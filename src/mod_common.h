#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstddef>
#include <cstdint>

namespace th06mod {

enum class ApplyTarget : int {
    Both = 0,
    MarisaA = 1,
    MarisaB = 2,
    None = 3,
};

enum class ReimuApplyTarget : int {
    Both = 0,
    ReimuA = 1,
    ReimuB = 2,
    None = 3,
};

enum class BombMode : int {
    Default = 0,
    Stardust = 1,
    MasterSpark = 2,
    Both = 3,
};

enum class ReimuBombMode : int {
    Default = 0,
    FantasySeal = 1,
    DreamSeal = 2,
    Both = 3,
};

struct ModConfig {
    bool enabled = true;
    ApplyTarget applyTo = ApplyTarget::Both;
    bool enableLog = true;

    // Marisa weapons
    bool enableMissiles = true;
    bool enableMissileHoming = true;
    bool rotateMissileSprite = true;
    bool enableLasers = true;

    // Reimu weapons & bomb
    ReimuApplyTarget reimuApplyTo = ReimuApplyTarget::Both;
    bool reimuEnableNeedles = true;
    bool reimuEnableHoming = true;
    bool reimuDoubleHoming = true;
    bool reimuFastHoming = true;       // raise Reimu homing cap 10.0 -> 14.0 px/f
    int reimuHitSparkMaxFrames = 2;    // reclaim dead state==2 hit sparks after N frames (30 = vanilla)
    float reimuPrimarySpeedMult = 1.5f;
    ReimuBombMode reimuBombMode = ReimuBombMode::Both;

    // Shared Power & Orbs
    bool unlockPower255 = true;
    bool enableOrbEvolution = true;

    bool tintOrbs = true;
    float orbRotationSpeed = 2.0f;  // degrees per frame for rotating 6/8-orb formations
    bool outerOrbCounterRotate = true;

    // Marisa bomb
    BombMode bombMode = BombMode::Both;
    bool masterSparkSlowdown = true;
    bool allowShotDuringBomb = false;
};

#pragma pack(push, 1)
struct Vec3 {
    float x;
    float y;
    float z;
};

// Exact binary layout of th06nc.exe CharacterPowerBulletData (36 bytes)
struct CharacterPowerBulletData {
    int16_t waitBetweenShots;
    int16_t waitBetweenShots2;  // start offset (or laser slot idx 0/1 for type==3)
    float offsetX;
    float offsetY;
    float sizeX;
    float sizeY;
    float angle;
    float speed;
    uint16_t damage;
    uint8_t option;      // 0 = player, 1 = left orb, 2 = right orb
    uint8_t bulletType;  // 0 = normal, 1 = ReimuA homing, 2 = MarisaA missile, 3 = MarisaB laser
    int16_t anmFileIndex;
    int16_t soundIdx;
};
static_assert(sizeof(CharacterPowerBulletData) == 36, "CharacterPowerBulletData must be 36 bytes");

// Exact binary layout of th06nc.exe CharacterPowerData (16 bytes)
struct CharacterPowerData {
    int32_t numBullets;
    int32_t power;
    const CharacterPowerBulletData* bullets;
};
static_assert(sizeof(CharacterPowerData) == 16, "CharacterPowerData must be 16 bytes");

struct AnmVmBuf {
    alignas(8) uint8_t bytes[0x120];
};
static_assert(sizeof(AnmVmBuf) == 0x120, "AnmVm must be 0x120 bytes");
#pragma pack(pop)

// Native function pointer signatures in th06nc.exe (x64 fastcall)
using PlayerRegisterChainFn = int(__fastcall*)();
using ReplayRegisterChainFn = int(__fastcall*)(uint8_t isPlayback, const char* fileName);
using ChainCallbackFn = int(__fastcall*)(uint8_t* player);
using FireBulletCallbackFn = int(__fastcall*)(uint8_t* player, uint8_t* bullet, int bulletIdx, int fireTimer);
using FireSingleBulletFn = int(__fastcall*)(
    uint8_t* player,
    uint8_t* bullet,
    int bulletIdx,
    int fireTimer,
    const CharacterPowerData* powerTable);
using BombCalcFn = void(__fastcall*)(uint8_t* player);
using BombDrawFn = void(__fastcall*)(uint8_t* player);
using AnmSetAndExecFn = void(__fastcall*)(void* unusedRcx, void* anmVm, int scriptIdx);
using AnmExecFn = int(__fastcall*)(void* anmManager, void* anmVm);
using AnmDraw2Fn = int(__fastcall*)(void* anmManager, void* anmVm, uint8_t flag);

struct BombCallbackEntry {
    BombCalcFn calc;
    BombDrawFn draw;
};

constexpr int kMaxSims = 8;

struct GameSymbols {
    uint8_t* imageBase = nullptr;
    uint8_t* textStart = nullptr;
    size_t textSize = 0;

