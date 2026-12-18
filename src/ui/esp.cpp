#include "esp.hpp"
#include "../game/state.hpp"
#include "../game/signatures.hpp"
#include "../game/offsets.hpp"
#include "../util/memory.hpp"
#include "../util/safe_call.hpp"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pumkim::ui {

static bool g_haveCamCache = false;
static float g_camW = 1920.f;
static float g_camH = 1080.f;
static Vec3 g_camPos{};
static float g_orthoSize = 3.f;
static unsigned int g_camRefreshTick = 0;

static void refreshCamera() {
    // Throttle: evita spam de chamadas de metodo Unity por RVA a cada frame.
    const unsigned int tick = g_camRefreshTick++;
    if (g_haveCamCache && (tick % 10) != 0) return;
    pumkim::safe::Run([&]() {
        void* cam = sig::CameraMain();
        if (!cam) { g_haveCamCache = false; return; }
        int pw = sig::CameraGetPixelWidth(cam);
        int ph = sig::CameraGetPixelHeight(cam);
        if (pw > 100 && ph > 100) { g_camW = (float)pw; g_camH = (float)ph; }
        float ortho = sig::CameraGetOrthoSize(cam);
        if (ortho > 0.01f && ortho < 1000.f) g_orthoSize = ortho;

        // camera position via transform
        void* tr = sig::ComponentGetTransform(cam);
        if (tr) {
            Vec3 p = sig::TransformGetPosition(tr);
            if (std::isfinite(p.x) && std::isfinite(p.y)) {
                g_camPos = p;
                g_haveCamCache = true;
                return;
            }
        }
        // fallback: keep last cached cam pos
        g_haveCamCache = (g_camW > 0 && g_camH > 0);
    });
}

bool WorldToScreen(const Vec2& world, ScreenPoint& out) {
    return WorldToScreen(Vec3{world.x, world.y, 0.f}, out);
}

bool WorldToScreen(const Vec3& world, ScreenPoint& out) {
    // Among Us is 2D with orthographic camera facing -Z (typical Unity 2D).
    // Convert world -> screen using camera world position + orthographic size.
    // screenY is inverted for ImGui.
    if (!std::isfinite(world.x) || !std::isfinite(world.y)) { out = {}; return false; }
    if (!g_haveCamCache) refreshCamera();
    if (!std::isfinite(g_camPos.x) || !std::isfinite(g_camPos.y) || !std::isfinite(g_orthoSize)) { out = {}; return false; }

    float aspect = (g_camH > 0.001f) ? (g_camW / g_camH) : 1.777f;
    if (!std::isfinite(aspect) || aspect <= 0.001f) aspect = 1.777f;
    float halfH = g_orthoSize;
    float halfW = g_orthoSize * aspect;
    if (!std::isfinite(halfW) || !std::isfinite(halfH) || halfW <= 0.001f || halfH <= 0.001f) { out = {}; return false; }

    float dx = world.x - g_camPos.x;
    float dy = world.y - g_camPos.y;
    if (!std::isfinite(dx) || !std::isfinite(dy)) { out = {}; return false; }

    // visible bounds check (a bit generous)
    if (dx < -halfW * 2.0f || dx > halfW * 2.0f || dy < -halfH * 2.0f || dy > halfH * 2.0f) {
        out.onScreen = false;
    }

    float nx = (dx / (halfW * 2.0f)) + 0.5f;
    float ny = (dy / (halfH * 2.0f)) + 0.5f;
    out.x = nx * g_camW;
    out.y = (1.0f - ny) * g_camH; // invert Y
    out.z = 0.f;
    out.onScreen = (out.x >= -100.f && out.x <= g_camW + 100.f && out.y >= -100.f && out.y <= g_camH + 100.f);
    return out.onScreen;
}

static ImU32 U32(const ColorRgba& c, float alphaMul = 1.f) {
    ImVec4 v(c.r, c.g, c.b, c.a * alphaMul);
    return ImGui::ColorConvertFloat4ToU32(v);
}

static void drawText(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* text, bool centered = false) {
    if (!text || !*text) return;
    ImVec2 p = pos;
    if (centered) {
        ImVec2 sz = ImGui::CalcTextSize(text);
        p.x -= sz.x * 0.5f;
    }
    dl->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0,0,0,180), text);
    dl->AddText(p, col, text);
}

