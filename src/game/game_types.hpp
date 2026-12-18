#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <cmath>
#include <algorithm>

namespace pumkim {

struct Vec2 {
    float x{0.f};
    float y{0.f};
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    float length() const { return std::sqrt(x * x + y * y); }
};

struct Vec3 {
    float x{0.f};
    float y{0.f};
    float z{0.f};
};

struct ColorRgba {
    float r{1.f}, g{1.f}, b{1.f}, a{1.f};
};

enum class PlayerStatus : uint8_t {
    Vivo = 0,
    Morto,
    Desconectado
};

struct PlayerColorInfo {
    const char* name;
    ColorRgba   color;
};

inline const PlayerColorInfo kPlayerColors[] = {
    {"Vermelho",     {0.77f, 0.07f, 0.07f, 1.f}}, // 0
    {"Azul",         {0.05f, 0.22f, 0.77f, 1.f}}, // 1
    {"Verde Escuro", {0.06f, 0.40f, 0.10f, 1.f}}, // 2
    {"Rosa",         {0.93f, 0.33f, 0.67f, 1.f}}, // 3
    {"Laranja",      {0.96f, 0.52f, 0.07f, 1.f}}, // 4
    {"Amarelo",      {0.96f, 0.94f, 0.25f, 1.f}}, // 5
    {"Preto",        {0.25f, 0.25f, 0.27f, 1.f}}, // 6
    {"Branco",       {0.93f, 0.94f, 0.96f, 1.f}}, // 7
    {"Roxo",         {0.45f, 0.18f, 0.75f, 1.f}}, // 8
    {"Marrom",       {0.45f, 0.28f, 0.16f, 1.f}}, // 9
    {"Ciano",        {0.22f, 0.96f, 0.78f, 1.f}}, // 10
    {"Lima",         {0.32f, 0.95f, 0.22f, 1.f}}, // 11
    {"Bordo",        {0.45f, 0.06f, 0.16f, 1.f}}, // 12
    {"Rose",         {0.96f, 0.74f, 0.82f, 1.f}}, // 13
    {"Banana",       {0.98f, 0.96f, 0.70f, 1.f}}, // 14
    {"Cinza",        {0.55f, 0.58f, 0.62f, 1.f}}, // 15
    {"Bege",         {0.62f, 0.52f, 0.40f, 1.f}}, // 16
    {"Coral",        {0.93f, 0.40f, 0.38f, 1.f}}, // 17
};

inline constexpr int kPlayerColorCount = (int)(sizeof(kPlayerColors) / sizeof(kPlayerColors[0]));

inline const PlayerColorInfo& GetPlayerColor(int colorId) {
    if (colorId >= 0 && colorId < kPlayerColorCount) return kPlayerColors[colorId];
    static const PlayerColorInfo unknown{"Desconhecida", {0.7f, 0.7f, 0.7f, 1.f}};
    return unknown;
}

inline const char* RoleName(uint16_t roleType) {
    switch (roleType) {
        case 0: return "Tripulante";
        case 1: return "Impostor";
        case 2: return "Cientista";
        case 3: return "Engenheiro";
        case 4: return "Anjo da Guarda";
        case 5: return "Metamorfo";
        case 6: return "Fantasma Trip.";
        case 7: return "Fantasma Imp.";
        case 8: return "Barulhento";
        case 9: return "Fantasma";
        case 10: return "Rastreador";
        case 12: return "Detetive";
        case 18: return "Viper";
        case 19: return "Juiz";
        case 21: return "Guia Espiritual";
        default: return "Desconhecido";
    }
}

inline bool IsImpostorRole(uint16_t roleType) {
    // RoleTeamTypes would be better, but roleType gives a good local read.
    return roleType == 1 /*Impostor*/ || roleType == 5 /*Shapeshifter*/ || roleType == 9 /*Phantom*/ || roleType == 18 /*Viper*/;
}

inline bool IsImpostorTeamRole(uint16_t roleType) {
    return IsImpostorRole(roleType);
}

inline const char* SystemTypeName(uint8_t t) {
    switch (t) {
        case 0: return "Corredor"; case 1: return "Armazem"; case 2: return "Cafeteria";
        case 3: return "Reator"; case 4: return "Motor Superior"; case 5: return "Navegacao";
        case 6: return "Admin"; case 7: return "Eletrica"; case 8: return "Oxigenio";
        case 9: return "Escudos"; case 10: return "Enfermaria"; case 11: return "Seguranca";
        case 12: return "Armas"; case 13: return "Motor Inferior"; case 14: return "Comunicacoes";
        case 16: return "Portas"; case 17: return "Sabotagem"; case 18: return "Descontaminacao";
        case 21: return "Laboratorio"; case 37: return "Ventilacao"; case 57: return "Sabotagem Cogumelo";
        case 58: return "Sabotagem Heli"; default: return "Sistema";
    }
}

inline const char* MapName(int mapType) {
    // ShipStatus.MapType values are not in the dump enum list we have; common mapping:
    // 0 Ship/Skeld, 1 HQ/Mira, 2 Pb/Polus, 3 Dleks, 4 Airship, 5 Fungle
    switch (mapType) {
        case 0: return "The Skeld"; case 1: return "MIRA HQ"; case 2: return "Polus";
        case 3: return "Dleks"; case 4: return "Airship"; case 5: return "The Fungle";
        default: return "Desconhecido";
    }
}

inline const char* GameStateName(int s) {
    switch (s) {
        case 0: return "Nao entrou"; case 1: return "Entrou"; case 2: return "Iniciada"; case 3: return "Encerrada";
        default: return "Desconhecido";
    }
}

} // namespace pumkim
