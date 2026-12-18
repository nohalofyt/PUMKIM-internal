#include "menu.hpp"
#include "esp.hpp"
#include "../game/state.hpp"
#include "../game/game_manager.hpp"
#include "../game/signatures.hpp"
#include "../game/offsets.hpp"
#include "../util/logger.hpp"
#include "../util/memory.hpp"

#include <imgui.h>
#include <algorithm>
#include <vector>
#include <string>
#include <cstdio>
#include <cmath>
#include <Windows.h>
#include <mutex>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace pumkim::ui {

static ID3D11ShaderResourceView* g_logoTex = nullptr;
static ID3D11ShaderResourceView* g_bgTex = nullptr;
static int g_logoW=0,g_logoH=0,g_bgW=0,g_bgH=0;
static bool g_texturesLoaded = false;
static bool g_texturesTried = false;

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(len, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), len, nullptr, nullptr);
    return s;
}

static std::wstring GetModuleDir(HMODULE hm) {
    if (!hm) return {};
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(hm, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::wstring p(path);
    auto pos = p.find_last_of(L"\\/");
    if (pos != std::wstring::npos) p = p.substr(0, pos);
    return p;
}

static std::wstring GetThisDllDir() {
    HMODULE hm = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCWSTR)&LoadTextures, &hm);
    return GetModuleDir(hm);
}

static std::wstring GetProcessExeDir() {
    return GetModuleDir(GetModuleHandleW(nullptr));
}

static bool LoadTextureFromFile(ID3D11Device* device, const char* filename, ID3D11ShaderResourceView** outSrv, int* outW, int* outH) {
    if (!filename || !*filename || !device || !outSrv || !outW || !outH) return false;
    int w = 0, h = 0, comp = 0;
    unsigned char* data = stbi_load(filename, &w, &h, &comp, 4);
    if (!data || w <= 0 || h <= 0) {
        if (data) stbi_image_free(data);
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(w);
    desc.Height = static_cast<UINT>(h);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA sub{};
    sub.pSysMem = data;
    sub.SysMemPitch = static_cast<UINT>(w * 4);

    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = device->CreateTexture2D(&desc, &sub, &tex);
    stbi_image_free(data);
    if (FAILED(hr) || !tex) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    hr = device->CreateShaderResourceView(tex, &srvDesc, outSrv);
    tex->Release();
    if (FAILED(hr) || !*outSrv) return false;
    *outW = w;
    *outH = h;
    return true;
}

void LoadTextures(ID3D11Device* device) {
    if (g_texturesTried || !device) return;
    g_texturesTried = true;

    std::vector<std::wstring> bases;
    bases.push_back(GetThisDllDir());
    bases.push_back(GetProcessExeDir());

    bool okLogo = false;
    bool okBg = false;
    for (const auto& b : bases) {
        if (b.empty()) continue;
        const std::string base = WideToUtf8(b);
        if (!okLogo) {
            const std::string logoPath = base + "\\assets\\icon_amongus.jpg";
            okLogo = LoadTextureFromFile(device, logoPath.c_str(), &g_logoTex, &g_logoW, &g_logoH);
        }
        if (!okBg) {
            const std::string bgPath = base + "\\assets\\background_light.jpg";
            okBg = LoadTextureFromFile(device, bgPath.c_str(), &g_bgTex, &g_bgW, &g_bgH);
        }
        if (okLogo && okBg) break;
    }

    if (!okLogo) log::Warn("Nao carregou logo (assets/icon_amongus.jpg).");
    if (!okBg) log::Warn("Nao carregou fundo (assets/background_light.jpg).");
    g_texturesLoaded = okLogo || okBg;
    log::Info("Texturas carregadas: logo=%d bg=%d", (int)okLogo, (int)okBg);
}

void ApplyStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 8.f;
    s.ChildRounding = 6.f;
    s.FrameRounding = 4.f;
    s.GrabRounding = 4.f;
    s.PopupRounding = 4.f;
    s.ScrollbarRounding = 4.f;
    s.TabRounding = 4.f;
    s.WindowPadding = ImVec2(12, 12);
    s.FramePadding = ImVec2(8, 5);
    s.ItemSpacing = ImVec2(8, 8);
    s.ItemInnerSpacing = ImVec2(6, 4);
    s.IndentSpacing = 18.f;
    s.ScrollbarSize = 12.f;
    s.GrabMinSize = 10.f;
    s.WindowBorderSize = 1.f;
    s.ChildBorderSize = 1.f;
    s.FrameBorderSize = 1.f;

    ImVec4* c = s.Colors;
    ImVec4 bgBase     = ImVec4(0.043f,0.051f,0.063f,0.96f);
    ImVec4 bgPanel    = ImVec4(0.078f,0.094f,0.114f,0.90f);
    ImVec4 bgInput    = ImVec4(0.059f,0.075f,0.094f,0.95f);
    ImVec4 border     = ImVec4(0.165f,0.192f,0.231f,1.0f);
    ImVec4 text       = ImVec4(0.949f,0.949f,0.949f,1.0f);
    ImVec4 accent     = ImVec4(1.0f,0.541f,0.239f,1.0f);
    ImVec4 green      = ImVec4(0.298f,0.686f,0.314f,1.0f);

    c[ImGuiCol_WindowBg] = ImVec4(0.043f,0.051f,0.063f,0.92f);
    c[ImGuiCol_ChildBg] = bgPanel;
    c[ImGuiCol_PopupBg] = ImVec4(0.08f,0.09f,0.11f,0.98f);
    c[ImGuiCol_Border] = border;
    c[ImGuiCol_FrameBg] = bgInput;
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.12f,0.14f,0.17f,1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.16f,0.18f,0.22f,1.0f);
    c[ImGuiCol_TitleBg] = ImVec4(0.04f,0.05f,0.06f,1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.10f,0.07f,0.06f,1.0f);
    c[ImGuiCol_TitleBgCollapsed] = bgBase;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.05f,0.06f,0.07f,1.0f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.25f,0.28f,0.32f,1.0f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.35f,0.38f,0.42f,1.0f);
    c[ImGuiCol_ScrollbarGrabActive] = accent;
    c[ImGuiCol_CheckMark] = green;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.0f,0.65f,0.35f,1.0f);
    c[ImGuiCol_Button] = ImVec4(0.165f,0.192f,0.231f,1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.227f,0.267f,0.322f,1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.29f,0.33f,0.40f,1.0f);
    c[ImGuiCol_Header] = ImVec4(1.0f,0.541f,0.239f,0.20f);
    c[ImGuiCol_HeaderHovered] = ImVec4(1.0f,0.541f,0.239f,0.35f);
    c[ImGuiCol_HeaderActive] = ImVec4(1.0f,0.541f,0.239f,0.50f);
    c[ImGuiCol_Separator] = border;
    c[ImGuiCol_Tab] = ImVec4(0.10f,0.12f,0.15f,1.0f);
    c[ImGuiCol_TabHovered] = ImVec4(1.0f,0.541f,0.239f,0.35f);
    c[ImGuiCol_TabSelected] = ImVec4(0.18f,0.14f,0.10f,1.0f);
    c[ImGuiCol_TabDimmed] = ImVec4(0.08f,0.09f,0.11f,1.0f);
    c[ImGuiCol_TabDimmedSelected] = ImVec4(0.12f,0.12f,0.14f,1.0f);
    c[ImGuiCol_Text] = text;
    c[ImGuiCol_TextDisabled] = ImVec4(0.42f,0.45f,0.50f,1.0f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.10f,0.12f,0.15f,1.0f);
    c[ImGuiCol_TableBorderStrong] = border;
    c[ImGuiCol_TableBorderLight] = ImVec4(0.12f,0.14f,0.17f,1.0f);
    c[ImGuiCol_TableRowBg] = ImVec4(0,0,0,0);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1,1,1,0.02f);
}