    // Multi-sim identification (v1.10+ sim registry: sim_current 0x0110, sim_v10F 0x010F, etc.)
    uint16_t simVersion = 0;
    char simName[32] = {};
    const uint8_t* simDescAddr = nullptr;
    uint8_t* simTextStart = nullptr;
    size_t simTextSize = 0;

    uint8_t* playerRegisterChainAddr = nullptr;
    uint8_t* gPlayer = nullptr;

    uint8_t* gCharacter = nullptr;       // 0 = Reimu, 1 = Marisa
    uint8_t* gShotType = nullptr;        // 0 = A, 1 = B (+0x01)
    int32_t* gCurrentStage = nullptr;    // 1..7 (+0x04)
    uint16_t* gPower = nullptr;          // 0..255 (+0x08)
    uint8_t* gIsReplay = nullptr;        // +0x0A (v1.10+) / +0x90C (legacy)
    uint8_t* gIsPractice = nullptr;      // +0x34 (v1.10+) / +0x934 (legacy)
    uint8_t* gIsSpellPractice = nullptr; // +0x35 (v1.10+) / +0x935 (legacy)
    uint32_t* gDifficulty = nullptr;     // 0..4 (+0x40 / +0x940)
    uint8_t* gIsChallengeMode = nullptr; // 0 = Standard, 1 = Challenge (+0x44 / +0x944)
    uint8_t* gIsTimeStopped = nullptr;   // resolved dynamically from Player::OnUpdate
    uint8_t* gHidePlayerFlag = nullptr;  // resolved dynamically from Player::OnDrawHighPrio

    BombCallbackEntry* bombTable = nullptr;
    BombCalcFn bombReimuACalc = nullptr;
    BombDrawFn bombReimuADraw = nullptr;
    BombCalcFn bombReimuBCalc = nullptr;
    BombDrawFn bombReimuBDraw = nullptr;
    BombCalcFn bombMarisaACalc = nullptr;
    BombDrawFn bombMarisaADraw = nullptr;
    BombCalcFn bombMarisaBCalc = nullptr;
    BombDrawFn bombMarisaBDraw = nullptr;
    uint8_t** gGuiPtr = nullptr;

    FireSingleBulletFn fireSingleBullet = nullptr;
    const CharacterPowerData* reimuAPowerTable = nullptr;
    const CharacterPowerData* reimuBPowerTable = nullptr;
    const CharacterPowerData* marisaAPowerTable = nullptr;
    const CharacterPowerData* marisaBPowerTable = nullptr;

    void** gAnmManagerPtr = nullptr;
    AnmSetAndExecFn anmSetAndExecuteScript = nullptr;
    AnmExecFn anmExecuteScript = nullptr;
    AnmDraw2Fn anmDraw2 = nullptr;

    uint8_t* updateBulletsSwitchAddr = nullptr;
    float laserScaleDivisor = 14.0f;           // resolved from Player::OnUpdate divss (14.0f)
    uint8_t* laserScaleDivisorAddr = nullptr;  // .rdata address of native 14.0f constant
    uint8_t* allowShotDuringBombAddr = nullptr;

