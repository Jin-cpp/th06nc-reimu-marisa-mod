#include "mod_common.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace th06mod {

namespace {

constexpr int kPowerLevels = 11;          // 0..8 (<8..189), 9 (190..254), 10 (>=255)
constexpr int kMaxBulletsPerLevel = 28;   // max: 4 lasers + 12 missiles + 5 primary = 21

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kHalfPi = 1.57079632679489661923f;

constexpr uint32_t kColorWhite = 0xFFFFFFFFu;
constexpr uint32_t kRgbMarisaMissileOrb = 0x00FFB055u;  // Warm gold-orange for Marisa missile orbs
constexpr uint32_t kRgbMarisaLaserOrb = 0x0080D8FFu;    // Ice cyan-blue for Marisa laser orbs
constexpr uint32_t kRgbReimuNeedleOrb = 0x00FF7888u;    // Crimson-rose for Reimu needle orbs
constexpr uint32_t kRgbReimuHomingOrb = 0x0078C8FFu;    // Spirit blue for Reimu homing orbs
constexpr float kOrbDrawZ = 0.491000f;                  // Exact 0x3efb645a from Player::OnDrawHighPrio
constexpr float kLaserPosZ = 0.440000f;                 // Exact 0x3ee147ae from Player::OnUpdate

enum class ActiveRole : uint8_t {
    None = 0,
    Marisa = 1,
    Reimu = 2,
};

ActiveRole g_activeRole = ActiveRole::None;

ReplayRegisterChainFn g_origReplayRegisterChain = nullptr;

struct Power255PatchState {
    bool ready = false;
    bool applied = false;
    uint8_t* enemyDropImmAddr = nullptr;        // mov eax, imm32 (+1)
    uint8_t* itemCapImmAddr[4] = {};            // mov edx, imm32 (+1)
    uint8_t* guiCmp1Addr = nullptr;             // 4B: cmp r9w,r15w <-> cmp r9b,0xFF (or cmp ax,r15w <-> cmp ax,0x00FF)
    uint8_t origGuiCmp1Bytes[4] = {};
    uint8_t newGuiCmp1Bytes[4] = {};
    uint8_t* guiCmp2Addr = nullptr;             // 4B: 66 41 3B C7 <-> 66 3D FF 00
    uint8_t* guiInvDispAddr = nullptr;          // int32_t disp32: 1/128 <-> 1/256
    int32_t origGuiInvDisp = 0;
    int32_t* powerLevelTailAddr = nullptr;      // &powerLevelTableAddr[8] (3 int32s: {999,1,0} <-> {190,255,999})
    uint8_t* smallPwrSfxFallbackAddr = nullptr; // 5B: Small P full-queue fallback -> dec rax; jmp short writeAddr
    uint8_t origSmallPwrSfxBytes[5] = {};
    uint8_t extSmallPwrSfxBytes[5] = {};
    uint8_t* bigPwrSfxFallbackAddr = nullptr;   // 8B: Big P full-queue fallback -> dec rax; jmp near writeAddr
    uint8_t origBigPwrSfxBytes[8] = {};
    uint8_t extBigPwrSfxBytes[8] = {};
};

struct SimPatchRuntime {
    PlayerRegisterChainFn origRegisterChain = nullptr;
    ChainCallbackFn origOnUpdate = nullptr;
    ChainCallbackFn origOnDrawHighPrio = nullptr;

    uint8_t* missileRelAddr = nullptr;
    int32_t origMissileRel = 0;
    int32_t homingMissileRel = 0;
    bool missileHomingApplied = false;

    uint8_t* reimuHomingCapDispAddr = nullptr;
    int32_t origReimuHomingCapDisp = 0;
    int32_t fastReimuHomingCapDisp = 0;
    bool reimuFastHomingApplied = false;

    uint8_t* allowShotOpAddr = nullptr;
    bool allowShotApplied = false;