static void DrawBackgroundImage(ImDrawList* dl, ImVec2 winPos, ImVec2 winSize) {
    if (g_bgTex) {
        float imgAspect = (g_bgH > 0) ? (float)g_bgW / (float)g_bgH : 1.0f;
        float winAspect = winSize.x / winSize.y;
        ImVec2 uv0(0,0), uv1(1,1);
        if (imgAspect > winAspect) {
            float visible = winAspect / imgAspect;
            float offset = (1.0f - visible) * 0.65f;
            uv0.x = offset; uv1.x = offset + visible;
        } else {
            float visible = imgAspect / winAspect;
            float offset = (1.0f - visible) * 0.2f;
            uv0.y = offset; uv1.y = offset + visible;
        }
        dl->AddImage((ImTextureID)(intptr_t)g_bgTex, winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y), uv0, uv1, IM_COL32(255,255,255,90));
    }
    dl->AddRectFilled(winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y), IM_COL32(11, 13, 16, 185), 8.f);
    dl->AddRectFilledMultiColor(winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y),
        IM_COL32(11,13,16,210), IM_COL32(11,13,16,110), IM_COL32(11,13,16,110), IM_COL32(11,13,16,210));
}

static bool Toggle(const char* label, bool* v, bool dangerous = false) {
    ImVec4 onColor = dangerous ? ImVec4(0.898f,0.224f,0.208f,1.0f) : ImVec4(0.298f,0.686f,0.414f,1.0f);
    ImVec4 offColor = ImVec4(0.227f,0.247f,0.278f,1.0f);
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float h = 20.f; float w = 38.f; float r = h * 0.5f;
    bool clicked = ImGui::InvisibleButton("##tgl", ImVec2(w, h));
    if (clicked) *v = !*v;
    bool hovered = ImGui::IsItemHovered();
    ImU32 bg = ImGui::ColorConvertFloat4ToU32(*v ? onColor : offColor);
    if (hovered) bg = ImGui::ColorConvertFloat4ToU32(*v ? ImVec4(onColor.x*1.1f,onColor.y*1.1f,onColor.z*1.1f,1.f) : ImVec4(0.30f,0.32f,0.36f,1.f));
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), bg, r);
    float cx = *v ? (p.x + w - r) : (p.x + r);
    dl->AddCircleFilled(ImVec2(cx, p.y + r), r - 3.f, IM_COL32(240,240,240,255));
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
    ImGui::PopID();
    return clicked;
}

static bool ActionButton(const char* label, bool enabled = true) {
    if (!enabled) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f,0.23f,0.23f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f,0.32f,0.32f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.21f,0.62f,0.62f,1.0f));
    bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    if (!enabled) ImGui::EndDisabled();
    return pressed;
}

static bool DangerButton(const char* label, bool enabled = true, bool armed = false) {
    if (!enabled) ImGui::BeginDisabled();
    const ImVec4 base = armed ? ImVec4(0.72f, 0.16f, 0.14f, 1.00f) : ImVec4(0.46f, 0.14f, 0.14f, 1.00f);
    const ImVec4 hov  = armed ? ImVec4(0.86f, 0.22f, 0.18f, 1.00f) : ImVec4(0.60f, 0.18f, 0.18f, 1.00f);
    const ImVec4 act  = armed ? ImVec4(0.95f, 0.28f, 0.24f, 1.00f) : ImVec4(0.70f, 0.20f, 0.20f, 1.00f);
    ImGui::PushStyleColor(ImGuiCol_Button, base);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hov);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, act);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.94f, 0.94f, 1.0f));
    if (armed) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.55f, 0.25f, 0.95f));
    }
    bool pressed = ImGui::Button(label);
    if (armed) {
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
    ImGui::PopStyleColor(4);
    if (!enabled) ImGui::EndDisabled();
    return pressed;
}

static void SectionTitle(const char* title, const char* subtitle = nullptr) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.62f, 1.0f), "%s", title);
    if (subtitle && subtitle[0]) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", subtitle);
    }
    ImGui::Separator();
    ImGui::Spacing();
}

static void ResetRpcArms(UiState& ui) {
    ui.rpcArmKill = ui.rpcArmMurderPlayer = ui.rpcArmCompleteTask = ui.rpcArmReportBody = false;
    ui.rpcArmSetRole = ui.rpcArmShapeshift = ui.rpcArmVanish = ui.rpcArmProtect = ui.rpcArmForceAnim = false;
    ui.rpcArmForceSkip = ui.rpcArmCloseMeeting = false;
}

static ImVec4 ActionStatusColor(const std::string& status) {
    if (status == "ok")   return ImVec4(0.40f, 0.90f, 0.50f, 1.0f);
    if (status == "erro") return ImVec4(1.00f, 0.42f, 0.42f, 1.0f);
    if (status == "warn" || status == "info") return ImVec4(1.00f, 0.78f, 0.32f, 1.0f);
    return ImVec4(0.78f, 0.80f, 0.84f, 1.0f);
}

static const char* ActionStatusPrefix(const std::string& status) {
    if (status == "ok")   return "OK";
    if (status == "erro") return "ERRO";
    if (status == "warn" || status == "info") return "AVISO";
    return "INFO";
}

static bool DangerousActionButton(const char* label, bool enabled, bool& armed, bool confirmEnabled,
                                  const char* confirmHint = "Clique de novo para confirmar") {
    bool fired = false;
    if (DangerButton(label, enabled, armed && confirmEnabled)) {
        if (!confirmEnabled || armed) {
            fired = true;
            armed = false;
        } else {
            armed = true;
        }
    }
    if (armed && confirmEnabled) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.32f, 1.0f), "%s", confirmHint);
    }
    return fired;
}

static const char* StatusLabel(const PlayerSnapshot& p) {
    if (p.disconnected) return "DESCONECTADO";
    if (p.isDead) return "MORTO";
    return "VIVO";
}

static ImVec4 StatusColor(const PlayerSnapshot& p) {
    if (p.disconnected) return ImVec4(0.545f,0.478f,0.608f,1.f);
    if (p.isDead) return ImVec4(0.478f,0.498f,0.529f,1.f);
    return ImVec4(0.298f,0.686f,0.414f,1.f);
}

