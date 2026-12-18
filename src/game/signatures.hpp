#pragma once
#include <cstdint>
#include <cstring>
#include <type_traits>
#include "offsets.hpp"
#include "game_types.hpp"
#include "../util/memory.hpp"
#include "../util/safe_call.hpp"
#include "../util/logger.hpp"

namespace pumkim::sig {

inline uintptr_t GA() {
    static uintptr_t base = 0;
    if (!base) base = mem::GetModuleBase(L"GameAssembly.dll");
    return base;
}

inline size_t GASize() {
    static size_t size = 0;
    if (!size) size = mem::GetModuleSize(L"GameAssembly.dll");
    return size;
}

inline uintptr_t RVA(uintptr_t rva) {
    auto b = GA();
    if (!b || !rva) return 0;
    auto sz = GASize();
    // Sanity: RVA must land inside GameAssembly image.
    if (sz > 0 && rva >= sz) return 0;
    return b + rva;
}

// --- generic ---
// RVA aponta para o corpo nativo no GameAssembly (IL2CPP). Por segurança passamos
// MethodInfo* = nullptr como argumento final em todas as chamadas (slot padrão).
template<typename Ret = void, typename... Args>
inline Ret Call(uintptr_t rva, Args... args) {
    using Fn = Ret(__fastcall*)(Args..., void*);
    auto addr = RVA(rva);
    if (!addr) { if constexpr (std::is_void_v<Ret>) return; else return Ret{}; }
    auto fn = reinterpret_cast<Fn>(addr);
    if constexpr (std::is_void_v<Ret>) {
        pumkim::safe::Run([&]() { fn(args..., nullptr); });
        return;
    } else {
        return pumkim::safe::Run([&]() -> Ret { return fn(args..., nullptr); }, Ret{});
    }
}

struct Vec2Packed { float x; float y; };
static_assert(sizeof(Vec2Packed) == 8);

inline Vec2 UnpackVec2(uint64_t packed) {
    Vec2 v{}; std::memcpy(&v, &packed, sizeof(v)); return v;
}
inline uint64_t PackVec2(const Vec2& v) {
    uint64_t p = 0; std::memcpy(&p, &v, sizeof(v)); return p;
}

// Hidden-return Vector3 (12 bytes) on MSVC x64: RCX = &ret, RDX = this, R8 = MethodInfo*
inline Vec3 CallGetVec3(uintptr_t rva, void* self) {
    using Fn = void(__fastcall*)(Vec3*, void*, void*);
    Vec3 out{};
    auto addr = RVA(rva);
    if (!addr || !self) return out;
    pumkim::safe::Run([&]() { reinterpret_cast<Fn>(addr)(&out, self, nullptr); });
    return out;
}

inline Vec2 CallGetVec2(uintptr_t rva, void* self) {
    using Fn = uint64_t(__fastcall*)(void*, void*);
    auto addr = RVA(rva);
    if (!addr || !self) return {};
    uint64_t packed = pumkim::safe::Run([&]() -> uint64_t {
        return reinterpret_cast<Fn>(addr)(self, nullptr);
    }, uint64_t{0});
    return UnpackVec2(packed);
}

// --- Camera / Unity ---
inline void* CameraMain() {
    return Call<void*>(amongus::off::method::Camera::get_main);
}
inline void* ComponentGetTransform(void* component) {
    if (!component) return nullptr;
    return Call<void*>(amongus::off::method::Component::get_transform, component);
}
inline Vec3 TransformGetPosition(void* transform) {
    return CallGetVec3(amongus::off::method::Transform::get_position, transform);
}
inline void TransformSetPosition(void* transform, const Vec3& pos) {
    // void set_position(Vector3 value) - 12-byte arg passed by pointer on MSVC x64
    using Fn = void(__fastcall*)(void*, const Vec3*, void*);
    auto addr = RVA(amongus::off::method::Transform::set_position);
    if (!addr || !transform) return;
    pumkim::safe::Run([&]() { reinterpret_cast<Fn>(addr)(transform, &pos, nullptr); });
}
inline float CameraGetOrthoSize(void* camera) {
    if (!camera) return 0.f;
    return Call<float>(amongus::off::method::Camera::get_orthographicSize, camera);
}
inline int CameraGetPixelWidth(void* camera) {
    if (!camera) return 0;
    return Call<int>(amongus::off::method::Camera::get_pixelWidth, camera);
}
inline int CameraGetPixelHeight(void* camera) {
    if (!camera) return 0;
    return Call<int>(amongus::off::method::Camera::get_pixelHeight, camera);
}

inline void* ObjectFindObjectsOfType(void* systemTypeObj) {
    if (!systemTypeObj) return nullptr;
    return Call<void*>(amongus::off::method::UnityObject::FindObjectsOfType, systemTypeObj);
}

// --- Game ---
inline void* PlayerControl_GetData(void* playerControl) {
    if (!playerControl) return nullptr;
    return Call<void*>(amongus::off::method::PlayerControl::get_Data, playerControl);
}
inline void* NetworkedPlayerInfo_GetDefaultOutfit(void* npi) {
    if (!npi) return nullptr;
    return Call<void*>(amongus::off::method::NetworkedPlayerInfo::get_DefaultOutfit, npi);
}
inline uintptr_t NetworkedPlayerInfo_GetPlayerName(void* npi) {
    if (!npi) return 0;
    return Call<uintptr_t>(amongus::off::method::NetworkedPlayerInfo::get_PlayerName, npi);
}
inline Vec2 PlayerControl_GetTruePosition(void* playerControl) {
    if (!playerControl) return {};
    return CallGetVec2(amongus::off::method::PlayerControl::GetTruePosition, playerControl);
}
inline Vec2 DeadBody_GetTruePosition(void* body) {
    if (!body) return {};
    return CallGetVec2(amongus::off::method::DeadBody::get_TruePosition, body);
}
inline bool InnerNetObject_get_AmOwner(void* obj) {
    if (!obj) return false;
    return Call<bool>(amongus::off::method::InnerNetObject::get_AmOwner, obj);
}

// --- Actions ---
inline void PlayerControl_MurderPlayer(void* self, void* target, int resultFlags) {
    if (!self || !target) return;
    Call<void>(amongus::off::method::PlayerControl::MurderPlayer, self, target, resultFlags);
}
inline void PlayerControl_RpcMurderPlayer(void* self, void* target, bool didSucceed) {
    if (!self || !target) return;
    Call<void>(amongus::off::method::PlayerControl::RpcMurderPlayer, self, target, didSucceed);
}
inline void PlayerControl_RpcCompleteTask(void* self, uint32_t idx) {
    if (!self) return;
    Call<void>(amongus::off::method::PlayerControl::RpcCompleteTask, self, idx);
}
inline void PlayerControl_CmdReportDeadBody(void* self, void* netInfo) {
    if (!self) return;
    Call<void>(amongus::off::method::PlayerControl::CmdReportDeadBody, self, netInfo);
}
inline void PlayerControl_RpcSetRole(void* self, uint16_t roleType, bool canOverride) {
    if (!self) return;
    Call<void>(amongus::off::method::PlayerControl::RpcSetRole, self, roleType, canOverride);
}
inline void PlayerControl_RpcProtectPlayer(void* self, void* target, int colorId) {
    if (!self || !target) return;
    Call<void>(amongus::off::method::PlayerControl::RpcProtectPlayer, self, target, colorId);
}
inline void PlayerControl_RpcShapeshift(void* self, void* target, bool shouldAnimate) {
    if (!self || !target) return;
    Call<void>(amongus::off::method::PlayerControl::RpcShapeshift, self, target, shouldAnimate);
}
inline void PlayerControl_RpcVanish(void* self) {
    if (!self) return;
    Call<void>(amongus::off::method::PlayerControl::RpcVanish, self);
}
inline void PlayerControl_RpcPlayAnimation(void* self, uint8_t animType) {
    if (!self) return;
    Call<void>(amongus::off::method::PlayerControl::RpcPlayAnimation, self, animType);
}
inline void CustomNetworkTransform_RpcSnapTo(void* cnt, const Vec2& pos) {
    if (!cnt) return;
    Call<void>(amongus::off::method::CustomNetworkTransform::RpcSnapTo, cnt, PackVec2(pos));
}
inline void CustomNetworkTransform_SnapTo(void* cnt, const Vec2& pos) {
    if (!cnt) return;
    Call<void>(amongus::off::method::CustomNetworkTransform::SnapTo, cnt, PackVec2(pos));
}
inline void ShipStatus_RpcCloseDoorsOfType(void* ship, uint8_t systemType) {
    if (!ship) return;
    Call<void>(amongus::off::method::ShipStatus::RpcCloseDoorsOfType, ship, systemType);
}
inline void ShipStatus_RpcUpdateSystem(void* ship, uint8_t systemType, uint8_t amount) {
    if (!ship) return;
    Call<void>(amongus::off::method::ShipStatus::RpcUpdateSystem, ship, systemType, amount);
}
inline void MeetingHud_CastVote(void* meeting, uint8_t srcPlayerId, uint8_t suspectPlayerId) {
    if (!meeting) return;
    Call<void>(amongus::off::method::MeetingHud::CastVote, meeting, srcPlayerId, suspectPlayerId);
}
inline void MeetingHud_CmdCastVote(void* meeting, uint8_t srcPlayerId, uint8_t suspectPlayerId) {
    if (!meeting) return;
    Call<void>(amongus::off::method::MeetingHud::CmdCastVote, meeting, srcPlayerId, suspectPlayerId);
}
inline void MeetingHud_ForceSkipAll(void* meeting) {
    if (!meeting) return;
    Call<void>(amongus::off::method::MeetingHud::ForceSkipAll, meeting);
}
inline void MeetingHud_RpcClose(void* meeting) {
    if (!meeting) return;
    Call<void>(amongus::off::method::MeetingHud::RpcClose, meeting);
}

} // namespace pumkim::sig