    Power255PatchState p255{};
};
SimPatchRuntime g_simRt[kMaxSims] = {};

enum class OrbGroup : uint8_t {
    Primary = 0,
    Laser = 1,
    Missile = 2,
};

struct BulletMeta {
    OrbGroup group = OrbGroup::Primary;
    uint8_t orbSlot = 0;    // 0..3 vertex index within its ring
    int8_t laserSlot = -1;  // 0..3 for lasers, -1 otherwise
};

// Dynamic merged shot tables (11 power levels each for Marisa A and Marisa B)
// Order inside every level: Lasers -> Missiles -> Primary
CharacterPowerData g_mergedTableA[kPowerLevels] = {};
CharacterPowerData g_mergedTableB[kPowerLevels] = {};
CharacterPowerBulletData g_mergedBulletsA[kPowerLevels][kMaxBulletsPerLevel] = {};
CharacterPowerBulletData g_mergedBulletsB[kPowerLevels][kMaxBulletsPerLevel] = {};
BulletMeta g_mergedMetaA[kPowerLevels][kMaxBulletsPerLevel] = {};
BulletMeta g_mergedMetaB[kPowerLevels][kMaxBulletsPerLevel] = {};
bool g_tablesBuilt = false;
const CharacterPowerData* g_tablesSourceA = nullptr;
bool g_tablesMissiles = false;
bool g_tablesLasers = false;
bool g_tablesOrbEvo = false;

// Shared multi-orb state (used by both Marisa and Reimu):
//   Inner ring (Marisa lasers / Reimu needles, or sole sub-weapon):
//     vertices 0..1 = native player->orbsVm[0..1]
//     vertices 2..3 = g_extraInnerVm[0..1]
//   Outer ring (Marisa missiles / Reimu homing when both sub-weapons enabled):
//     vertices 0..3 = g_extraOuterVm[0..3]
bool g_extraOrbsInitialized = false;
Vec3 g_innerOrbsPos[4] = {};
Vec3 g_outerOrbsPos[4] = {};
AnmVmBuf g_extraInnerVm[2] = {};
AnmVmBuf g_extraOuterVm[4] = {};

float g_orbOrbitAngle = 0.0f;
float g_focusInterp = 0.0f;

// Synchronized multi-laser state (for Marisa Laser #2 and Laser #3 beyond native laserTimer[0..1])
int32_t g_extraLaserTimer[2] = {};
int8_t g_bulletLaserOrb[BulletOff::kCount] = {};

// Per-frame primary-shot overflow throttle decision (kept consistent across a full primary volley)
bool g_primaryVolleyDecided = false;
bool g_allowPrimaryThisFrame = true;

// Dual Marisa Bomb (Stardust Reverie + Master Spark simultaneous) shadow context
struct DualBombState {
    bool starActive = false;
    bool sparkActive = false;
    int32_t starPrevTimer = -999;
    int32_t starTimer = 0;
    int32_t starDuration = 250;
    int32_t sparkPrevTimer = -999;
    int32_t sparkTimer = 0;
    int32_t sparkDuration = 300;
    AnmVmBuf sparkSprites[4] = {};
    Vec3 sparkPos[4] = {};
};
DualBombState g_dualBomb{};

bool IsMarisaTargetForSym(const GameSymbols& sym) {
    if (!sym.gCharacter || !sym.gShotType) {
        return false;
    }
    if (*sym.gCharacter != 1) {
        return false;  // Not Marisa
    }
    const uint8_t shotType = *sym.gShotType;  // 0 = A, 1 = B
    switch (g_config.applyTo) {
        case ApplyTarget::MarisaA:
            return shotType == 0;
        case ApplyTarget::MarisaB:
            return shotType == 1;
        case ApplyTarget::None:
            return false;
        case ApplyTarget::Both:
        default:
            return true;
    }
}

bool IsReimuTargetForSym(const GameSymbols& sym) {
    if (!sym.gCharacter || !sym.gShotType) {
        return false;
    }
    if (*sym.gCharacter != 0) {
        return false;  // Not Reimu
    }
    const uint8_t shotType = *sym.gShotType;  // 0 = A, 1 = B
    switch (g_config.reimuApplyTo) {
        case ReimuApplyTarget::ReimuA:
            return shotType == 0;
        case ReimuApplyTarget::ReimuB:
            return shotType == 1;
        case ReimuApplyTarget::None:
            return false;
        case ReimuApplyTarget::Both:
        default:
            return true;
    }
}

bool IsCurrentMarisaTarget() {
    return IsMarisaTargetForSym(g_sym);
}

bool IsMarisaDualWeaponMode() {
    return g_config.enableMissiles && g_config.enableLasers;
}

bool IsActiveDualWeaponMode() {
    if (g_activeRole == ActiveRole::Marisa) {
        return IsMarisaDualWeaponMode();
    }
    if (g_activeRole == ActiveRole::Reimu) {
        return IsReimuDualWeaponMode();
    }
    return false;
}

bool ActiveHasSubWeapon() {
    if (g_activeRole == ActiveRole::Marisa) {
        return g_config.enableLasers || g_config.enableMissiles;
    }
    if (g_activeRole == ActiveRole::Reimu) {
        return ReimuHasAnySubWeapon();
    }
    return false;
}

uint32_t GetActiveInnerOrbRgb() {
    return (g_activeRole == ActiveRole::Reimu) ? kRgbReimuNeedleOrb : kRgbMarisaLaserOrb;
}

uint32_t GetActiveOuterOrbRgb() {
    return (g_activeRole == ActiveRole::Reimu) ? kRgbReimuHomingOrb : kRgbMarisaMissileOrb;
}

void AppendBullet(
    CharacterPowerBulletData outBullets[kMaxBulletsPerLevel],
    BulletMeta outMeta[kMaxBulletsPerLevel],
    int& dst,
    const CharacterPowerBulletData& b,
    const BulletMeta& meta) {
    if (dst < kMaxBulletsPerLevel) {
        outBullets[dst] = b;
        outMeta[dst] = meta;
        ++dst;
    }
}

void BuildOneMergedTable(
    const CharacterPowerData* mainTable,
    CharacterPowerData outTable[kPowerLevels],
    CharacterPowerBulletData outBullets[kPowerLevels][kMaxBulletsPerLevel],
    BulletMeta outMeta[kPowerLevels][kMaxBulletsPerLevel]) {
    const CharacterPowerData* tabA = g_sym.marisaAPowerTable;
    const CharacterPowerData* tabB = g_sym.marisaBPowerTable;

    // Locate max-tier (lvl 8) missile and laser templates from vanilla tables
    CharacterPowerBulletData laserTmpl{};
    bool hasLaserTmpl = false;
    for (int i = 0; i < tabB[8].numBullets; ++i) {
        if (tabB[8].bullets[i].bulletType == 3) {
            laserTmpl = tabB[8].bullets[i];
            hasLaserTmpl = true;
            break;
        }
    }

    CharacterPowerBulletData missileTmpl{};
    bool hasMissileTmpl = false;
    for (int i = 0; i < tabA[8].numBullets; ++i) {
        if (tabA[8].bullets[i].bulletType == 2) {
            missileTmpl = tabA[8].bullets[i];
            hasMissileTmpl = true;
            break;
        }
    }

    for (int lvl = 0; lvl < kPowerLevels; ++lvl) {
        int dst = 0;
        const int srcLvl = (lvl < 9) ? lvl : 8;

        // Priority 1: Marisa-B Lasers (type == 3) - placed FIRST so lasers never starve
        if (g_config.enableLasers) {
            if (lvl < 9) {
                const int cntB = tabB[srcLvl].numBullets;
                for (int i = 0; i < cntB; ++i) {
                    const CharacterPowerBulletData& b = tabB[srcLvl].bullets[i];
                    if (b.bulletType == 3) {
                        const uint8_t slot = (b.option >= 1) ? static_cast<uint8_t>(b.option - 1) : 0;
                        const int8_t lslot = static_cast<int8_t>(b.waitBetweenShots2);
                        AppendBullet(outBullets[lvl], outMeta[lvl], dst, b, BulletMeta{OrbGroup::Laser, slot, lslot});
                    }
                }
            } else if (hasLaserTmpl) {
                const int nOrbs = (lvl == 9) ? 3 : 4;
                for (int k = 0; k < nOrbs; ++k) {
                    CharacterPowerBulletData lb = laserTmpl;
                    lb.option = (k == 1) ? 2 : 1;
                    lb.waitBetweenShots2 = (k == 1) ? 1 : 0;  // k=2,3 share native slot 0 via Hook_FireMarisaCustom swap
                    AppendBullet(outBullets[lvl], outMeta[lvl], dst, lb,
                                 BulletMeta{OrbGroup::Laser, static_cast<uint8_t>(k), static_cast<int8_t>(k)});
                }
            }
        }

        // Priority 2: Marisa-A Missiles (type == 2) - placed SECOND before primary
        if (g_config.enableMissiles) {
            if (lvl < 9) {
                const int cntA = tabA[srcLvl].numBullets;
                for (int i = 0; i < cntA; ++i) {
                    const CharacterPowerBulletData& b = tabA[srcLvl].bullets[i];
                    if (b.bulletType == 2) {
                        const uint8_t slot = (b.option >= 1) ? static_cast<uint8_t>(b.option - 1) : 0;
                        AppendBullet(outBullets[lvl], outMeta[lvl], dst, b, BulletMeta{OrbGroup::Missile, slot, -1});
                    }
                }
            } else if (hasMissileTmpl) {
                const int nOrbs = (lvl == 9) ? 3 : 4;
                // Symmetrical 3-stream pattern per orb (all periods divide the 30-frame fireTimer evenly):
                //   lvl 9 (3 orbs): 24 missiles / 30f (+33% vs 128P)
                //   lvl 10 (4 orbs): 32 missiles / 30f (+78% vs 128P)
                static constexpr int16_t kStreamWait[3] = {10, 10, 15};
                static constexpr int16_t kStreamOff[3] = {0, 5, 0};
                static constexpr uint16_t kStreamDmg[3] = {14, 10, 10};
                static constexpr float kStreamAngle[3] = {-kHalfPi - 0.14f, -kHalfPi + 0.14f, -kHalfPi};

                for (int s = 0; s < 3; ++s) {
                    for (int k = 0; k < nOrbs; ++k) {
                        CharacterPowerBulletData mb = missileTmpl;
                        mb.waitBetweenShots = kStreamWait[s];
                        mb.waitBetweenShots2 = kStreamOff[s];
                        mb.damage = kStreamDmg[s];
                        mb.angle = kStreamAngle[s];
                        mb.option = (k == 1) ? 2 : 1;  // valid native option; redirected to g_outerOrbsPos[k]
                        mb.soundIdx = -1;
                        AppendBullet(outBullets[lvl], outMeta[lvl], dst, mb,
                                     BulletMeta{OrbGroup::Missile, static_cast<uint8_t>(k), -1});
                    }
                }
            }
        }

        // Priority 3: Primary shot (type == 0) - placed LAST & dynamically throttled under pool pressure
        const int mainCnt = mainTable[srcLvl].numBullets;
        for (int i = 0; i < mainCnt; ++i) {
            const CharacterPowerBulletData& b = mainTable[srcLvl].bullets[i];
            if (b.bulletType == 0) {
                AppendBullet(outBullets[lvl], outMeta[lvl], dst, b, BulletMeta{OrbGroup::Primary, 0, -1});
            }
        }

        int32_t pwrThresh = mainTable[srcLvl].power;
        if (lvl == 8) {
            pwrThresh = g_config.enableOrbEvolution ? 190 : 999;
        } else if (lvl == 9) {
            pwrThresh = 255;
        } else if (lvl == 10) {
            pwrThresh = 999;
        }

        if (dst == 0) {
            outTable[lvl] = mainTable[srcLvl];
            outTable[lvl].power = pwrThresh;
        } else {
            outTable[lvl].numBullets = dst;
            outTable[lvl].power = pwrThresh;
            outTable[lvl].bullets = outBullets[lvl];
        }
    }
}

void EnsureMergedShotTablesBuilt() {
    if (g_tablesBuilt &&
        g_tablesSourceA == g_sym.marisaAPowerTable &&
        g_tablesMissiles == g_config.enableMissiles &&
        g_tablesLasers == g_config.enableLasers &&
        g_tablesOrbEvo == g_config.enableOrbEvolution) {
        return;
    }
    BuildOneMergedTable(g_sym.marisaAPowerTable, g_mergedTableA, g_mergedBulletsA, g_mergedMetaA);
    BuildOneMergedTable(g_sym.marisaBPowerTable, g_mergedTableB, g_mergedBulletsB, g_mergedMetaB);
    g_tablesBuilt = true;
    g_tablesSourceA = g_sym.marisaAPowerTable;
    g_tablesMissiles = g_config.enableMissiles;
    g_tablesLasers = g_config.enableLasers;
    g_tablesOrbEvo = g_config.enableOrbEvolution;
    WriteLog("[TH06NCMod] Built 11-level Marisa shot tables (Lasers->Missiles->Primary, Missiles=%d, Lasers=%d, OrbEvo=%d): lvl8 A=%d B=%d | lvl9 A=%d B=%d | lvl10 A=%d B=%d.",
             g_config.enableMissiles ? 1 : 0,
             g_config.enableLasers ? 1 : 0,
             g_config.enableOrbEvolution ? 1 : 0,
             g_mergedTableA[8].numBullets, g_mergedTableB[8].numBullets,
             g_mergedTableA[9].numBullets, g_mergedTableB[9].numBullets,
             g_mergedTableA[10].numBullets, g_mergedTableB[10].numBullets);
}

void ApplyOrbTintRgb(uint8_t* vmBytes, uint32_t rgb) {
    auto* colorPtr = reinterpret_cast<uint32_t*>(vmBytes + AnmVmOff::kColor);
    const uint32_t alpha = (*colorPtr & 0xFF000000u);
    *colorPtr = (alpha ? alpha : 0xFF000000u) | (rgb & 0x00FFFFFFu);
}

void InitExtraOrbs(uint8_t* player) {
    g_extraOrbsInitialized = false;
    std::memset(g_extraInnerVm, 0, sizeof(g_extraInnerVm));
    std::memset(g_extraOuterVm, 0, sizeof(g_extraOuterVm));

    const bool dual = IsActiveDualWeaponMode();
    const bool hasSub = ActiveHasSubWeapon();
    const bool needAnyExtra = dual || (g_config.enableOrbEvolution && hasSub);
    if (!needAnyExtra) {
        *reinterpret_cast<uint32_t*>(player + PlayerOff::kOrbsVm0 + AnmVmOff::kColor) = kColorWhite;
        *reinterpret_cast<uint32_t*>(player + PlayerOff::kOrbsVm1 + AnmVmOff::kColor) = kColorWhite;
        return;
    }

    if (!g_sym.gAnmManagerPtr || !*g_sym.gAnmManagerPtr) {
        return;
    }

    void* anmMgr = *g_sym.gAnmManagerPtr;
    g_sym.anmSetAndExecuteScript(anmMgr, &g_extraInnerVm[0], 0x4A0);
    g_sym.anmSetAndExecuteScript(anmMgr, &g_extraInnerVm[1], 0x4A1);
    for (int i = 0; i < 4; ++i) {
        g_sym.anmSetAndExecuteScript(anmMgr, &g_extraOuterVm[i], (i & 1) ? 0x4A1 : 0x4A0);
    }

    ComputeCurrentOrbPositions(player, dual);

    if (dual && g_config.tintOrbs) {
        const uint32_t inRgb = GetActiveInnerOrbRgb();
        const uint32_t outRgb = GetActiveOuterOrbRgb();
        ApplyOrbTintRgb(player + PlayerOff::kOrbsVm0, inRgb);
        ApplyOrbTintRgb(player + PlayerOff::kOrbsVm1, inRgb);
        ApplyOrbTintRgb(g_extraInnerVm[0].bytes, inRgb);
        ApplyOrbTintRgb(g_extraInnerVm[1].bytes, inRgb);
        for (int i = 0; i < 4; ++i) {
            ApplyOrbTintRgb(g_extraOuterVm[i].bytes, outRgb);
        }
    } else {
        *reinterpret_cast<uint32_t*>(player + PlayerOff::kOrbsVm0 + AnmVmOff::kColor) = kColorWhite;
        *reinterpret_cast<uint32_t*>(player + PlayerOff::kOrbsVm1 + AnmVmOff::kColor) = kColorWhite;
    }

    g_extraOrbsInitialized = true;
}

void PositionLaserBullet(uint8_t* bullet, const Vec3& orbPos) {
    const float offsetX = *reinterpret_cast<const float*>(bullet + BulletOff::kOffsetX);
    const float velX = *reinterpret_cast<const float*>(bullet + BulletOff::kVelX);
    const float velY = *reinterpret_cast<const float*>(bullet + BulletOff::kVelY);

    const float bx = orbPos.x + offsetX + velX;
    const float by = orbPos.y * 0.5f + velY;
    *reinterpret_cast<float*>(bullet + BulletOff::kPosX) = bx;
    *reinterpret_cast<float*>(bullet + BulletOff::kPosY) = by;
    *reinterpret_cast<float*>(bullet + BulletOff::kPosZ) = kLaserPosZ;
    *reinterpret_cast<float*>(bullet + BulletOff::kSizeY) = orbPos.y;
    *reinterpret_cast<float*>(bullet + BulletOff::kVmPosX) = bx;
    *reinterpret_cast<float*>(bullet + BulletOff::kVmPosX + 4) = by;
    *reinterpret_cast<float*>(bullet + BulletOff::kVmPosX + 8) = kLaserPosZ;
    const float divisor = (g_sym.laserScaleDivisor > 1.0f) ? g_sym.laserScaleDivisor : 14.0f;
    *reinterpret_cast<float*>(bullet + BulletOff::kVmScaleY) = orbPos.y / divisor;
}

const CharacterPowerData* SelectActiveMergedTable() {
    return (*g_sym.gShotType == 0) ? g_mergedTableA : g_mergedTableB;
}

const BulletMeta (*SelectActiveMergedMeta())[kMaxBulletsPerLevel] {
    return (*g_sym.gShotType == 0) ? g_mergedMetaA : g_mergedMetaB;
}

int __fastcall Hook_FireMarisaCustom(uint8_t* player, uint8_t* bullet, int bulletIdx, int fireTimer) {
    const CharacterPowerData* table = SelectActiveMergedTable();
    const auto* metaTable = SelectActiveMergedMeta();

    const int curPower = static_cast<int>(*g_sym.gPower);
    int lvl = 0;
    while (lvl < kPowerLevels - 1 && curPower >= table[lvl].power) {
        ++lvl;
    }
    const CharacterPowerData& levelData = table[lvl];

    if (bulletIdx == 0) {
        ResetPrimaryVolleyDecision();
    }

    if (bulletIdx < 0 || bulletIdx >= levelData.numBullets) {
        return g_sym.fireSingleBullet(player, bullet, bulletIdx, fireTimer, table);
    }

    const BulletMeta& meta = metaTable[lvl][bulletIdx];
    const CharacterPowerBulletData& bd = levelData.bullets[bulletIdx];
    const int skipRet = (bulletIdx < levelData.numBullets - 1) ? -1 : -2;

    // Primary shot overflow protection: dynamically reduce primary cadence when bullet pool nears 80 slots
    if (meta.group == OrbGroup::Primary) {
        if (!ShouldAllowPrimaryShotThisFrame(player, fireTimer)) {
            return skipRet;
        }
    }

    const ptrdiff_t byteOff = bullet - (player + PlayerOff::kBullets);
    const int bulletSlot = (byteOff >= 0 && (byteOff % static_cast<ptrdiff_t>(BulletOff::kStride)) == 0)
        ? static_cast<int>(byteOff / static_cast<ptrdiff_t>(BulletOff::kStride))
        : -1;
    const bool validSlot = (bulletSlot >= 0 && bulletSlot < BulletOff::kCount);

    // Extra lasers (#2 and #3) share native laserTimer[0] lifecycle via atomic swap
    if (meta.group == OrbGroup::Laser && meta.laserSlot >= 2) {
        const int extraIdx = meta.laserSlot - 2;
        if (extraIdx < 0 || extraIdx >= 2) {
            return skipRet;
        }
        auto* nativeT0 = reinterpret_cast<int32_t*>(player + PlayerOff::kLaserTimer0);
        const int32_t savedT0 = *nativeT0;

        // Spawn when idle AND either starting a fresh wave or joining an active wave before its 70f fade-out
        const bool canSpawn = (g_extraLaserTimer[extraIdx] == 0) && (savedT0 == 0 || savedT0 > 75);
        if (!canSpawn) {
            return skipRet;
        }

        *nativeT0 = 0;
        const int ret = g_sym.fireSingleBullet(player, bullet, bulletIdx, fireTimer, table);
        if (ret >= 0) {
            if (savedT0 > 0) {
                *nativeT0 = savedT0;
            }
            g_extraLaserTimer[extraIdx] = *nativeT0;
            if (validSlot) {
                g_bulletLaserOrb[bulletSlot] = static_cast<int8_t>(meta.orbSlot);
            }
            ComputeCurrentOrbPositions(player, IsMarisaDualWeaponMode());
            if (meta.orbSlot < 4) {
                PositionLaserBullet(bullet, g_innerOrbsPos[meta.orbSlot]);
            }
        } else {
            *nativeT0 = savedT0;
        }
        return ret;
    }

    const int ret = g_sym.fireSingleBullet(player, bullet, bulletIdx, fireTimer, table);
    if (ret >= 0) {
        const bool dual = IsMarisaDualWeaponMode();
        if (meta.group == OrbGroup::Laser) {
            if (validSlot) {
                g_bulletLaserOrb[bulletSlot] = static_cast<int8_t>(meta.orbSlot);
            }
            if (GetCurrentOrbCountPerWeapon() >= 3 && meta.orbSlot < 4) {
                ComputeCurrentOrbPositions(player, dual);
                PositionLaserBullet(bullet, g_innerOrbsPos[meta.orbSlot]);
            }
        } else if (meta.group == OrbGroup::Missile) {
            const bool needRedirect = dual || GetCurrentOrbCountPerWeapon() >= 3;
            if (needRedirect && meta.orbSlot < 4) {
                ComputeCurrentOrbPositions(player, dual);
                const Vec3& orb = g_outerOrbsPos[meta.orbSlot];
                *reinterpret_cast<float*>(bullet + BulletOff::kPosX) = orb.x + bd.offsetX;
                *reinterpret_cast<float*>(bullet + BulletOff::kPosY) = orb.y + bd.offsetY;
            }
        }
    }
    return ret;
}

void SyncActiveLasersAndTimers(uint8_t* player) {
    const int nOrbs = GetCurrentOrbCountPerWeapon();
    const int32_t nativeT0 = *reinterpret_cast<const int32_t*>(player + PlayerOff::kLaserTimer0);
    // Only clamp downward (e.g. death/dialogue forcing nativeT0 to 2 or 0);
    // never inflate upward so unspawned extra lasers cannot be locked out across wave boundaries.
    for (int k = 0; k < 2; ++k) {
        if (nativeT0 <= 0) {
            g_extraLaserTimer[k] = 0;
        } else if (g_extraLaserTimer[k] > nativeT0) {
            g_extraLaserTimer[k] = nativeT0;
        }
    }

    uint8_t* bullet = player + PlayerOff::kBullets;
    for (int i = 0; i < BulletOff::kCount; ++i, bullet += BulletOff::kStride) {
        const uint16_t state = *reinterpret_cast<const uint16_t*>(bullet + BulletOff::kState);
        const int16_t type = *reinterpret_cast<const int16_t*>(bullet + BulletOff::kType);
        if (state == 0 || type != 3) {
            g_bulletLaserOrb[i] = -1;
            continue;
        }
        int orbIdx = g_bulletLaserOrb[i];
        if (orbIdx < 0 || orbIdx >= 4) {
            const int16_t opt = *reinterpret_cast<const int16_t*>(bullet + BulletOff::kOption);
            orbIdx = std::clamp(static_cast<int>(opt) - 1, 0, 1);
        }
        if (orbIdx >= nOrbs) {
            orbIdx = nOrbs - 1;
        }
        if (nOrbs >= 3 || orbIdx >= 2) {
            PositionLaserBullet(bullet, g_innerOrbsPos[orbIdx]);
        }
    }
}

void UpdateMarisaMissileAngles(uint8_t* player) {
    if (!g_config.rotateMissileSprite || !g_config.enableMissileHoming) {
        return;
    }
    uint8_t* bullet = player + PlayerOff::kBullets;
    for (int i = 0; i < BulletOff::kCount; ++i, bullet += BulletOff::kStride) {
        const uint16_t state = *reinterpret_cast<const uint16_t*>(bullet + BulletOff::kState);
        const int16_t type = *reinterpret_cast<const int16_t*>(bullet + BulletOff::kType);
        if (state == 1 && type == 2) {
            const float vx = *reinterpret_cast<const float*>(bullet + BulletOff::kVelX);
            const float vy = *reinterpret_cast<const float*>(bullet + BulletOff::kVelY);
            if (vx * vx + vy * vy > 1e-6f) {
                *reinterpret_cast<float*>(bullet + BulletOff::kAngle) = std::atan2(vy, vx);
                *reinterpret_cast<uint16_t*>(bullet + BulletOff::kAutoRotate) = 1;
            }
        }
    }
}

void __fastcall Hook_MasterSparkNoSlowCalc(uint8_t* player) {
    g_sym.bombMarisaBCalc(player);
    if (!g_config.masterSparkSlowdown) {
        *reinterpret_cast<float*>(player + PlayerOff::kHorizSpeedMult) = 1.0f;
        *reinterpret_cast<float*>(player + PlayerOff::kVertSpeedMult) = 1.0f;
    }
}

// Simultaneous Stardust Reverie (Marisa-A, 250f, slots 0..7) + Master Spark (Marisa-B, 300f, relocated to slot 8)
void __fastcall Hook_DualMarisaBombCalc(uint8_t* player) {
    const int32_t inPrev = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombPrevTimer);
    const int32_t inCur = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombTimer);

    if (inCur == 0 && inPrev == -999) {
        g_dualBomb = DualBombState{};
        g_dualBomb.starActive = true;
        g_dualBomb.sparkActive = true;
        g_dualBomb.starPrevTimer = -999;
        g_dualBomb.starTimer = 0;
        g_dualBomb.starDuration = 999;
        g_dualBomb.sparkPrevTimer = -999;
        g_dualBomb.sparkTimer = 0;
        g_dualBomb.sparkDuration = 999;
    }

    // Step A: Run Marisa-A Stardust Reverie in native slots 0..7
    if (g_dualBomb.starActive) {
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombPrevTimer) = g_dualBomb.starPrevTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombTimer) = g_dualBomb.starTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombDuration) = g_dualBomb.starDuration;

        uint8_t* guiObj = (g_sym.gGuiPtr && *g_sym.gGuiPtr) ? *g_sym.gGuiPtr : nullptr;
        const uint16_t savedGuiFade = guiObj ? *reinterpret_cast<const uint16_t*>(guiObj + 0x7A2) : 0;

        g_sym.bombMarisaACalc(player);

        g_dualBomb.starPrevTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombPrevTimer);
        g_dualBomb.starTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombTimer);
        g_dualBomb.starDuration = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombDuration);

        if (*reinterpret_cast<const uint8_t*>(player + PlayerOff::kBombIsInUse) == 0) {
            g_dualBomb.starActive = false;
            if (g_dualBomb.sparkActive) {
                *reinterpret_cast<uint8_t*>(player + PlayerOff::kBombIsInUse) = 1;
                if (guiObj) {
                    *reinterpret_cast<uint16_t*>(guiObj + 0x7A2) = savedGuiFade;
                }
            }
        }
    }

    // Step B: Run Marisa-B Master Spark via context swap and relocate damage/cancel slot 0 -> slot 8
    if (g_dualBomb.sparkActive) {
        AnmVmBuf savedStarSprites[4];
        Vec3 savedStarPos[4];
        Vec3 savedRegPos0;
        Vec3 savedRegSize0;
        int32_t savedRegDmg0 = 0;
        uint8_t savedProj0[16];

        std::memcpy(savedStarSprites, player + PlayerOff::kBombSprites, sizeof(savedStarSprites));
        std::memcpy(savedStarPos, player + PlayerOff::kBombPosArray, sizeof(savedStarPos));
        std::memcpy(&savedRegPos0, player + PlayerOff::kBombRegionPos, sizeof(savedRegPos0));
        std::memcpy(&savedRegSize0, player + PlayerOff::kBombRegionSize, sizeof(savedRegSize0));
        std::memcpy(&savedRegDmg0, player + PlayerOff::kBombRegionDamage, sizeof(savedRegDmg0));
        std::memcpy(savedProj0, player + PlayerOff::kBombProjectiles, sizeof(savedProj0));

        std::memset(player + PlayerOff::kBombRegionPos, 0, sizeof(Vec3));
        std::memset(player + PlayerOff::kBombRegionSize, 0, sizeof(Vec3));
        std::memset(player + PlayerOff::kBombRegionDamage, 0, sizeof(int32_t));
        std::memset(player + PlayerOff::kBombProjectiles, 0, sizeof(savedProj0));

        std::memcpy(player + PlayerOff::kBombSprites, g_dualBomb.sparkSprites, sizeof(g_dualBomb.sparkSprites));
        std::memcpy(player + PlayerOff::kBombPosArray, g_dualBomb.sparkPos, sizeof(g_dualBomb.sparkPos));
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombPrevTimer) = g_dualBomb.sparkPrevTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombTimer) = g_dualBomb.sparkTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombDuration) = g_dualBomb.sparkDuration;

        g_sym.bombMarisaBCalc(player);

        if (!g_config.masterSparkSlowdown) {
            *reinterpret_cast<float*>(player + PlayerOff::kHorizSpeedMult) = 1.0f;
            *reinterpret_cast<float*>(player + PlayerOff::kVertSpeedMult) = 1.0f;
        }

        std::memcpy(player + PlayerOff::kBombRegionPos + 8 * sizeof(Vec3), player + PlayerOff::kBombRegionPos, sizeof(Vec3));
        std::memcpy(player + PlayerOff::kBombRegionSize + 8 * sizeof(Vec3), player + PlayerOff::kBombRegionSize, sizeof(Vec3));
        std::memcpy(player + PlayerOff::kBombRegionDamage + 8 * sizeof(int32_t), player + PlayerOff::kBombRegionDamage, sizeof(int32_t));
        std::memcpy(player + PlayerOff::kBombProjectiles + 8 * 16, player + PlayerOff::kBombProjectiles, 16);

        std::memcpy(g_dualBomb.sparkSprites, player + PlayerOff::kBombSprites, sizeof(g_dualBomb.sparkSprites));
        std::memcpy(g_dualBomb.sparkPos, player + PlayerOff::kBombPosArray, sizeof(g_dualBomb.sparkPos));
        g_dualBomb.sparkPrevTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombPrevTimer);
        g_dualBomb.sparkTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombTimer);
        g_dualBomb.sparkDuration = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombDuration);

        if (*reinterpret_cast<const uint8_t*>(player + PlayerOff::kBombIsInUse) == 0) {
            g_dualBomb.sparkActive = false;
        }

        std::memcpy(player + PlayerOff::kBombSprites, savedStarSprites, sizeof(savedStarSprites));
        std::memcpy(player + PlayerOff::kBombPosArray, savedStarPos, sizeof(savedStarPos));
        std::memcpy(player + PlayerOff::kBombRegionPos, &savedRegPos0, sizeof(savedRegPos0));
        std::memcpy(player + PlayerOff::kBombRegionSize, &savedRegSize0, sizeof(savedRegSize0));
        std::memcpy(player + PlayerOff::kBombRegionDamage, &savedRegDmg0, sizeof(savedRegDmg0));
        std::memcpy(player + PlayerOff::kBombProjectiles, savedProj0, sizeof(savedProj0));
    }

    // Step C: Unify shared bomb status & screen darkening timeline (300 frames)
    if (g_dualBomb.starActive || g_dualBomb.sparkActive) {
        *reinterpret_cast<uint8_t*>(player + PlayerOff::kBombIsInUse) = 1;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombPrevTimer) = g_dualBomb.sparkPrevTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombTimer) = g_dualBomb.sparkTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombDuration) = g_dualBomb.sparkDuration;
    } else {
        *reinterpret_cast<uint8_t*>(player + PlayerOff::kBombIsInUse) = 0;
        *reinterpret_cast<float*>(player + PlayerOff::kHorizSpeedMult) = 1.0f;
        *reinterpret_cast<float*>(player + PlayerOff::kVertSpeedMult) = 1.0f;
    }
}