static std::vector<int> FilteredIndices(const GameSnapshot& snap, const UiState& ui) {
    std::vector<int> idx;
    idx.reserve(snap.players.size());
    for (int i = 0; i < (int)snap.players.size(); ++i) {
        const auto& p = snap.players[i];
        if (ui.onlyAlive && p.isDead) continue;
        if (ui.onlyDead && !p.isDead) continue;
        if (!ui.showDisconnected && p.disconnected) continue;
        if (ui.nameFilter[0]) {
            std::string name = p.name;
            std::string filt = ui.nameFilter;
            std::transform(name.begin(), name.end(), name.begin(), ::tolower);
            std::transform(filt.begin(), filt.end(), filt.begin(), ::tolower);
            if (name.find(filt) == std::string::npos) continue;
        }
        idx.push_back(i);
    }
    std::sort(idx.begin(), idx.end(), [&](int a, int b){
        const auto& pa = snap.players[a];
        const auto& pb = snap.players[b];
        switch (ui.sortMode) {
            case 0: if (pa.isImpostor != pb.isImpostor) return pa.isImpostor > pb.isImpostor;
                    if (pa.isDead != pb.isDead) return pa.isDead < pb.isDead; return pa.name < pb.name;
            case 1: return pa.name < pb.name;
            case 2: {
                const float da = std::isfinite(pa.distanceToLocal) ? pa.distanceToLocal : 1e9f;
                const float db = std::isfinite(pb.distanceToLocal) ? pb.distanceToLocal : 1e9f;
                if (da != db) return da < db;
                return pa.name < pb.name;
            }
            case 3: if (pa.isDead != pb.isDead) return pa.isDead < pb.isDead; return pa.name < pb.name;
            case 4: if (pa.isDead != pb.isDead) return pa.isDead > pb.isDead; return pa.name < pb.name;
            default: return a < b;
        }
    });
    return idx;
}

static void DrawHeader(const GameSnapshot& snap, const UiState& ui) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;

    float logoSz = 44.f;
    if (g_logoTex) {
        dl->AddImage((ImTextureID)(intptr_t)g_logoTex, ImVec2(pos.x, pos.y), ImVec2(pos.x + logoSz, pos.y + logoSz));
    } else {
        dl->AddRectFilled(ImVec2(pos.x, pos.y), ImVec2(pos.x + logoSz, pos.y + logoSz), IM_COL32(255, 138, 61, 180), 6.f);
        dl->AddText(ImVec2(pos.x + 14, pos.y + 12), IM_COL32(20,20,20,255), "P");
    }

    ImGui::SetCursorScreenPos(ImVec2(pos.x + logoSz + 10.f, pos.y + 1.f));
    ImGui::TextColored(ImVec4(1.0f, 0.541f, 0.239f, 1.0f), "PUMKIM internal");
    ImGui::SetCursorScreenPos(ImVec2(pos.x + logoSz + 10.f, pos.y + 21.f));
    ImGui::TextDisabled("Among Us - build 26576233 - IL2CPP x64");

    auto pill = [&](const char* text, ImU32 col, float& x) {
        ImVec2 ts = ImGui::CalcTextSize(text);
        float pw = ts.x + 16.f; float ph = 20.f;
        x -= pw;
        dl->AddRectFilled(ImVec2(x, pos.y + 2.f), ImVec2(x + pw, pos.y + 2.f + ph), col, 10.f);
        dl->AddText(ImVec2(x + 8.f, pos.y + 4.f), IM_COL32(242,242,242,255), text);
        x -= 6.f;
    };

    float x = pos.x + w;
    pill(snap.attached ? "ANEXADO" : "AGUARDANDO", snap.attached ? IM_COL32(56, 132, 72, 220) : IM_COL32(130, 90, 40, 220), x);

    char playersBuf[48];
    snprintf(playersBuf, sizeof(playersBuf), "Jogadores: %d", snap.playerCount);
    pill(playersBuf, IM_COL32(45, 58, 78, 220), x);

    char mapBuf[72];
    snprintf(mapBuf, sizeof(mapBuf), "Mapa: %s", snap.mapName.empty() ? "Nenhum" : snap.mapName.c_str());
    pill(mapBuf, IM_COL32(45, 58, 78, 220), x);

    char salaBuf[64];
    snprintf(salaBuf, sizeof(salaBuf), "Sala: %s", GameStateName(snap.gameState));
    pill(salaBuf, IM_COL32(45, 58, 78, 220), x);

    if (snap.localIsHost) pill("HOST", IM_COL32(92, 72, 28, 230), x);
    if (snap.inMeeting)   pill("REUNIAO", IM_COL32(120, 52, 40, 230), x);

    // Status bar (estado + feedback da ultima acao)
    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + logoSz + 8.f));
    ImGui::Separator();

    ImVec4 statusCol = !snap.attached ? ImVec4(0.78f, 0.60f, 0.35f, 1.f)
                     : snap.inMeeting ? ImVec4(1.00f, 0.62f, 0.38f, 1.f)
                     : snap.inGame    ? ImVec4(0.40f, 0.90f, 0.50f, 1.f)
                                      : ImVec4(0.92f, 0.78f, 0.35f, 1.f);
    const char* statusText = !snap.attached ? "Aguardando anexo ao jogo..."
                           : snap.inMeeting ? "Reuniao em andamento"
                           : snap.inGame    ? "Partida em andamento"
                                            : "Anexado - fora da partida";

    dl->AddCircleFilled(ImVec2(pos.x + 5.f, pos.y + logoSz + 20.f), 4.f, ImGui::ColorConvertFloat4ToU32(statusCol));
    ImGui::SetCursorScreenPos(ImVec2(pos.x + 14.f, pos.y + logoSz + 12.f));
    ImGui::TextColored(statusCol, "%s", statusText);

    if (!ui.lastAction.empty()) {
        ImVec4 ac = ActionStatusColor(ui.lastActionStatus);
        std::string msg = ui.lastAction;
        if (msg.size() > 88) msg = msg.substr(0, 85) + "...";
        char rightBuf[180];
        snprintf(rightBuf, sizeof(rightBuf), "[%s] %s", ActionStatusPrefix(ui.lastActionStatus), msg.c_str());
        ImVec2 ts = ImGui::CalcTextSize(rightBuf);
        float rx = pos.x + w - ts.x;
        if (rx < pos.x + 300.f) rx = pos.x + 300.f;
        ImGui::SetCursorScreenPos(ImVec2(rx, pos.y + logoSz + 12.f));
        ImGui::TextColored(ac, "%s", rightBuf);
    }

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + logoSz + 32.f));
    ImGui::Spacing();
}

