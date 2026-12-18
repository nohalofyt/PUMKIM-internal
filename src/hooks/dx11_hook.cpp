#include "dx11_hook.hpp"
#include "../util/logger.hpp"
#include "../util/safe_call.hpp"
#include "../ui/menu.hpp"
#include "../game/state.hpp"
#include "../game/game_manager.hpp"

#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <d3d11.h>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace pumkim::hooks {

static PresentFn oPresent = nullptr;
static ResizeBuffersFn oResizeBuffers = nullptr;
static WndProcFn oWndProc = nullptr;

static HWND g_hwnd = nullptr;
static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static std::atomic<bool> g_imguiInit{false};
static std::atomic<bool> g_shuttingDown{false};
static std::atomic<bool> g_imguiBroken{false};
static std::atomic<uint32_t> g_frameFaults{0};
static std::atomic<int> g_lastRenderStage{0}; // 0=none 1=esp 2=header 3=tab
static std::atomic<int> g_lastRenderTab{-1};

HWND GetGameWindow() { return g_hwnd; }
ID3D11Device* GetDevice() { return g_device; }
ID3D11DeviceContext* GetContext() { return g_context; }

static void CleanupRenderTarget() {
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
}

static void CreateRenderTarget(IDXGISwapChain* swapChain) {
    CleanupRenderTarget();
    if (!g_device || !swapChain) return;
    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backBuffer)) && backBuffer) {
        g_device->CreateRenderTargetView(backBuffer, nullptr, &g_rtv);
        backBuffer->Release();
    }
}

static LRESULT CALLBACK WndProcHook(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_imguiInit.load() && !g_imguiBroken.load()) {
        // toggle menu (INSERT)
        if (msg == WM_KEYDOWN && wParam == VK_INSERT) {
            {
                std::lock_guard<std::mutex> lk(GState().uiMutex());
                GState().ui().menuOpen = !GState().ui().menuOpen;
            }
            return 0;
        }
        // feed imgui when menu is open
        bool menuOpen = false;
        { std::lock_guard<std::mutex> lk(GState().uiMutex()); menuOpen = GState().ui().menuOpen; }
        if (menuOpen) {
            if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
                return true;
            // block game input when menu open for clicks/keys that imgui wants
            ImGuiIO& io = ImGui::GetIO();
            if (io.WantCaptureMouse && (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST)) return true;
            if (io.WantCaptureKeyboard && (msg >= WM_KEYFIRST && msg <= WM_KEYLAST)) return true;
        }
    }
    return CallWindowProcW(oWndProc, hWnd, msg, wParam, lParam);
}

static void InitImGui(IDXGISwapChain* swapChain) {
    if (g_imguiInit.load()) return;
    if (!swapChain) return;

    if (FAILED(swapChain->GetDevice(__uuidof(ID3D11Device), (void**)&g_device)) || !g_device) {
        log::Error("SwapChain->GetDevice falhou.");
        return;
    }
    g_device->GetImmediateContext(&g_context);
    if (!g_context) {
        log::Error("GetImmediateContext retornou null.");
        return;
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    swapChain->GetDesc(&sd);
    g_hwnd = sd.OutputWindow;
    if (!g_hwnd) { log::Error("OutputWindow nulo."); return; }

    CreateRenderTarget(swapChain);
    if (!g_rtv) { log::Error("CreateRenderTarget falhou."); return; }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // no ini spam
    io.LogFilename = nullptr;

    // load font (Segoe UI) - fallback to default
    ImFontConfig cfg{};
    cfg.PixelSnapH = true;
    cfg.OversampleH = 2; cfg.OversampleV = 2;
    const char* fontPath = "C:\\Windows\\Fonts\\segoeui.ttf";
    ImFont* font = io.Fonts->AddFontFromFileTTF(fontPath, 16.0f, &cfg, io.Fonts->GetGlyphRangesDefault());
    if (!font) {
        io.Fonts->AddFontDefault();
        log::Warn("Segoe UI nao carregada, usando fonte padrao.");
    }

    ui::ApplyStyle();

    if (!ImGui_ImplWin32_Init(g_hwnd)) {
        log::Error("ImGui_ImplWin32_Init falhou.");
        return;
    }
    if (!ImGui_ImplDX11_Init(g_device, g_context)) {
        log::Error("ImGui_ImplDX11_Init falhou.");
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return;
    }

    // load textures (logo/background) now that device is ready
    ui::LoadTextures(g_device);

    oWndProc = (WndProcFn)SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)WndProcHook);

    g_imguiInit.store(true);
    log::Info("ImGui inicializado.");
}