void __fastcall Hook_DualMarisaBombDraw(uint8_t* player) {
    if (g_dualBomb.starActive) {
        g_sym.bombMarisaADraw(player);
    }
    if (g_dualBomb.sparkActive) {
        AnmVmBuf savedStarSprites[4];
        std::memcpy(savedStarSprites, player + PlayerOff::kBombSprites, sizeof(savedStarSprites));
        std::memcpy(player + PlayerOff::kBombSprites, g_dualBomb.sparkSprites, sizeof(g_dualBomb.sparkSprites));

        g_sym.bombMarisaBDraw(player);

        std::memcpy(g_dualBomb.sparkSprites, player + PlayerOff::kBombSprites, sizeof(g_dualBomb.sparkSprites));
        std::memcpy(player + PlayerOff::kBombSprites, savedStarSprites, sizeof(savedStarSprites));
    }
}

int __fastcall Hook_PlayerOnUpdate(uint8_t* player) {
    ChainCallbackFn origUpd = g_simRt[g_activeSimIdx].origOnUpdate;
    if (g_activeRole == ActiveRole::None) {
        return origUpd(player);
    }

    ResetPrimaryVolleyDecision();

    const bool timeStopped = g_sym.gIsTimeStopped && (*g_sym.gIsTimeStopped != 0);
    if (!timeStopped && player) {
        const bool focused = (*reinterpret_cast<const uint8_t*>(player + PlayerOff::kIsFocused) != 0);
        g_focusInterp = std::clamp(g_focusInterp + (focused ? 0.125f : -0.125f), 0.0f, 1.0f);

        g_orbOrbitAngle += g_config.orbRotationSpeed * (kPi / 180.0f);
        if (g_orbOrbitAngle >= kTwoPi) {
            g_orbOrbitAngle -= kTwoPi;
        } else if (g_orbOrbitAngle < 0.0f) {
            g_orbOrbitAngle += kTwoPi;
        }

        if (g_activeRole == ActiveRole::Reimu) {
            // Reclaim dead state==2 hit sparks (type 0/1 only) BEFORE FireBullets scans the 80-slot pool
            ReclaimReimuDeadHitSparks(player);
        } else if (g_activeRole == ActiveRole::Marisa && g_config.enableLasers) {
            // Mirror native laserTimer[0] decrement BEFORE FireSingleBullet runs inside g_origOnUpdate,
            // ensuring extra lasers #2/#3 reset to 0 on the exact wave-boundary frame while holding Shoot.
            const int32_t preT0 = *reinterpret_cast<const int32_t*>(player + PlayerOff::kLaserTimer0);
            for (int k = 0; k < 2; ++k) {
                if (preT0 <= 1) {
                    g_extraLaserTimer[k] = 0;
                } else if (g_extraLaserTimer[k] > 0) {
                    g_extraLaserTimer[k] = preT0 - 1;
                }
            }
        }
    }

    const int ret = origUpd(player);

    if (!timeStopped && player) {
        const bool dual = IsActiveDualWeaponMode();
        const bool hasSubWeapon = ActiveHasSubWeapon();
        ComputeCurrentOrbPositions(player, dual);

        const int nOrbs = GetCurrentOrbCountPerWeapon();
        if (nOrbs >= 3 && hasSubWeapon) {
            // Update native orbsPosition[0..1] to inner ring vertices 0..1 for native orb drawing
            *reinterpret_cast<Vec3*>(player + PlayerOff::kOrbsPos0) = g_innerOrbsPos[0];
            *reinterpret_cast<Vec3*>(player + PlayerOff::kOrbsPos1) = g_innerOrbsPos[1];
        }

        if (g_activeRole == ActiveRole::Marisa && g_config.enableLasers) {
            SyncActiveLasersAndTimers(player);
        }

        if (g_extraOrbsInitialized &&
            *reinterpret_cast<const uint8_t*>(player + PlayerOff::kOrbsState) != 0 &&
            g_sym.gAnmManagerPtr && *g_sym.gAnmManagerPtr) {
            void* anmMgr = *g_sym.gAnmManagerPtr;
            const int extraInnerCount = (nOrbs > 2 && hasSubWeapon) ? (nOrbs - 2) : 0;
            for (int i = 0; i < extraInnerCount; ++i) {
                g_sym.anmExecuteScript(anmMgr, &g_extraInnerVm[i]);
            }
            if (dual) {
                for (int i = 0; i < nOrbs; ++i) {
                    g_sym.anmExecuteScript(anmMgr, &g_extraOuterVm[i]);
                }
            }
        }
    }
    return ret;
}