static void DrawImpostorBanner(const GameSnapshot& snap) {
    std::vector<const PlayerSnapshot*> impostors;
    impostors.reserve(4);
    for (const auto& p : snap.players) {
        if (p.isImpostor) impostors.push_back(&p);
    }

    const bool hasData = snap.attached && (!snap.players.empty() || snap.inGame);
    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float bannerH = 60.f;

    ImVec4 bg     = impostors.empty() ? ImVec4(0.12f, 0.10f, 0.11f, 0.80f) : ImVec4(0.22f, 0.06f, 0.07f, 0.88f);
    ImVec4 border = impostors.empty() ? ImVec4(0.35f, 0.30f, 0.30f, 0.55f) : ImVec4(0.90f, 0.22f, 0.21f, 0.65f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
    ImGui::PushStyleColor(ImGuiCol_Border, border);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.f);
    ImGui::BeginChild("##impostor_banner", ImVec2(avail.x, bannerH), true, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetWindowPos();
    ImVec2 p1 = ImVec2(p0.x + ImGui::GetWindowSize().x, p0.y + ImGui::GetWindowSize().y);
    dl->AddRect(p0, p1, ImGui::ColorConvertFloat4ToU32(border), 8.f, 0, 1.2f);

    ImGui::SetCursorPos(ImVec2(12.f, 8.f));
    ImGui::TextColored(ImVec4(1.0f, 0.46f, 0.44f, 1.0f), "QUEM E O IMPOSTOR");

    char countBuf[40];
    snprintf(countBuf, sizeof(countBuf), "%d encontrado%s", (int)impostors.size(), impostors.size() == 1 ? "" : "s");
    ImVec2 csz = ImGui::CalcTextSize(countBuf);
    ImGui::SetCursorPos(ImVec2(ImGui::GetWindowSize().x - csz.x - 14.f, 8.f));
    ImGui::TextDisabled("%s", countBuf);

    ImGui::SetCursorPos(ImVec2(12.f, 32.f));
    if (!hasData) {
        ImGui::TextDisabled("Entre em uma partida para identificar os impostores.");
    } else if (impostors.empty()) {
        ImGui::TextDisabled("Nenhum impostor identificado ainda.");
    } else {
        for (size_t i = 0; i < impostors.size(); ++i) {
            const auto* imp = impostors[i];
            if (i > 0) { ImGui::SameLine(); ImGui::TextDisabled(" | "); ImGui::SameLine(); }

            ImVec2 dpos = ImGui::GetCursorScreenPos();
            ImU32 dot = imp->isDead ? IM_COL32(150,150,150,255) : IM_COL32(255,90,88,255);
            dl->AddCircleFilled(ImVec2(dpos.x + 5.f, dpos.y + 7.f), 4.5f, dot);
            ImGui::Dummy(ImVec2(14.f, 14.f));
            ImGui::SameLine(0.f, 2.f);

            ImVec4 nameCol = imp->isDead ? ImVec4(0.68f,0.68f,0.68f,1.f) : ImVec4(1.0f,0.42f,0.40f,1.0f);
            ImGui::TextColored(nameCol, "%s", imp->name.empty() ? "???" : imp->name.c_str());

            std::string meta = RoleName(imp->roleType);
            if (imp->isDead) meta += ", morto";
            if (imp->disconnected) meta += ", saiu";
            ImGui::SameLine(0.f, 4.f);
            ImGui::TextDisabled("(%s)", meta.c_str());
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    ImGui::Spacing();
}

static void DrawPlayersTab(const GameSnapshot& snap, UiState& ui) {
    if (ImGui::BeginChild("##players_left", ImVec2(0, 0), false)) {
        ImGui::Text("Jogadores");
        ImGui::Separator();
        ImGui::InputTextWithHint("##filter", "Buscar jogador...", ui.nameFilter, sizeof(ui.nameFilter));

        const char* sortItems[] = { "Impostores primeiro", "Nome A-Z", "Distancia", "Vivos primeiro", "Mortos primeiro" };
        ImGui::SetNextItemWidth(180.f);
        if (ui.sortMode < 0 || ui.sortMode > 4) ui.sortMode = 0;
        ImGui::Combo("Ordenar", &ui.sortMode, sortItems, IM_ARRAYSIZE(sortItems));

        ImGui::SameLine();
        ImGui::Checkbox("So vivos", &ui.onlyAlive);
        ImGui::SameLine();
        ImGui::Checkbox("So mortos", &ui.onlyDead);
        ImGui::SameLine();
        ImGui::Checkbox("Mostrar desconectados", &ui.showDisconnected);

        if (ui.onlyAlive && ui.onlyDead) ui.onlyDead = false;

        ImGui::Spacing();

        auto indices = FilteredIndices(snap, ui);
        if (indices.empty()) {
            ImGui::TextDisabled("Nenhum jogador encontrado.");
        } else {
        if (ui.selectedPlayerIndex >= (int)snap.players.size()) ui.selectedPlayerIndex = -1;

        ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("##players_table", 7, flags, ImVec2(0, 0))) {
            ImGui::TableSetupColumn("Jogador", ImGuiTableColumnFlags_WidthStretch, 2.2f);
            ImGui::TableSetupColumn("Cor", ImGuiTableColumnFlags_WidthFixed, 90.f);
            ImGui::TableSetupColumn("Funcao", ImGuiTableColumnFlags_WidthFixed, 120.f);
            ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 100.f);
            ImGui::TableSetupColumn("Tasks", ImGuiTableColumnFlags_WidthFixed, 70.f);
            ImGui::TableSetupColumn("Dist.", ImGuiTableColumnFlags_WidthFixed, 60.f);
            ImGui::TableSetupColumn("Info", ImGuiTableColumnFlags_WidthFixed, 70.f);
            ImGui::TableHeadersRow();

            for (int row = 0; row < (int)indices.size(); ++row) {
                const auto& p = snap.players[indices[row]];
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                bool selected = (ui.selectedPlayerIndex == indices[row]);
                std::string label = p.name.empty() ? "???" : p.name;
                if (p.isLocal) label += "  [voce]";
                ImGuiSelectableFlags selFlags = ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap;
                if (ImGui::Selectable((label + "##p" + std::to_string(row)).c_str(), selected, selFlags, ImVec2(0, 0))) {
                    ui.selectedPlayerIndex = indices[row];
                }

                ImGui::TableSetColumnIndex(1);
                const auto& cc = GetPlayerColor(p.colorId);
                ImVec2 cp = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(cp.x + 7, cp.y + 7), 6.f, ImGui::ColorConvertFloat4ToU32(ImVec4(cc.color.r, cc.color.g, cc.color.b, 1.f)));
                ImGui::Dummy(ImVec2(16.f, 14.f));
                ImGui::SameLine();
                ImGui::TextUnformatted(cc.name);

                ImGui::TableSetColumnIndex(2);
                if (p.isImpostor) ImGui::TextColored(ImVec4(0.95f,0.32f,0.30f,1.f), "%s", RoleName(p.roleType));
                else ImGui::TextColored(ImVec4(0.42f,0.82f,0.82f,1.f), "%s", RoleName(p.roleType));

                ImGui::TableSetColumnIndex(3);
                ImGui::TextColored(StatusColor(p), "%s", StatusLabel(p));

                ImGui::TableSetColumnIndex(4);
                if (p.tasksTotal > 0) ImGui::Text("%d/%d", p.tasksCompleted, p.tasksTotal);
                else ImGui::TextDisabled("-");

                ImGui::TableSetColumnIndex(5);
                if (p.isLocal || !p.hasWorldPos) ImGui::TextDisabled("-");
                else ImGui::Text("%.1f", p.distanceToLocal);

                ImGui::TableSetColumnIndex(6);
                if (p.inVent) ImGui::TextColored(ImVec4(1.f,0.7f,0.2f,1.f), "VENT");
                else if (p.onLadder) ImGui::TextColored(ImVec4(0.8f,0.8f,0.4f,1.f), "LAD");
                else ImGui::TextDisabled("");
            }
            ImGui::EndTable();
        }
        }
    }
    ImGui::EndChild();
}

