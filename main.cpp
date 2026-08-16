#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <dxgi.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <vector>
#include <cmath>
#include <cstdio>

#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma warning(disable: 4996)

const char* VERSION = "1.0";

HWND g_hWnd = NULL;
WNDPROC g_OriginalWndProc = NULL;
bool g_bInitialized = false;
bool g_bMenuOpen = false;

// Для D3D9 перехват
IDirect3DDevice9* g_pD3D9Device = NULL;
typedef HRESULT(__stdcall* PresentD3D9)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
PresentD3D9 oPresentD3D9 = nullptr;

// Для рендеринга ImGui используем D3D11 (создаём отдельное устройство)
ID3D11Device* g_pImGuiDevice = NULL;
ID3D11DeviceContext* g_pImGuiContext = NULL;
ID3D11RenderTargetView* g_pImGuiRT = NULL;
IDXGISwapChain* g_pImGuiSwapChain = NULL; // для рендеринга в оверлей

// Настройки меню (как в Lua)
const char* tabNames[] = { "AimBot", "AutoShot", "Other" };
int currentTab = 0;

struct AimBotSettings {
    bool Enable = false;
    bool IsFire = false;
    float Smooth = 5.0f;
    float Radius = 80.0f;
    float SafeZone = 1.0f;
    float SuperSmooth = 1.0f;
    bool VisibleCheck = false;
    bool DynamicSmooth = false;
    bool IgnoreRange = false;
    bool IgnoreStun = false;
    bool DrawFOV = false;
    bool DrawShoot = false;
} aimBot;

struct AutoShotSettings {
    bool Enable = false;
    int Key = 82;
    float Distance = 50.0f;
    float Delay = 1.0f;
} autoShot;

struct OtherSettings {
    bool Poluslide = false;
    bool AutoCbug = false;
    bool AutoScroll = false;
} other;