static HRESULT __stdcall PresentHook(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
    if (g_shuttingDown.load()) return oPresent(swapChain, syncInterval, flags);
    if (!oPresent) return DXGI_ERROR_INVALID_CALL;

    if (!g_imguiInit.load() && !g_imguiBroken.load()) {
        const bool initOk = pumkim::safe::Run([&]() { InitImGui(swapChain); });
        if (!initOk) {
            log::Error("InitImGui falhou com excecao capturada; overlay desativado.");
            g_imguiBroken.store(true);
        }
    }

    // Game state tick: leaf calls are guarded individually (mem/sig/il2cpp).
    // No big VEH/longjmp guard here to avoid skipping C++ destructors.
    game::Tick();
    {
        GameSnapshot snap = GState().read();
        game::ApplyLocalPatches(snap);
    }

    // ImGui frame: guarded. If this faults, mark ImGui broken and stop rendering.
    if (g_imguiInit.load() && !g_imguiBroken.load() && g_rtv && g_context) {
        // Snapshot UI state outside the guard (no mutex/locks inside safe::Run).
        UiState uiCopy;
        { std::lock_guard<std::mutex> lk(GState().uiMutex()); uiCopy = GState().ui(); }
        GameSnapshot snap = GState().read();
        UiState newUi = uiCopy;
        int frameStage = 0;
        int frameTab = uiCopy.activeTab;

        const bool frameOk = pumkim::safe::Run([&]() {
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();

            frameStage = 1; // rendering
            newUi = ui::Render(snap, uiCopy);
            frameStage = 2; // rendered

            ImGui::Render();
            g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            frameStage = 3; // presented
        });

        if (!frameOk) {
            const uint32_t n = g_frameFaults.fetch_add(1) + 1;
            log::Error("Falha capturada no frame ImGui (#%u, stage=%d, tab=%d). Overlay desativado para manter o jogo vivo.", (unsigned)n, frameStage, frameTab);
            g_imguiBroken.store(true);
            // Try to recover ImGui context so the game can keep running cleanly.
            pumkim::safe::Run([&]() {
                ImGui::EndFrame();
            });
        } else {
            // Write back UI, preserving fields mutated by WndProc/actions.
            std::lock_guard<std::mutex> lk(GState().uiMutex());
            UiState& live = GState().ui();
            const bool menuToggledByWndProc = (live.menuOpen != uiCopy.menuOpen);
            const std::string lastAction = live.lastAction;
            const std::string lastStatus = live.lastActionStatus;
            const bool menuOpenNow = live.menuOpen; // read after potential wndproc toggle

            live = newUi;

            // Preserve action status messages written by Action* during this render.
            if (!lastAction.empty()) {
                live.lastAction = lastAction;
                live.lastActionStatus = lastStatus;
            }
            // Preserve INSERT toggle from WndProc that happened while we were rendering.
            if (menuToggledByWndProc) {
                live.menuOpen = menuOpenNow;
            }
        }
    }

    return oPresent(swapChain, syncInterval, flags);
}

static HRESULT __stdcall ResizeBuffersHook(IDXGISwapChain* swapChain, UINT bufferCount, UINT width, UINT height, DXGI_FORMAT newFormat, UINT swapChainFlags) {
    if (g_imguiInit.load() && !g_imguiBroken.load()) {
        ImGui_ImplDX11_InvalidateDeviceObjects();
        CleanupRenderTarget();
    }
    HRESULT hr = oResizeBuffers ? oResizeBuffers(swapChain, bufferCount, width, height, newFormat, swapChainFlags) : DXGI_ERROR_INVALID_CALL;
    if (SUCCEEDED(hr) && g_imguiInit.load() && !g_imguiBroken.load()) {
        CreateRenderTarget(swapChain);
        ImGui_ImplDX11_CreateDeviceObjects();
    }
    return hr;
}

static bool CreateDeviceAndGetVTable(void** vtable, size_t /*count*/) {
    WNDCLASSEXW wc{ sizeof(WNDCLASSEXW), CS_CLASSDC, DefWindowProcW, 0,0, GetModuleHandleW(nullptr), nullptr,nullptr,nullptr,nullptr, L"PUMKIM_DX", nullptr };
    RegisterClassExW(&wc);
    HWND tmpWnd = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0,0,100,100, nullptr,nullptr,wc.hInstance,nullptr);
    if (!tmpWnd) {
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        log::Error("CreateWindowW temp falhou.");
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = tmpWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    IDXGISwapChain* sc = nullptr;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &level, 1,
        D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);
    if (FAILED(hr) || !sc) {
        if (sc) sc->Release();
        if (ctx) ctx->Release();
        if (dev) dev->Release();
        DestroyWindow(tmpWnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        log::Error("D3D11CreateDeviceAndSwapChain (temp) falhou: 0x%X", (unsigned)hr);
        return false;
    }

    void** scVt = *reinterpret_cast<void***>(sc);
    // copy needed entries
    vtable[8] = scVt[8];   // Present
    vtable[13] = scVt[13]; // ResizeBuffers

    sc->Release(); ctx->Release(); dev->Release();
    DestroyWindow(tmpWnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return true;
}

bool Init() {
    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) {
        log::Error("MH_Initialize falhou: %d", (int)st);
        return false;
    }

    void* vt[16]{};
    if (!CreateDeviceAndGetVTable(vt, 16)) return false;

    if (MH_CreateHook(vt[8], reinterpret_cast<LPVOID>(&PresentHook), reinterpret_cast<LPVOID*>(&oPresent)) != MH_OK) {
        log::Error("MH_CreateHook Present falhou.");
        return false;
    }
    if (MH_CreateHook(vt[13], reinterpret_cast<LPVOID>(&ResizeBuffersHook), reinterpret_cast<LPVOID*>(&oResizeBuffers)) != MH_OK) {
        log::Error("MH_CreateHook ResizeBuffers falhou.");
        return false;
    }
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        log::Error("MH_EnableHook falhou.");
        return false;
    }

    log::Info("Hooks DX11 instalados.");
    return true;
}

void Shutdown() {
    g_shuttingDown.store(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    if (oWndProc && g_hwnd) {
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)oWndProc);
        oWndProc = nullptr;
    }

    if (g_imguiInit.load() && !g_imguiBroken.load()) {
        // Best effort only.
        pumkim::safe::Run([&]() {
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
        });
        g_imguiInit.store(false);
    }
    CleanupRenderTarget();
    if (g_context) { g_context->Release(); g_context = nullptr; }
    if (g_device) { g_device->Release(); g_device = nullptr; }

    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    log::Info("Hooks DX11 removidos.");
}

} // namespace pumkim::hooks