int __fastcall Hook_PlayerOnDrawHighPrio(uint8_t* player) {
    ChainCallbackFn origDraw = g_simRt[g_activeSimIdx].origOnDrawHighPrio;
    if (g_activeRole == ActiveRole::None) {
        return origDraw(player);
    }

    const bool dual = IsActiveDualWeaponMode();
    const uint32_t innerRgb = GetActiveInnerOrbRgb();
    const uint32_t outerRgb = GetActiveOuterOrbRgb();

    if (player) {
        if (g_activeRole == ActiveRole::Marisa) {
            UpdateMarisaMissileAngles(player);
        }
        if (g_extraOrbsInitialized && dual && g_config.tintOrbs) {
            ApplyOrbTintRgb(player + PlayerOff::kOrbsVm0, innerRgb);
            ApplyOrbTintRgb(player + PlayerOff::kOrbsVm1, innerRgb);
        }
    }

    const int ret = origDraw(player);

    if (player && g_extraOrbsInitialized && g_sym.gAnmManagerPtr && *g_sym.gAnmManagerPtr) {
        const bool hideGlobal = g_sym.gHidePlayerFlag && (*g_sym.gHidePlayerFlag != 0);
        const bool hidePlayer = (*reinterpret_cast<const uint8_t*>(player + PlayerOff::kHidePlayer) != 0);
        const uint8_t orbsState = *reinterpret_cast<const uint8_t*>(player + PlayerOff::kOrbsState);
        const uint8_t playerState = *reinterpret_cast<const uint8_t*>(player + PlayerOff::kPlayerState);

        if (!hideGlobal && !hidePlayer && orbsState != 0 && (playerState == 0 || playerState == 3)) {
            void* anmMgr = *g_sym.gAnmManagerPtr;
            const int nOrbs = GetCurrentOrbCountPerWeapon();
            const bool hasSubWeapon = ActiveHasSubWeapon();

            // Extra inner-ring orbs (vertex #2 for triangle, #2..#3 for square)
            const int extraInnerCount = (nOrbs > 2 && hasSubWeapon) ? (nOrbs - 2) : 0;
            for (int i = 0; i < extraInnerCount; ++i) {
                ApplyOrbTintRgb(g_extraInnerVm[i].bytes, (dual && g_config.tintOrbs) ? innerRgb : 0x00FFFFFFu);
                auto* vmPos = reinterpret_cast<Vec3*>(g_extraInnerVm[i].bytes + AnmVmOff::kPos);
                vmPos->x = g_innerOrbsPos[2 + i].x;
                vmPos->y = g_innerOrbsPos[2 + i].y;
                vmPos->z = kOrbDrawZ;
                g_sym.anmDraw2(anmMgr, &g_extraInnerVm[i], 1);
            }

            // Outer-ring orbs (2, 3, or 4 orbs when both sub-weapons are enabled)
            if (dual) {
                for (int i = 0; i < nOrbs; ++i) {
                    ApplyOrbTintRgb(g_extraOuterVm[i].bytes, g_config.tintOrbs ? outerRgb : 0x00FFFFFFu);
                    auto* vmPos = reinterpret_cast<Vec3*>(g_extraOuterVm[i].bytes + AnmVmOff::kPos);
                    vmPos->x = g_outerOrbsPos[i].x;
                    vmPos->y = g_outerOrbsPos[i].y;
                    vmPos->z = kOrbDrawZ;
                    g_sym.anmDraw2(anmMgr, &g_extraOuterVm[i], 1);
                }
            }
        }
    }
    return ret;
}

