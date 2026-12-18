#include <Windows.h>
#include <thread>
#include <atomic>
#include "util/logger.hpp"
#include "game/il2cpp_resolver.hpp"
#include "hooks/dx11_hook.hpp"
#include "game/state.hpp"

namespace {

std::atomic<bool> g_unloading{false};
HMODULE g_module = nullptr;

DWORD WINAPI MainThread(LPVOID lpParam) {
    g_module = static_cast<HMODULE>(lpParam);

    pumkim::log::Init();
    pumkim::log::Info("PUMKIM internal carregando...");

    HMODULE ga = nullptr;
    for (int i = 0; i < 300; ++i) {
        ga = GetModuleHandleW(L"GameAssembly.dll");
        if (ga) break;
        Sleep(100);
    }
    if (!ga) {
        pumkim::log::Error("GameAssembly.dll nao apareceu. Abortando.");
        FreeLibraryAndExitThread(g_module, 0);
        return 0;
    }
    pumkim::log::Info("GameAssembly.dll encontrado: 0x%p", ga);

    for (int i = 0; i < 60 && !pumkim::il2cpp::Get().ready.load(std::memory_order_acquire); ++i) {
        if (pumkim::il2cpp::Init()) break;
        Sleep(500);
    }

    // Even if IL2CPP init fails here, keep retrying in-game via Tick() and still install hooks.
    bool hooked = false;
    for (int i = 0; i < 60 && !hooked; ++i) {
        hooked = pumkim::hooks::Init();
        if (!hooked) Sleep(500);
    }
    if (!hooked) {
        pumkim::log::Error("Falha ao instalar hooks DX11.");
    } else {
        pumkim::log::Info("PUMKIM internal ativo. INSERT abre/fecha menu. END descarrega.");
    }

    while (!g_unloading.load()) {
        if (GetAsyncKeyState(VK_END) & 1) {
            pumkim::log::Info("END pressionado, descarregando...");
            break;
        }
        Sleep(100);
    }

    pumkim::hooks::Shutdown();
    pumkim::GState().running.store(false);
    pumkim::log::Info("PUMKIM internal descarregado.");

    Sleep(300);
    FreeLibraryAndExitThread(g_module, 0);
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        HANDLE t = CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