static void DrawImpostoresTab(const GameSnapshot& snap, UiState& ui) {
    DrawImpostorBanner(snap);
    ImGui::Text("Lista de jogadores");
    ImGui::Spacing();
    DrawPlayersTab(snap, ui);
}

static void DrawRadar(const GameSnapshot& snap, const UiState& ui) {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float size = ui.radarSize;
    if (size > avail.x - 10.f) size = avail.x - 10.f;
    if (size > avail.y - 10.f) size = avail.y - 10.f;
    if (size < 80.f) size = 80.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 center(p.x + size * 0.5f, p.y + size * 0.5f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + size, p.y + size), IM_COL32(20, 26, 32, 200), 6.f);
    dl->AddRect(p, ImVec2(p.x + size, p.y + size), IM_COL32(70, 82, 100, 220), 6.f, 0, 1.2f);
    dl->AddLine(ImVec2(center.x, p.y), ImVec2(center.x, p.y + size), IM_COL32(60,70,85,120), 1.f);
    dl->AddLine(ImVec2(p.x, center.y), ImVec2(p.x + size, center.y), IM_COL32(60,70,85,120), 1.f);
    dl->AddCircle(center, 3.f, IM_COL32(120, 220, 255, 255), 0, 2.f);

    Vec2 localPos{};
    bool hasLocal = false;
    for (const auto& pl : snap.players) { if (pl.isLocal && pl.hasWorldPos) { localPos = pl.worldPos; hasLocal = true; break; } }
    if (!hasLocal) { ImGui::Dummy(ImVec2(size, size)); ImGui::TextDisabled("Radar sem posicao do jogador local."); return; }

    float scale = (size * 0.40f) / (10.0f / (ui.radarZoom < 0.2f ? 0.2f : ui.radarZoom));
    for (const auto& pl : snap.players) {
        if (!pl.hasWorldPos || pl.isLocal) continue;
        if (pl.isDead && !ui.radarBodies) continue;
        Vec2 d = pl.worldPos - localPos;
        float rx = center.x + d.x * scale;
        float ry = center.y - d.y * scale;
        if (rx < p.x+4 || rx > p.x+size-4 || ry < p.y+4 || ry > p.y+size-4) continue;
        ImU32 col = pl.isDead ? IM_COL32(170,170,170,220) : ImGui::ColorConvertFloat4ToU32(ImVec4(GetPlayerColor(pl.colorId).color.r, GetPlayerColor(pl.colorId).color.g, GetPlayerColor(pl.colorId).color.b, 1.f));
        if (ui.radarImpostors && pl.isImpostor && !pl.isDead) col = IM_COL32(229,57,53,255);
        dl->AddCircleFilled(ImVec2(rx, ry), (ui.radarImpostors && pl.isImpostor) ? 4.0f : 3.0f, col);
        if (ui.radarNames) {
            dl->AddText(ImVec2(rx + 5.f, ry - 6.f), IM_COL32(230,230,230,220), pl.name.c_str());
        }
    }

    ImGui::Dummy(ImVec2(size, size));
}

static void DrawVisualTab(UiState& ui, const GameSnapshot& snap) {
    (void)snap;
    if (ImGui::BeginChild("##visual_left", ImVec2(ImGui::GetContentRegionAvail().x * 0.55f, 0), true)) {
        ImGui::Text("ESP");
        ImGui::Separator();
        Toggle("Ativar ESP", &ui.espEnabled);
        ImGui::Spacing();
        ImGui::BeginDisabled(!ui.espEnabled);
        Toggle("Box", &ui.espBox);
        Toggle("Linha", &ui.espLine);
        Toggle("Nome", &ui.espName);
        Toggle("Funcao", &ui.espRole);
        Toggle("Distancia", &ui.espDistance);
        ImGui::EndDisabled();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Filtros do ESP");
        ImGui::Checkbox("Somente vivos", &ui.espOnlyAlive);
        ImGui::SameLine();
        ImGui::Checkbox("Somente mortos", &ui.espOnlyDead);
        ImGui::SetNextItemWidth(180.f);
        ImGui::SliderFloat("Distancia maxima (0 = sem limite)", &ui.espMaxDistance, 0.f, 50.f, "%.1f");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Destaques");
        Toggle("Destacar impostores", &ui.highlightImpostors);
        Toggle("Mostrar corpos no ESP (marcador)", &ui.highlightBodies);
        Toggle("Marcar vents (experimental)", &ui.markVents);
        ImGui::TextDisabled("Posicao de vents no mundo: depende de resolver Transform (marcado como FILL no codigo).");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Visao / luz (local, best-effort)");
        Toggle("Ativar ajuste de visao (placeholder)", &ui.visionEnabled);
        ImGui::BeginDisabled(!ui.visionEnabled);
        ImGui::SliderFloat("Raio de luz (info)", &ui.visionRadius, 0.5f, 10.f, "%.2f");
        ImGui::SliderFloat("Offset X (info)", &ui.lightOffsetX, -5.f, 5.f, "%.2f");
        ImGui::SliderFloat("Offset Y (info)", &ui.lightOffsetY, -5.f, 5.f, "%.2f");
        ImGui::TextDisabled("Aplicacao real de luz/offset depende de offsets de componentes Unity nao mapeados no dump.");
        ImGui::EndDisabled();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##visual_right", ImVec2(0, 0), true)) {
        ImGui::Text("Radar 2D");
        ImGui::Separator();
        Toggle("Ativar radar", &ui.radarEnabled);
        ImGui::BeginDisabled(!ui.radarEnabled);
        ImGui::SliderFloat("Tamanho do radar", &ui.radarSize, 120.f, 320.f, "%.0f");
        ImGui::SliderFloat("Zoom do radar", &ui.radarZoom, 0.5f, 3.0f, "%.2f");
        Toggle("Mostrar nomes no radar", &ui.radarNames);
        Toggle("Destacar impostores no radar", &ui.radarImpostors);
        Toggle("Mostrar corpos no radar", &ui.radarBodies);
        ImGui::EndDisabled();
        ImGui::Spacing();
        DrawRadar(snap, ui);
    }
    ImGui::EndChild();
}

