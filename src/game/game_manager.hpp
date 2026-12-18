#pragma once
#include <cstdint>
#include <string>
#include "offsets.hpp"
#include "game_types.hpp"
#include "state.hpp"

namespace pumkim::game {

void StartWorker();
void StopWorker();

// Chamado no thread de render (Present hook). Le estado do jogo (IL2CPP) e publica snapshot.
void Tick();

// Chamado no thread de render para aplicar toggles locais no jogador local.
void ApplyLocalPatches(const GameSnapshot& snap);

// Acoes disparadas por botao no menu (revalidam estado/alvo no momento da acao).
void ActionKill(const PlayerSnapshot& target);
void ActionMurderPlayer(const PlayerSnapshot& target);
void ActionCompleteTask();
void ActionReportBody();
void ActionSetRole(const PlayerSnapshot& target, uint16_t role);
void ActionProtect(const PlayerSnapshot& target);
void ActionShapeshift(const PlayerSnapshot& target);
void ActionVanish();
void ActionForceAnim(uint8_t animId);
void ActionTeleportTo(const Vec2& pos);
void ActionTeleportToPlayer(const PlayerSnapshot& target);
void ActionCloseDoors(uint8_t systemType);
void ActionSabotage(uint8_t systemType, uint8_t amount);
void ActionRepair(uint8_t systemType);
void ActionCastVote(uint8_t targetId);
void ActionSkipVote();
void ActionForceSkip();
void ActionCloseMeeting();

} // namespace pumkim::game