void ApplyBombModeToPlayer(uint8_t* player) {
    g_dualBomb = DualBombState{};
    switch (g_config.bombMode) {
        case BombMode::Stardust:
            *reinterpret_cast<BombCalcFn*>(player + PlayerOff::kBombCalcFn) = g_sym.bombMarisaACalc;
            *reinterpret_cast<BombDrawFn*>(player + PlayerOff::kBombDrawFn) = g_sym.bombMarisaADraw;
            break;
        case BombMode::MasterSpark:
            *reinterpret_cast<BombCalcFn*>(player + PlayerOff::kBombCalcFn) =
                g_config.masterSparkSlowdown ? g_sym.bombMarisaBCalc : &Hook_MasterSparkNoSlowCalc;
            *reinterpret_cast<BombDrawFn*>(player + PlayerOff::kBombDrawFn) = g_sym.bombMarisaBDraw;
            break;
        case BombMode::Both:
            *reinterpret_cast<BombCalcFn*>(player + PlayerOff::kBombCalcFn) = &Hook_DualMarisaBombCalc;
            *reinterpret_cast<BombDrawFn*>(player + PlayerOff::kBombDrawFn) = &Hook_DualMarisaBombDraw;
            break;
        case BombMode::Default:
        default:
            break;
    }
}

void SetMissileHomingPatchState(int simIdx, bool enable) {
    SimPatchRuntime& rt = g_simRt[simIdx];
    if (!rt.missileRelAddr || rt.missileHomingApplied == enable) {
        return;
    }
    const int32_t targetRel = enable ? rt.homingMissileRel : rt.origMissileRel;
    if (PatchMemory(rt.missileRelAddr, &targetRel, sizeof(targetRel))) {
        rt.missileHomingApplied = enable;
    }
}

void SetReimuFastHomingPatchState(int simIdx, bool enable) {
    SimPatchRuntime& rt = g_simRt[simIdx];
    if (!rt.reimuHomingCapDispAddr || rt.reimuFastHomingApplied == enable) {
        return;
    }
    const int32_t targetDisp = enable ? rt.fastReimuHomingCapDisp : rt.origReimuHomingCapDisp;
    if (PatchMemory(rt.reimuHomingCapDispAddr, &targetDisp, sizeof(targetDisp))) {
        rt.reimuFastHomingApplied = enable;
    }
}

void SetAllowShotDuringBombPatchState(int simIdx, bool enable) {
    SimPatchRuntime& rt = g_simRt[simIdx];
    if (!rt.allowShotOpAddr || rt.allowShotApplied == enable) {
        return;
    }
    const uint8_t op = enable ? 0xEB : 0x74;
    if (PatchMemory(rt.allowShotOpAddr, &op, 1)) {
        rt.allowShotApplied = enable;
    }
}

void SetPower255PatchState(int simIdx, bool enable) {
    Power255PatchState& p255 = g_simRt[simIdx].p255;
    if (!p255.ready || p255.applied == enable) {
        return;
    }
    const uint32_t capVal = enable ? 255u : 128u;
    static constexpr uint8_t kOrigCmp2[4] = {0x66, 0x41, 0x3B, 0xC7};  // cmp ax, r15w
    static constexpr uint8_t kNewCmp2[4] = {0x66, 0x3D, 0xFF, 0x00};   // cmp ax, 0x00FF
    const int32_t guiDisp = enable ? (p255.origGuiInvDisp - 8) : p255.origGuiInvDisp;

    bool ok = true;
    ok &= PatchMemory(p255.enemyDropImmAddr, &capVal, sizeof(capVal));
    for (int i = 0; i < 4; ++i) {
        ok &= PatchMemory(p255.itemCapImmAddr[i], &capVal, sizeof(capVal));
    }
    ok &= PatchMemory(p255.guiCmp1Addr, enable ? p255.newGuiCmp1Bytes : p255.origGuiCmp1Bytes, 4);
    ok &= PatchMemory(p255.guiCmp2Addr, enable ? kNewCmp2 : kOrigCmp2, 4);
    ok &= PatchMemory(p255.guiInvDispAddr, &guiDisp, sizeof(guiDisp));
    if (p255.powerLevelTailAddr) {
        static constexpr int32_t kOrigTail[3] = {999, 1, 0};
        static constexpr int32_t kExtTail[3] = {190, 255, 999};
        ok &= PatchMemory(p255.powerLevelTailAddr, enable ? kExtTail : kOrigTail, sizeof(kOrigTail));
    }
    if (p255.smallPwrSfxFallbackAddr) {
        ok &= PatchMemory(
            p255.smallPwrSfxFallbackAddr,
            enable ? p255.extSmallPwrSfxBytes : p255.origSmallPwrSfxBytes,
            sizeof(p255.origSmallPwrSfxBytes));
    }
    if (p255.bigPwrSfxFallbackAddr) {
        ok &= PatchMemory(
            p255.bigPwrSfxFallbackAddr,
            enable ? p255.extBigPwrSfxBytes : p255.origBigPwrSfxBytes,
            sizeof(p255.origBigPwrSfxBytes));
    }

    if (ok) {
        p255.applied = enable;
    }
}

int SelectReplaySimIndex(const uint8_t* replayData) {
    if (g_simCount <= 1) {
        return 0;
    }
    const GameSymbols& base = g_simSyms[0];
    if (base.gActiveSimPtr && *base.gActiveSimPtr) {
        const uint8_t* activeDesc = *base.gActiveSimPtr;
        for (int i = 0; i < g_simCount; ++i) {
            if (g_simSyms[i].simDescAddr == activeDesc) {
                return i;
            }
        }
    }
    if (replayData) {
        uint16_t rpySimVer = 0;
        std::memcpy(&rpySimVer, replayData + 0x3C, sizeof(rpySimVer));
        if (rpySimVer != 0) {
            for (int i = 0; i < g_simCount; ++i) {
                if (g_simSyms[i].simVersion == rpySimVer) {
                    return i;
                }
            }
        }
    }
    return 0;
}

int __fastcall Hook_ReplayRegisterChain(uint8_t isPlayback, const char* fileName) {
    const int ret = g_origReplayRegisterChain(isPlayback, fileName);
    if (ret != 0 || isPlayback == 0 || !g_config.unlockPower255 || g_simCount <= 0) {
        return ret;
    }
    const GameSymbols& shared = g_simSyms[0];
    if (!shared.gReplayManagerPtr || !*shared.gReplayManagerPtr) {
        return ret;
    }

    uint8_t* replayMgr = *shared.gReplayManagerPtr;
    uint8_t* replayData = *reinterpret_cast<uint8_t**>(replayMgr + shared.replayDataOff);
    if (!replayData) {
        return ret;
    }

    const int simIdx = SelectReplaySimIndex(replayData);
    const GameSymbols& sym = g_simSyms[simIdx];
    if (!sym.gPower || !sym.gCurrentStage) {
        return ret;
    }
    if (!IsMarisaTargetForSym(sym) && !IsReimuTargetForSym(sym)) {
        return ret;
    }

    const int32_t stage = *sym.gCurrentStage;
    if (stage < 1 || stage > 7) {
        return ret;
    }
    uint8_t* stageHdr = *reinterpret_cast<uint8_t**>(
        replayData + shared.replayStageArrOff + static_cast<size_t>(stage - 1) * 8);
    if (!stageHdr) {
        return ret;
    }

    // Legacy 256P replay rescue (pure playback-only, zero .rpy format changes):
    // Previous 256P builds overflowed uint8_t ReplayStageData[+0x0C] to 0.
    // Restore to 255P when savedPower==0 AND (full-power score count > 0 OR Challenge Mode).
    const uint8_t savedPower = stageHdr[0x0C];
    const uint8_t savedScoreCount = stageHdr[0x10];
    const bool isChallenge = (sym.gIsChallengeMode && *sym.gIsChallengeMode != 0);
    if (savedPower == 0 && (savedScoreCount > 0 || isChallenge)) {
        *sym.gPower = 255u;
        WriteLog("[TH06NCMod] Replay rescue [%s] (stage %d): restored legacy 256P overflow (0 -> 255, scoreCnt=%u, challenge=%d).",
                 sym.simName,
                 stage,
                 static_cast<unsigned>(savedScoreCount),
                 isChallenge ? 1 : 0);
    }
    return ret;
}

