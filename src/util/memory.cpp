#include "memory.hpp"
#include <Psapi.h>
#include <vector>
#include <cstring>
#include <algorithm>
#include "safe_call.hpp"

namespace pumkim::mem {

bool IsReadable(const void* ptr, size_t size) {
    if (!ptr || size == 0) return false;
    // Cheap range sanity check first (user-mode canonical range on x64).
    auto p = reinterpret_cast<uintptr_t>(ptr);
    if (p < 0x10000) return false;
    if (p > 0x7FFFFFFFFFFFULL) return false;

    MEMORY_BASIC_INFORMATION mbi{};
    const SIZE_T q = VirtualQuery(ptr, &mbi, sizeof(mbi));
    if (q != sizeof(mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    // Writable-execute/read-only/read-write etc are all readable except NOACCESS/GUARD.
    const DWORD prot = mbi.Protect & 0xff;
    const bool readable =
        prot == PAGE_READONLY || prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
        prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
    if (!readable) return false;

    const auto base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
    const auto end = base + mbi.RegionSize;
    return (p + size) > p && (p + size) <= end;
}

bool IsWritable(const void* ptr, size_t size) {
    if (!ptr || size == 0) return false;
    auto p = reinterpret_cast<uintptr_t>(ptr);
    if (p < 0x10000) return false;
    if (p > 0x7FFFFFFFFFFFULL) return false;

    MEMORY_BASIC_INFORMATION mbi{};
    const SIZE_T q = VirtualQuery(ptr, &mbi, sizeof(mbi));
    if (q != sizeof(mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD prot = mbi.Protect & 0xff;
    const bool writable =
        prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
        prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
    if (!writable) return false;

    const auto base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
    const auto end = base + mbi.RegionSize;
    return (p + size) > p && (p + size) <= end;
}

std::string ReadIl2CppString(uintptr_t strPtr) {
    return ReadIl2CppStringSafe(strPtr, 128);
}

std::string ReadIl2CppStringSafe(uintptr_t strPtr, size_t maxChars) {
    if (strPtr < 0x10000 || strPtr > 0x7FFFFFFFFFFFULL) return {};
    // Il2CppString: [klass][monitor][length][chars...]
    int32_t length = 0;
    if (!Read<int32_t>(strPtr + 0x10, length)) return {};
    if (length < 0) return {};
    const size_t cap = std::min<size_t>(maxChars, 256);
    const size_t charsToRead = std::min<size_t>(static_cast<size_t>(length), cap);
    if (charsToRead == 0) return {};

    std::wstring ws;
    ws.resize(charsToRead);
    if (!IsReadable(reinterpret_cast<const void*>(strPtr + 0x14), charsToRead * sizeof(wchar_t))) return {};

    const bool ok = pumkim::safe::Run([&]() {
        std::memcpy(ws.data(), reinterpret_cast<const void*>(strPtr + 0x14), charsToRead * sizeof(wchar_t));
    });
    if (!ok) return {};

    // UTF-16 -> UTF-8 (simple BMP-safe)
    std::string out;
    out.reserve(ws.size());
    for (wchar_t wc : ws) {
        if (wc == 0) break;
        const unsigned short c = static_cast<unsigned short>(wc);
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | ((c >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | ((c >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

uintptr_t GetModuleBase(const wchar_t* name) {
    HMODULE h = GetModuleHandleW(name);
    return reinterpret_cast<uintptr_t>(h);
}

size_t GetModuleSize(const wchar_t* name) {
    HMODULE h = GetModuleHandleW(name);
    if (!h) return 0;
    MODULEINFO mi{};
    if (!GetModuleInformation(GetCurrentProcess(), h, &mi, sizeof(mi))) return 0;
    return static_cast<size_t>(mi.SizeOfImage);
}

} // namespace pumkim::mem
