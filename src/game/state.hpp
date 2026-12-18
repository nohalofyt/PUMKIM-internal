#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include "game_types.hpp"

namespace pumkim {

struct PlayerSnapshot {
    uintptr_t objectPtr{0};          // PlayerControl*
    uintptr_t netInfoPtr{0};         // NetworkedPlayerInfo*
    uintptr_t physicsPtr{0};
    uintptr_t netTransformPtr{0};
    int       playerId{-1};
    int       clientId{-1};
    std::string name;
    int       colorId{-1};
    uint16_t  roleType{0};
    bool      isImpostor{false};
    bool      isDead{false};
    bool      disconnected{false};
    bool      isLocal{false};
    bool      inVent{false};
    bool      onLadder{false};
    int       tasksCompleted{0};
    int       tasksTotal{0};
    Vec2      worldPos{};
    float     distanceToLocal{0.f};
    bool      hasWorldPos{false};
};

struct VentSnapshot {
    int id{-1};
    Vec2 worldPos{};
    bool valid{false};
    bool hasWorldPos{false};
};

struct DeadBodySnapshot {
    uintptr_t ptr{0};
    int parentId{-1};
    Vec2 worldPos{};
    bool reported{false};
    bool hasWorldPos{false};
};

struct GameSnapshot {
    bool attached{false};
    bool inGame{false};
    bool inMeeting{false};
    bool shipLoaded{false};
    bool localIsHost{false};
    int  gameState{0};
    int  mapType{-1};
    std::string mapName;
    std::string localPlayerName;
    uintptr_t localPlayerPtr{0};
    int localPlayerId{-1};
    int playerCount{0};
    std::vector<PlayerSnapshot> players;
    std::vector<VentSnapshot> vents;
    std::vector<DeadBodySnapshot> bodies;
    uint64_t tick{0};
};

enum class UiAction : uint8_t {
    None = 0,
    TeleportToPos,
    TeleportToPlayer,
    Kill,
    MurderPlayer,
    CompleteTask,
    ReportBody,
    SetRole,
    Protect,
    Shapeshift,
    Vanish,
    ForceAnim,
    CloseDoors,
    Sabotage,
    Repair,
    CastVote,
    SkipVote,
    ForceSkip,
    CloseMeeting,
};

struct UiActionRequest {
    UiAction action{UiAction::None};
    int targetPlayerIndex{-1};
    int secondaryPlayerIndex{-1};
    uint16_t role{0};
    uint8_t arg8{0};
    uint8_t arg8b{0};
    Vec2 pos{};
};

struct UiState {
    bool menuOpen{true};
    bool menuKeyWasDown{false};
    int  activeTab{0}; // 0 Impostores 1 Jogadores 2 Visual 3 Movimento 4 Acoes RPC 5 Mapa & Reuniao

    // Players / filter
    char nameFilter[64]{};
    int  sortMode{0}; // 0 impostores primeiro, 1 nome, 2 distancia, 3 vivos primeiro, 4 mortos primeiro
    bool onlyAlive{false};
    bool onlyDead{false};
    bool showDisconnected{true};
    int  selectedPlayerIndex{-1};

    // Visual
    bool espEnabled{false};
    bool espBox{true};
    bool espLine{true};
    bool espName{true};
    bool espRole{true};
    bool espDistance{true};
    bool espOnlyAlive{false};
    bool espOnlyDead{false};
    float espMaxDistance{0.f}; // 0 = sem limite
    bool highlightImpostors{true};
    bool highlightBodies{true};
    bool markVents{false};
    bool radarEnabled{false};
    float radarSize{180.f};
    float radarZoom{1.0f};
    bool radarNames{false};
    bool radarImpostors{true};
    bool radarBodies{true};
    bool showRoomList{true};

    // Movement
    bool speedEnabled{false};
    float speedValue{1.5f};
    bool noclip{false};
    float teleportX{0.f};
    float teleportY{0.f};
    bool hasSavedPos{false};
    float savedX{0.f};
    float savedY{0.f};
    bool visionEnabled{false};
    float visionRadius{1.0f};
    float lightOffsetX{0.f};
    float lightOffsetY{0.f};
    bool cooldownEnabled{false};
    float cooldownValue{0.f};
    float currentCooldown{0.f};

    // RPC / actions
    bool rpcMasterEnabled{false};
    bool rpcConfirmDanger{true};
    int  rpcTargetPlayerIndex{-1};
    int  rpcRoleToSet{1};
    int  rpcShapeshiftTargetIndex{-1};
    int  rpcAnimId{0};
    bool rpcArmKill{false};
    bool rpcArmMurderPlayer{false};
    bool rpcArmCompleteTask{false};
    bool rpcArmReportBody{false};
    bool rpcArmSetRole{false};
    bool rpcArmShapeshift{false};
    bool rpcArmVanish{false};
    bool rpcArmProtect{false};
    bool rpcArmForceAnim{false};

    // Map / meeting
    bool doorsEnabled{false};
    int  doorTypeIndex{0};
    bool sabotageEnabled{false};
    int  sabotageSystemIndex{0};
    bool votingEnabled{false};
    int  voteTargetIndex{0}; // 0 = skip, others map to players list
    bool rpcArmForceSkip{false};
    bool rpcArmCloseMeeting{false};

    // misc
    float windowOpacity{1.0f};
    std::string lastAction;
    std::string lastActionStatus; // "ok" "erro" "info"
};

class SharedState {
public:
    void publish(const GameSnapshot& snap) {
        std::lock_guard<std::mutex> lk(m_);
        snap_ = snap;
    }
    GameSnapshot read() const {
        std::lock_guard<std::mutex> lk(m_);
        return snap_;
    }
    UiState& ui() { return ui_; }
    const UiState& ui() const { return ui_; }
    std::mutex& uiMutex() { return uiMutex_; }

    std::atomic<bool> running{true};
    std::atomic<bool> hooksReady{false};

private:
    mutable std::mutex m_;
    GameSnapshot snap_{};
    UiState ui_{};
    std::mutex uiMutex_;
};

inline SharedState& GState() {
    static SharedState s;
    return s;
}

} // namespace pumkim