int __fastcall Hook_PlayerRegisterChainForSim(int simIdx) {
    if (simIdx < 0 || simIdx >= g_simCount) {
        return -1;
    }

    g_activeSimIdx = simIdx;
    g_sym = g_simSyms[simIdx];

    g_activeRole = ActiveRole::None;
    g_extraOrbsInitialized = false;
    g_dualBomb = DualBombState{};
    ResetReimuRuntimeState();
    g_orbOrbitAngle = 0.0f;
    g_focusInterp = 0.0f;
    g_extraLaserTimer[0] = 0;
    g_extraLaserTimer[1] = 0;
    std::memset(g_bulletLaserOrb, -1, sizeof(g_bulletLaserOrb));
    ResetPrimaryVolleyDecision();

    SimPatchRuntime& rt = g_simRt[simIdx];
    const int ret = rt.origRegisterChain();
    if (ret != 0) {
        return ret;
    }

    const bool marisaActive = IsCurrentMarisaTarget();
    const bool reimuActive = IsCurrentReimuTarget();
    const bool anyActive = marisaActive || reimuActive;

    SetMissileHomingPatchState(simIdx, marisaActive && g_config.enableMissileHoming);
    SetReimuFastHomingPatchState(simIdx, reimuActive && g_config.reimuFastHoming);
    SetAllowShotDuringBombPatchState(simIdx, marisaActive && g_config.allowShotDuringBomb);
    SetPower255PatchState(simIdx, anyActive && g_config.unlockPower255);

    if (!anyActive) {
        return ret;
    }

    g_activeRole = marisaActive ? ActiveRole::Marisa : ActiveRole::Reimu;
    uint8_t* player = g_sym.gPlayer;

    auto isInGameText = [](const uint8_t* p, size_t needBytes) {
        return g_sym.textStart && p >= g_sym.textStart &&
               static_cast<size_t>(p - g_sym.textStart) + needBytes <= g_sym.textSize;
    };

    // Hook Player::OnUpdate via ChainElem->callback pointer (offset +0x08)
    uint8_t* calcChain = *reinterpret_cast<uint8_t**>(player + PlayerOff::kCalcChain);
    if (calcChain) {
        auto* cbSlot = reinterpret_cast<ChainCallbackFn*>(calcChain + 0x08);
        if (*cbSlot != &Hook_PlayerOnUpdate) {
            rt.origOnUpdate = *cbSlot;
            auto* updBytes = reinterpret_cast<uint8_t*>(rt.origOnUpdate);
            if (!g_sym.gIsTimeStopped && isInGameText(updBytes, 0x14) &&
                updBytes[0x0D] == 0x80 && updBytes[0x0E] == 0x3D) {
                int32_t disp = 0;
                std::memcpy(&disp, updBytes + 0x0F, sizeof(disp));
                g_sym.gIsTimeStopped = (updBytes + 0x0D) + 7 + disp;
                g_simSyms[simIdx].gIsTimeStopped = g_sym.gIsTimeStopped;
            }
            *cbSlot = &Hook_PlayerOnUpdate;
        }
    }

    // Hook Player::OnDrawHighPrio via ChainElem->callback pointer (offset +0x08)
    uint8_t* drawHighChain = *reinterpret_cast<uint8_t**>(player + PlayerOff::kDrawChainHigh);
    if (drawHighChain) {
        auto* cbSlot = reinterpret_cast<ChainCallbackFn*>(drawHighChain + 0x08);
        if (*cbSlot != &Hook_PlayerOnDrawHighPrio) {
            rt.origOnDrawHighPrio = *cbSlot;
            auto* drawBytes = reinterpret_cast<uint8_t*>(rt.origOnDrawHighPrio);
            if (!g_sym.gHidePlayerFlag && isInGameText(drawBytes, 0x15A) &&
                drawBytes[0x153] == 0x80 && drawBytes[0x154] == 0x3D) {
                int32_t disp = 0;
                std::memcpy(&disp, drawBytes + 0x155, sizeof(disp));
                g_sym.gHidePlayerFlag = (drawBytes + 0x153) + 7 + disp;
                g_simSyms[simIdx].gHidePlayerFlag = g_sym.gHidePlayerFlag;
            }
            *cbSlot = &Hook_PlayerOnDrawHighPrio;
        }
    }

    const int stage = g_sym.gCurrentStage ? *g_sym.gCurrentStage : 0;
    const unsigned initPower = g_sym.gPower ? static_cast<unsigned>(*g_sym.gPower) : 0u;
    const int isChal = (g_sym.gIsChallengeMode && *g_sym.gIsChallengeMode != 0) ? 1 : 0;
    const int isPrac = (g_sym.gIsPractice && *g_sym.gIsPractice != 0) ? 1 : 0;
    const int isSpell = (g_sym.gIsSpellPractice && *g_sym.gIsSpellPractice != 0) ? 1 : 0;
    const int isRpy = (g_sym.gIsReplay && *g_sym.gIsReplay != 0) ? 1 : 0;
    const unsigned diff = g_sym.gDifficulty ? static_cast<unsigned>(*g_sym.gDifficulty) : 0u;

    if (marisaActive) {
        EnsureMergedShotTablesBuilt();
        *reinterpret_cast<FireBulletCallbackFn*>(player + PlayerOff::kFireCallback) = &Hook_FireMarisaCustom;
        *reinterpret_cast<FireBulletCallbackFn*>(player + PlayerOff::kFireFocusCallback) = &Hook_FireMarisaCustom;
        InitExtraOrbs(player);
        ApplyBombModeToPlayer(player);

        WriteLog("[TH06NCMod] Activated [%s 0x%04X] for Marisa-%c | Stage=%d Pwr=%u Mode[Chal=%d Prac=%d Spell=%d Rpy=%d Diff=%u] (Missiles=%d, Homing=%d, Lasers=%d, P255=%d, OrbEvo=%d, BombMode=%d).",
                 g_sym.simName, static_cast<unsigned>(g_sym.simVersion),
                 (*g_sym.gShotType == 0) ? 'A' : 'B',
                 stage, initPower, isChal, isPrac, isSpell, isRpy, diff,
                 g_config.enableMissiles ? 1 : 0,
                 g_config.enableMissileHoming ? 1 : 0,
                 g_config.enableLasers ? 1 : 0,
                 rt.p255.applied ? 1 : 0,
                 g_config.enableOrbEvolution ? 1 : 0,
                 static_cast<int>(g_config.bombMode));
    } else {
        EnsureReimuShotTablesBuilt();
        *reinterpret_cast<FireBulletCallbackFn*>(player + PlayerOff::kFireCallback) = &Hook_FireReimuCustom;
        *reinterpret_cast<FireBulletCallbackFn*>(player + PlayerOff::kFireFocusCallback) = &Hook_FireReimuCustom;
        InitExtraOrbs(player);
        ApplyReimuBombModeToPlayer(player);

        WriteLog("[TH06NCMod] Activated [%s 0x%04X] for Reimu-%c | Stage=%d Pwr=%u Mode[Chal=%d Prac=%d Spell=%d Rpy=%d Diff=%u] (Needles=%d, Homing=%d, 2xHoming=%d, FastH=%d, SparkMax=%d, PrimSpd=%.2f, P255=%d, OrbEvo=%d, BombMode=%d).",
                 g_sym.simName, static_cast<unsigned>(g_sym.simVersion),
                 (*g_sym.gShotType == 0) ? 'A' : 'B',
                 stage, initPower, isChal, isPrac, isSpell, isRpy, diff,
                 g_config.reimuEnableNeedles ? 1 : 0,
                 g_config.reimuEnableHoming ? 1 : 0,
                 g_config.reimuDoubleHoming ? 1 : 0,
                 rt.reimuFastHomingApplied ? 1 : 0,
                 g_config.reimuHitSparkMaxFrames,
                 static_cast<double>(g_config.reimuPrimarySpeedMult),
                 rt.p255.applied ? 1 : 0,
                 g_config.enableOrbEvolution ? 1 : 0,
                 static_cast<int>(g_config.reimuBombMode));
    }

    return ret;
}

template <int Idx>
int __fastcall Hook_PlayerRegisterChainSim() {
    return Hook_PlayerRegisterChainForSim(Idx);
}

constexpr PlayerRegisterChainFn kSimRegHooks[kMaxSims] = {
    &Hook_PlayerRegisterChainSim<0>,
    &Hook_PlayerRegisterChainSim<1>,
    &Hook_PlayerRegisterChainSim<2>,
    &Hook_PlayerRegisterChainSim<3>,
    &Hook_PlayerRegisterChainSim<4>,
    &Hook_PlayerRegisterChainSim<5>,
    &Hook_PlayerRegisterChainSim<6>,
    &Hook_PlayerRegisterChainSim<7>,
};

bool InitMissileHomingPatchForSim(int simIdx) {
    const GameSymbols& sym = g_simSyms[simIdx];
    SimPatchRuntime& rt = g_simRt[simIdx];
    if (!sym.updateBulletsSwitchAddr) {
        WriteLog("[TH06NCMod] ERROR [%s]: UpdateBullets switch address missing.", sym.simName);
        return false;
    }

    uint8_t* jeCase1 = sym.updateBulletsSwitchAddr + 22;
    uint8_t* jeCase2 = sym.updateBulletsSwitchAddr + 31;

    int32_t relCase1 = 0;
    int32_t relCase2 = 0;
    std::memcpy(&relCase1, jeCase1 + 2, sizeof(relCase1));
    std::memcpy(&relCase2, jeCase2 + 2, sizeof(relCase2));

    uint8_t* targetCase1 = (jeCase1 + 6) + relCase1;
    uint8_t* targetCase2 = (jeCase2 + 6) + relCase2;

    // Target prologue: 66 41 3B D4 (cmp dx, r12w) or 66 41 3B D7 (cmp dx, r15w)
    auto isValidTargetHead = [](const uint8_t* p) {
        return p[0] == 0x66 && p[1] == 0x41 && p[2] == 0x3B && (p[3] == 0xD4 || p[3] == 0xD7);
    };
    if (!isValidTargetHead(targetCase1) || !isValidTargetHead(targetCase2)) {
        WriteLog("[TH06NCMod] ERROR [%s]: UpdateBullets target prologue check failed.", sym.simName);
        return false;
    }

    rt.missileRelAddr = jeCase2 + 2;
    rt.origMissileRel = relCase2;
    rt.homingMissileRel = static_cast<int32_t>(targetCase1 - (jeCase2 + 6));
    rt.missileHomingApplied = false;

    if (!g_config.enableMissileHoming) {
        WriteLog("[TH06NCMod] [%s] Missile homing disabled by config (keeping vanilla straight missiles).", sym.simName);
        return true;
    }

    SetMissileHomingPatchState(simIdx, true);
    if (!rt.missileHomingApplied) {
        WriteLog("[TH06NCMod] ERROR [%s]: Failed to patch missile homing jump.", sym.simName);
        return false;
    }

    WriteLog("[TH06NCMod] OK [%s]: Prepared missile homing redirect (case 2 @ 0x%zx -> Reimu-A case 1 @ 0x%zx).",
             sym.simName,
             static_cast<size_t>(targetCase2 - sym.imageBase),
             static_cast<size_t>(targetCase1 - sym.imageBase));
    return true;
}

