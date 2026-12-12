#include "mod_common.h"

#include <cstring>

namespace th06mod {

namespace {

constexpr int kReimuPowerLevels = 11;          // 0..8 (<8..189), 9 (190..254), 10 (>=255)
constexpr int kReimuMaxBulletsPerLevel = 48;   // max: 8 needles + 18 homing + 5 primary = 31
constexpr float kHalfPi = 1.57079632679489661923f;
constexpr float kHomingTwinSpread = 0.12f;     // +/-0.12 rad symmetric twin spread for 2x homing
constexpr float kReimuNeedleSpeed = 26.0f;     // faster needles (vanilla 22.0) reduce pool dwell time

// Reimu primary overflow thresholds (relaxed from Marisa's 52/64/72 after dead-spark reclaim)
constexpr int kReimuPrimaryHalfAt = 66;
constexpr int kReimuPrimaryThirdAt = 72;
constexpr int kReimuPrimaryPauseAt = 76;

enum class ReimuOrbGroup : uint8_t {
    Primary = 0,
    Needle = 1,
    Homing = 2,
};

struct ReimuBulletMeta {
    ReimuOrbGroup group = ReimuOrbGroup::Primary;
    uint8_t orbSlot = 0;  // 0..3 vertex index within its ring
};

// Dynamic merged shot tables (11 power levels each for Reimu A and Reimu B)
// Order inside every level: Needles -> Homing -> Primary
CharacterPowerData g_reimuTableA[kReimuPowerLevels] = {};
CharacterPowerData g_reimuTableB[kReimuPowerLevels] = {};
CharacterPowerBulletData g_reimuBulletsA[kReimuPowerLevels][kReimuMaxBulletsPerLevel] = {};
CharacterPowerBulletData g_reimuBulletsB[kReimuPowerLevels][kReimuMaxBulletsPerLevel] = {};
ReimuBulletMeta g_reimuMetaA[kReimuPowerLevels][kReimuMaxBulletsPerLevel] = {};
ReimuBulletMeta g_reimuMetaB[kReimuPowerLevels][kReimuMaxBulletsPerLevel] = {};

bool g_reimuTablesBuilt = false;
const CharacterPowerData* g_reimuTablesSourceA = nullptr;
bool g_reimuTablesNeedles = false;
bool g_reimuTablesHoming = false;
bool g_reimuTablesDoubleHoming = false;
bool g_reimuTablesFastHoming = false;
float g_reimuTablesPrimaryMult = 1.0f;
bool g_reimuTablesOrbEvo = false;

// Per-slot age counter for dead state==2 hit-spark animations (type 0/1 only)
uint8_t g_reimuSparkAge[BulletOff::kCount] = {};

// Dual Reimu Bomb (Dream Seal / Reimu-B 140f + Fantasy Seal / Reimu-A 300f simultaneous)
struct ReimuDualBombState {
    bool dreamActive = false;
    bool fantasyActive = false;
    int32_t dreamPrevTimer = -999;
    int32_t dreamTimer = 0;
    int32_t dreamDuration = 140;
    int32_t fantasyPrevTimer = -999;
    int32_t fantasyTimer = 0;
    int32_t fantasyDuration = 300;
    AnmVmBuf dreamSprites[4] = {};
    Vec3 dreamPos[4] = {};
};
ReimuDualBombState g_reimuDualBomb{};

// Relocated slots for Dream Seal (4 hitboxes/projectiles: slots 9..12, avoiding Reimu-A's 1..7 and frame-0 proj[8])
constexpr size_t kDreamRelocSlotBase = 9;
constexpr size_t kDreamRelocSlotCount = 4;

void AppendReimuBullet(
    CharacterPowerBulletData outBullets[kReimuMaxBulletsPerLevel],
    ReimuBulletMeta outMeta[kReimuMaxBulletsPerLevel],
    int& dst,
    const CharacterPowerBulletData& b,
    const ReimuBulletMeta& meta) {
    if (dst < kReimuMaxBulletsPerLevel) {
        outBullets[dst] = b;
        outMeta[dst] = meta;
        ++dst;
    }
}

void AppendHomingEntry(
    CharacterPowerBulletData outBullets[kReimuMaxBulletsPerLevel],
    ReimuBulletMeta outMeta[kReimuMaxBulletsPerLevel],
    int& dst,
    const CharacterPowerBulletData& b,
    uint8_t orbSlot) {
    const ReimuBulletMeta meta{ReimuOrbGroup::Homing, orbSlot};
    if (g_config.reimuDoubleHoming) {
        CharacterPowerBulletData bLeft = b;
        CharacterPowerBulletData bRight = b;
        bLeft.angle = b.angle - kHomingTwinSpread;
        bRight.angle = b.angle + kHomingTwinSpread;
        bRight.soundIdx = -1;
        AppendReimuBullet(outBullets, outMeta, dst, bLeft, meta);
        AppendReimuBullet(outBullets, outMeta, dst, bRight, meta);
    } else {
        AppendReimuBullet(outBullets, outMeta, dst, b, meta);
    }
}

void BuildOneReimuTable(
    const CharacterPowerData* mainTable,
    CharacterPowerData outTable[kReimuPowerLevels],
    CharacterPowerBulletData outBullets[kReimuPowerLevels][kReimuMaxBulletsPerLevel],
    ReimuBulletMeta outMeta[kReimuPowerLevels][kReimuMaxBulletsPerLevel]) {
    const CharacterPowerData* tabA = g_sym.reimuAPowerTable;
    const CharacterPowerData* tabB = g_sym.reimuBPowerTable;

    // Locate max-tier (lvl 8) needle and homing templates from vanilla Reimu tables
    CharacterPowerBulletData needleTmpl{};
    bool hasNeedleTmpl = false;
    for (int i = 0; i < tabB[8].numBullets; ++i) {
        const CharacterPowerBulletData& b = tabB[8].bullets[i];
        if (b.bulletType == 0 && b.option >= 1) {
            needleTmpl = b;
            hasNeedleTmpl = true;
            break;
        }
    }

    CharacterPowerBulletData homingTmpl{};
    bool hasHomingTmpl = false;
    for (int i = 0; i < tabA[8].numBullets; ++i) {
        const CharacterPowerBulletData& b = tabA[8].bullets[i];
        if (b.bulletType == 1) {
            homingTmpl = b;
            hasHomingTmpl = true;
            break;
        }
    }

    const float homingSpd = g_config.reimuFastHoming ? 14.0f : 10.0f;

    for (int lvl = 0; lvl < kReimuPowerLevels; ++lvl) {
        int dst = 0;
        const int srcLvl = (lvl < 9) ? lvl : 8;

        // Priority 1: Reimu-B Persuasion Needles (type == 0, option >= 1), speed boosted 22 -> 26 px/f
        if (g_config.reimuEnableNeedles) {
            if (lvl < 8) {
                const int cntB = tabB[srcLvl].numBullets;
                for (int i = 0; i < cntB; ++i) {
                    CharacterPowerBulletData nb = tabB[srcLvl].bullets[i];
                    if (nb.bulletType == 0 && nb.option >= 1) {
                        nb.speed = kReimuNeedleSpeed;
                        const uint8_t slot = static_cast<uint8_t>(nb.option - 1);
                        AppendReimuBullet(outBullets[lvl], outMeta[lvl], dst, nb, ReimuBulletMeta{ReimuOrbGroup::Needle, slot});
                    }
                }
            } else if (hasNeedleTmpl) {
                // Consolidated high-density dual-stream needles per orb (cleanly dividing 30f):
                //   lvl 8 (2 orbs, 128..189P): w=(5,0)+(5,2),  dmg=21 -> 24 needles/30f (1,008 DPS)
                //   lvl 9 (3 orbs, 190..254P): w=(5,0)+(10,2), dmg=24 -> 27 needles/30f (1,296 DPS)
                //   lvl 10 (4 orbs, >=255P):   w=(5,0)+(10,2), dmg=24 -> 36 needles/30f (1,728 DPS)
                const int nOrbs = (lvl == 8) ? 2 : ((lvl == 9) ? 3 : 4);
                const int16_t streamWait[2] = {5, static_cast<int16_t>((lvl == 8) ? 5 : 10)};
                static constexpr int16_t kStreamOff[2] = {0, 2};
                const float offX = (lvl == 8) ? 10.0f : 8.0f;
                const float streamOffX[2] = {offX, -offX};
                const uint16_t streamDmg = (lvl == 8) ? 21u : 24u;

                for (int s = 0; s < 2; ++s) {
                    for (int k = 0; k < nOrbs; ++k) {
                        CharacterPowerBulletData nb = needleTmpl;
                        nb.waitBetweenShots = streamWait[s];
                        nb.waitBetweenShots2 = kStreamOff[s];
                        nb.offsetX = streamOffX[s];
                        nb.offsetY = -16.0f;
                        nb.speed = kReimuNeedleSpeed;
                        nb.damage = streamDmg;
                        nb.option = (k == 1) ? 2 : 1;  // valid native option; redirected to inner orb k when nOrbs >= 3
                        nb.soundIdx = (s == 0 && k == 0) ? 0 : -1;
                        AppendReimuBullet(outBullets[lvl], outMeta[lvl], dst, nb,
                                          ReimuBulletMeta{ReimuOrbGroup::Needle, static_cast<uint8_t>(k)});
                    }
                }
            }
        }

        // Priority 2: Reimu-A Homing Amulets (type == 1), optionally doubled (2x), speed 14 px/f when FastHoming enabled
        if (g_config.reimuEnableHoming) {
            if (lvl < 8) {
                const int cntA = tabA[srcLvl].numBullets;
                for (int i = 0; i < cntA; ++i) {
                    CharacterPowerBulletData hb = tabA[srcLvl].bullets[i];
                    if (hb.bulletType == 1) {
                        hb.speed = homingSpd;
                        const uint8_t slot = (hb.option >= 1) ? static_cast<uint8_t>(hb.option - 1) : 0;
                        AppendHomingEntry(outBullets[lvl], outMeta[lvl], dst, hb, slot);
                    }
                }
            } else if (hasHomingTmpl) {
                if (lvl == 8) {
                    // lvl 8 (2 orbs): 4 evenly-spaced w=15 streams/orb (off 0/4/8/11, avg dmg 12)
                    //   -> 32 doubled amulets/30f (768 DPS), eliminating vanilla w=16 frame-boundary spike
                    static constexpr int16_t kHOff8[4] = {0, 4, 8, 11};
                    static constexpr uint16_t kHDmg8[4] = {13u, 12u, 11u, 12u};
                    static constexpr float kHAngL[4] = {
                        -1.91986215f, -2.26892805f, -2.61799407f, -2.96705961f};
                    static constexpr float kHAngR[4] = {
                        -1.22173059f, -0.87266463f, -0.52359879f, -0.17453291f};
                    for (int s = 0; s < 4; ++s) {
                        for (int k = 0; k < 2; ++k) {
                            CharacterPowerBulletData hb = homingTmpl;
                            hb.waitBetweenShots = 15;
                            hb.waitBetweenShots2 = kHOff8[s];
                            hb.offsetX = 0.0f;
                            hb.offsetY = 0.0f;
                            hb.angle = (k == 0) ? kHAngL[s] : kHAngR[s];
                            hb.speed = homingSpd;
                            hb.damage = kHDmg8[s];
                            hb.option = (k == 1) ? 2 : 1;
                            hb.soundIdx = -1;
                            AppendHomingEntry(outBullets[lvl], outMeta[lvl], dst, hb, static_cast<uint8_t>(k));
                        }
                    }
                } else if (lvl == 9) {
                    // lvl 9 (3 orbs): 3 streams/orb (w=15, off=0/5/10, dmg=15) -> 36 doubled amulets/30f (1,080 DPS)
                    static constexpr int16_t kHWait[3] = {15, 15, 15};
                    static constexpr int16_t kHOff[3] = {0, 5, 10};
                    static constexpr float kHAng[3] = {-kHalfPi - 0.45f, -kHalfPi, -kHalfPi + 0.45f};
                    for (int s = 0; s < 3; ++s) {
                        for (int k = 0; k < 3; ++k) {
                            CharacterPowerBulletData hb = homingTmpl;
                            hb.waitBetweenShots = kHWait[s];
                            hb.waitBetweenShots2 = kHOff[s];
                            hb.offsetX = 0.0f;
                            hb.offsetY = 0.0f;
                            hb.angle = kHAng[s];
                            hb.speed = homingSpd;
                            hb.damage = 15u;
                            hb.option = (k == 1) ? 2 : 1;
                            hb.soundIdx = -1;
                            AppendHomingEntry(outBullets[lvl], outMeta[lvl], dst, hb, static_cast<uint8_t>(k));
                        }
                    }
                } else {
                    // lvl 10 (4 orbs): 2 phase-staggered streams/orb (w=10 off=0, w=15 off=7, dmg=18)
                    //   -> 40 doubled amulets/30f (1,440 DPS) with zero frame overlap between streams
                    static constexpr int16_t kHWait[2] = {10, 15};
                    static constexpr int16_t kHOff[2] = {0, 7};
                    static constexpr float kHAng[2] = {-kHalfPi - 0.35f, -kHalfPi + 0.35f};
                    for (int s = 0; s < 2; ++s) {
                        for (int k = 0; k < 4; ++k) {
                            CharacterPowerBulletData hb = homingTmpl;
                            hb.waitBetweenShots = kHWait[s];
                            hb.waitBetweenShots2 = kHOff[s];
                            hb.offsetX = 0.0f;
                            hb.offsetY = 0.0f;
                            hb.angle = kHAng[s];
                            hb.speed = homingSpd;
                            hb.damage = 18u;
                            hb.option = (k == 1) ? 2 : 1;
                            hb.soundIdx = -1;
                            AppendHomingEntry(outBullets[lvl], outMeta[lvl], dst, hb, static_cast<uint8_t>(k));
                        }
                    }
                }
            }
        }

        // Priority 3: Primary shot (type == 0, option == 0), speed scaled by PrimarySpeedMultiplier (default 1.5x)
        const int mainCnt = mainTable[srcLvl].numBullets;
        for (int i = 0; i < mainCnt; ++i) {
            CharacterPowerBulletData b = mainTable[srcLvl].bullets[i];
            if (b.bulletType == 0 && b.option == 0) {
                b.speed *= g_config.reimuPrimarySpeedMult;
                AppendReimuBullet(outBullets[lvl], outMeta[lvl], dst, b, ReimuBulletMeta{ReimuOrbGroup::Primary, 0});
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

void ClearRelocatedDreamSlots(uint8_t* player) {
    std::memset(player + PlayerOff::kBombRegionPos + kDreamRelocSlotBase * sizeof(Vec3), 0, kDreamRelocSlotCount * sizeof(Vec3));
    std::memset(player + PlayerOff::kBombRegionSize + kDreamRelocSlotBase * sizeof(Vec3), 0, kDreamRelocSlotCount * sizeof(Vec3));
    std::memset(player + PlayerOff::kBombRegionDamage + kDreamRelocSlotBase * sizeof(int32_t), 0, kDreamRelocSlotCount * sizeof(int32_t));
    std::memset(player + PlayerOff::kBombRegionTotalDmg + kDreamRelocSlotBase * sizeof(int32_t), 0, kDreamRelocSlotCount * sizeof(int32_t));
    std::memset(player + PlayerOff::kBombProjectiles + kDreamRelocSlotBase * 16, 0, kDreamRelocSlotCount * 16);
}

// Simultaneous Dream Seal (Reimu-B, 140f, relocated to slots 9..12) + Fantasy Seal (Reimu-A, 300f, native slots 1..7 + proj[8])
void __fastcall Hook_DualReimuBombCalc(uint8_t* player) {
    const int32_t inPrev = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombPrevTimer);
    const int32_t inCur = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombTimer);

    if (inCur == 0 && inPrev == -999) {
        g_reimuDualBomb = ReimuDualBombState{};
        g_reimuDualBomb.dreamActive = true;
        g_reimuDualBomb.fantasyActive = true;
        g_reimuDualBomb.dreamPrevTimer = -999;
        g_reimuDualBomb.dreamTimer = 0;
        g_reimuDualBomb.dreamDuration = 999;
        g_reimuDualBomb.fantasyPrevTimer = -999;
        g_reimuDualBomb.fantasyTimer = 0;
        g_reimuDualBomb.fantasyDuration = 999;
        ClearRelocatedDreamSlots(player);
    }

    // Step A: Run Reimu-B Dream Seal (140f) via context swap of sprites[0..3] & pos[0..3], relocating hitboxes to slots 9..12
    if (g_reimuDualBomb.dreamActive) {
        AnmVmBuf savedSprites[4];
        Vec3 savedPos[4];
        Vec3 savedRegPos[4];
        Vec3 savedRegSize[4];
        int32_t savedRegDmg[4];
        int32_t savedRegTotalDmg[4];
        uint8_t savedProj[4 * 16];

        std::memcpy(savedSprites, player + PlayerOff::kBombSprites, sizeof(savedSprites));
        std::memcpy(savedPos, player + PlayerOff::kBombPosArray, sizeof(savedPos));
        std::memcpy(savedRegPos, player + PlayerOff::kBombRegionPos, sizeof(savedRegPos));
        std::memcpy(savedRegSize, player + PlayerOff::kBombRegionSize, sizeof(savedRegSize));
        std::memcpy(savedRegDmg, player + PlayerOff::kBombRegionDamage, sizeof(savedRegDmg));
        std::memcpy(savedRegTotalDmg, player + PlayerOff::kBombRegionTotalDmg, sizeof(savedRegTotalDmg));
        std::memcpy(savedProj, player + PlayerOff::kBombProjectiles, sizeof(savedProj));

        // Load previous Dream Seal relocated regions (9..12) into 0..3
        std::memcpy(player + PlayerOff::kBombRegionPos,
                    player + PlayerOff::kBombRegionPos + kDreamRelocSlotBase * sizeof(Vec3), sizeof(savedRegPos));
        std::memcpy(player + PlayerOff::kBombRegionSize,
                    player + PlayerOff::kBombRegionSize + kDreamRelocSlotBase * sizeof(Vec3), sizeof(savedRegSize));
        std::memcpy(player + PlayerOff::kBombRegionDamage,
                    player + PlayerOff::kBombRegionDamage + kDreamRelocSlotBase * sizeof(int32_t), sizeof(savedRegDmg));
        std::memcpy(player + PlayerOff::kBombRegionTotalDmg,
                    player + PlayerOff::kBombRegionTotalDmg + kDreamRelocSlotBase * sizeof(int32_t), sizeof(savedRegTotalDmg));
        std::memcpy(player + PlayerOff::kBombProjectiles,
                    player + PlayerOff::kBombProjectiles + kDreamRelocSlotBase * 16, sizeof(savedProj));

        std::memcpy(player + PlayerOff::kBombSprites, g_reimuDualBomb.dreamSprites, sizeof(g_reimuDualBomb.dreamSprites));
        std::memcpy(player + PlayerOff::kBombPosArray, g_reimuDualBomb.dreamPos, sizeof(g_reimuDualBomb.dreamPos));
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombPrevTimer) = g_reimuDualBomb.dreamPrevTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombTimer) = g_reimuDualBomb.dreamTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombDuration) = g_reimuDualBomb.dreamDuration;

        uint8_t* guiObj = (g_sym.gGuiPtr && *g_sym.gGuiPtr) ? *g_sym.gGuiPtr : nullptr;
        const uint16_t savedGuiFade = guiObj ? *reinterpret_cast<const uint16_t*>(guiObj + 0x7A2) : 0;

        g_sym.bombReimuBCalc(player);

        g_reimuDualBomb.dreamPrevTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombPrevTimer);
        g_reimuDualBomb.dreamTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombTimer);
        g_reimuDualBomb.dreamDuration = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombDuration);
        std::memcpy(g_reimuDualBomb.dreamSprites, player + PlayerOff::kBombSprites, sizeof(g_reimuDualBomb.dreamSprites));
        std::memcpy(g_reimuDualBomb.dreamPos, player + PlayerOff::kBombPosArray, sizeof(g_reimuDualBomb.dreamPos));

        if (*reinterpret_cast<const uint8_t*>(player + PlayerOff::kBombIsInUse) == 0) {
            g_reimuDualBomb.dreamActive = false;
            ClearRelocatedDreamSlots(player);
            if (g_reimuDualBomb.fantasyActive) {
                *reinterpret_cast<uint8_t*>(player + PlayerOff::kBombIsInUse) = 1;
                if (guiObj) {
                    *reinterpret_cast<uint16_t*>(guiObj + 0x7A2) = savedGuiFade;
                }
            }
        } else {
            // Relocate active Dream Seal regions 0..3 -> 9..12
            std::memcpy(player + PlayerOff::kBombRegionPos + kDreamRelocSlotBase * sizeof(Vec3),
                        player + PlayerOff::kBombRegionPos, sizeof(savedRegPos));
            std::memcpy(player + PlayerOff::kBombRegionSize + kDreamRelocSlotBase * sizeof(Vec3),
                        player + PlayerOff::kBombRegionSize, sizeof(savedRegSize));
            std::memcpy(player + PlayerOff::kBombRegionDamage + kDreamRelocSlotBase * sizeof(int32_t),
                        player + PlayerOff::kBombRegionDamage, sizeof(savedRegDmg));
            std::memcpy(player + PlayerOff::kBombRegionTotalDmg + kDreamRelocSlotBase * sizeof(int32_t),
                        player + PlayerOff::kBombRegionTotalDmg, sizeof(savedRegTotalDmg));
            std::memcpy(player + PlayerOff::kBombProjectiles + kDreamRelocSlotBase * 16,
                        player + PlayerOff::kBombProjectiles, sizeof(savedProj));
        }

        // Restore native slots 0..3 for Reimu-A
        std::memcpy(player + PlayerOff::kBombSprites, savedSprites, sizeof(savedSprites));
        std::memcpy(player + PlayerOff::kBombPosArray, savedPos, sizeof(savedPos));
        std::memcpy(player + PlayerOff::kBombRegionPos, savedRegPos, sizeof(savedRegPos));
        std::memcpy(player + PlayerOff::kBombRegionSize, savedRegSize, sizeof(savedRegSize));
        std::memcpy(player + PlayerOff::kBombRegionDamage, savedRegDmg, sizeof(savedRegDmg));
        std::memcpy(player + PlayerOff::kBombRegionTotalDmg, savedRegTotalDmg, sizeof(savedRegTotalDmg));
        std::memcpy(player + PlayerOff::kBombProjectiles, savedProj, sizeof(savedProj));
    }

    // Step B: Run Reimu-A Fantasy Seal (300f, invuln 360f) natively in slots 1..7 + frame-0 proj[8]
    if (g_reimuDualBomb.fantasyActive) {
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombPrevTimer) = g_reimuDualBomb.fantasyPrevTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombTimer) = g_reimuDualBomb.fantasyTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombDuration) = g_reimuDualBomb.fantasyDuration;

        g_sym.bombReimuACalc(player);

        g_reimuDualBomb.fantasyPrevTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombPrevTimer);
        g_reimuDualBomb.fantasyTimer = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombTimer);
        g_reimuDualBomb.fantasyDuration = *reinterpret_cast<const int32_t*>(player + PlayerOff::kBombDuration);

        if (*reinterpret_cast<const uint8_t*>(player + PlayerOff::kBombIsInUse) == 0) {
            g_reimuDualBomb.fantasyActive = false;
        }
    }

    // Step C: Unify bomb timeline to Fantasy Seal (300f)
    if (g_reimuDualBomb.dreamActive || g_reimuDualBomb.fantasyActive) {
        *reinterpret_cast<uint8_t*>(player + PlayerOff::kBombIsInUse) = 1;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombPrevTimer) = g_reimuDualBomb.fantasyPrevTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombTimer) = g_reimuDualBomb.fantasyTimer;
        *reinterpret_cast<int32_t*>(player + PlayerOff::kBombDuration) = g_reimuDualBomb.fantasyDuration;
    } else {
        *reinterpret_cast<uint8_t*>(player + PlayerOff::kBombIsInUse) = 0;
        ClearRelocatedDreamSlots(player);
    }
}