static void DrawMovimentoTab(const GameSnapshot& snap, UiState& ui) {
    if (ImGui::BeginChild("##mov_left", ImVec2(ImGui::GetContentRegionAvail().x * 0.5f, 0), true)) {
        ImGui::Text("Movimento");
        ImGui::Separator();
        Toggle("Ativar velocidade", &ui.speedEnabled);
        ImGui::BeginDisabled(!ui.speedEnabled);
        ImGui::SliderFloat("Velocidade", &ui.speedValue, 0.5f, 8.0f, "%.2fx");
        ImGui::EndDisabled();

        ImGui::Spacing();
        Toggle("Noclip (experimental)", &ui.noclip);
        ImGui::TextDisabled("Best-effort: mantem moveable=true. Noclip real de colisao depende de componente Unity nao mapeado.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Cooldown de kill (local)");
        Toggle("Forcar cooldown de kill", &ui.cooldownEnabled);
        ImGui::BeginDisabled(!ui.cooldownEnabled);
        ImGui::SliderFloat("Cooldown (s)", &ui.cooldownValue, 0.f, 60.f, "%.1f");
        ImGui::EndDisabled();
        ImGui::TextDisabled("Cooldown atual (lido): %.2fs", ui.currentCooldown);
        ImGui::TextDisabled("Best-effort: escreve PlayerControl.killTimer.");
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##mov_right", ImVec2(0, 0), true)) {
        ImGui::Text("Teleporte");
        ImGui::Separator();
        ImGui::InputFloat("X", &ui.teleportX, 0.1f, 1.0f, "%.2f");
        ImGui::InputFloat("Y", &ui.teleportY, 0.1f, 1.0f, "%.2f");
        if (ActionButton("Teleportar para coordenada")) {
            game::ActionTeleportTo(Vec2{ui.teleportX, ui.teleportY});
        }
        if (ActionButton("Salvar posicao atual")) {
            for (const auto& p : snap.players) { if (p.isLocal && p.hasWorldPos) { ui.savedX = p.worldPos.x; ui.savedY = p.worldPos.y; ui.hasSavedPos = true; break; } }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!ui.hasSavedPos);
        if (ActionButton("Teleportar para salvo")) {
            game::ActionTeleportTo(Vec2{ui.savedX, ui.savedY});
        }
        ImGui::EndDisabled();
        if (ui.hasSavedPos) ImGui::TextDisabled("Salvo: %.2f, %.2f", ui.savedX, ui.savedY);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Teleportar para jogador");
        static int tpTarget = 0;
        if (!snap.players.empty()) {
            std::vector<const char*> names;
            std::vector<int> mapIdx;
            for (int i = 0; i < (int)snap.players.size(); ++i) { if (!snap.players[i].isLocal) { names.push_back(snap.players[i].name.c_str()); mapIdx.push_back(i); } }
            if (!names.empty()) {
                if (tpTarget < 0 || tpTarget >= (int)names.size()) tpTarget = 0;
                ImGui::SetNextItemWidth(200.f);
                ImGui::Combo("Alvo##tp", &tpTarget, names.data(), (int)names.size());
                if (ActionButton("Teleportar para jogador")) {
                    if (tpTarget >= 0 && tpTarget < (int)mapIdx.size()) {
                        game::ActionTeleportToPlayer(snap.players[mapIdx[tpTarget]]);
                    }
                }
            } else {
                ImGui::TextDisabled("Sem outros jogadores.");
            }
        } else {
            ImGui::TextDisabled("Sem jogadores na sala.");
        }
    }
    ImGui::EndChild();
}