// ======== Отрисовка меню ========
void RenderMenu() {
    if (!g_bMenuOpen) return;

    ImGui::SetNextWindowSize(ImVec2(490, 450), ImGuiCond_Once);
    ImGui::SetNextWindowPos(ImVec2(100, 100), ImGuiCond_Once);
    ImGui::Begin("AmegaAim", nullptr,
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse);

    // Левая панель
    ImGui::BeginChild("##buttons", ImVec2(205, 150), true,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.05f, 0.5f));

    for (int i = 0; i < 3; i++) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (currentTab == i) {
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(p.x, p.y + 10),
                ImVec2(p.x + 3, p.y + 35),
                ImGui::GetColorU32(ImGuiCol_ButtonHovered),
                5.0f);
        }
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.5f, 0.5f, 0.5f, (currentTab == i) ? 0.1f : 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.5f, 0.5f, 0.5f, 0.15f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.5f, 0.5f, 0.5f, 0.1f));
        ImGui::SetCursorPosX(10);
        if (ImGui::Button(tabNames[i], ImVec2(182, 35))) {
            if (currentTab != i) currentTab = i;
        }
        ImGui::PopStyleColor(3);
    }
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("##sliders", ImVec2(245, 150), true);
    if (currentTab == 0) {
        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 75, ImGui::GetCursorPosY() + 35));
        if (ImGui::Button("Enable", ImVec2(50, 20))) aimBot.Enable = !aimBot.Enable;
        ImGui::SameLine();
        ImGui::Text("Enable");
        if (aimBot.Enable) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 75);
            if (ImGui::Button("IsFire", ImVec2(50, 20))) aimBot.IsFire = !aimBot.IsFire;
            ImGui::SameLine();
            ImGui::Text("IsFire");
        }
    }
    else if (currentTab == 1) {
        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 70, ImGui::GetCursorPosY() + 50));
        if (ImGui::Button("Enable", ImVec2(50, 20))) autoShot.Enable = !autoShot.Enable;
        ImGui::SameLine();
        ImGui::Text("Enable");
    }
    ImGui::EndChild();

    ImGui::SetCursorPos(ImVec2(15, 175));
    ImGui::BeginChild("##toggles and sliders", ImVec2(462, 260), true);

    if (currentTab == 0) {
        ImGui::PushItemWidth(140);
        if (ImGui::SliderFloat("##Smooth", &aimBot.Smooth, 1.0f, 25.0f, "%.1f")) {}
        ImGui::SameLine(165);
        ImGui::Text("Smooth");
        ImGui::SameLine();
        ImGui::SetCursorPosX(227);
        if (ImGui::SliderFloat("##Radius", &aimBot.Radius, 1.0f, 300.0f, "%.1f")) {}
        ImGui::SameLine(375);
        ImGui::Text("Radius");

        if (ImGui::SliderFloat("##SafeZone", &aimBot.SafeZone, 1.0f, 300.0f, "%.1f")) {}
        ImGui::SameLine(165);
        ImGui::Text("SafeZone");
        ImGui::SameLine();
        ImGui::SetCursorPosX(227);
        if (ImGui::SliderFloat("##SuperSmooth", &aimBot.SuperSmooth, 1.0f, 25.0f, "%.1f")) {}
        ImGui::SameLine(375);
        ImGui::Text("SuperSmooth");

        if (ImGui::Button("VisibleCheck", ImVec2(100, 20))) aimBot.VisibleCheck = !aimBot.VisibleCheck;
        ImGui::SameLine();
        ImGui::Text("VisibleCheck");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 30);
        if (ImGui::Button("DynamicSmooth", ImVec2(100, 20))) aimBot.DynamicSmooth = !aimBot.DynamicSmooth;
        ImGui::SameLine();
        ImGui::Text("DynamicSmooth");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 20);
        if (ImGui::Button("IgnoreRange", ImVec2(100, 20))) aimBot.IgnoreRange = !aimBot.IgnoreRange;
        ImGui::SameLine();
        ImGui::Text("IgnoreRange");

        if (ImGui::Button("IgnoreStun", ImVec2(100, 20))) aimBot.IgnoreStun = !aimBot.IgnoreStun;
        ImGui::SameLine();
        ImGui::Text("IgnoreStun");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 40);
        if (ImGui::Button("DrawFOV", ImVec2(100, 20))) aimBot.DrawFOV = !aimBot.DrawFOV;
        ImGui::SameLine();
        ImGui::Text("DrawFOV");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 59);
        if (ImGui::Button("DrawShoot", ImVec2(100, 20))) aimBot.DrawShoot = !aimBot.DrawShoot;
        ImGui::SameLine();
        ImGui::Text("DrawShoot");

        ImGui::Separator();
        if (ImGui::Button("Silent Aim", ImVec2(100, 20))) {}
        ImGui::SameLine();
        ImGui::Text("Silent Aim");
        ImGui::PopItemWidth();
    }
    else if (currentTab == 1) {
        ImGui::PushItemWidth(150);
        ImGui::BeginGroup();
        ImGui::Text("Key Pressed: R");
        ImGui::InputText("##id_key_shoot", (char*)&autoShot.Key, 4);
        ImGui::SameLine();
        if (ImGui::Button("Delete")) autoShot.Key = 0;
        if (ImGui::SliderFloat("##delay", &autoShot.Delay, 0.0f, 10.0f, "%.1f")) {}
        ImGui::SameLine();
        ImGui::Text("Delay");
        if (ImGui::SliderFloat("##Distance", &autoShot.Distance, 0.0f, 900.0f, "%.1f")) {}
        ImGui::SameLine();
        ImGui::Text("Distance");
        ImGui::EndGroup();
        ImGui::PopItemWidth();
    }
    else if (currentTab == 2) {
        if (ImGui::Button("Poluslide", ImVec2(100, 20))) other.Poluslide = !other.Poluslide;
        ImGui::SameLine();
        ImGui::Text("Poluslide");
        if (ImGui::Button("Auto +C", ImVec2(100, 20))) other.AutoCbug = !other.AutoCbug;
        ImGui::SameLine();
        ImGui::Text("Auto +C");
        if (ImGui::Button("Auto Scroll Gun", ImVec2(100, 20))) other.AutoScroll = !other.AutoScroll;
        ImGui::SameLine();
        ImGui::Text("Auto Scroll Gun(slide)");
    }

    ImGui::EndChild();
    ImGui::End();
}

// ======== Обработчик окна ========
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK HookedWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;
    if (msg == WM_KEYDOWN && wParam == VK_INSERT) {
        g_bMenuOpen = !g_bMenuOpen;
        return true;
    }
    return CallWindowProc(g_OriginalWndProc, hWnd, msg, wParam, lParam);
}

