#include "game_manager.hpp"
#include "il2cpp_resolver.hpp"
#include "signatures.hpp"
#include "../util/logger.hpp"
#include "../util/memory.hpp"
#include "../util/safe_call.hpp"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <cstdio>

namespace pumkim::game {

static uint64_t g_tick = 0;
static DWORD g_lastTickMs = 0;

struct CachedPlayerMeta {
    std::string name = "???";
    int colorId = -1;
    uint64_t lastOkTick = 0;
    uint64_t lastFailTick = 0;
};

static std::unordered_map<uintptr_t, CachedPlayerMeta> g_playerMetaCache;
static int g_methodCallFailures = 0;
static uint64_t g_methodCallsDisabledUntilTick = 0;

static bool methodCallsTemporarilyDisabled(uint64_t tick) {
    return tick < g_methodCallsDisabledUntilTick;
}

static void noteMethodCallFailure(uint64_t tick) {
    g_methodCallFailures++;
    if (g_methodCallFailures >= 3) {
        g_methodCallsDisabledUntilTick = tick + 600; // ~60s
        g_methodCallFailures = 0;
    }
}

static void noteMethodCallSuccess() {
    if (g_methodCallFailures > 0) g_methodCallFailures--;
}

static std::string safeName(uintptr_t netInfo, uint64_t tick) {
    if (!netInfo) return "???";
    auto it = g_playerMetaCache.find(netInfo);
    if (it != g_playerMetaCache.end()) {
        const auto& c = it->second;
        if (!c.name.empty() && c.name != "???" && (tick - c.lastOkTick) < 120) return c.name;
        if ((tick - c.lastFailTick) < 120 && c.lastFailTick != 0) return c.name.empty() ? "???" : c.name;
    }

    if (methodCallsTemporarilyDisabled(tick)) {
        auto& c = g_playerMetaCache[netInfo];
        return c.name.empty() ? "???" : c.name;
    }

    uintptr_t strPtr = sig::NetworkedPlayerInfo_GetPlayerName(reinterpret_cast<void*>(netInfo));
    if (!strPtr) {
        auto& c = g_playerMetaCache[netInfo];
        c.lastFailTick = tick;
        noteMethodCallFailure(tick);
        return c.name.empty() ? "???" : c.name;
    }
    auto s = mem::ReadIl2CppStringSafe(strPtr, 48);
    if (s.empty()) {
        auto& c = g_playerMetaCache[netInfo];
        c.lastFailTick = tick;
        noteMethodCallFailure(tick);
        return c.name.empty() ? "???" : c.name;
    }
    auto& c = g_playerMetaCache[netInfo];
    c.name = s;
    c.lastOkTick = tick;
    noteMethodCallSuccess();
    return s;
}

static int readColorId(uintptr_t netInfo, uint64_t tick) {
    if (!netInfo) return -1;
    auto it = g_playerMetaCache.find(netInfo);
    if (it != g_playerMetaCache.end()) {
        const auto& c = it->second;
        if (c.colorId >= 0 && (tick - c.lastOkTick) < 120) return c.colorId;
        if ((tick - c.lastFailTick) < 120 && c.lastFailTick != 0) return c.colorId;
    }

    if (methodCallsTemporarilyDisabled(tick)) {
        auto& c = g_playerMetaCache[netInfo];
        return c.colorId;
    }

    uintptr_t outfit = reinterpret_cast<uintptr_t>(sig::NetworkedPlayerInfo_GetDefaultOutfit(reinterpret_cast<void*>(netInfo)));
    if (!outfit) {
        auto& c = g_playerMetaCache[netInfo];
        c.lastFailTick = tick;
        noteMethodCallFailure(tick);
        return c.colorId;
    }
    int color = -1;
    mem::Read<int>(outfit + amongus::off::PlayerOutfit::ColorId, color);
    auto& c = g_playerMetaCache[netInfo];
    if (color >= 0) {
        c.colorId = color;
        c.lastOkTick = tick;
        noteMethodCallSuccess();
    } else {
        c.lastFailTick = tick;
        noteMethodCallFailure(tick);
    }
    return c.colorId;
}

static void countTasks(uintptr_t netInfo, int& done, int& total) {
    done = 0; total = 0;
    if (!netInfo) return;
    uintptr_t listPtr = 0;
    if (!mem::ReadPtr(netInfo + amongus::off::NetworkedPlayerInfo::Tasks, listPtr) || !listPtr) return;
    // List<T> (IL2CPP): _items @ 0x10, _size @ 0x18
    int size = 0;
    if (!mem::Read<int>(listPtr + 0x18, size)) return;
    if (size < 0 || size > 64) return;
    uintptr_t items = 0;
    if (!mem::ReadPtr(listPtr + 0x10, items) || !items) return;
    int arrLen = 0;
    if (!mem::Read<int>(items + 0x18, arrLen)) return;
    if (arrLen < size) size = arrLen;
    if (size > 64) size = 64;
    for (int i = 0; i < size; ++i) {
        uintptr_t taskPtr = 0;
        if (!mem::ReadPtr(items + 0x20 + (uintptr_t)i * 8, taskPtr) || !taskPtr) continue;
        uint8_t complete = 0;
        mem::Read<uint8_t>(taskPtr + amongus::off::TaskInfo::Complete, complete);
        total++;
        if (complete) done++;
    }
}

static std::vector<PlayerSnapshot> readPlayers(uintptr_t localPlayerPtr, Vec2 localPos, bool hasLocalPos, uint64_t tick) {
    std::vector<PlayerSnapshot> out;
    uintptr_t gameData = il2cpp::GetStaticFieldValue("", "GameData", "Instance");
    if (!gameData) return out;
    uintptr_t listPtr = 0;
    if (!mem::ReadPtr(gameData + amongus::off::GameData::AllPlayers, listPtr) || !listPtr) return out;
    int size = 0;
    if (!mem::Read<int>(listPtr + 0x18, size)) return out;
    if (size < 0 || size > 32) return out;
    uintptr_t items = 0;
    if (!mem::ReadPtr(listPtr + 0x10, items) || !items) return out;
    int arrLen = 0;
    if (!mem::Read<int>(items + 0x18, arrLen)) return out;
    if (arrLen < size) size = arrLen;
    if (size < 0 || size > 32) return out;

    for (int i = 0; i < size; ++i) {
        uintptr_t infoPtr = 0;
        if (!mem::ReadPtr(items + 0x20 + (uintptr_t)i * 8, infoPtr) || !infoPtr) continue;

        PlayerSnapshot ps{};
        ps.netInfoPtr = infoPtr;
        uint8_t playerIdByte = 0xFF;
        if (mem::Read<uint8_t>(infoPtr + amongus::off::NetworkedPlayerInfo::PlayerId, playerIdByte)) {
            ps.playerId = static_cast<int>(playerIdByte);
        } else {
            ps.playerId = -1;
        }
        mem::Read<int>(infoPtr + amongus::off::NetworkedPlayerInfo::ClientId, ps.clientId);
        mem::Read<uint16_t>(infoPtr + amongus::off::NetworkedPlayerInfo::RoleType, ps.roleType);
        mem::Read<bool>(infoPtr + amongus::off::NetworkedPlayerInfo::IsDead, ps.isDead);
        mem::Read<bool>(infoPtr + amongus::off::NetworkedPlayerInfo::Disconnected, ps.disconnected);
        mem::ReadPtr(infoPtr + amongus::off::NetworkedPlayerInfo::Object, ps.objectPtr);

        ps.isImpostor = IsImpostorRole(ps.roleType);
        ps.name = safeName(infoPtr, tick);
        ps.colorId = readColorId(infoPtr, tick);
        countTasks(infoPtr, ps.tasksCompleted, ps.tasksTotal);

        if (ps.objectPtr) {
            mem::ReadPtr(ps.objectPtr + amongus::off::PlayerControl::MyPhysics, ps.physicsPtr);
            mem::ReadPtr(ps.objectPtr + amongus::off::PlayerControl::NetTransform, ps.netTransformPtr);
            mem::Read<bool>(ps.objectPtr + amongus::off::PlayerControl::inVent, ps.inVent);
            mem::Read<bool>(ps.objectPtr + amongus::off::PlayerControl::onLadder, ps.onLadder);
            // Preferir leitura direta (sem chamada de metodo por RVA) para reduzir crash.
            if (ps.netTransformPtr) {
                Vec2 lp{};
                if (mem::Read<Vec2>(ps.netTransformPtr + amongus::off::CustomNetworkTransform::lastPosition, lp)) {
                    ps.worldPos = lp;
                    ps.hasWorldPos = std::isfinite(lp.x) && std::isfinite(lp.y) && (lp.x != 0.f || lp.y != 0.f);
                }
            }
        }

        ps.isLocal = (ps.objectPtr != 0 && ps.objectPtr == localPlayerPtr);
        if (hasLocalPos && ps.hasWorldPos) {
            ps.distanceToLocal = (ps.worldPos - localPos).length();
        }

        out.push_back(std::move(ps));
    }
    return out;
}

static void readVents(GameSnapshot& snap, uintptr_t shipStatus) {
    snap.vents.clear();
    if (!shipStatus) return;
    uintptr_t ventsArr = 0;
    if (!mem::ReadPtr(shipStatus + amongus::off::ShipStatus::AllVents, ventsArr) || !ventsArr) return;
    int len = 0;
    if (!mem::Read<int>(ventsArr + 0x18, len)) return;
    if (len < 0 || len > 128) return;
    // `len` aqui e o max_length do array IL2CPP (mesmo offset usado para clamp).
    for (int i = 0; i < len; ++i) {
        uintptr_t ventPtr = 0;
        if (!mem::ReadPtr(ventsArr + 0x20 + (uintptr_t)i * 8, ventPtr) || !ventPtr) continue;
        VentSnapshot v{};
        v.valid = true;
        mem::Read<int>(ventPtr + amongus::off::Vent::Id, v.id);
        // FILL: posicao world do vent desativada por seguranca (chamadas Unity podem crashar em build errada).
        v.hasWorldPos = false;
        snap.vents.push_back(v);
    }
}

void StartWorker() { /* Tick() e chamado no Present hook */ }
void StopWorker() {}

static void readDeadBodies(GameSnapshot& snap);

void Tick() {
    DWORD now = GetTickCount();
    if (now - g_lastTickMs < 100) return; // ~10 Hz
    g_lastTickMs = now;

    // Leaf operations (mem::Read/Write, il2cpp calls, sig::Call) are individually guarded.
    // Do NOT wrap the whole tick in safe::Run: that would longjmp over std::string/std::vector
    // destructors and corrupt the heap.
    if (!il2cpp::Get().ready.load(std::memory_order_acquire)) {
        il2cpp::Init();
    }
    if (!il2cpp::Get().ready.load(std::memory_order_acquire)) {
        GameSnapshot s{}; s.tick = ++g_tick; GState().publish(s);
        return;
    }
    il2cpp::AttachCurrentThread();

    GameSnapshot snap{};
    snap.tick = ++g_tick;
    snap.attached = true;

    uintptr_t amongUsClient = il2cpp::GetStaticFieldValue("", "AmongUsClient", "Instance");
    if (amongUsClient) {
        mem::Read<int>(amongUsClient + amongus::off::InnerNetClient::GameState, snap.gameState);
        snap.inGame = (snap.gameState == amongus::off::enums::GameStates::Started ||
                       snap.gameState == amongus::off::enums::GameStates::Joined);
    }

    uintptr_t shipStatus = il2cpp::GetStaticFieldValue("", "ShipStatus", "Instance");
    if (shipStatus) {
        snap.shipLoaded = true;
        mem::Read<int>(shipStatus + amongus::off::ShipStatus::Type, snap.mapType);
        snap.mapName = MapName(snap.mapType);
        readVents(snap, shipStatus);
    } else {
        snap.mapName = "Nenhum";
    }

    uintptr_t meetingHud = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    snap.inMeeting = (meetingHud != 0);

    uintptr_t localPlayer = il2cpp::GetStaticFieldValue("", "PlayerControl", "LocalPlayer");
    snap.localPlayerPtr = localPlayer;

    Vec2 localPos{};
    bool hasLocalPos = false;
    if (localPlayer) {
        uintptr_t localNetTransform = 0;
        if (mem::ReadPtr(localPlayer + amongus::off::PlayerControl::NetTransform, localNetTransform) && localNetTransform) {
            Vec2 lp{};
            if (mem::Read<Vec2>(localNetTransform + amongus::off::CustomNetworkTransform::lastPosition, lp)) {
                localPos = lp;
                hasLocalPos = std::isfinite(lp.x) && std::isfinite(lp.y) && (lp.x != 0.f || lp.y != 0.f);
            }
        }
    }

    snap.players = readPlayers(localPlayer, localPos, hasLocalPos, snap.tick);
    snap.playerCount = (int)snap.players.size();
    for (auto& p : snap.players) {
        if (p.isLocal) { snap.localPlayerName = p.name; snap.localPlayerId = p.playerId; break; }
    }

    // Host heuristico (best-effort): OwnerId do local vs ClientId do AmongUsClient.
    if (localPlayer && amongUsClient) {
        int ownerId = 0, clientId = 0;
        mem::Read<int>(localPlayer + amongus::off::InnerNetObject::OwnerId, ownerId);
        mem::Read<int>(amongUsClient + amongus::off::InnerNetClient::ClientId, clientId);
        if (ownerId != 0 && ownerId == clientId) snap.localIsHost = true;
        if (ownerId == -2) snap.localIsHost = true; // host sentinel em alguns contextos
    }

    // Corpos no chao (best-effort).
    readDeadBodies(snap);

    GState().publish(snap);
}

static void readDeadBodies(GameSnapshot& snap) {
    // Desativado por seguranca: enumarar DeadBody via Unity Object.FindObjectsOfType pode crashar
    // dependendo do estado/versao. O ESP ja marca jogadores mortos pela lista de players.
    // FILL: reativar com cuidado quando validar build 26576233.
    snap.bodies.clear();
}

static void setAction(const std::string& msg, const std::string& status) {
    std::lock_guard<std::mutex> lk(GState().uiMutex());
    GState().ui().lastAction = msg;
    GState().ui().lastActionStatus = status;
    log::Info("[action][%s] %s", status.c_str(), msg.c_str());
}

static bool rateLimit(const char* key, DWORD minIntervalMs) {
    static std::unordered_map<std::string, DWORD> last;
    const DWORD now = GetTickCount();
    auto it = last.find(key);
    if (it != last.end()) {
        const DWORD dt = now - it->second;
        if (dt < minIntervalMs) return false;
    }
    last[key] = now;
    return true;
}

struct ResolvedTarget {
    bool found{false};
    PlayerSnapshot current{};
};

static bool ptrLooksValid(uintptr_t p) {
    return p > 0x10000 && p < 0x7FFFFFFFFFFFULL;
}

static ResolvedTarget resolveTarget(const GameSnapshot& snap, const PlayerSnapshot& requested) {
    ResolvedTarget r{};
    if (requested.playerId < 0 && requested.objectPtr == 0) return r;
    for (const auto& p : snap.players) {
        if (!ptrLooksValid(p.objectPtr) && !ptrLooksValid(p.netInfoPtr)) continue;
        const bool idMatch = (requested.playerId >= 0 && p.playerId == requested.playerId);
        const bool ptrMatch = (requested.objectPtr != 0 && p.objectPtr == requested.objectPtr);
        if (idMatch || ptrMatch) {
            // If both identifiers are present they must agree (prevents stale pointer reuse).
            if (requested.playerId >= 0 && requested.objectPtr != 0 && (!idMatch || !ptrMatch)) {
                continue;
            }
            r.found = true;
            r.current = p;
            return r;
        }
    }
    return r;
}

static const PlayerSnapshot* findLocal(const GameSnapshot& snap) {
    for (const auto& p : snap.players) {
        if (p.isLocal && p.objectPtr != 0) return &p;
    }
    return nullptr;
}

static bool ensureInGame(const GameSnapshot& snap, const char* actionName) {
    if (!snap.attached || !il2cpp::Get().ready.load(std::memory_order_acquire)) {
        setAction(std::string(actionName) + " bloqueada: jogo/IL2CPP nao anexado.", "erro");
        return false;
    }
    if (!snap.inGame) {
        setAction(std::string(actionName) + " bloqueada: entre em uma partida.", "erro");
        return false;
    }
    if (snap.localPlayerPtr == 0) {
        setAction(std::string(actionName) + " bloqueada: jogador local indisponivel.", "erro");
        return false;
    }
    return true;
}

static bool ensureNotInMeeting(const GameSnapshot& snap, const char* actionName) {
    if (snap.inMeeting) {
        setAction(std::string(actionName) + " bloqueada: acao indisponivel durante reuniao.", "erro");
        return false;
    }
    return true;
}

static bool ensureShip(const GameSnapshot& snap, const char* actionName, uintptr_t& shipOut) {
    shipOut = il2cpp::GetStaticFieldValue("", "ShipStatus", "Instance");
    if (!ptrLooksValid(shipOut)) {
        setAction(std::string(actionName) + " bloqueada: ShipStatus indisponivel.", "erro");
        return false;
    }
    return true;
}

void ApplyLocalPatches(const GameSnapshot& snap) {
    if (!snap.localPlayerPtr) return;
    if (!snap.attached || !snap.inGame || snap.gameState != amongus::off::enums::GameStates::Started) return;

    // Copy UI state under lock (no safe::Run while holding lock).
    UiState ui;
    { std::lock_guard<std::mutex> lk(GState().uiMutex()); ui = GState().ui(); }

    const bool needSpeed = ui.speedEnabled;
    const bool needNoclip = ui.noclip;
    const bool needCooldown = ui.cooldownEnabled;
    if (!needSpeed && !needNoclip && !needCooldown) return;

    // So aplica quando o snapshot atual confirma local vivo/valido.
    const PlayerSnapshot* localSnap = nullptr;
    for (const auto& p : snap.players) {
        if (p.isLocal) { localSnap = &p; break; }
    }
    if (!localSnap) return;
    if (localSnap->objectPtr != snap.localPlayerPtr) return;
    if (localSnap->isDead || localSnap->disconnected) return;
    if (!ptrLooksValid(snap.localPlayerPtr)) return;

    uintptr_t local = snap.localPlayerPtr;
    float currentCd = -1.0f;
    bool cdRead = false;

    // Leaf memory writes are guarded individually by mem::Read/Write (safe::Run inside).
    // Velocidade (local)
    if (needSpeed) {
        uintptr_t physics = 0;
        if (mem::ReadPtr(local + amongus::off::PlayerControl::MyPhysics, physics) && ptrLooksValid(physics)) {
            float sp = std::isfinite(ui.speedValue) ? ui.speedValue : 1.0f;
            sp = std::clamp(sp, 0.1f, 20.f);
            mem::Write<float>(physics + amongus::off::PlayerPhysics::Speed, sp);
        }
    }

    // Noclip (best-effort): mantem moveable true. Colisao completa depende de componente Unity nao mapeado no dump.
    if (needNoclip) {
        bool one = true;
        mem::Write<bool>(local + amongus::off::PlayerControl::moveable, one);
    }

    // Cooldown de kill (local, best-effort): escreve killTimer quando habilitado.
    if (needCooldown) {
        float cd = 0.f;
        if (mem::Read<float>(local + amongus::off::PlayerControl::killTimer, cd)) {
            float desired = std::isfinite(ui.cooldownValue) ? ui.cooldownValue : 0.f;
            desired = std::clamp(desired, 0.f, 120.f);
            mem::Write<float>(local + amongus::off::PlayerControl::killTimer, desired);
            currentCd = desired;
            cdRead = true;
        }
    } else {
        float cd = 0.f;
        if (mem::Read<float>(local + amongus::off::PlayerControl::killTimer, cd)) {
            currentCd = std::isfinite(cd) ? cd : -1.0f;
            cdRead = std::isfinite(currentCd);
        }
    }

    if (cdRead) {
        std::lock_guard<std::mutex> lk(GState().uiMutex());
        GState().ui().currentCooldown = currentCd;
    }
    // Visao/luz: FILL/best-effort - offsets de LightSource/PlayerControl visibility nao mapeados com seguranca no dump.
    // (UI expoe os valores; aplicacao real requer mapear componente de luz no runtime.)
}

void ActionTeleportTo(const Vec2& pos) {
    if (!rateLimit("tp_pos", 250)) { setAction("Teleporte ignorado: aguarde um instante.", "info"); return; }
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) { setAction("Teleporte bloqueado: coordenadas invalidas.", "erro"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Teleporte")) return;
    if (!ensureNotInMeeting(snap, "Teleporte")) return;

    const PlayerSnapshot* local = findLocal(snap);
    if (local && local->isDead) { setAction("Teleporte bloqueado: jogador local morto.", "erro"); return; }

    uintptr_t localObj = (local && ptrLooksValid(local->objectPtr)) ? local->objectPtr : snap.localPlayerPtr;
    if (!ptrLooksValid(localObj)) { setAction("Teleporte falhou: jogador local invalido.", "erro"); return; }

    uintptr_t nt = 0;
    mem::ReadPtr(localObj + amongus::off::PlayerControl::NetTransform, nt);
    if (!ptrLooksValid(nt)) { setAction("Teleporte falhou: NetTransform invalido.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::CustomNetworkTransform_SnapTo(reinterpret_cast<void*>(nt), pos);
    });
    setAction(ok ? "Teleportado para coordenada." : "Teleporte falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionTeleportToPlayer(const PlayerSnapshot& target) {
    if (!rateLimit("tp_player", 250)) { setAction("Teleporte ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Teleporte")) return;
    if (!ensureNotInMeeting(snap, "Teleporte")) return;

    const ResolvedTarget rt = resolveTarget(snap, target);
    if (!rt.found || !ptrLooksValid(rt.current.objectPtr)) { setAction("Teleporte falhou: alvo nao encontrado (lista atualizada).", "erro"); return; }
    if (!rt.current.hasWorldPos) { setAction("Teleporte falhou: posicao do alvo indisponivel.", "erro"); return; }

    const PlayerSnapshot* local = findLocal(snap);
    if (local && local->isDead) { setAction("Teleporte bloqueado: jogador local morto.", "erro"); return; }
    uintptr_t localObj = (local && ptrLooksValid(local->objectPtr)) ? local->objectPtr : snap.localPlayerPtr;
    if (!ptrLooksValid(localObj)) { setAction("Teleporte falhou: jogador local invalido.", "erro"); return; }

    uintptr_t nt = 0;
    mem::ReadPtr(localObj + amongus::off::PlayerControl::NetTransform, nt);
    if (!ptrLooksValid(nt)) { setAction("Teleporte falhou: NetTransform invalido.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::CustomNetworkTransform_SnapTo(reinterpret_cast<void*>(nt), rt.current.worldPos);
    });
    setAction(ok ? ("Teleportado para " + rt.current.name + ".") : "Teleporte falhou (falha protegida).", ok ? "ok" : "erro");
}

static bool validateKillContext(const GameSnapshot& snap, const PlayerSnapshot& requested, const PlayerSnapshot** outTarget, const PlayerSnapshot** outLocal, std::string& why, bool requireImpostor, const char* actionName) {
    if (!ensureInGame(snap, actionName)) { why.clear(); return false; }
    if (snap.gameState != amongus::off::enums::GameStates::Started) {
        setAction(std::string(actionName) + " bloqueada: partida nao esta em andamento.", "erro");
        why.clear();
        return false;
    }
    if (!ensureNotInMeeting(snap, actionName)) { why.clear(); return false; }

    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { why = "jogador local invalido."; return false; }
    if (local->isDead) { why = "seu jogador esta morto."; return false; }
    if (local->disconnected) { why = "seu jogador esta desconectado."; return false; }
    if (requireImpostor && !local->isImpostor) { why = "seu jogador nao e impostor."; return false; }

    const ResolvedTarget rt = resolveTarget(snap, requested);
    if (!rt.found) { why = "alvo nao encontrado (lista mudou)."; return false; }
    if (!ptrLooksValid(rt.current.objectPtr)) { why = "ponteiro do alvo invalido."; return false; }
    if (rt.current.isLocal || rt.current.objectPtr == local->objectPtr || (rt.current.playerId >= 0 && rt.current.playerId == local->playerId)) {
        why = "voce nao pode mirar em si mesmo.";
        return false;
    }
    if (rt.current.isDead) { why = "alvo ja esta morto."; return false; }
    if (rt.current.disconnected) { why = "alvo desconectado."; return false; }

    // Basic kill cooldown / state guards (best effort; prevents obvious bad-state calls).
    float killTimer = 0.f;
    if (mem::Read<float>(local->objectPtr + amongus::off::PlayerControl::killTimer, killTimer)) {
        if (std::isfinite(killTimer) && killTimer > 0.25f) {
            char b[64]; snprintf(b, sizeof(b), "cooldown de kill ativo (%.1fs).", killTimer);
            why = b;
            return false;
        }
    }
    bool isKilling = false;
    if (mem::Read<bool>(local->objectPtr + amongus::off::PlayerControl::isKilling, isKilling) && isKilling) {
        why = "ja existe um kill em andamento.";
        return false;
    }

    // Re-check object pointer still points to a PlayerControl-like object by reading a couple of fields safely.
    uintptr_t netTransform = 0;
    mem::ReadPtr(rt.current.objectPtr + amongus::off::PlayerControl::NetTransform, netTransform);
    if (!ptrLooksValid(netTransform)) { why = "alvo invalido (NetTransform nulo)."; return false; }

    // Return stable copies (valid for this call).
    static thread_local PlayerSnapshot s_local;
    static thread_local PlayerSnapshot s_target;
    s_local = *local;
    s_target = rt.current;
    *outLocal = &s_local;
    *outTarget = &s_target;
    return true;
}

void ActionKill(const PlayerSnapshot& target) {
    // ACAO DE ALTO RISCO (muta estado local de gameplay, nao RPC de rede).
    // Mantida somente com validacoes fortes para evitar crash/dessincronizacao.
    if (!rateLimit("kill", 1200)) { setAction("Kill ignorado: aguarde um instante (anti-spam).", "info"); return; }
    auto snap = GState().read();
    const PlayerSnapshot* local = nullptr;
    const PlayerSnapshot* tgt = nullptr;
    std::string why;
    if (!validateKillContext(snap, target, &tgt, &local, why, true, "Kill")) {
        if (!why.empty()) setAction("Kill bloqueado: " + why, "erro");
        return;
    }

    bool ok = pumkim::safe::Run([&]() {
        // Assinatura (dump Among Us 2024+): MurderPlayer(PlayerControl target, MurderResultFlags resultFlags)
        sig::PlayerControl_MurderPlayer(reinterpret_cast<void*>(local->objectPtr), reinterpret_cast<void*>(tgt->objectPtr), 1 /* Succeeded */);
    });
    setAction(ok ? ("Kill (local) executado em " + tgt->name + ".") : "Kill falhou (falha protegida; nada crashou).", ok ? "ok" : "erro");
}

void ActionMurderPlayer(const PlayerSnapshot& target) {
    // RPC de kill: alto risco (pode ser rejeitado por servidor/estado e alguns builds diferem em assinatura).
    // Revalida tudo no momento da acao para evitar ponteiro stale/estado invalido.
    if (!rateLimit("rpc_murder", 1200)) { setAction("MurderPlayer RPC ignorado: aguarde um instante (anti-spam).", "info"); return; }
    auto snap = GState().read();
    const PlayerSnapshot* local = nullptr;
    const PlayerSnapshot* tgt = nullptr;
    std::string why;
    if (!validateKillContext(snap, target, &tgt, &local, why, true, "MurderPlayer")) {
        if (!why.empty()) setAction("MurderPlayer bloqueado: " + why, "erro");
        return;
    }

    bool ok = pumkim::safe::Run([&]() {
        // Assinatura (dump Among Us 2024+ / IL2CPP, build 26576233 mapeado): RpcMurderPlayer(PlayerControl target, bool didSucceed)
        // OBS: em algumas versoes a semantica do 2o arg mudou (resultFlags). Confirmado por heuristica do dump local.
        sig::PlayerControl_RpcMurderPlayer(reinterpret_cast<void*>(local->objectPtr), reinterpret_cast<void*>(tgt->objectPtr), true);
    });
    setAction(ok ? ("RpcMurderPlayer enviado para " + tgt->name + ".") : "RpcMurderPlayer falhou (falha protegida; nada crashou).", ok ? "ok" : "erro");
}

void ActionCompleteTask() {
    if (!rateLimit("task", 600)) { setAction("CompleteTask ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Completar task")) return;
    if (snap.gameState != amongus::off::enums::GameStates::Started) {
        setAction("Completar task bloqueado: partida nao esta em andamento.", "erro");
        return;
    }
    if (!ensureNotInMeeting(snap, "Completar task")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Completar task falhou: local invalido.", "erro"); return; }
    if (local->isDead) { setAction("Completar task bloqueado: jogador local morto.", "erro"); return; }
    if (local->tasksTotal <= 0) { setAction("Completar task bloqueado: sem tarefas detectadas.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_RpcCompleteTask(reinterpret_cast<void*>(local->objectPtr), 0);
    });
    setAction(ok ? "RpcCompleteTask enviado (idx 0)." : "RpcCompleteTask falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionReportBody() {
    if (!rateLimit("report", 1000)) { setAction("Report ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Report")) return;
    if (snap.inMeeting) { setAction("Report bloqueado: ja esta em reuniao.", "erro"); return; }

    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Report falhou: local invalido.", "erro"); return; }
    if (local->isDead) { setAction("Report bloqueado: jogador local morto.", "erro"); return; }

    uintptr_t targetInfo = 0;
    for (const auto& p : snap.players) {
        if (p.isLocal) continue;
        if (p.isDead && ptrLooksValid(p.netInfoPtr)) { targetInfo = p.netInfoPtr; break; }
    }
    if (!ptrLooksValid(targetInfo)) { setAction("Report bloqueado: nenhum corpo/jogador morto valido encontrado.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_CmdReportDeadBody(reinterpret_cast<void*>(local->objectPtr), reinterpret_cast<void*>(targetInfo));
    });
    setAction(ok ? "CmdReportDeadBody enviado." : "Report falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionSetRole(const PlayerSnapshot& target, uint16_t role) {
    if (!rateLimit("setrole", 900)) { setAction("SetRole ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "SetRole")) return;
    if (snap.gameState != amongus::off::enums::GameStates::Started) {
        setAction("SetRole bloqueado: partida nao esta em andamento.", "erro");
        return;
    }
    if (snap.inMeeting) {
        setAction("SetRole bloqueado: acao indisponivel durante reuniao.", "erro");
        return;
    }
    const ResolvedTarget rt = resolveTarget(snap, target);
    if (!rt.found || !ptrLooksValid(rt.current.objectPtr)) { setAction("SetRole bloqueado: alvo invalido/nao encontrado.", "erro"); return; }
    if (rt.current.disconnected) { setAction("SetRole bloqueado: alvo desconectado.", "erro"); return; }

    // Validate role id is within known range used by this build/menu.
    const uint16_t allowed[] = {0,1,2,3,4,5,7,8,9,10,12,18,19,21};
    bool roleOk = false;
    for (uint16_t a : allowed) { if (a == role) { roleOk = true; break; } }
    if (!roleOk) { setAction("SetRole bloqueado: role invalida.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_RpcSetRole(reinterpret_cast<void*>(rt.current.objectPtr), role, true);
    });
    setAction(ok ? ("RpcSetRole enviado para " + rt.current.name + ".") : "SetRole falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionProtect(const PlayerSnapshot& target) {
    if (!rateLimit("protect", 900)) { setAction("Protect ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Protect")) return;
    if (!ensureNotInMeeting(snap, "Protect")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Protect falhou: local invalido.", "erro"); return; }
    const ResolvedTarget rt = resolveTarget(snap, target);
    if (!rt.found || !ptrLooksValid(rt.current.objectPtr)) { setAction("Protect falhou: alvo invalido.", "erro"); return; }
    if (rt.current.isDead || rt.current.disconnected) { setAction("Protect bloqueado: alvo morto/desconectado.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_RpcProtectPlayer(reinterpret_cast<void*>(local->objectPtr), reinterpret_cast<void*>(rt.current.objectPtr), rt.current.colorId >= 0 ? rt.current.colorId : 0);
    });
    setAction(ok ? ("Protect enviado para " + rt.current.name + ".") : "Protect falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionShapeshift(const PlayerSnapshot& target) {
    if (!rateLimit("shift", 1000)) { setAction("Shapeshift ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Shapeshift")) return;
    if (!ensureNotInMeeting(snap, "Shapeshift")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Shapeshift falhou: local invalido.", "erro"); return; }
    if (local->isDead) { setAction("Shapeshift bloqueado: local morto.", "erro"); return; }
    // No Among Us real, shapeshift exige role/habilidade; chamamos mesmo assim? melhor bloquear se nao impostor.
    if (!local->isImpostor) { setAction("Shapeshift bloqueado: seu jogador nao e impostor.", "erro"); return; }

    const ResolvedTarget rt = resolveTarget(snap, target);
    if (!rt.found || !ptrLooksValid(rt.current.objectPtr)) { setAction("Shapeshift falhou: alvo invalido.", "erro"); return; }
    if (rt.current.isDead || rt.current.disconnected) { setAction("Shapeshift bloqueado: alvo morto/desconectado.", "erro"); return; }

    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_RpcShapeshift(reinterpret_cast<void*>(local->objectPtr), reinterpret_cast<void*>(rt.current.objectPtr), true);
    });
    setAction(ok ? ("Shapeshift enviado para " + rt.current.name + ".") : "Shapeshift falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionVanish() {
    if (!rateLimit("vanish", 1000)) { setAction("Vanish ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Vanish")) return;
    if (!ensureNotInMeeting(snap, "Vanish")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Vanish falhou: local invalido.", "erro"); return; }
    if (local->isDead) { setAction("Vanish bloqueado: local morto.", "erro"); return; }
    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_RpcVanish(reinterpret_cast<void*>(local->objectPtr));
    });
    setAction(ok ? "Vanish enviado." : "Vanish falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionForceAnim(uint8_t animId) {
    if (!rateLimit("anim", 350)) { setAction("Animacao ignorada: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Animacao")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Animacao falhou: local invalido.", "erro"); return; }
    bool ok = pumkim::safe::Run([&]() {
        sig::PlayerControl_RpcPlayAnimation(reinterpret_cast<void*>(local->objectPtr), animId);
    });
    setAction(ok ? "Animacao enviada." : "Animacao falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionCloseDoors(uint8_t systemType) {
    if (!rateLimit("doors", 1000)) { setAction("Fechar portas ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Fechar portas")) return;
    if (!ensureNotInMeeting(snap, "Fechar portas")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Fechar portas bloqueado: jogador local indisponivel.", "erro"); return; }
    if (!local->isImpostor) { setAction("Fechar portas bloqueado: seu jogador nao e impostor.", "erro"); return; }
    uintptr_t ship = 0;
    if (!ensureShip(snap, "Fechar portas", ship)) return;
    bool ok = pumkim::safe::Run([&]() {
        sig::ShipStatus_RpcCloseDoorsOfType(reinterpret_cast<void*>(ship), systemType);
    });
    setAction(ok ? "RpcCloseDoorsOfType enviado." : "Fechar portas falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionSabotage(uint8_t systemType, uint8_t amount) {
    if (!rateLimit("sabotage", 1000)) { setAction("Sabotagem ignorada: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Sabotagem")) return;
    if (!ensureNotInMeeting(snap, "Sabotagem")) return;
    const PlayerSnapshot* local = findLocal(snap);
    if (!local || !ptrLooksValid(local->objectPtr)) { setAction("Sabotagem bloqueada: jogador local indisponivel.", "erro"); return; }
    if (!local->isImpostor) { setAction("Sabotagem bloqueada: seu jogador nao e impostor.", "erro"); return; }
    uintptr_t ship = 0;
    if (!ensureShip(snap, "Sabotagem", ship)) return;
    bool ok = pumkim::safe::Run([&]() {
        sig::ShipStatus_RpcUpdateSystem(reinterpret_cast<void*>(ship), systemType, amount);
    });
    setAction(ok ? "RpcUpdateSystem enviado." : "Sabotagem falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionRepair(uint8_t systemType) {
    if (!rateLimit("repair", 1000)) { setAction("Repair ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Repair")) return;
    if (snap.gameState != amongus::off::enums::GameStates::Started) {
        setAction("Repair bloqueado: partida nao esta em andamento.", "erro");
        return;
    }
    uintptr_t ship = 0;
    if (!ensureShip(snap, "Repair", ship)) return;
    bool ok = pumkim::safe::Run([&]() {
        sig::ShipStatus_RpcUpdateSystem(reinterpret_cast<void*>(ship), systemType, 0);
    });
    setAction(ok ? "Repair/Update enviado." : "Repair falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionCastVote(uint8_t targetId) {
    if (!rateLimit("vote", 900)) { setAction("Voto ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "Voto")) return;
    if (!snap.inMeeting) { setAction("Voto bloqueado: nao ha reuniao ativa.", "erro"); return; }
    uintptr_t meeting = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    if (!ptrLooksValid(meeting)) { setAction("Voto falhou: MeetingHud nulo.", "erro"); return; }
    const PlayerSnapshot* local = findLocal(snap);
    uint8_t src = (local && local->playerId >= 0) ? (uint8_t)local->playerId : (snap.localPlayerId >= 0 ? (uint8_t)snap.localPlayerId : 0xFF);
    if (src == 0xFF) { setAction("Voto bloqueado: playerId local invalido.", "erro"); return; }
    bool ok = pumkim::safe::Run([&]() {
        sig::MeetingHud_CmdCastVote(reinterpret_cast<void*>(meeting), src, targetId);
    });
    setAction(ok ? "Voto enviado." : "Voto falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionSkipVote() { ActionCastVote(253); }

void ActionForceSkip() {
    if (!rateLimit("forceskip", 1200)) { setAction("ForceSkip ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "ForceSkip")) return;
    if (!snap.inMeeting) { setAction("ForceSkip bloqueado: nao ha reuniao ativa.", "erro"); return; }
    uintptr_t meeting = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    if (!ptrLooksValid(meeting)) { setAction("ForceSkip falhou: MeetingHud nulo.", "erro"); return; }
    bool ok = pumkim::safe::Run([&]() {
        sig::MeetingHud_ForceSkipAll(reinterpret_cast<void*>(meeting));
    });
    setAction(ok ? "ForceSkipAll enviado." : "ForceSkip falhou (falha protegida).", ok ? "ok" : "erro");
}

void ActionCloseMeeting() {
    if (!rateLimit("closemeeting", 1200)) { setAction("CloseMeeting ignorado: aguarde um instante.", "info"); return; }
    auto snap = GState().read();
    if (!ensureInGame(snap, "CloseMeeting")) return;
    if (!snap.inMeeting) { setAction("CloseMeeting bloqueado: nao ha reuniao ativa.", "erro"); return; }
    uintptr_t meeting = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    if (!ptrLooksValid(meeting)) { setAction("CloseMeeting falhou: MeetingHud nulo.", "erro"); return; }
    bool ok = pumkim::safe::Run([&]() {
        sig::MeetingHud_RpcClose(reinterpret_cast<void*>(meeting));
    });
    setAction(ok ? "RpcClose enviado." : "CloseMeeting falhou (falha protegida).", ok ? "ok" : "erro");
}

} // namespace pumkim::game