static void DrawAcoesTab(const GameSnapshot& snap, UiState& ui) {
    // Lista de alvos (exceto jogador local)
    std::vector<const char*> names;
    std::vector<int> mapIdx;
    names.reserve(snap.players.size());
    mapIdx.reserve(snap.players.size());
    for (int i = 0; i < (int)snap.players.size(); ++i) {
        if (!snap.players[i].isLocal) {
            names.push_back(snap.players[i].name.empty() ? "???" : snap.players[i].name.c_str());
            mapIdx.push_back(i);
        }
    }
    if (names.empty()) {
        ui.rpcTargetPlayerIndex = 0;
    } else if (ui.rpcTargetPlayerIndex < 0 || ui.rpcTargetPlayerIndex >= (int)names.size()) {
        ui.rpcTargetPlayerIndex = 0;
    }
    const bool hasTarget = !names.empty();
    const PlayerSnapshot* target = (hasTarget && ui.rpcTargetPlayerIndex >= 0 && ui.rpcTargetPlayerIndex < (int)mapIdx.size())
        ? &snap.players[mapIdx[ui.rpcTargetPlayerIndex]]
        : nullptr;

    // Seguranca: troca de alvo/master/confirmacao cancela confirmacoes armadas.
    static int s_lastRpcTargetIndex = -1;
    static uintptr_t s_lastRpcTargetPtr = 0;
    static bool s_lastConfirmDanger = true;
    static bool s_lastMaster = false;
    const uintptr_t targetPtr = target ? target->objectPtr : 0;
    if (ui.rpcTargetPlayerIndex != s_lastRpcTargetIndex || targetPtr != s_lastRpcTargetPtr) {
        ResetRpcArms(ui);
        s_lastRpcTargetIndex = ui.rpcTargetPlayerIndex;
        s_lastRpcTargetPtr = targetPtr;
    }
    if (s_lastConfirmDanger != ui.rpcConfirmDanger) {
        if (!ui.rpcConfirmDanger) ResetRpcArms(ui);
        s_lastConfirmDanger = ui.rpcConfirmDanger;
    }
    if (s_lastMaster != ui.rpcMasterEnabled) {
        if (!ui.rpcMasterEnabled) ResetRpcArms(ui);
        s_lastMaster = ui.rpcMasterEnabled;
    }

    const PlayerSnapshot* local = nullptr;
    for (const auto& p : snap.players) { if (p.isLocal) { local = &p; break; } }
    const bool gameReady = snap.attached && snap.inGame && !snap.inMeeting;
    const bool localAlive = local && !local->isDead;
    const bool localImpostor = local && local->isImpostor;
    const bool canKillNow = ui.rpcMasterEnabled && hasTarget && gameReady && localAlive && localImpostor && target && !target->isDead && !target->disconnected;

    if (ImGui::BeginChild("##acoes_left", ImVec2(ImGui::GetContentRegionAvail().x * 0.54f, 0), true)) {
        ImGui::Text("Acoes RPC / Host");
        ImGui::SameLine();
        ImGui::TextDisabled("- use com cuidado");
        ImGui::Separator();
        ImGui::Spacing();

        Toggle("Ativar acoes RPC", &ui.rpcMasterEnabled);
        Toggle("Exigir confirmacao para acoes perigosas", &ui.rpcConfirmDanger, false);
        ImGui::SameLine();
        if (ImGui::SmallButton("Cancelar confirmacoes")) ResetRpcArms(ui);

        if (!ui.rpcMasterEnabled) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.32f, 1.0f), "Acoes bloqueadas: ative o master para habilitar os botoes.");
        }
        if (!ui.rpcConfirmDanger) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "Confirmacao desativada: acoes perigosas executam com 1 clique.");
        }

        SectionTitle("Alvo");
        if (hasTarget) {
            ImGui::SetNextItemWidth(260.f);
            ImGui::Combo("Jogador alvo", &ui.rpcTargetPlayerIndex, names.data(), (int)names.size());
            if (target) {
                ImGui::SameLine();
                ImGui::TextDisabled("| %s | %s", RoleName(target->roleType), StatusLabel(*target));
            }
        } else {
            ImGui::TextDisabled("Nenhum outro jogador disponivel na sala.");
        }

        SectionTitle("Acoes letais", "(perigosas)");
        ImGui::TextDisabled("Afetam diretamente o alvo. Bloqueadas fora de partida/reuniao ou sem impostor vivo.");
        ImGui::Spacing();
        ImGui::BeginDisabled(!canKillNow);
        if (DangerousActionButton("Kill (local / arriscado)", canKillNow, ui.rpcArmKill, ui.rpcConfirmDanger)) {
            if (target) game::ActionKill(*target);
        }
        if (DangerousActionButton("MurderPlayer RPC", canKillNow, ui.rpcArmMurderPlayer, ui.rpcConfirmDanger)) {
            if (target) game::ActionMurderPlayer(*target);
        }
        ImGui::EndDisabled();
        if (ui.rpcMasterEnabled && hasTarget && !canKillNow) {
            ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.32f, 1.0f), "Kill bloqueado: precisa estar em partida, fora da reuniao, vivo como impostor e com alvo vivo.");
        }

        SectionTitle("Role e habilidade", "(perigosas)");
        const char* roleNames[] = { "Tripulante (0)", "Impostor (1)", "Cientista (2)", "Engenheiro (3)", "Anjo Guardiao (4)", "Metamorfo (5)", "Fantasma Impostor (7)", "Noisemaker (8)", "Tracker (10)", "Detetive (12)", "Viper (18)" };
        const uint16_t roleValues[] = { 0,1,2,3,4,5,7,8,10,12,18 };
        const int roleCount = (int)IM_ARRAYSIZE(roleNames);
        if (ui.rpcRoleToSet < 0 || ui.rpcRoleToSet >= roleCount) ui.rpcRoleToSet = 0;
        ImGui::SetNextItemWidth(220.f);
        ImGui::Combo("Role para aplicar", &ui.rpcRoleToSet, roleNames, IM_ARRAYSIZE(roleNames));

        ImGui::BeginDisabled(!ui.rpcMasterEnabled || !hasTarget || !gameReady);
        if (DangerousActionButton("Aplicar role no alvo", ui.rpcMasterEnabled && hasTarget && gameReady, ui.rpcArmSetRole, ui.rpcConfirmDanger)) {
            if (target && ui.rpcRoleToSet >= 0 && ui.rpcRoleToSet < (int)(sizeof(roleValues) / sizeof(roleValues[0]))) {
                game::ActionSetRole(*target, roleValues[ui.rpcRoleToSet]);
            }
        }

        if (hasTarget) {
            if (ui.rpcShapeshiftTargetIndex < 0 || ui.rpcShapeshiftTargetIndex >= (int)names.size()) ui.rpcShapeshiftTargetIndex = 0;
            ImGui::SetNextItemWidth(220.f);
            ImGui::Combo("Copiar aparencia de", &ui.rpcShapeshiftTargetIndex, names.data(), (int)names.size());
            if (DangerousActionButton("Shapeshift", ui.rpcMasterEnabled && hasTarget && gameReady && localImpostor && localAlive, ui.rpcArmShapeshift, ui.rpcConfirmDanger)) {
                if (ui.rpcShapeshiftTargetIndex >= 0 && ui.rpcShapeshiftTargetIndex < (int)mapIdx.size()) {
                    game::ActionShapeshift(snap.players[mapIdx[ui.rpcShapeshiftTargetIndex]]);
                }
            }
        }

        if (DangerousActionButton("Proteger alvo (ProtectPlayer)", ui.rpcMasterEnabled && hasTarget && gameReady && localAlive, ui.rpcArmProtect, ui.rpcConfirmDanger)) {
            if (target) game::ActionProtect(*target);
        }
        ImGui::EndDisabled();

        ImGui::BeginDisabled(!ui.rpcMasterEnabled || !gameReady || !localAlive);
        if (DangerousActionButton("Vanish (ficar invisivel)", ui.rpcMasterEnabled && gameReady && localAlive, ui.rpcArmVanish, ui.rpcConfirmDanger)) {
            game::ActionVanish();
        }
        ImGui::EndDisabled();

        SectionTitle("Utilitarios", "(uso cuidadoso)");
        ImGui::TextDisabled("Tambem disparam RPC/estado de jogo; mantenha confirmacao ligada.");
        ImGui::Spacing();
        ImGui::BeginDisabled(!ui.rpcMasterEnabled || !gameReady);
        if (DangerousActionButton("Reportar corpo", ui.rpcMasterEnabled && gameReady && localAlive, ui.rpcArmReportBody, ui.rpcConfirmDanger)) {
            game::ActionReportBody();
        }
        if (DangerousActionButton("Completar task (indice 0)", ui.rpcMasterEnabled && gameReady && localAlive, ui.rpcArmCompleteTask, ui.rpcConfirmDanger)) {
            game::ActionCompleteTask();
        }
        ImGui::SetNextItemWidth(120.f);
        ImGui::InputInt("ID da animacao", &ui.rpcAnimId);
        if (DangerousActionButton("Forcar animacao", ui.rpcMasterEnabled && gameReady && localAlive, ui.rpcArmForceAnim, ui.rpcConfirmDanger)) {
            game::ActionForceAnim((uint8_t)ui.rpcAnimId);
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##acoes_right", ImVec2(0, 0), true)) {
        SectionTitle("Seguranca");
        ImGui::BulletText("Mantenha \"Exigir confirmacao\" ligado.");
        ImGui::BulletText("Botao vermelho = acao perigosa/disruptiva.");
        ImGui::BulletText("Trocar o alvo cancela confirmacoes pendentes.");
        ImGui::BulletText("Acoes de kill sao bloqueadas fora de partida/reuniao.");
        ImGui::BulletText("RPC depende do estado da partida, papel e validacao do host/servidor.");
        ImGui::Spacing();

        if (snap.localIsHost) ImGui::TextColored(ImVec4(0.40f, 1.0f, 0.55f, 1.0f), "Host: voce parece ser host (heuristica).");
        else ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.35f, 1.0f), "Host: nao confirmado / provavelmente nao.");

        if (target) {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::Text("Alvo atual");
            ImGui::TextColored(ImVec4(0.95f,0.95f,0.95f,1.f), "%s", target->name.empty() ? "???" : target->name.c_str());
            ImGui::TextDisabled("Role: %s", RoleName(target->roleType));
            ImGui::TextDisabled("Status: %s", StatusLabel(*target));
            ImGui::TextDisabled("Cor: %s", GetPlayerColor(target->colorId).name);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("Ultima acao");
        if (!ui.lastAction.empty()) {
            ImVec4 c = ActionStatusColor(ui.lastActionStatus);
            ImGui::TextColored(c, "[%s]", ActionStatusPrefix(ui.lastActionStatus));
            ImGui::SameLine();
            ImGui::TextWrapped("%s", ui.lastAction.c_str());
        } else {
            ImGui::TextDisabled("Nenhuma acao executada ainda.");
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("Atalhos");
        ImGui::BulletText("INSERT: abrir/fechar menu");
        ImGui::BulletText("END: descarregar DLL");
        ImGui::Spacing();
        ImGui::TextDisabled("Dica: confira o log para validar envio/erro da RPC.");
    }
    ImGui::EndChild();
}

