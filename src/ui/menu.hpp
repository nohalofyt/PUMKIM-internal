#pragma once
#include <d3d11.h>
#include "../game/state.hpp"

namespace pumkim::ui {

void ApplyStyle();
void LoadTextures(ID3D11Device* device);

// Renderiza menu/ESP. Recebe copias do estado (sem locks internos) e retorna o UI atualizado.
UiState Render(const GameSnapshot& snap, UiState ui);

} // namespace pumkim::ui