void __fastcall Hook_DualReimuBombDraw(uint8_t* player) {
    if (g_reimuDualBomb.dreamActive) {
        AnmVmBuf savedSprites[4];
        std::memcpy(savedSprites, player + PlayerOff::kBombSprites, sizeof(savedSprites));
        std::memcpy(player + PlayerOff::kBombSprites, g_reimuDualBomb.dreamSprites, sizeof(g_reimuDualBomb.dreamSprites));

        g_sym.bombReimuBDraw(player);

        std::memcpy(g_reimuDualBomb.dreamSprites, player + PlayerOff::kBombSprites, sizeof(g_reimuDualBomb.dreamSprites));
        std::memcpy(player + PlayerOff::kBombSprites, savedSprites, sizeof(savedSprites));
    }
    if (g_reimuDualBomb.fantasyActive) {
        g_sym.bombReimuADraw(player);
    }
}

}  // namespace

bool IsCurrentReimuTarget() {
    if (!g_sym.gCharacter || !g_sym.gShotType) {
        return false;
    }
    if (*g_sym.gCharacter != 0) {
        return false;  // Not Reimu
    }
    const uint8_t shotType = *g_sym.gShotType;  // 0 = A, 1 = B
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

bool IsReimuDualWeaponMode() {
    return g_config.reimuEnableNeedles && g_config.reimuEnableHoming;
}

bool ReimuHasAnySubWeapon() {
    return g_config.reimuEnableNeedles || g_config.reimuEnableHoming;
}

void ResetReimuRuntimeState() {
    g_reimuDualBomb = ReimuDualBombState{};
    std::memset(g_reimuSparkAge, 0, sizeof(g_reimuSparkAge));
}

void ReclaimReimuDeadHitSparks(uint8_t* player) {
    if (!player || g_config.reimuHitSparkMaxFrames >= 30) {
        return;
    }
    const int maxFrames = g_config.reimuHitSparkMaxFrames;
    uint8_t* bullet = player + PlayerOff::kBullets;
    for (int i = 0; i < BulletOff::kCount; ++i, bullet += BulletOff::kStride) {
        const uint16_t state = *reinterpret_cast<const uint16_t*>(bullet + BulletOff::kState);
        const int16_t type = *reinterpret_cast<const int16_t*>(bullet + BulletOff::kType);
        // Only Reimu bullets (type 0 = primary/needle, type 1 = homing) deal 0 damage in state==2.
        // Never touch type 2 (Marisa AoE missile explosion) or type 3 (laser).
        if (state == 2 && (type == 0 || type == 1)) {
            if (g_reimuSparkAge[i] < 255) {
                ++g_reimuSparkAge[i];
            }
            if (static_cast<int>(g_reimuSparkAge[i]) > maxFrames) {
                *reinterpret_cast<uint16_t*>(bullet + BulletOff::kState) = 0;
                g_reimuSparkAge[i] = 0;
            }
        } else {
            g_reimuSparkAge[i] = 0;
        }
    }
}

void EnsureReimuShotTablesBuilt() {
    if (g_reimuTablesBuilt &&
        g_reimuTablesSourceA == g_sym.reimuAPowerTable &&
        g_reimuTablesNeedles == g_config.reimuEnableNeedles &&
        g_reimuTablesHoming == g_config.reimuEnableHoming &&
        g_reimuTablesDoubleHoming == g_config.reimuDoubleHoming &&
        g_reimuTablesFastHoming == g_config.reimuFastHoming &&
        g_reimuTablesPrimaryMult == g_config.reimuPrimarySpeedMult &&
        g_reimuTablesOrbEvo == g_config.enableOrbEvolution) {
        return;
    }
    BuildOneReimuTable(g_sym.reimuAPowerTable, g_reimuTableA, g_reimuBulletsA, g_reimuMetaA);
    BuildOneReimuTable(g_sym.reimuBPowerTable, g_reimuTableB, g_reimuBulletsB, g_reimuMetaB);
    g_reimuTablesBuilt = true;
    g_reimuTablesSourceA = g_sym.reimuAPowerTable;
    g_reimuTablesNeedles = g_config.reimuEnableNeedles;
    g_reimuTablesHoming = g_config.reimuEnableHoming;
    g_reimuTablesDoubleHoming = g_config.reimuDoubleHoming;
    g_reimuTablesFastHoming = g_config.reimuFastHoming;
    g_reimuTablesPrimaryMult = g_config.reimuPrimarySpeedMult;
    g_reimuTablesOrbEvo = g_config.enableOrbEvolution;
    WriteLog("[TH06NCMod] Built 11-level Reimu shot tables (Needles->Homing->Primary, Needles=%d, Homing=%d, 2xHoming=%d, FastH=%d, PrimSpd=%.2f, OrbEvo=%d): lvl8 A=%d B=%d | lvl9 A=%d B=%d | lvl10 A=%d B=%d.",
             g_config.reimuEnableNeedles ? 1 : 0,
             g_config.reimuEnableHoming ? 1 : 0,
             g_config.reimuDoubleHoming ? 1 : 0,
             g_config.reimuFastHoming ? 1 : 0,
             static_cast<double>(g_config.reimuPrimarySpeedMult),
             g_config.enableOrbEvolution ? 1 : 0,
             g_reimuTableA[8].numBullets, g_reimuTableB[8].numBullets,
             g_reimuTableA[9].numBullets, g_reimuTableB[9].numBullets,
             g_reimuTableA[10].numBullets, g_reimuTableB[10].numBullets);
}

int __fastcall Hook_FireReimuCustom(uint8_t* player, uint8_t* bullet, int bulletIdx, int fireTimer) {
    const CharacterPowerData* table = (*g_sym.gShotType == 0) ? g_reimuTableA : g_reimuTableB;
    const auto* metaTable = (*g_sym.gShotType == 0) ? g_reimuMetaA : g_reimuMetaB;

    const int curPower = static_cast<int>(*g_sym.gPower);
    int lvl = 0;
    while (lvl < kReimuPowerLevels - 1 && curPower >= table[lvl].power) {
        ++lvl;
    }
    const CharacterPowerData& levelData = table[lvl];

    if (bulletIdx == 0) {
        ResetPrimaryVolleyDecision();
    }
    if (bulletIdx < 0 || bulletIdx >= levelData.numBullets) {
        return g_sym.fireSingleBullet(player, bullet, bulletIdx, fireTimer, table);
    }

    const ReimuBulletMeta& meta = metaTable[lvl][bulletIdx];
    const CharacterPowerBulletData& bd = levelData.bullets[bulletIdx];
    const int skipRet = (bulletIdx < levelData.numBullets - 1) ? -1 : -2;

    if (meta.group == ReimuOrbGroup::Primary) {
        if (!ShouldAllowPrimaryShotThisFrame(
                player, fireTimer, kReimuPrimaryHalfAt, kReimuPrimaryThirdAt, kReimuPrimaryPauseAt)) {
            return skipRet;
        }
    }

    const int ret = g_sym.fireSingleBullet(player, bullet, bulletIdx, fireTimer, table);
    if (ret >= 0) {
        const bool dual = IsReimuDualWeaponMode();
        const int nOrbs = GetCurrentOrbCountPerWeapon();
        if (meta.group == ReimuOrbGroup::Needle) {
            if (nOrbs >= 3 && meta.orbSlot < 4) {
                ComputeCurrentOrbPositions(player, dual);
                const Vec3& orb = GetInnerOrbPositions()[meta.orbSlot];
                *reinterpret_cast<float*>(bullet + BulletOff::kPosX) = orb.x + bd.offsetX;
                *reinterpret_cast<float*>(bullet + BulletOff::kPosY) = orb.y + bd.offsetY;
            }
        } else if (meta.group == ReimuOrbGroup::Homing) {
            if ((dual || nOrbs >= 3) && meta.orbSlot < 4) {
                ComputeCurrentOrbPositions(player, dual);
                const Vec3& orb = GetOuterOrbPositions()[meta.orbSlot];
                *reinterpret_cast<float*>(bullet + BulletOff::kPosX) = orb.x + bd.offsetX;
                *reinterpret_cast<float*>(bullet + BulletOff::kPosY) = orb.y + bd.offsetY;
            }
        }
    }
    return ret;
}

void ApplyReimuBombModeToPlayer(uint8_t* player) {
    g_reimuDualBomb = ReimuDualBombState{};
    switch (g_config.reimuBombMode) {
        case ReimuBombMode::FantasySeal:
            *reinterpret_cast<BombCalcFn*>(player + PlayerOff::kBombCalcFn) = g_sym.bombReimuACalc;
            *reinterpret_cast<BombDrawFn*>(player + PlayerOff::kBombDrawFn) = g_sym.bombReimuADraw;
            break;
        case ReimuBombMode::DreamSeal:
            *reinterpret_cast<BombCalcFn*>(player + PlayerOff::kBombCalcFn) = g_sym.bombReimuBCalc;
            *reinterpret_cast<BombDrawFn*>(player + PlayerOff::kBombDrawFn) = g_sym.bombReimuBDraw;
            break;
        case ReimuBombMode::Both:
            *reinterpret_cast<BombCalcFn*>(player + PlayerOff::kBombCalcFn) = &Hook_DualReimuBombCalc;
            *reinterpret_cast<BombDrawFn*>(player + PlayerOff::kBombDrawFn) = &Hook_DualReimuBombDraw;
            break;
        case ReimuBombMode::Default:
        default:
            break;
    }
}

}  // namespace th06mod