static void DrawMapaTab(const GameSnapshot& snap, UiState& ui) {
    if (ImGui::BeginChild("##mapa_left", ImVec2(ImGui::GetContentRegionAvail().x * 0.5f, 0), true)) {
        ImGui::Text("Mapa / Sabotagem / Portas");
        ImGui::Separator();
        ImGui::Text("Mapa atual: %s", snap.mapName.empty() ? "Nenhum" : snap.mapName.c_str());
        ImGui::Text("Sala: %s", GameStateName(snap.gameState));
        ImGui::Text("Reuniao: %s", snap.inMeeting ? "SIM" : "NAO");
        ImGui::Spacing();

        Toggle("Ativar sabotagem", &ui.sabotageEnabled);
        const char* systems[] = { "Reator", "Oxigenio (O2)", "Eletrica/Luzes", "Comunicacoes", "Laboratorio", "Heli (sabotagem)", "Mushroom Mixup" };
        const uint8_t systemIds[] = { 3, 8, 7, 14, 21, 58, 57 }; // IDs de SystemTypes (build 26576233)
        const int systemsCount = (int)IM_ARRAYSIZE(systems);
        if (ui.sabotageSystemIndex < 0 || ui.sabotageSystemIndex >= systemsCount) ui.sabotageSystemIndex = 0;
        ImGui::SetNextItemWidth(200.f);
        ImGui::Combo("Sistema", &ui.sabotageSystemIndex, systems, IM_ARRAYSIZE(systems));
        ImGui::BeginDisabled(!ui.sabotageEnabled || !ui.rpcMasterEnabled);
        if (ActionButton("Sabotar")) {
            if (ui.sabotageSystemIndex >= 0 && ui.sabotageSystemIndex < systemsCount) game::ActionSabotage(systemIds[ui.sabotageSystemIndex], 128);
        }
        ImGui::SameLine();
        if (ActionButton("Reparar/Update")) {
            if (ui.sabotageSystemIndex >= 0 && ui.sabotageSystemIndex < systemsCount) game::ActionRepair(systemIds[ui.sabotageSystemIndex]);
        }
        ImGui::EndDisabled();

        ImGui::Spacing();
        ImGui::Separator();
        Toggle("Ativar controle de portas", &ui.doorsEnabled);
        const char* doors[] = { "Cafeteria", "Armazem", "Eletrica", "Enfermaria", "Motor Superior", "Motor Inferior", "Seguranca" };
        const uint8_t doorIds[] = { 2, 1, 7, 10, 4, 13, 11 };
        const int doorsCount = (int)IM_ARRAYSIZE(doors);
        if (ui.doorTypeIndex < 0 || ui.doorTypeIndex >= doorsCount) ui.doorTypeIndex = 0;
        ImGui::SetNextItemWidth(200.f);
        ImGui::Combo("Porta", &ui.doorTypeIndex, doors, IM_ARRAYSIZE(doors));
        ImGui::BeginDisabled(!ui.doorsEnabled || !ui.rpcMasterEnabled);
        if (ActionButton("Fechar portas")) {
            if (ui.doorTypeIndex >= 0 && ui.doorTypeIndex < doorsCount) game::ActionCloseDoors(doorIds[ui.doorTypeIndex]);
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Portas/sabotagem dependem do mapa e do estado da sala.");
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##mapa_right", ImVec2(0, 0), true)) {
        ImGui::Text("Reuniao / Votacao");
        ImGui::Separator();
        Toggle("Ativar controle de votacao", &ui.votingEnabled);

        std::vector<std::string> voteLabels;
        voteLabels.push_back("Pular voto");
        std::vector<uint8_t> voteIds;
        voteIds.push_back(253); // skip
        for (const auto& pl : snap.players) {
            if (pl.playerId >= 0) { voteLabels.push_back(pl.name + (pl.isDead ? " (morto)" : "")); voteIds.push_back((uint8_t)pl.playerId); }
        }
        std::vector<const char*> voteC;
        for (auto& s : voteLabels) voteC.push_back(s.c_str());
        if (voteC.empty()) { voteC.push_back("Pular voto"); voteIds.clear(); voteIds.push_back(253); }
        if (ui.voteTargetIndex < 0 || ui.voteTargetIndex >= (int)voteC.size()) ui.voteTargetIndex = 0;
        ImGui::SetNextItemWidth(220.f);
        ImGui::Combo("Voto", &ui.voteTargetIndex, voteC.data(), (int)voteC.size());

        ImGui::BeginDisabled(!ui.votingEnabled || !ui.rpcMasterEnabled);
        if (ActionButton("Votar")) {
            if (ui.voteTargetIndex >= 0 && ui.voteTargetIndex < (int)voteIds.size()) game::ActionCastVote(voteIds[ui.voteTargetIndex]);
        }
        ImGui::SameLine();
        if (ActionButton("Pular (skip)")) { game::ActionSkipVote(); }

        ImGui::Spacing();
        if (DangerousActionButton("Forcar Skip All", ui.votingEnabled && ui.rpcMasterEnabled, ui.rpcArmForceSkip, ui.rpcConfirmDanger)) {
            game::ActionForceSkip();
        }
        if (DangerousActionButton("Fechar reuniao (RpcClose)", ui.votingEnabled && ui.rpcMasterEnabled, ui.rpcArmCloseMeeting, ui.rpcConfirmDanger)) {
            game::ActionCloseMeeting();
        }
        ImGui::EndDisabled();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Info da sala");
        ImGui::BulletText("Jogadores: %d", snap.playerCount);
        ImGui::BulletText("Local: %s", snap.localPlayerName.empty() ? "-" : snap.localPlayerName.c_str());
        ImGui::BulletText("GameState: %s", GameStateName(snap.gameState));
    }
    ImGui::EndChild();
}

UiState Render(const GameSnapshot& snap, UiState ui) {
    // Draw ESP overlay (world) even when menu is closed.
    DrawEsp(snap, ui);

    if (!ui.menuOpen) {
        return ui;
    }

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(1020, 680), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(860, 560), ImVec2(1800, 1200));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 10));

    bool open = ui.menuOpen;
    if (ImGui::Begin("PUMKIM internal##main", &open, flags)) {
        DrawBackgroundImage(ImGui::GetWindowDrawList(), ImGui::GetWindowPos(), ImGui::GetWindowSize());
        DrawHeader(snap, ui);

        if (ImGui::BeginTabBar("##main_tabs", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
            if (ImGui::BeginTabItem("Impostores")) { ui.activeTab = 0; DrawImpostoresTab(snap, ui); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Jogadores")) { ui.activeTab = 1; DrawPlayersTab(snap, ui); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Visual")) { ui.activeTab = 2; DrawVisualTab(ui, snap); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Movimento")) { ui.activeTab = 3; DrawMovimentoTab(snap, ui); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Acoes RPC")) { ui.activeTab = 4; DrawAcoesTab(snap, ui); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Mapa & Reuniao")) { ui.activeTab = 5; DrawMapaTab(snap, ui); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("PUMKIM internal");
        ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
        ImGui::TextDisabled("NOHA LOFYT");
        ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
        ImGui::TextDisabled("github.com/nohalofyt");
        ImGui::SameLine();
        float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - 160.f;
        ImGui::SetCursorScreenPos(ImVec2(right, ImGui::GetCursorScreenPos().y));
        ImGui::TextDisabled("INSERT menu | END sair");
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // Window X closes menu; INSERT toggle is handled in WndProcHook.
    ui.menuOpen = open;
    return ui;
}

} // namespace pumkim::ui
