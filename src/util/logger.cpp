#include "logger.hpp"
#include <cstdio>
#include <cstdarg>
#include <mutex>
#include <fstream>

namespace pumkim::log {

static std::mutex g_m;
static std::filesystem::path g_path;
static bool g_inited = false;

static void writeLine(const char* level, const char* msg) {
    std::lock_guard<std::mutex> lk(g_m);
    std::ofstream f(g_path, std::ios::app);
    if (!f) return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char ts[64];
    sprintf_s(ts, "%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    f << "[" << ts << "][" << level << "] " << msg << "\n";
}

static void vlog(const char* level, const char* fmt, va_list ap) {
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    buf[sizeof(buf) - 1] = 0;
    writeLine(level, buf);
}

void Init() {
    std::lock_guard<std::mutex> lk(g_m);
    if (g_inited) return;
    wchar_t tmp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmp);
    g_path = std::filesystem::path(tmp) / "PUMKIM_internal.log";
    g_inited = true;
    std::ofstream f(g_path, std::ios::app);
    if (f) f << "\n=== PUMKIM internal start ===\n";
}

void Info(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vlog("INFO", fmt, ap); va_end(ap); }
void Warn(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vlog("WARN", fmt, ap); va_end(ap); }
void Error(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vlog("ERR", fmt, ap); va_end(ap); }
std::filesystem::path LogPath() { return g_path; }

} // namespace pumkim::log
