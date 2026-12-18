#pragma once
#include <cstdint>
#include <cstddef>
#include <csetjmp>
#include <cstring>
#include <windows.h>

namespace pumkim::safe {

// Crash guard for game-function calls and raw memory access.
// Uses VEH + setjmp/longjmp so a bad RVA / bad pointer does not kill the game
// process. Works with both MinGW (no SEH) and MSVC builds.
//
// Nestable: an inner Run() becomes the active catch point; faults jump to the
// innermost active Run(). Outer state is restored when the inner Run() returns.
//
// Rules:
// - Only guard leaf operations that do NOT hold mutexes or own RAII resources.
//   longjmp skips C++ destructors.
// - Do not hold std::mutex / std::lock_guard inside a guarded region.

struct GuardState {
    jmp_buf env{};
    volatile long active{0};     // 1 = inside guarded region
    volatile unsigned long code{0};
};

inline GuardState& TlsGuard() {
    static thread_local GuardState s;
    return s;
}

inline void*& VehHandleStorage() {
    static void* h = nullptr;
    return h;
}

inline LONG CALLBACK VehHandler(PEXCEPTION_POINTERS info) {
    if (!info || !info->ExceptionRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    const bool fatal =
        code == EXCEPTION_ACCESS_VIOLATION ||
        code == EXCEPTION_IN_PAGE_ERROR ||
        code == EXCEPTION_ILLEGAL_INSTRUCTION ||
        code == EXCEPTION_PRIV_INSTRUCTION ||
        code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        code == EXCEPTION_INT_OVERFLOW ||
        code == EXCEPTION_FLT_DIVIDE_BY_ZERO ||
        code == EXCEPTION_FLT_INVALID_OPERATION ||
        code == EXCEPTION_FLT_INEXACT_RESULT ||
        code == EXCEPTION_FLT_OVERFLOW ||
        code == EXCEPTION_FLT_UNDERFLOW ||
        code == EXCEPTION_FLT_STACK_CHECK;
    // Deliberately NOT catching EXCEPTION_STACK_OVERFLOW (unsafe to recover),
    // heap corruption (0xC0000374) or fast-fail (0xC0000409).
    if (!fatal) return EXCEPTION_CONTINUE_SEARCH;

    GuardState& g = TlsGuard();
    if (InterlockedCompareExchange(const_cast<volatile long*>(&g.active), 0, 0) == 0) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    g.code = code;
    InterlockedExchange(const_cast<volatile long*>(&g.active), 0);
    // Jump back to the innermost active Run(). Destructors inside the guarded
    // lambda are skipped by design.
    longjmp(g.env, 1);
    // not reached
    return EXCEPTION_CONTINUE_SEARCH;
}

inline void EnsureHandlerInstalled() {
    static volatile LONG installed = 0;
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&installed), 1, 0) == 0) {
        VehHandleStorage() = AddVectoredExceptionHandler(1 /*first*/, &VehHandler);
    }
}

inline void RemoveHandler() {
    void* h = VehHandleStorage();
    if (h) {
        RemoveVectoredExceptionHandler(h);
        VehHandleStorage() = nullptr;
    }
}

template<typename Fn>
#if defined(_MSC_VER)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
inline bool Run(Fn&& fn) noexcept {
    EnsureHandlerInstalled();
    GuardState& g = TlsGuard();

    // Save outer state so nested Run() calls are safe.
    jmp_buf outerEnv;
    std::memcpy(static_cast<void*>(&outerEnv), static_cast<const void*>(&g.env), sizeof(jmp_buf));
    const long outerActive = g.active;
    const unsigned long outerCode = g.code;

    g.code = 0;
    if (setjmp(g.env) == 0) {
        InterlockedExchange(const_cast<volatile long*>(&g.active), 1);
        fn();
        InterlockedExchange(const_cast<volatile long*>(&g.active), 0);
        // Restore outer guard context.
        std::memcpy(static_cast<void*>(&g.env), static_cast<const void*>(&outerEnv), sizeof(jmp_buf));
        g.active = outerActive;
        g.code = outerCode;
        return true;
    }

    // Returned via longjmp from VEH handler (fault inside this Run's lambda).
    InterlockedExchange(const_cast<volatile long*>(&g.active), 0);
    const unsigned long faultCode = g.code;
    // Restore outer guard context.
    std::memcpy(static_cast<void*>(&g.env), static_cast<const void*>(&outerEnv), sizeof(jmp_buf));
    g.active = outerActive;
    g.code = outerCode;
    (void)faultCode;
    return false;
}

template<typename Fn, typename Ret>
inline Ret Run(Fn&& fn, Ret fallback) noexcept {
    Ret out = fallback;
    const bool ok = Run([&]() { out = fn(); });
    return ok ? out : fallback;
}

} // namespace pumkim::safe