// ======== Инициализация ImGui через D3D11 ========
void InitImGui() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;
    ImGui_ImplWin32_Init(g_hWnd);

    // Создаём D3D11 устройство для рендеринга оверлея
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.Width = 1;
    sd.BufferDesc.Height = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = g_hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;

    D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &g_pImGuiSwapChain, &g_pImGuiDevice, NULL, &g_pImGuiContext);
    if (g_pImGuiSwapChain) {
        ID3D11Texture2D* pBackBuffer;
        g_pImGuiSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer);
        g_pImGuiDevice->CreateRenderTargetView(pBackBuffer, NULL, &g_pImGuiRT);
        pBackBuffer->Release();
    }

    ImGui_ImplDX11_Init(g_pImGuiDevice, g_pImGuiContext);

    // Фиолетовая тема
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.WindowPadding = ImVec2(15, 15);
    style.WindowRounding = 6.0f;
    style.FramePadding = ImVec2(5, 5);
    style.FrameRounding = 5.0f;
    style.ItemSpacing = ImVec2(12, 8);
    style.ItemInnerSpacing = ImVec2(8, 6);
    style.IndentSpacing = 25.0f;
    style.ScrollbarSize = 15;
    style.ScrollbarRounding = 9.0f;
    style.GrabMinSize = 5.0f;
    style.GrabRounding = 3.0f;
    style.ChildRounding = 7.0f;
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.14f, 0.12f, 0.16f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.05f, 0.05f, 0.10f, 0.90f);
    colors[ImGuiCol_Border] = ImVec4(0.89f, 0.85f, 0.92f, 0.30f);
    colors[ImGuiCol_Separator] = ImVec4(0.89f, 0.85f, 0.92f, 0.30f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.30f, 0.20f, 0.39f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.41f, 0.19f, 0.63f, 0.68f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.41f, 0.19f, 0.63f, 0.45f);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.41f, 0.19f, 0.63f, 0.35f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.41f, 0.19f, 0.63f, 0.78f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.30f, 0.20f, 0.39f, 0.57f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.30f, 0.20f, 0.39f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.41f, 0.19f, 0.63f, 0.31f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.41f, 0.19f, 0.63f, 0.78f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.56f, 0.61f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.41f, 0.19f, 0.63f, 0.44f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.41f, 0.19f, 0.63f, 0.86f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.64f, 0.33f, 0.94f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.41f, 0.19f, 0.63f, 0.76f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.41f, 0.19f, 0.63f, 0.86f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.41f, 0.19f, 0.63f, 0.20f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.41f, 0.19f, 0.63f, 0.78f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_PlotLines] = ImVec4(0.89f, 0.85f, 0.92f, 0.63f);
    colors[ImGuiCol_PlotLinesHovered] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_PlotHistogram] = ImVec4(0.89f, 0.85f, 0.92f, 0.63f);
    colors[ImGuiCol_PlotHistogramHovered] = ImVec4(0.41f, 0.19f, 0.63f, 1.00f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.41f, 0.19f, 0.63f, 0.43f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.20f, 0.20f, 0.20f, 0.35f);
}

// ======== Хук Present D3D9 ========
HRESULT __stdcall HookedPresent9(IDirect3DDevice9* device, const RECT* pSourceRect, const RECT* pDestRect,
    HWND hDestWindowOverride, const RGNDATA* pDirtyRegion) {
    if (!g_bInitialized) {
        g_hWnd = GetActiveWindow();
        g_pD3D9Device = device;
        g_OriginalWndProc = (WNDPROC)SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)HookedWndProc);
        InitImGui(); // создаёт D3D11 устройство для ImGui
        g_bInitialized = true;
    }

    static bool lastIns = false;
    bool currIns = GetAsyncKeyState(VK_INSERT) & 0x8000;
    if (currIns && !lastIns) g_bMenuOpen = !g_bMenuOpen;
    lastIns = currIns;

    if (g_bMenuOpen) {
        // Рендерим меню в отдельный swapchain (оверлей поверх игры)
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        RenderMenu();
        ImGui::Render();

        g_pImGuiContext->OMSetRenderTargets(1, &g_pImGuiRT, NULL);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        // Показываем оверлей
        g_pImGuiSwapChain->Present(0, 0);
    }

    return oPresentD3D9(device, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion);
}

// ======== Установка хука D3D9 ========
void HookD3D9() {
    WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, DefWindowProc, 0, 0, GetModuleHandle(NULL), NULL, NULL, NULL, NULL, L"Dummy", NULL };
    RegisterClassEx(&wc);
    HWND hWnd = CreateWindowEx(0, L"Dummy", L"Dummy", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);

    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hWnd;

    IDirect3DDevice9* device = nullptr;
    if (d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hWnd,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &device) == D3D_OK) {
        DWORD* vtable = *(DWORD**)device;
        DWORD oldProtect;
        VirtualProtect(&vtable[17], sizeof(DWORD), PAGE_EXECUTE_READWRITE, &oldProtect);
        oPresentD3D9 = (PresentD3D9)vtable[17];
        vtable[17] = (DWORD)&HookedPresent9;
        VirtualProtect(&vtable[17], sizeof(DWORD), oldProtect, &oldProtect);
        device->Release();
    }
    if (d3d) d3d->Release();
    DestroyWindow(hWnd);
    UnregisterClass(L"Dummy", wc.hInstance);
}

// ======== Главный поток ========
DWORD WINAPI MainThread(LPVOID lpReserved) {
    Sleep(2000);
    HookD3D9();

    AllocConsole();
    freopen("CONOUT$", "w", stdout);
    printf("[+] Чит заинжекчен. Версия: %s\n", VERSION);
    printf("[+] Хук D3D9 установлен. Нажмите Insert для меню.\n");
    return 0;
}

BOOL WINAPI DllMain(HMODULE hMod, DWORD dwReason, LPVOID lpReserved) {
    if (dwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hMod);
        CreateThread(NULL, 0, MainThread, NULL, 0, NULL);
    }
    return TRUE;
}