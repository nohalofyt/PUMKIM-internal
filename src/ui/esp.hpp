#pragma once
#include "../game/state.hpp"
#include <cstdint>

namespace pumkim::ui {

struct ScreenPoint {
    float x{0}, y{0}, z{0};
    bool onScreen{false};
};

bool WorldToScreen(const Vec2& world, ScreenPoint& out);
bool WorldToScreen(const Vec3& world, ScreenPoint& out);

void DrawEsp(const GameSnapshot& snap, const UiState& ui);

} // namespace pumkim::ui
