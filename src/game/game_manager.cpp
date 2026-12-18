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

namespace pumkim::game {

static uint64_t g_tick = 0;
static DWORD g_lastTickMs = 0;

static std::string safeName(uintptr_t netInfo) {
    if (!netInfo) return "???";
    uintptr_t strPtr = sig::NetworkedPlayerInfo_GetPlayerName(reinterpret_cast<void*>(netInfo));
    if (!strPtr) return "???";
    auto s = mem::ReadIl2CppStringSafe(strPtr, 48);
    if (s.empty()) return "???";
    return s;
}

static int readColorId(uintptr_t netInfo) {
    if (!netInfo) return -1;
    uintptr_t outfit = reinterpret_cast<uintptr_t>(sig::NetworkedPlayerInfo_GetDefaultOutfit(reinterpret_cast<void*>(netInfo)));
    if (!outfit) return -1;
    int color = -1;
    mem::Read<int>(outfit + amongus::off::PlayerOutfit::ColorId, color);
    return color;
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

static std::vector<PlayerSnapshot> readPlayers(uintptr_t localPlayerPtr, Vec2 localPos, bool hasLocalPos) {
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

    for (int i = 0; i < size; ++i) {
        uintptr_t infoPtr = 0;
        if (!mem::ReadPtr(items + 0x20 + (uintptr_t)i * 8, infoPtr) || !infoPtr) continue;

        PlayerSnapshot ps{};
        ps.netInfoPtr = infoPtr;
        mem::Read<int>(infoPtr + amongus::off::NetworkedPlayerInfo::PlayerId, ps.playerId);
        mem::Read<int>(infoPtr + amongus::off::NetworkedPlayerInfo::ClientId, ps.clientId);
        mem::Read<uint16_t>(infoPtr + amongus::off::NetworkedPlayerInfo::RoleType, ps.roleType);
        mem::Read<bool>(infoPtr + amongus::off::NetworkedPlayerInfo::IsDead, ps.isDead);
        mem::Read<bool>(infoPtr + amongus::off::NetworkedPlayerInfo::Disconnected, ps.disconnected);
        mem::ReadPtr(infoPtr + amongus::off::NetworkedPlayerInfo::Object, ps.objectPtr);

        ps.isImpostor = IsImpostorRole(ps.roleType);
        ps.name = safeName(infoPtr);
        ps.colorId = readColorId(infoPtr);
        countTasks(infoPtr, ps.tasksCompleted, ps.tasksTotal);

        if (ps.objectPtr) {
            mem::ReadPtr(ps.objectPtr + amongus::off::PlayerControl::MyPhysics, ps.physicsPtr);
            mem::ReadPtr(ps.objectPtr + amongus::off::PlayerControl::NetTransform, ps.netTransformPtr);
            mem::Read<bool>(ps.objectPtr + amongus::off::PlayerControl::inVent, ps.inVent);
            mem::Read<bool>(ps.objectPtr + amongus::off::PlayerControl::onLadder, ps.onLadder);
            ps.worldPos = sig::PlayerControl_GetTruePosition(reinterpret_cast<void*>(ps.objectPtr));
            ps.hasWorldPos = (std::isfinite(ps.worldPos.x) && std::isfinite(ps.worldPos.y) && (ps.worldPos.x != 0.f || ps.worldPos.y != 0.f));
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

    // Build snapshot in a local (no mutex held). Leaf operations are individually guarded.
    GameSnapshot snap{};
    bool ok = false;

    ok = pumkim::safe::Run([&]() {
        // Ensure IL2CPP thread attachment on the render thread.
        if (!il2cpp::Get().ready) {
            il2cpp::Init();
        }
        if (!il2cpp::Get().ready) {
            snap = GameSnapshot{};
            snap.tick = ++g_tick;
            return;
        }
        il2cpp::AttachCurrentThread();

        snap = GameSnapshot{};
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
            localPos = sig::PlayerControl_GetTruePosition(reinterpret_cast<void*>(localPlayer));
            hasLocalPos = (std::isfinite(localPos.x) && std::isfinite(localPos.y) && (localPos.x != 0.f || localPos.y != 0.f));
        }

        snap.players = readPlayers(localPlayer, localPos, hasLocalPos);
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
    });

    if (!ok) {
        // Keep last good snapshot but mark tick so UI doesn't look frozen.
        GameSnapshot s = GState().read();
        s.tick = ++g_tick;
        GState().publish(s);
        static DWORD lastLog = 0;
        if (now - lastLog > 5000) {
            lastLog = now;
            log::Warn("Tick() recuperou de excecao (snapshot anterior preservado).");
        }
        return;
    }

    // Publish outside the safe::Run guard (publish locks a mutex; longjmp would skip unlock).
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
}

void ApplyLocalPatches(const GameSnapshot& snap) {
    if (!snap.localPlayerPtr) return;

    // Copy UI state under lock (no safe::Run while holding lock).
    UiState ui;
    { std::lock_guard<std::mutex> lk(GState().uiMutex()); ui = GState().ui(); }

    uintptr_t local = snap.localPlayerPtr;
    float currentCd = -1.0f;
    bool cdRead = false;

    // Leaf memory writes are guarded individually by mem::Read/Write/safe::Run.
    const bool ok = pumkim::safe::Run([&]() {
        // Velocidade (local)
        uintptr_t physics = 0;
        mem::ReadPtr(local + amongus::off::PlayerControl::MyPhysics, physics);
        if (physics && ui.speedEnabled) {
            float sp = std::clamp(ui.speedValue, 0.1f, 20.f);
            mem::Write<float>(physics + amongus::off::PlayerPhysics::Speed, sp);
        }

        // Noclip (best-effort): mantem moveable true. Colisao completa depende de componente Unity nao mapeado no dump.
        if (ui.noclip) {
            bool one = true;
            mem::Write<bool>(local + amongus::off::PlayerControl::moveable, one);
        }

        // Cooldown de kill (local, best-effort): escreve killTimer quando habilitado.
        float cd = 0.f;
        if (mem::Read<float>(local + amongus::off::PlayerControl::killTimer, cd)) {
            if (ui.cooldownEnabled) {
                float desired = std::clamp(ui.cooldownValue, 0.f, 120.f);
                mem::Write<float>(local + amongus::off::PlayerControl::killTimer, desired);
                cd = desired;
            }
            currentCd = cd;
            cdRead = true;
        }
    });
    (void)ok;

    if (cdRead) {
        std::lock_guard<std::mutex> lk(GState().uiMutex());
        GState().ui().currentCooldown = currentCd;
    }
    // Visao/luz: FILL/best-effort - offsets de LightSource/PlayerControl visibility nao mapeados com seguranca no dump.
    // (UI expoe os valores; aplicacao real requer mapear componente de luz no runtime.)
}

void ActionTeleportTo(const Vec2& pos) {
    auto snap = GState().read();
    if (!snap.localPlayerPtr) { setAction("Teleporte falhou: jogador local nao encontrado", "erro"); return; }
    uintptr_t nt = 0;
    mem::ReadPtr(snap.localPlayerPtr + amongus::off::PlayerControl::NetTransform, nt);
    if (!nt) { setAction("Teleporte falhou: NetTransform nulo", "erro"); return; }
    sig::CustomNetworkTransform_SnapTo(reinterpret_cast<void*>(nt), pos);
    setAction("Teleportado para coordenada", "ok");
}

void ActionTeleportToPlayer(const PlayerSnapshot& target) {
    if (!target.hasWorldPos) { setAction("Teleporte falhou: posicao do alvo indisponivel", "erro"); return; }
    auto snap = GState().read();
    if (!snap.localPlayerPtr) { setAction("Teleporte falhou: jogador local nao encontrado", "erro"); return; }
    uintptr_t nt = 0;
    mem::ReadPtr(snap.localPlayerPtr + amongus::off::PlayerControl::NetTransform, nt);
    if (!nt) { setAction("Teleporte falhou: NetTransform nulo", "erro"); return; }
    sig::CustomNetworkTransform_SnapTo(reinterpret_cast<void*>(nt), target.worldPos);
    setAction("Teleportado para " + target.name, "ok");
}

void ActionKill(const PlayerSnapshot& target) {
    auto snap = GState().read();
    if (!snap.localPlayerPtr || !target.objectPtr) { setAction("Kill falhou: alvo/local invalido", "erro"); return; }
    sig::PlayerControl_MurderPlayer(reinterpret_cast<void*>(snap.localPlayerPtr), reinterpret_cast<void*>(target.objectPtr), 1);
    setAction("Kill executado em " + target.name, "ok");
}

void ActionMurderPlayer(const PlayerSnapshot& target) {
    auto snap = GState().read();
    if (!snap.localPlayerPtr || !target.objectPtr) { setAction("MurderPlayer falhou: alvo/local invalido", "erro"); return; }
    sig::PlayerControl_RpcMurderPlayer(reinterpret_cast<void*>(snap.localPlayerPtr), reinterpret_cast<void*>(target.objectPtr), true);
    setAction("RpcMurderPlayer enviado para " + target.name, "ok");
}

void ActionCompleteTask() {
    auto snap = GState().read();
    if (!snap.localPlayerPtr) { setAction("Completar task falhou: local nulo", "erro"); return; }
    sig::PlayerControl_RpcCompleteTask(reinterpret_cast<void*>(snap.localPlayerPtr), 0);
    setAction("RpcCompleteTask enviado (idx 0)", "ok");
}

void ActionReportBody() {
    auto snap = GState().read();
    if (!snap.localPlayerPtr) { setAction("Report falhou: local nulo", "erro"); return; }
    uintptr_t targetInfo = 0;
    for (auto& p : snap.players) { if (p.isDead && p.netInfoPtr && !p.isLocal) { targetInfo = p.netInfoPtr; break; } }
    if (!targetInfo) { setAction("Report falhou: nenhum corpo/jogador morto encontrado", "erro"); return; }
    sig::PlayerControl_CmdReportDeadBody(reinterpret_cast<void*>(snap.localPlayerPtr), reinterpret_cast<void*>(targetInfo));
    setAction("CmdReportDeadBody enviado", "ok");
}

void ActionSetRole(const PlayerSnapshot& target, uint16_t role) {
    if (!target.objectPtr) { setAction("SetRole falhou: alvo invalido", "erro"); return; }
    sig::PlayerControl_RpcSetRole(reinterpret_cast<void*>(target.objectPtr), role, true);
    setAction("RpcSetRole enviado para " + target.name, "ok");
}

void ActionProtect(const PlayerSnapshot& target) {
    auto snap = GState().read();
    if (!snap.localPlayerPtr || !target.objectPtr) { setAction("Protect falhou: alvo/local invalido", "erro"); return; }
    sig::PlayerControl_RpcProtectPlayer(reinterpret_cast<void*>(snap.localPlayerPtr), reinterpret_cast<void*>(target.objectPtr), target.colorId >= 0 ? target.colorId : 0);
    setAction("Protect enviado para " + target.name, "ok");
}

void ActionShapeshift(const PlayerSnapshot& target) {
    auto snap = GState().read();
    if (!snap.localPlayerPtr || !target.objectPtr) { setAction("Shapeshift falhou: alvo/local invalido", "erro"); return; }
    sig::PlayerControl_RpcShapeshift(reinterpret_cast<void*>(snap.localPlayerPtr), reinterpret_cast<void*>(target.objectPtr), true);
    setAction("Shapeshift enviado para " + target.name, "ok");
}

void ActionVanish() {
    auto snap = GState().read();
    if (!snap.localPlayerPtr) { setAction("Vanish falhou: local nulo", "erro"); return; }
    sig::PlayerControl_RpcVanish(reinterpret_cast<void*>(snap.localPlayerPtr));
    setAction("Vanish enviado", "ok");
}

void ActionForceAnim(uint8_t animId) {
    auto snap = GState().read();
    if (!snap.localPlayerPtr) { setAction("Animacao falhou: local nulo", "erro"); return; }
    sig::PlayerControl_RpcPlayAnimation(reinterpret_cast<void*>(snap.localPlayerPtr), animId);
    setAction("Animacao enviada", "ok");
}

void ActionCloseDoors(uint8_t systemType) {
    uintptr_t ship = il2cpp::GetStaticFieldValue("", "ShipStatus", "Instance");
    if (!ship) { setAction("Fechar portas falhou: ShipStatus nulo", "erro"); return; }
    sig::ShipStatus_RpcCloseDoorsOfType(reinterpret_cast<void*>(ship), systemType);
    setAction("RpcCloseDoorsOfType enviado", "ok");
}

void ActionSabotage(uint8_t systemType, uint8_t amount) {
    uintptr_t ship = il2cpp::GetStaticFieldValue("", "ShipStatus", "Instance");
    if (!ship) { setAction("Sabotagem falhou: ShipStatus nulo", "erro"); return; }
    sig::ShipStatus_RpcUpdateSystem(reinterpret_cast<void*>(ship), systemType, amount);
    setAction("RpcUpdateSystem enviado", "ok");
}

void ActionRepair(uint8_t systemType) {
    ActionSabotage(systemType, 0);
    setAction("Repair/Update enviado", "ok");
}

void ActionCastVote(uint8_t targetId) {
    uintptr_t meeting = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    auto snap = GState().read();
    if (!meeting) { setAction("Voto falhou: sem reuniao", "erro"); return; }
    uint8_t src = (snap.localPlayerId >= 0) ? (uint8_t)snap.localPlayerId : 0;
    sig::MeetingHud_CmdCastVote(reinterpret_cast<void*>(meeting), src, targetId);
    setAction("Voto enviado", "ok");
}

void ActionSkipVote() { ActionCastVote(253); }

void ActionForceSkip() {
    uintptr_t meeting = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    if (!meeting) { setAction("ForceSkip falhou: sem reuniao", "erro"); return; }
    sig::MeetingHud_ForceSkipAll(reinterpret_cast<void*>(meeting));
    setAction("ForceSkipAll enviado", "ok");
}

void ActionCloseMeeting() {
    uintptr_t meeting = il2cpp::GetStaticFieldValue("", "MeetingHud", "Instance");
    if (!meeting) { setAction("Close falhou: sem reuniao", "erro"); return; }
    sig::MeetingHud_RpcClose(reinterpret_cast<void*>(meeting));
    setAction("RpcClose enviado", "ok");
}

} // namespace pumkim::game
