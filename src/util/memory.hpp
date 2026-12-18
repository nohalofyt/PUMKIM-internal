#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <optional>
#include <Windows.h>
#include "safe_call.hpp"

namespace pumkim::mem {

bool IsReadable(const void* ptr, size_t size);
bool IsWritable(const void* ptr, size_t size);

template<typename T>
bool Read(uintptr_t address, T& out) {
    if (address < 0x10000) return false;
    if (!IsReadable(reinterpret_cast<const void*>(address), sizeof(T))) return false;
    return pumkim::safe::Run([&]() {
        out = *reinterpret_cast<const T*>(address);
    });
}

template<typename T>
bool Write(uintptr_t address, const T& value) {
    if (address < 0x10000) return false;
    if (!IsWritable(reinterpret_cast<const void*>(address), sizeof(T))) return false;
    return pumkim::safe::Run([&]() {
        *reinterpret_cast<T*>(address) = value;
    });
}

inline bool ReadPtr(uintptr_t address, uintptr_t& out) {
    out = 0;
    if (!Read<uintptr_t>(address, out)) return false;
    return out > 0x10000 && out < 0x7FFFFFFFFFFFULL;
}

std::string ReadIl2CppString(uintptr_t strPtr);
std::string ReadIl2CppStringSafe(uintptr_t strPtr, size_t maxChars = 64);

uintptr_t GetModuleBase(const wchar_t* name);
size_t    GetModuleSize(const wchar_t* name);

} // namespace pumkim::mem
