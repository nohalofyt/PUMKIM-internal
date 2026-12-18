#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <string>
#include <filesystem>

namespace fs = std::filesystem;

static void PrintErr(const char* what) {
    DWORD e = GetLastError();
    std::fprintf(stderr, "[ERRO] %s (GetLastError=%lu)\n", what, e);
}

static void PauseExit() {
    std::printf("\nPressione ENTER para sair...");
    std::fflush(stdout);
    int c = std::getchar();
    (void)c;
}

static bool EnableDebugPrivilege() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    if (!LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &tp.Privileges[0].Luid)) {
        CloseHandle(token);
        return false;
    }
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    const BOOL ok = AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    const DWORD err = GetLastError();
    CloseHandle(token);
    return ok && err == ERROR_SUCCESS;
}

static DWORD FindProcessId(const std::wstring& exeName) {
    DWORD pid = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exeName.c_str()) == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static fs::path GetExeDir() {
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return fs::current_path();
    fs::path p(buf);
    return p.parent_path();
}

static bool FileExists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec) && fs::is_regular_file(p, ec);
}

static fs::path ResolveDllPath(int argc, wchar_t** argv) {
    if (argc >= 3 && argv[2] && argv[2][0]) {
        return fs::path(argv[2]);
    }

    const fs::path base = GetExeDir();
    const fs::path candidates[] = {
        base / L"PUMKIM_internal.dll",
        base / L"PUMKIM" / L"PUMKIM_internal.dll",
        base / L"PUMKIM_internal" / L"PUMKIM_internal.dll",
        base / L"build-mingw" / L"libPUMKIM_internal.dll",
    };
    for (const auto& c : candidates) {
        if (FileExists(c)) return c;
    }
    return candidates[0];
}

int wmain(int argc, wchar_t** argv) {
    std::wprintf(L"PUMKIM loader\n");
    std::wprintf(L"=============\n\n");

    EnableDebugPrivilege(); // best-effort

    const std::wstring processName = (argc >= 2 && argv[1] && argv[1][0]) ? argv[1] : L"Among Us.exe";

    fs::path dllPath = ResolveDllPath(argc, argv);

    std::error_code ec;
    dllPath = fs::weakly_canonical(dllPath, ec);
    if (ec) {
        ec.clear();
        dllPath = fs::absolute(dllPath, ec);
        if (ec) dllPath = GetExeDir() / L"PUMKIM_internal.dll";
    }

    std::wprintf(L"Processo alvo: %ls\n", processName.c_str());
    std::wprintf(L"DLL: %ls\n\n", dllPath.c_str());

    if (!FileExists(dllPath)) {
        std::fwprintf(stderr, L"[ERRO] DLL nao encontrada: %ls\n", dllPath.c_str());
        std::fwprintf(stderr, L"Coloque PUMKIM_internal.dll na mesma pasta do PUMKIM.exe (ou dentro da pasta PUMKIM\\).\n");
        std::fwprintf(stderr, L"Tambem pode passar: PUMKIM.exe \"Among Us.exe\" \"C:\\caminho\\PUMKIM_internal.dll\"\n");
        PauseExit();
        return 1;
    }

    DWORD pid = FindProcessId(processName);
    if (!pid) {
        std::fwprintf(stderr, L"[ERRO] Processo nao encontrado: %ls\n", processName.c_str());
        std::fwprintf(stderr, L"Abra o Among Us e rode o PUMKIM.exe de novo (como administrador).\n");
        PauseExit();
        return 1;
    }
    std::wprintf(L"PID encontrado: %lu\n", pid);

    HANDLE proc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!proc) {
        PrintErr("OpenProcess falhou. Rode como Administrador.");
        PauseExit();
        return 1;
    }

    const std::wstring dllPathW = dllPath.wstring();
    const SIZE_T bytes = (dllPathW.size() + 1) * sizeof(wchar_t);

    void* remote = VirtualAllocEx(proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        PrintErr("VirtualAllocEx falhou");
        CloseHandle(proc);
        PauseExit();
        return 1;
    }

    if (!WriteProcessMemory(proc, remote, dllPathW.c_str(), bytes, nullptr)) {
        PrintErr("WriteProcessMemory falhou");
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        PauseExit();
        return 1;
    }

    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (!k32) {
        PrintErr("GetModuleHandleW(kernel32.dll) falhou");
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        PauseExit();
        return 1;
    }

    auto loadLib = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(k32, "LoadLibraryW"));
    if (!loadLib) {
        PrintErr("GetProcAddress(LoadLibraryW) falhou");
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        PauseExit();
        return 1;
    }

    HANDLE th = CreateRemoteThread(proc, nullptr, 0, loadLib, remote, 0, nullptr);
    if (!th) {
        PrintErr("CreateRemoteThread falhou");
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        PauseExit();
        return 1;
    }

    WaitForSingleObject(th, 10000);

    DWORD exitCode = 0;
    if (GetExitCodeThread(th, &exitCode)) {
        if (exitCode == 0) {
            std::fwprintf(stderr, L"[ERRO] LoadLibraryW retornou NULL no processo alvo. A DLL nao carregou.\n");
            std::fwprintf(stderr, L"Verifique: arquitetura x64, caminho da DLL, e dependencias.\n");
            CloseHandle(th);
            VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
            CloseHandle(proc);
            PauseExit();
            return 1;
        } else {
            std::wprintf(L"LoadLibraryW retornou 0x%lX\n", static_cast<unsigned long>(exitCode));
        }
    }

    CloseHandle(th);
    VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
    CloseHandle(proc);

    std::wprintf(L"\n[OK] DLL injetada com sucesso.\n");
    std::wprintf(L"No jogo: INSERT abre/fecha o menu. END descarrega a DLL.\n");
    std::wprintf(L"Log: %%TEMP%%\\PUMKIM_internal.log\n");
    PauseExit();
    return 0;
}