void DrawEsp(const GameSnapshot& snap, const UiState& ui) {
    if (!ui.espEnabled && !ui.markVents && !ui.highlightBodies) return;
    if (!snap.inGame && snap.players.empty()) return;

    refreshCamera();

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (disp.x > 100 && disp.y > 100) { g_camW = disp.x; g_camH = disp.y; }

    // Vents
    if (ui.markVents) {
        for (const auto& v : snap.vents) {
            if (!v.hasWorldPos) continue;
            ScreenPoint sp{};
            WorldToScreen(v.worldPos, sp);
            if (!sp.onScreen) continue;
            ImU32 col = IM_COL32(255, 220, 80, 220);
            dl->AddCircleFilled(ImVec2(sp.x, sp.y), 4.0f, col);
            dl->AddCircle(ImVec2(sp.x, sp.y), 6.0f, IM_COL32(0,0,0,160), 0, 1.5f);
            char buf[32]; snprintf(buf, sizeof(buf), "VENT %d", v.id);
            drawText(dl, ImVec2(sp.x, sp.y - 16.f), col, buf, true);
        }
    }

    // Dead bodies (posicoes reais quando disponiveis; FILL: popular snap.bodies via FindObjectsOfType)
    if (ui.highlightBodies) {
        for (const auto& b : snap.bodies) {
            if (!b.hasWorldPos) continue;
            ScreenPoint sp{};
            WorldToScreen(b.worldPos, sp);
            if (!sp.onScreen) continue;
            ImU32 col = IM_COL32(220, 220, 220, 230);
            dl->AddLine(ImVec2(sp.x - 6, sp.y - 6), ImVec2(sp.x + 6, sp.y + 6), col, 2.0f);
            dl->AddLine(ImVec2(sp.x - 6, sp.y + 6), ImVec2(sp.x + 6, sp.y - 6), col, 2.0f);
            drawText(dl, ImVec2(sp.x, sp.y - 18.f), col, "CORPO", true);
        }
    }

    for (const auto& p : snap.players) {
        if (!p.hasWorldPos) continue;
        if (p.isLocal) continue;
        if (ui.espOnlyAlive && p.isDead) continue;
        if (ui.espOnlyDead && !p.isDead) continue;
        if (ui.espMaxDistance > 0.1f && p.distanceToLocal > ui.espMaxDistance) continue;
        if (!ui.showDisconnected && p.disconnected) continue;

        ScreenPoint sp{};
        WorldToScreen(p.worldPos, sp);
        if (!sp.onScreen) continue;

        const auto& pc = GetPlayerColor(p.colorId);
        ImU32 baseCol = U32(pc.color, 0.95f);
        if (ui.highlightImpostors && p.isImpostor) baseCol = IM_COL32(229, 57, 53, 240);
        if (p.isDead) baseCol = IM_COL32(140, 140, 140, 200);

        // box (approximate by distance)
        float dist = std::max(0.5f, p.distanceToLocal);
        float scale = std::clamp(g_orthoSize / 3.0f, 0.6f, 2.5f);
        float boxH = std::clamp((g_camH / (dist * 6.5f)) * (1.0f / scale), 28.f, 140.f);
        float boxW = boxH * 0.55f;
        ImVec2 top(sp.x - boxW * 0.5f, sp.y - boxH);
        ImVec2 bot(sp.x + boxW * 0.5f, sp.y + boxH * 0.15f);

        if (ui.espEnabled && ui.espBox) {
            dl->AddRect(ImVec2(top.x - 1, top.y - 1), ImVec2(bot.x + 1, bot.y + 1), IM_COL32(0,0,0,160), 0.f, 0, 2.0f);
            dl->AddRect(top, bot, baseCol, 0.f, 0, 1.5f);
        }
        if (ui.espEnabled && ui.espLine) {
            dl->AddLine(ImVec2(disp.x * 0.5f, disp.y), ImVec2(sp.x, bot.y), baseCol, 1.0f);
        }

        float y = top.y - 2.f;
        if (ui.espEnabled && ui.espName) {
            char nameBuf[96];
            snprintf(nameBuf, sizeof(nameBuf), "%s", p.name.empty() ? "???" : p.name.c_str());
            ImVec2 ts = ImGui::CalcTextSize(nameBuf);
            y -= ts.y;
            drawText(dl, ImVec2(sp.x, y), IM_COL32(242,242,242,235), nameBuf, true);
            y -= 2.f;
        }
        if (ui.espEnabled && ui.espRole) {
            const char* role = RoleName(p.roleType);
            ImU32 roleCol = p.isImpostor ? IM_COL32(229,57,53,235) : IM_COL32(53,207,207,235);
            if (p.isDead) roleCol = IM_COL32(170,170,170,220);
            ImVec2 ts = ImGui::CalcTextSize(role);
            y -= ts.y;
            drawText(dl, ImVec2(sp.x, y), roleCol, role, true);
            y -= 2.f;
        }
        if (ui.espEnabled && ui.espDistance) {
            char dbuf[32];
            snprintf(dbuf, sizeof(dbuf), "%.1fm", p.distanceToLocal);
            drawText(dl, ImVec2(sp.x, bot.y + 2.f), IM_COL32(200,200,200,220), dbuf, true);
        }

        // status marker (dead)
        if (p.isDead && ui.highlightBodies) {
            drawText(dl, ImVec2(sp.x, bot.y + (ui.espDistance ? 16.f : 2.f)), IM_COL32(200,200,200,220), "[MORTO]", true);
        }
    }
}

} // namespace pumkim::ui