void InitReimuHomingSpeedPatchForSim(int simIdx) {
    const GameSymbols& sym = g_simSyms[simIdx];
    SimPatchRuntime& rt = g_simRt[simIdx];
    rt.reimuHomingCapDispAddr = nullptr;
    rt.origReimuHomingCapDisp = 0;
    rt.fastReimuHomingCapDisp = 0;
    rt.reimuFastHomingApplied = false;

    if (!sym.updateBulletsSwitchAddr) {
        return;
    }

    // Dynamically scan [updateBulletsSwitchAddr - 0x40, updateBulletsSwitchAddr) for:
    //   F3 44 0F 10 <modrm> <disp32>  (movss xmm8..15, [rip+disp32]) loading native 10.0f homing speed cap
    uint8_t* movssInsn = nullptr;
    int32_t origDisp = 0;
    uint8_t* val10Addr = nullptr;

    uint8_t* scanStart = sym.updateBulletsSwitchAddr - 0x40;
    if (sym.textStart && scanStart < sym.textStart) {
        scanStart = sym.textStart;
    }
    for (uint8_t* p = scanStart; p + 9 <= sym.updateBulletsSwitchAddr; ++p) {
        if (p[0] == 0xF3 && p[1] == 0x44 && p[2] == 0x0F && p[3] == 0x10 && (p[4] & 0xC7) == 0x05) {
            int32_t d = 0;
            std::memcpy(&d, p + 5, sizeof(d));
            uint8_t* candAddr = p + 9 + d;
            float v = 0.0f;
            std::memcpy(&v, candAddr, sizeof(v));
            if (std::fabs(v - 10.0f) < 1e-5f) {
                movssInsn = p;
                origDisp = d;
                val10Addr = candAddr;
                break;
            }
        }
    }
    if (!movssInsn || !val10Addr) {
        WriteLog("[TH06NCMod] WARN [%s]: Reimu homing speed cap instruction mismatch; keeping vanilla 10.0 px/f.", sym.simName);
        return;
    }

    // Reuse native 14.0f resolved from laser divss (+0xBF), with fallback to +0x10 / +0x1C
    uint8_t* val14Addr = sym.laserScaleDivisorAddr;
    auto is14f = [](const uint8_t* addr) {
        if (!addr) return false;
        float v = 0.0f;
        std::memcpy(&v, addr, sizeof(v));
        return std::fabs(v - 14.0f) < 1e-5f;
    };
    if (!is14f(val14Addr)) {
        if (is14f(val10Addr + 0x1C)) {
            val14Addr = val10Addr + 0x1C;
        } else if (is14f(val10Addr + 0x10)) {
            val14Addr = val10Addr + 0x10;
        } else {
            WriteLog("[TH06NCMod] WARN [%s]: Native 14.0f constant not found; keeping vanilla 10.0 px/f.", sym.simName);
            return;
        }
    }

    const ptrdiff_t fastDispDiff = val14Addr - (movssInsn + 9);
    if (fastDispDiff < INT32_MIN || fastDispDiff > INT32_MAX) {
        return;
    }

    rt.reimuHomingCapDispAddr = movssInsn + 5;
    rt.origReimuHomingCapDisp = origDisp;
    rt.fastReimuHomingCapDisp = static_cast<int32_t>(fastDispDiff);
    rt.reimuFastHomingApplied = false;

    WriteLog("[TH06NCMod] OK [%s]: Prepared Reimu fast homing cap patch (10.0 -> 14.0 px/f @ RVA 0x%zx -> 0x%zx).",
             sym.simName,
             static_cast<size_t>(movssInsn - sym.imageBase),
             static_cast<size_t>(val14Addr - sym.imageBase));
}

void InitAllowShotDuringBombPatchForSim(int simIdx) {
    const GameSymbols& sym = g_simSyms[simIdx];
    SimPatchRuntime& rt = g_simRt[simIdx];
    if (!sym.allowShotDuringBombAddr) {
        if (g_config.allowShotDuringBomb) {
            WriteLog("[TH06NCMod] WARN [%s]: AllowShotDuringBomb site not found.", sym.simName);
        }
        return;
    }
    uint8_t* jeSite = sym.allowShotDuringBombAddr + 7;
    if (jeSite[0] == 0x74 && jeSite[1] == 0x16) {
        rt.allowShotOpAddr = jeSite;
        rt.allowShotApplied = false;
        if (g_config.allowShotDuringBomb) {
            SetAllowShotDuringBombPatchState(simIdx, true);
            if (rt.allowShotApplied) {
                WriteLog("[TH06NCMod] OK [%s]: Prepared shooting-during-bomb patch (RVA 0x%zx).",
                         sym.simName,
                         static_cast<size_t>(jeSite - sym.imageBase));
            }
        }
    }
}

void InitPower255PatchesForSim(int simIdx) {
    const GameSymbols& sym = g_simSyms[simIdx];
    Power255PatchState& p255 = g_simRt[simIdx].p255;
    p255 = Power255PatchState{};

    if (!sym.enemyDropPower128Addr || !sym.guiPowerCmp1Addr || !sym.guiPowerCmp2Addr ||
        !sym.itemMgrCapAddr[0] || !sym.itemMgrCapAddr[1] ||
        !sym.itemMgrCapAddr[2] || !sym.itemMgrCapAddr[3]) {
        if (g_config.unlockPower255) {
            WriteLog("[TH06NCMod] WARN [%s]: One or more Power 255 patch sites not found; keeping vanilla 128 cap.", sym.simName);
        }
        return;
    }

    // Determine exact 4-byte comparison patch for GuiPowerCmp1:
    //   v1.10+: 66 45 3B CF (cmp r9w, r15w) -> 41 80 F9 FF (cmp r9b, 0xFF)
    //   legacy: 66 41 3B C7 (cmp ax, r15w)  -> 66 3D FF 00 (cmp ax, 0x00FF)
    uint8_t* cmp1Addr = sym.guiPowerCmp1Addr + sym.guiPowerCmp1Off;
    static constexpr uint8_t kCmpR9wR15w[4] = {0x66, 0x45, 0x3B, 0xCF};
    static constexpr uint8_t kCmpR9b255[4] = {0x41, 0x80, 0xF9, 0xFF};
    static constexpr uint8_t kCmpAxR15w[4] = {0x66, 0x41, 0x3B, 0xC7};
    static constexpr uint8_t kCmpAx255[4] = {0x66, 0x3D, 0xFF, 0x00};
    if (std::memcmp(cmp1Addr, kCmpR9wR15w, 4) == 0) {
        std::memcpy(p255.origGuiCmp1Bytes, kCmpR9wR15w, 4);
        std::memcpy(p255.newGuiCmp1Bytes, kCmpR9b255, 4);
    } else if (std::memcmp(cmp1Addr, kCmpAxR15w, 4) == 0) {
        std::memcpy(p255.origGuiCmp1Bytes, kCmpAxR15w, 4);
        std::memcpy(p255.newGuiCmp1Bytes, kCmpAx255, 4);
    } else {
        WriteLog("[TH06NCMod] WARN [%s]: GuiPowerCmp1 instruction mismatch; keeping vanilla 128 cap.", sym.simName);
        return;
    }

    // Dynamically locate Gui::OnDraw movss xmm8, [rip+disp32] (1/128) within [guiPowerCmp1Addr, +0x60)
    static constexpr uint8_t kMovssXmm8[5] = {0xF3, 0x44, 0x0F, 0x10, 0x05};
    uint8_t* movssInsn = nullptr;
    int32_t disp = 0;
    uint8_t* inv128Addr = nullptr;
    uint8_t* inv256Addr = nullptr;
    for (size_t off = 0x10; off + 9 <= 0x60; ++off) {
        uint8_t* cand = sym.guiPowerCmp1Addr + off;
        if (std::memcmp(cand, kMovssXmm8, sizeof(kMovssXmm8)) == 0) {
            int32_t d = 0;
            std::memcpy(&d, cand + 5, sizeof(d));
            uint8_t* f128Addr = cand + 9 + d;
            uint8_t* f256Addr = f128Addr - 8;
            float v128 = 0.0f;
            float v256 = 0.0f;
            std::memcpy(&v128, f128Addr, sizeof(v128));
            std::memcpy(&v256, f256Addr, sizeof(v256));
            if (std::fabs(v128 - (1.0f / 128.0f)) <= 1e-7f &&
                std::fabs(v256 - (1.0f / 256.0f)) <= 1e-7f) {
                movssInsn = cand;
                disp = d;
                inv128Addr = f128Addr;
                inv256Addr = f256Addr;
                break;
            }
        }
    }
    if (!movssInsn || !inv128Addr || !inv256Addr) {
        WriteLog("[TH06NCMod] WARN [%s]: Gui power bar 1/128 -> 1/256 scale site mismatch; keeping vanilla 128 cap.", sym.simName);
        return;
    }

    p255.enemyDropImmAddr = sym.enemyDropPower128Addr + 1;
    for (int i = 0; i < 4; ++i) {
        p255.itemCapImmAddr[i] = sym.itemMgrCapAddr[i] + 1;
    }
    p255.guiCmp1Addr = cmp1Addr;
    p255.guiCmp2Addr = sym.guiPowerCmp2Addr + 7;
    p255.guiInvDispAddr = movssInsn + 5;
    p255.origGuiInvDisp = disp;

    // Optional verification of ItemManager g_PowerLevelThresholds:
    // Vanilla:  {8, 16, 32, 48, 64, 80, 96, 128, 999, 1, 0}
    // Extended: {8, 16, 32, 48, 64, 80, 96, 128, 190, 255, 999} so 128/190 play PowerUp+SFX and 255 plays FullPower+PowerUp+SFX
    if (sym.powerLevelTableAddr) {
        static constexpr int32_t kExpectedVanilla[11] = {8, 16, 32, 48, 64, 80, 96, 128, 999, 1, 0};
        if (std::memcmp(sym.powerLevelTableAddr, kExpectedVanilla, sizeof(kExpectedVanilla)) == 0) {
            p255.powerLevelTailAddr = sym.powerLevelTableAddr + 8;
        } else {
            WriteLog("[TH06NCMod] WARN [%s]: PowerUp threshold table mismatch; keeping vanilla table.", sym.simName);
        }
    }

    // Optional PowerUp SFX (0x1F) full-queue priority patch:
    // When all 3 per-frame SFX slots are occupied by rapid shot/hit/bullet sounds,
    // overwrite slot[2] instead of silently dropping se_powerup.
    if (sym.itemMgrSmallPwrSfxFallbackAddr && sym.itemMgrSmallPwrSfxWriteAddr) {
        const ptrdiff_t smallRel = sym.itemMgrSmallPwrSfxWriteAddr - (sym.itemMgrSmallPwrSfxFallbackAddr + 5);
        if (smallRel >= -128 && smallRel <= 127) {
            p255.smallPwrSfxFallbackAddr = sym.itemMgrSmallPwrSfxFallbackAddr;
            std::memcpy(p255.origSmallPwrSfxBytes, p255.smallPwrSfxFallbackAddr, 5);
            p255.extSmallPwrSfxBytes[0] = 0x48;  // dec rax (3 -> 2)
            p255.extSmallPwrSfxBytes[1] = 0xFF;
            p255.extSmallPwrSfxBytes[2] = 0xC8;
            p255.extSmallPwrSfxBytes[3] = 0xEB;  // jmp short writeAddr
            p255.extSmallPwrSfxBytes[4] = static_cast<uint8_t>(static_cast<int8_t>(smallRel));
        }
    }
    if (sym.itemMgrBigPwrSfxFallbackAddr && sym.itemMgrSmallPwrSfxWriteAddr) {
        const ptrdiff_t bigRel = sym.itemMgrSmallPwrSfxWriteAddr - (sym.itemMgrBigPwrSfxFallbackAddr + 8);
        if (bigRel >= INT32_MIN && bigRel <= INT32_MAX) {
            p255.bigPwrSfxFallbackAddr = sym.itemMgrBigPwrSfxFallbackAddr;
            std::memcpy(p255.origBigPwrSfxBytes, p255.bigPwrSfxFallbackAddr, 8);
            p255.extBigPwrSfxBytes[0] = 0x48;  // dec rax (3 -> 2)
            p255.extBigPwrSfxBytes[1] = 0xFF;
            p255.extBigPwrSfxBytes[2] = 0xC8;
            p255.extBigPwrSfxBytes[3] = 0xE9;  // jmp rel32 writeAddr
            const int32_t bigRel32 = static_cast<int32_t>(bigRel);
            std::memcpy(p255.extBigPwrSfxBytes + 4, &bigRel32, sizeof(bigRel32));
        }
    }

    p255.ready = true;
    p255.applied = false;

    if (g_config.unlockPower255) {
        SetPower255PatchState(simIdx, true);
        if (p255.applied) {
            WriteLog("[TH06NCMod] OK [%s]: Unlocked Power cap to 255 (ItemMgr x4, EnemyDrop, Gui MAX x2, Gui gauge 1/256 @ RVA 0x%zx, PowerUpTbl 128/190/255=%d, SfxPrio=%d).",
                     sym.simName,
                     static_cast<size_t>(inv256Addr - sym.imageBase),
                     p255.powerLevelTailAddr ? 1 : 0,
                     (p255.smallPwrSfxFallbackAddr && p255.bigPwrSfxFallbackAddr) ? 1 : 0);
        }
    }
}

}  // namespace

