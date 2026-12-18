#pragma once
#include <cstdint>
#include <cstddef>

namespace amongus {
inline constexpr uintptr_t image_base = 0x180000000; // preferred ImageBase, not a runtime guarantee
inline constexpr int build = 26576233;

namespace b26576233 {

namespace GameData { // TypeDefIndex 686
inline constexpr uintptr_t Instance = 0x0; // static field storage (use il2cpp_field_static_get_value)
inline constexpr uintptr_t AllPlayers = 0x20; // List<NetworkedPlayerInfo>
inline constexpr uintptr_t TotalTasks = 0x30;
inline constexpr uintptr_t CompletedTasks = 0x34;
}

namespace NetworkedPlayerInfo { // TypeDefIndex 692
inline constexpr uintptr_t PlayerId = 0x38;     // byte
inline constexpr uintptr_t ClientId = 0x3C;     // int
inline constexpr uintptr_t FriendCode = 0x40;    // System.String*
inline constexpr uintptr_t Puid = 0x48;          // System.String*
inline constexpr uintptr_t RoleType = 0x50;      // RoleTypes (ushort)
inline constexpr uintptr_t RoleWhenAlive = 0x52; // Nullable<RoleTypes>
inline constexpr uintptr_t Outfits = 0x58;       // Dictionary<PlayerOutfitType, PlayerOutfit>
inline constexpr uintptr_t PlayerLevel = 0x60;   // uint
inline constexpr uintptr_t Disconnected = 0x64;  // bool
inline constexpr uintptr_t Role = 0x68;          // RoleBehaviour*
inline constexpr uintptr_t Tasks = 0x70;         // List<TaskInfo>
inline constexpr uintptr_t IsDead = 0x78;        // bool
inline constexpr uintptr_t WasEjected = 0x79;    // bool
inline constexpr uintptr_t Object = 0x80;        // PlayerControl* (_object)
}

namespace PlayerOutfit { // TypeDefIndex 688
inline constexpr uintptr_t ColorId = 0x10;
inline constexpr uintptr_t HatId = 0x18;
inline constexpr uintptr_t PetId = 0x20;
inline constexpr uintptr_t SkinId = 0x28;
inline constexpr uintptr_t VisorId = 0x30;
inline constexpr uintptr_t NamePlateId = 0x38;
inline constexpr uintptr_t PlayerName = 0x40; // System.String*
}

namespace TaskInfo { // TypeDefIndex 687
inline constexpr uintptr_t Id = 0x10;
inline constexpr uintptr_t TypeId = 0x14;
inline constexpr uintptr_t Complete = 0x15; // bool
}

namespace PlayerControl { // TypeDefIndex 1478
inline constexpr uintptr_t LocalPlayer = 0x0; // static field storage
inline constexpr uintptr_t PlayerId = 0x38;
inline constexpr uintptr_t FriendCode = 0x40;
inline constexpr uintptr_t Puid = 0x48;
inline constexpr uintptr_t moveable = 0x54;
inline constexpr uintptr_t inVent = 0x68;
inline constexpr uintptr_t onLadder = 0x6C;
inline constexpr uintptr_t protectedByGuardianThisRound = 0x6D;
inline constexpr uintptr_t shapeshifting = 0x6E;
inline constexpr uintptr_t isKilling = 0x70;
inline constexpr uintptr_t CachedPlayerData = 0x78; // NetworkedPlayerInfo*
inline constexpr uintptr_t protectedByGuardianId = 0x80;
inline constexpr uintptr_t killTimer = 0xB8; // float (local cooldown)
inline constexpr uintptr_t lightSource = 0xC8; // LightSource*
inline constexpr uintptr_t Collider = 0xD0; // Collider2D*
inline constexpr uintptr_t MyPhysics = 0xD8;   // PlayerPhysics*
inline constexpr uintptr_t NetTransform = 0xE0; // CustomNetworkTransform*
inline constexpr uintptr_t myTasks = 0x100;     // List<PlayerTask>*
inline constexpr uintptr_t isDummy = 0x118;
inline constexpr uintptr_t notRealPlayer = 0x119;
inline constexpr uintptr_t roleAssigned = 0x171;
}

namespace PlayerPhysics { // TypeDefIndex 1494
inline constexpr uintptr_t Speed = 0x50;      // float
inline constexpr uintptr_t GhostSpeed = 0x54; // float
inline constexpr uintptr_t body = 0x60;       // Rigidbody2D*
inline constexpr uintptr_t myPlayer = 0x68;   // PlayerControl*
}

namespace CustomNetworkTransform { // TypeDefIndex 1052
inline constexpr uintptr_t myPlayer = 0x38;
inline constexpr uintptr_t body = 0x40; // Rigidbody2D*
inline constexpr uintptr_t lastPosition = 0x64; // Vector2
}

namespace RoleBehaviour { // TypeDefIndex 1671
inline constexpr uintptr_t Role = 0x20;        // RoleTypes
inline constexpr uintptr_t CanUseKillButton = 0x69;
inline constexpr uintptr_t CanBeKilled = 0x6A;
inline constexpr uintptr_t CanVent = 0x6B;
inline constexpr uintptr_t TeamType = 0x74;    // RoleTeamTypes
inline constexpr uintptr_t Player = 0xB0;      // NetworkedPlayerInfo*
}

namespace AmongUsClient { // TypeDefIndex 1174 (inherits InnerNetClient)
inline constexpr uintptr_t Instance = 0x0; // static field storage
}

namespace InnerNetClient { // TypeDefIndex 2342
inline constexpr uintptr_t GameState = 0xAC; // int (GameStates) - inherited by AmongUsClient
inline constexpr uintptr_t NetworkMode = 0x44;
inline constexpr uintptr_t ClientId = 0x50;
}

namespace InnerNetObject { // TypeDefIndex 2345
inline constexpr uintptr_t SpawnId = 0x20;
inline constexpr uintptr_t NetId = 0x24;
inline constexpr uintptr_t DirtyBits = 0x28;
inline constexpr uintptr_t OwnerId = 0x30;
}

namespace MeetingHud { // TypeDefIndex 980
inline constexpr uintptr_t Instance = 0x0; // static field storage
inline constexpr uintptr_t playerStates = 0x88; // PlayerVoteArea[]
inline constexpr uintptr_t state = 0xE0; // VoteStates
inline constexpr uintptr_t reporterId = 0x114; // byte
inline constexpr uintptr_t discussionTimer = 0x110; // float
}

namespace ShipStatus { // TypeDefIndex 1841
inline constexpr uintptr_t Instance = 0x0; // static field storage
inline constexpr uintptr_t AllCameras = 0xD8;
inline constexpr uintptr_t AllDoors = 0xE0;
inline constexpr uintptr_t Systems = 0xF8;
inline constexpr uintptr_t AllVents = 0x128; // Vent[] backing field (<AllVents>k__BackingField) confirmed in dump
inline constexpr uintptr_t Type = 0x1AC; // MapType
}

namespace Vent { // TypeDefIndex 1854
inline constexpr uintptr_t Id = 0x20; // int
inline constexpr uintptr_t Left = 0x28;
inline constexpr uintptr_t Right = 0x30;
inline constexpr uintptr_t Center = 0x38;
}

namespace DeadBody { // TypeDefIndex 1418
inline constexpr uintptr_t Reported = 0x20;
inline constexpr uintptr_t ParentId = 0x21; // byte (player id)
}

namespace method {
namespace PlayerControl {
inline constexpr uintptr_t get_Data = 0x6F8BC0; // NetworkedPlayerInfo* get_Data()
inline constexpr uintptr_t GetTruePosition = 0x6EE630; // Vector2()
inline constexpr uintptr_t MurderPlayer = 0x6EFDE0; // void(PlayerControl* target, MurderResultFlags)
inline constexpr uintptr_t RpcMurderPlayer = 0x6F3140; // void(PlayerControl* target, bool didSucceed)
inline constexpr uintptr_t RpcCompleteTask = 0x6F3070; // void(uint idx)
inline constexpr uintptr_t CmdReportDeadBody = 0x6EB730; // void(NetworkedPlayerInfo* target)
inline constexpr uintptr_t RpcSetRole = 0x6F4090; // void(RoleTypes roleType, bool canOverrideRole)
inline constexpr uintptr_t RpcProtectPlayer = 0x6F3370; // void(PlayerControl* target, int colorId)
inline constexpr uintptr_t RpcShapeshift = 0x6F46D0; // void(PlayerControl* target, bool shouldAnimate)
inline constexpr uintptr_t RpcVanish = 0x6F4D30; // void()
inline constexpr uintptr_t RpcPlayAnimation = 0x6F3250; // void(byte animType)
}
namespace CustomNetworkTransform {
inline constexpr uintptr_t RpcSnapTo = 0x63B3A0; // void(Vector2)
inline constexpr uintptr_t SnapTo = 0x63BD10;    // void(Vector2)
}
namespace ShipStatus {
inline constexpr uintptr_t RpcCloseDoorsOfType = 0x77E490; // void(SystemTypes)
inline constexpr uintptr_t RpcUpdateSystem = 0x77E580;     // void(SystemTypes, byte)
}
namespace MeetingHud {
inline constexpr uintptr_t CastVote = 0x626D10;    // void(byte src, byte suspect)
inline constexpr uintptr_t CmdCastVote = 0x627C80; // void(byte src, byte suspect)
inline constexpr uintptr_t ForceSkipAll = 0x6287B0; // void() (private in dump)
inline constexpr uintptr_t RpcClose = 0x62A1B0;    // void()
}
namespace DeadBody {
inline constexpr uintptr_t get_TruePosition = 0x6D22E0; // Vector2()
}
namespace NetworkedPlayerInfo {
inline constexpr uintptr_t get_PlayerName = 0x96CD20;    // System.String*()
inline constexpr uintptr_t get_DefaultOutfit = 0x96CA20; // PlayerOutfit*()
}
namespace Camera {
inline constexpr uintptr_t get_main = 0x22CB5C0;          // static Camera*()
inline constexpr uintptr_t WorldToScreenPoint = 0x22CA880; // Vector3(Camera*, Vector3) hidden-ret
inline constexpr uintptr_t get_orthographicSize = 0x22CB720; // float()
inline constexpr uintptr_t get_pixelWidth = 0x22CB8C0;       // int()
inline constexpr uintptr_t get_pixelHeight = 0x22CB7E0;      // int()
}
namespace Component {
inline constexpr uintptr_t get_transform = 0x23078D0; // Transform*() (RVA from dump)
}
namespace Transform {
inline constexpr uintptr_t get_position = 0x2322770; // Vector3() hidden-ret on x64 MSVC
inline constexpr uintptr_t set_position = 0x2322FC0; // void(Vector3 by ptr)
}
namespace UnityObject {
inline constexpr uintptr_t FindObjectsOfType = 0x230EF10;    // static Object[](Type)
inline constexpr uintptr_t FindObjectsOfTypeAll = 0x2316B80; // static Object[](Type)
}
namespace InnerNetObject {
inline constexpr uintptr_t get_AmOwner = 0x85CBB0; // bool()
}
} // namespace method

namespace enums {
namespace RoleTypes {
inline constexpr uint16_t Crewmate = 0;
inline constexpr uint16_t Impostor = 1;
inline constexpr uint16_t Scientist = 2;
inline constexpr uint16_t Engineer = 3;
inline constexpr uint16_t GuardianAngel = 4;
inline constexpr uint16_t Shapeshifter = 5;
inline constexpr uint16_t CrewmateGhost = 6;
inline constexpr uint16_t ImpostorGhost = 7;
inline constexpr uint16_t Noisemaker = 8;
inline constexpr uint16_t Phantom = 9;
inline constexpr uint16_t Tracker = 10;
inline constexpr uint16_t Detective = 12;
inline constexpr uint16_t Viper = 18;
inline constexpr uint16_t Judge = 19;
inline constexpr uint16_t SpiritGuide = 21;
}
namespace RoleTeamTypes {
inline constexpr int Crewmate = 0;
inline constexpr int Impostor = 1;
}
namespace GameStates {
inline constexpr int NotJoined = 0;
inline constexpr int Joined = 1;
inline constexpr int Started = 2;
inline constexpr int Ended = 3;
}
namespace SystemTypes {
inline constexpr uint8_t Hallway = 0;
inline constexpr uint8_t Storage = 1;
inline constexpr uint8_t Cafeteria = 2;
inline constexpr uint8_t Reactor = 3;
inline constexpr uint8_t UpperEngine = 4;
inline constexpr uint8_t Nav = 5;
inline constexpr uint8_t Admin = 6;
inline constexpr uint8_t Electrical = 7;
inline constexpr uint8_t LifeSupp = 8;
inline constexpr uint8_t Shields = 9;
inline constexpr uint8_t MedBay = 10;
inline constexpr uint8_t Security = 11;
inline constexpr uint8_t Weapons = 12;
inline constexpr uint8_t LowerEngine = 13;
inline constexpr uint8_t Comms = 14;
inline constexpr uint8_t Doors = 16;
inline constexpr uint8_t Sabotage = 17;
inline constexpr uint8_t Decontamination = 18;
inline constexpr uint8_t Laboratory = 21;
inline constexpr uint8_t Ventilation = 37;
inline constexpr uint8_t MushroomMixupSabotage = 57;
inline constexpr uint8_t HeliSabotage = 58;
}
} // namespace enums

} // namespace b26576233
namespace off = b26576233; // active build alias
} // namespace amongus