    // Power 255 unlock & PowerUp SFX guarantee patch sites
    uint8_t* enemyDropPower128Addr = nullptr;          // mov eax, 0x80; cmp [gPower], ax
    uint8_t* guiPowerCmp1Addr = nullptr;               // movzx r9d/eax,[gPower]; cmp r9w/ax,r15w
    size_t guiPowerCmp1Off = 7;                        // byte offset of 4B cmp instruction inside guiPowerCmp1Addr
    uint8_t* guiPowerCmp2Addr = nullptr;               // movzx eax,[gPower]; cmp ax,r15w (+0x07)
    uint8_t* itemMgrCapAddr[4] = {};                   // 4x mov edx, 0x80
    int32_t* powerLevelTableAddr = nullptr;            // {8,16,32,48,64,80,96,128,999,1,0}
    uint8_t* itemMgrSmallPwrSfxFallbackAddr = nullptr; // Small P full-queue drop site
    uint8_t* itemMgrSmallPwrSfxWriteAddr = nullptr;    // writes 0x1F (se_powerup) to soundQueue[rax]
    uint8_t* itemMgrBigPwrSfxFallbackAddr = nullptr;   // Big P full-queue drop site

    // Shared ReplayManager playback-only legacy rescue hook & active-sim pointer
    uint8_t* replayRegisterChainAddr = nullptr;
    uint8_t** gReplayManagerPtr = nullptr;
    const uint8_t** gActiveSimPtr = nullptr;
    size_t replayDataOff = 0x68;       // offset of ReplayData* in ReplayManager (+0x68 v1.10+ / +0x70 legacy)
    size_t replayStageArrOff = 0x60;   // offset of stageReplayData[7] in ReplayData (+0x60 v1.10+ / +0x40 legacy)
};

// Known offsets inside Player struct (verified against th06nc.exe ver 1.03)
namespace PlayerOff {
constexpr size_t kBombRegionPos = 0x000;        // Vec3[32] (stride 12)
constexpr size_t kBombRegionSize = 0x180;       // Vec3[32] (stride 12)
constexpr size_t kBombRegionDamage = 0x300;     // int32_t[32] (stride 4)
constexpr size_t kBombRegionTotalDmg = 0x380;   // int32_t[32] (stride 4)
constexpr size_t kBullets = 0x410;              // PlayerBullet[80] (stride 0x170)
constexpr size_t kHorizSpeedMult = 0x7710;      // float
constexpr size_t kVertSpeedMult = 0x7714;       // float
constexpr size_t kFireCallback = 0x7720;        // FireBulletCallbackFn
constexpr size_t kFireFocusCallback = 0x7728;   // FireBulletCallbackFn
constexpr size_t kPos = 0x7730;                 // Vec3
constexpr size_t kBombProjectiles = 0x7754;     // 16B[16] (sizeX, sizeY, posX, posY)
constexpr size_t kInvulnPrevTimer = 0x7854;     // int32_t
constexpr size_t kInvulnTimer = 0x7858;         // int32_t
constexpr size_t kIsFocused = 0x785C;           // uint8_t (1 = Shift held)
constexpr size_t kOrbsPos0 = 0x7880;            // Vec3
constexpr size_t kOrbsPos1 = 0x788C;            // Vec3
constexpr size_t kPlayerState = 0x7898;         // uint8_t (0=alive, 1=spawning, 2=dying, 3=invuln)
constexpr size_t kCalcChain = 0x78A8;           // ChainElem*
constexpr size_t kDrawChainHigh = 0x78B8;       // ChainElem*
constexpr size_t kLaserTimer0 = 0x79EC;         // int32_t
constexpr size_t kLaserTimer1 = 0x79F4;         // int32_t
constexpr size_t kOrbsState = 0x79F8;           // uint8_t (0=hidden, 1..4=active)
constexpr size_t kBombPosArray = 0x7A00;        // Vec3[8]
constexpr size_t kBombPrevTimer = 0x7AC0;       // int32_t
constexpr size_t kBombTimer = 0x7AC4;           // int32_t
constexpr size_t kBombSprites = 0x7AC8;         // AnmVm[32] (stride 0x120)
constexpr size_t kBombIsInUse = 0x9EC8;         // uint8_t
constexpr size_t kBombCalcFn = 0x9ED0;          // BombCalcFn
constexpr size_t kBombDrawFn = 0x9ED8;          // BombDrawFn
constexpr size_t kBombDuration = 0x9F20;        // int32_t
constexpr size_t kOrbsVm0 = 0x9F38;             // AnmVm
constexpr size_t kOrbsVm1 = 0xA058;             // AnmVm
constexpr size_t kHidePlayer = 0xA2B4;          // uint8_t (1 = hidden on Game Over)
}  // namespace PlayerOff

namespace BulletOff {
constexpr size_t kStride = 0x170;
constexpr int kCount = 80;
constexpr size_t kVelX = 0x08;
constexpr size_t kVelY = 0x0C;
constexpr size_t kState = 0x10;        // uint16_t (0=unused, 1=flying, 2=colliding)
constexpr size_t kType = 0x12;         // int16_t (0=norm, 1=ReimuA, 2=MarisaA, 3=MarisaB)
constexpr size_t kAutoRotate = 0xA0;   // uint16_t (AnmVm + 0x88)
constexpr size_t kVmPosX = 0xE0;       // Vec3 (AnmVm + 0xC8)
constexpr size_t kVmScaleY = 0xFC;     // float (AnmVm + 0xE4)
constexpr size_t kLaserIdx = 0x138;    // int16_t
constexpr size_t kPosX = 0x13C;
constexpr size_t kPosY = 0x140;
constexpr size_t kPosZ = 0x144;
constexpr size_t kOffsetX = 0x148;     // float
constexpr size_t kOption = 0x14C;      // int16_t
constexpr size_t kAngle = 0x158;
constexpr size_t kSizeY = 0x164;       // float
}  // namespace BulletOff

namespace AnmVmOff {
constexpr size_t kPos = 0xC8;     // Vec3
constexpr size_t kColor = 0xEC;   // uint32_t 0xAARRGGBB
}  // namespace AnmVmOff

extern ModConfig g_config;
extern GameSymbols g_sym;
extern GameSymbols g_simSyms[kMaxSims];
extern int g_simCount;
extern int g_activeSimIdx;

// Config & Logging
void InitModPaths(HMODULE hModule);
void LoadModConfig();
void ResetModLog();
void WriteLog(const char* fmt, ...);

// Pattern & Symbols
bool ResolveGameSymbols(HMODULE mainMod);
uint8_t* FindUniquePattern(uint8_t* start, size_t size, const int16_t* pattern, size_t patLen, size_t& outCount);
bool PatchMemory(void* addr, const void* bytes, size_t len);
void* InstallDetour(uint8_t* target, void* detourFn, size_t stolenLen);
void* InstallDetour15(uint8_t* target, void* detourFn);

// Shared Player Core & Marisa Features
bool InstallGameplayMod();
int GetCurrentOrbCountPerWeapon();
int CountActiveBullets(const uint8_t* player);
void ResetPrimaryVolleyDecision();
bool ShouldAllowPrimaryShotThisFrame(
    const uint8_t* player,
    int fireTimer,
    int halfAt = 52,
    int thirdAt = 64,
    int pauseAt = 72);
void ComputeCurrentOrbPositions(const uint8_t* player, bool dualMode);
const Vec3* GetInnerOrbPositions();
const Vec3* GetOuterOrbPositions();

// Reimu Features
bool IsCurrentReimuTarget();
bool IsReimuDualWeaponMode();
bool ReimuHasAnySubWeapon();
void EnsureReimuShotTablesBuilt();
void ResetReimuRuntimeState();
void ReclaimReimuDeadHitSparks(uint8_t* player);
int __fastcall Hook_FireReimuCustom(uint8_t* player, uint8_t* bullet, int bulletIdx, int fireTimer);
void ApplyReimuBombModeToPlayer(uint8_t* player);

}  // namespace th06mod
