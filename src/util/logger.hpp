#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>
#include <filesystem>

namespace pumkim::log {

void Init();
void Info(const char* fmt, ...);
void Warn(const char* fmt, ...);
void Error(const char* fmt, ...);
std::filesystem::path LogPath();

} // namespace pumkim::log