int GetCurrentOrbCountPerWeapon() {
    if (!g_config.enableOrbEvolution || !g_sym.gPower) {
        return 2;
    }
    const uint16_t pwr = *g_sym.gPower;
    if (pwr >= 255) {
        return 4;  // Square formation (4 inner + 4 outer = 8 orbs)
    }
    if (pwr >= 190) {
        return 3;  // Equilateral triangle formation (3 inner + 3 outer = 6 orbs)
    }
    return 2;  // Classic 2-orb / 4-orb dual-wing formation
}

int CountActiveBullets(const uint8_t* player) {
    int active = 0;
    const uint8_t* b = player + PlayerOff::kBullets;
    for (int i = 0; i < BulletOff::kCount; ++i, b += BulletOff::kStride) {
        if (*reinterpret_cast<const uint16_t*>(b + BulletOff::kState) != 0) {
            ++active;
        }
    }
    return active;
}

void ResetPrimaryVolleyDecision() {
    g_primaryVolleyDecided = false;
}

bool ShouldAllowPrimaryShotThisFrame(
    const uint8_t* player,
    int fireTimer,
    int halfAt,
    int thirdAt,
    int pauseAt) {
    if (!g_primaryVolleyDecided) {
        const int active = CountActiveBullets(player);
        if (active >= pauseAt) {
            g_allowPrimaryThisFrame = false;
        } else if (active >= thirdAt) {
            g_allowPrimaryThisFrame = (fireTimer % 15) == 0;
        } else if (active >= halfAt) {
            g_allowPrimaryThisFrame = (fireTimer % 10) == 0;
        } else {
            g_allowPrimaryThisFrame = true;
        }
        g_primaryVolleyDecided = true;
    }
    return g_allowPrimaryThisFrame;
}

void ComputeCurrentOrbPositions(const uint8_t* player, bool dualMode) {
    const Vec3 playerPos = *reinterpret_cast<const Vec3*>(player + PlayerOff::kPos);
    const int nOrbs = GetCurrentOrbCountPerWeapon();

    if (nOrbs <= 2) {
        // Classic 2-orb / 4-orb wing formation (Power < 190 or EnableOrbEvolution == 0)
        const Vec3 nativeLeft = *reinterpret_cast<const Vec3*>(player + PlayerOff::kOrbsPos0);
        const Vec3 nativeRight = *reinterpret_cast<const Vec3*>(player + PlayerOff::kOrbsPos1);

        g_innerOrbsPos[0] = nativeLeft;
        g_innerOrbsPos[1] = nativeRight;

        if (dualMode) {
            const float baseDx = nativeRight.x - playerPos.x;  // 24.0 -> 8.0
            const float baseDy = nativeRight.y - playerPos.y;  //  0.0 -> -32.0
            const float tQuad = std::clamp((24.0f - baseDx) / 16.0f, 0.0f, 1.0f);
            const float tLin = std::clamp(-baseDy / 32.0f, 0.0f, 1.0f);

            const float outerDx = 42.0f - 18.0f * tQuad;
            const float outerDy = 8.0f - 26.0f * tLin;

            g_outerOrbsPos[0] = Vec3{playerPos.x - outerDx, playerPos.y + outerDy, playerPos.z};
            g_outerOrbsPos[1] = Vec3{playerPos.x + outerDx, playerPos.y + outerDy, playerPos.z};
        } else {
            g_outerOrbsPos[0] = nativeLeft;
            g_outerOrbsPos[1] = nativeRight;
        }
        return;
    }

    // Rotating Equilateral Triangle (N=3, Power >= 190) or Square (N=4, Power >= 255)
    const float rInner = 28.0f - 12.0f * g_focusInterp;  // 28px -> 16px focused
    const float rOuter = 48.0f - 18.0f * g_focusInterp;  // 48px -> 30px focused
    const float step = kTwoPi / static_cast<float>(nOrbs);
    const float outerOrbit = g_config.outerOrbCounterRotate ? -g_orbOrbitAngle : g_orbOrbitAngle;

    for (int k = 0; k < nOrbs; ++k) {
        const float angIn = -kHalfPi + g_orbOrbitAngle + step * static_cast<float>(k);
        const Vec3 inPos{
            playerPos.x + std::cos(angIn) * rInner,
            playerPos.y + std::sin(angIn) * rInner,
            playerPos.z,
        };
        g_innerOrbsPos[k] = inPos;

        if (dualMode) {
            const float angOut = -kHalfPi + outerOrbit + step * static_cast<float>(k);
            g_outerOrbsPos[k] = Vec3{
                playerPos.x + std::cos(angOut) * rOuter,
                playerPos.y + std::sin(angOut) * rOuter,
                playerPos.z,
            };
        } else {
            g_outerOrbsPos[k] = inPos;
        }
    }
}

const Vec3* GetInnerOrbPositions() {
    return g_innerOrbsPos;
}

const Vec3* GetOuterOrbPositions() {
    return g_outerOrbsPos;
}

bool InstallGameplayMod() {
    if (g_simCount <= 0) {
        WriteLog("[TH06NCMod] ERROR: No simulation engine resolved.");
        return false;
    }

    for (int i = 0; i < g_simCount; ++i) {
        g_simRt[i] = SimPatchRuntime{};
        InitMissileHomingPatchForSim(i);
        InitReimuHomingSpeedPatchForSim(i);
        InitAllowShotDuringBombPatchForSim(i);
        InitPower255PatchesForSim(i);

        void* tramp = InstallDetour15(
            g_simSyms[i].playerRegisterChainAddr,
            reinterpret_cast<void*>(kSimRegHooks[i]));
        if (!tramp) {
            WriteLog("[TH06NCMod] ERROR [%s]: Failed to hook Player::RegisterChain.", g_simSyms[i].simName);
            if (i == 0) {
                return false;
            }
            continue;
        }
        g_simRt[i].origRegisterChain = reinterpret_cast<PlayerRegisterChainFn>(tramp);
        WriteLog("[TH06NCMod] OK [%s 0x%04X]: Hooked Player::RegisterChain @ RVA 0x%zx.",
                 g_simSyms[i].simName,
                 static_cast<unsigned>(g_simSyms[i].simVersion),
                 static_cast<size_t>(g_simSyms[i].playerRegisterChainAddr - g_simSyms[i].imageBase));
    }

    if (g_simSyms[0].replayRegisterChainAddr) {
        void* replayTramp = InstallDetour15(
            g_simSyms[0].replayRegisterChainAddr,
            reinterpret_cast<void*>(&Hook_ReplayRegisterChain));
        if (replayTramp) {
            g_origReplayRegisterChain = reinterpret_cast<ReplayRegisterChainFn>(replayTramp);
            WriteLog("[TH06NCMod] OK: Hooked ReplayManager::RegisterChain @ RVA 0x%zx (legacy 256P->255P playback rescue across %d sims).",
                     static_cast<size_t>(g_simSyms[0].replayRegisterChainAddr - g_simSyms[0].imageBase),
                     g_simCount);
        } else {
            WriteLog("[TH06NCMod] WARN: Failed to hook ReplayManager::RegisterChain.");
        }
    }
    return true;
}

}  // namespace th06mod
