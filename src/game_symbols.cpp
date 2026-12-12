#include "mod_common.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace th06mod {

GameSymbols g_sym{};
GameSymbols g_simSyms[kMaxSims]{};
int g_simCount = 0;
int g_activeSimIdx = 0;

namespace {

bool GetSectionByName(HMODULE mod, const char* secName, uint8_t*& outStart, size_t& outSize) {
    auto* base = reinterpret_cast<uint8_t*>(mod);
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    const size_t nameLen = std::strlen(secName);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        char buf[9] = {};
        std::memcpy(buf, sec[i].Name, 8);
        if (std::strlen(buf) == nameLen && std::memcmp(buf, secName, nameLen) == 0) {
            outStart = base + sec[i].VirtualAddress;
            outSize = sec[i].Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

uint8_t* ResolveRel32(uint8_t* insnAddr, size_t dispOffset, size_t insnLen) {
    int32_t disp = 0;
    std::memcpy(&disp, insnAddr + dispOffset, sizeof(disp));
    return insnAddr + insnLen + disp;
}

bool MatchPatternAt(const uint8_t* p, const int16_t* pattern, size_t patLen) {
    for (size_t j = 0; j < patLen; ++j) {
        if (pattern[j] >= 0 && p[j] != static_cast<uint8_t>(pattern[j])) {
            return false;
        }
    }
    return true;
}

uint8_t* FindUniquePatternWithRelTarget(
    uint8_t* start,
    size_t size,
    const int16_t* pattern,
    size_t patLen,
    size_t insnOff,
    size_t dispOff,
    size_t insnLen,
    const uint8_t* expectedTarget,
    size_t& outCount) {
    outCount = 0;
    uint8_t* found = nullptr;
    if (patLen == 0 || size < patLen) {
        return nullptr;
    }
    const size_t limit = size - patLen + 1;
    for (size_t i = 0; i < limit; ++i) {
        if (!MatchPatternAt(start + i, pattern, patLen)) {
            continue;
        }
        uint8_t* target = ResolveRel32(start + i + insnOff, dispOff, insnLen);
        if (target == expectedTarget) {
            ++outCount;
            found = start + i;
        }
    }
    return (outCount == 1) ? found : nullptr;
}

struct SimRegion {
    uint16_t simVersion = 0;
    char simName[32] = {};
    const uint8_t* descAddr = nullptr;
    uint8_t* minCode = nullptr;
    uint8_t* sliceStart = nullptr;
    size_t sliceSize = 0;
};

bool IsInRange(uintptr_t addr, const uint8_t* start, size_t size, size_t needBytes = 1) {
    const uintptr_t lo = reinterpret_cast<uintptr_t>(start);
    const uintptr_t hi = lo + size;
    return addr >= lo && addr + needBytes <= hi;
}

bool ExtractSimEntryFromDesc(
    const uint8_t* desc,
    uint16_t expectedVer,
    const uint8_t* textStart,
    size_t textSize,
    const uint8_t* rdataStart,
    size_t rdataSize,
    SimRegion& out) {
    if (!IsInRange(reinterpret_cast<uintptr_t>(desc), rdataStart, rdataSize, 0x18)) {
        return false;
    }
    uint16_t descVer = 0;
    std::memcpy(&descVer, desc + 4, sizeof(descVer));
    if (descVer != expectedVer || descVer < 0x0100 || descVer > 0x0FFF) {
        return false;
    }

    uintptr_t namePtrVal = 0;
    uintptr_t vtPtrVal = 0;
    std::memcpy(&namePtrVal, desc + 8, sizeof(namePtrVal));
    std::memcpy(&vtPtrVal, desc + 0x10, sizeof(vtPtrVal));

    if (!IsInRange(namePtrVal, rdataStart, rdataSize, 5)) {
        return false;
    }
    const char* nameStr = reinterpret_cast<const char*>(namePtrVal);
    if (std::memcmp(nameStr, "sim_", 4) != 0) {
        return false;
    }
    if (!IsInRange(vtPtrVal, rdataStart, rdataSize, 0x20)) {
        return false;
    }

    // Scan vtable entries (up to 0xD0 bytes) for code pointers into .text
    uint8_t* minCode = nullptr;
    const auto* vtBytes = reinterpret_cast<const uint8_t*>(vtPtrVal);
    for (size_t off = 0; off + 8 <= 0xD0; off += 8) {
        if (!IsInRange(vtPtrVal + off, rdataStart, rdataSize, 8)) {
            break;
        }
        uintptr_t fnVal = 0;
        std::memcpy(&fnVal, vtBytes + off, sizeof(fnVal));
        if (IsInRange(fnVal, textStart, textSize, 1)) {
            auto* fnPtr = reinterpret_cast<uint8_t*>(fnVal);
            if (!minCode || fnPtr < minCode) {
                minCode = fnPtr;
            }
        }
    }
    if (!minCode) {
        return false;
    }

    out = SimRegion{};
    out.simVersion = descVer;
    std::snprintf(out.simName, sizeof(out.simName), "%.31s", nameStr);
    out.descAddr = desc;
    out.minCode = minCode;
    return true;
}

void DiscoverSimRegions(
    HMODULE mainMod,
    uint8_t* textStart,
    size_t textSize,
    SimRegion outRegions[kMaxSims],
    int& outCount) {
    outCount = 0;

    uint8_t* rdataStart = nullptr;
    size_t rdataSize = 0;
    if (GetSectionByName(mainMod, ".rdata", rdataStart, rdataSize) && rdataSize >= 0x40) {
        // 1. Locate exact NUL-terminated string "sim_current\0" in .rdata
        static constexpr char kSimCurrentStr[] = "sim_current";
        constexpr size_t kSimCurrentLen = sizeof(kSimCurrentStr);  // includes NUL
        const uint8_t* strAddr = nullptr;
        for (size_t i = 0; i + kSimCurrentLen <= rdataSize; ++i) {
            if (std::memcmp(rdataStart + i, kSimCurrentStr, kSimCurrentLen) == 0) {
                strAddr = rdataStart + i;
                break;
            }
        }

        // 2. Locate descriptor pointing to "sim_current\0" at +0x08
        const uint8_t* simCurrentDesc = nullptr;
        uint16_t simCurrentVer = 0;
        if (strAddr) {
            const uintptr_t strVal = reinterpret_cast<uintptr_t>(strAddr);
            for (size_t off = 8; off + 8 <= rdataSize; off += 8) {
                uintptr_t v = 0;
                std::memcpy(&v, rdataStart + off, sizeof(v));
                if (v == strVal) {
                    const uint8_t* candDesc = rdataStart + off - 8;
                    uint16_t candVer = 0;
                    std::memcpy(&candVer, candDesc + 4, sizeof(candVer));
                    SimRegion probe{};
                    if (ExtractSimEntryFromDesc(candDesc, candVer, textStart, textSize, rdataStart, rdataSize, probe)) {
                        simCurrentDesc = candDesc;
                        simCurrentVer = candVer;
                        break;
                    }
                }
            }
        }

        // 3. Locate the sim registry array in .rdata: entries of { uint64_t version; const SimDesc* desc; }
        if (simCurrentDesc) {
            const uintptr_t descVal = reinterpret_cast<uintptr_t>(simCurrentDesc);
            size_t regAnchorOff = 0;
            bool foundReg = false;
            for (size_t off = 8; off + 8 <= rdataSize; off += 8) {
                uintptr_t ptrVal = 0;
                uint64_t verVal = 0;
                std::memcpy(&ptrVal, rdataStart + off, sizeof(ptrVal));
                std::memcpy(&verVal, rdataStart + off - 8, sizeof(verVal));
                if (ptrVal == descVal && verVal == static_cast<uint64_t>(simCurrentVer)) {
                    regAnchorOff = off - 8;
                    foundReg = true;
                    break;
                }
            }

            if (foundReg) {
                // Walk backwards to start of registry table
                size_t startOff = regAnchorOff;
                while (startOff >= 16) {
                    uint64_t prevVer = 0;
                    uintptr_t prevDesc = 0;
                    std::memcpy(&prevVer, rdataStart + startOff - 16, sizeof(prevVer));
                    std::memcpy(&prevDesc, rdataStart + startOff - 8, sizeof(prevDesc));
                    SimRegion probe{};
                    if (prevVer >= 0x0100 && prevVer <= 0x0FFF &&
                        ExtractSimEntryFromDesc(
                            reinterpret_cast<const uint8_t*>(prevDesc),
                            static_cast<uint16_t>(prevVer),
                            textStart, textSize, rdataStart, rdataSize, probe)) {
                        startOff -= 16;
                    } else {
                        break;
                    }
                }

                // Walk forwards collecting all valid registered sims
                for (size_t off = startOff; off + 16 <= rdataSize && outCount < kMaxSims; off += 16) {
                    uint64_t curVer = 0;
                    uintptr_t curDesc = 0;
                    std::memcpy(&curVer, rdataStart + off, sizeof(curVer));
                    std::memcpy(&curDesc, rdataStart + off + 8, sizeof(curDesc));
                    SimRegion entry{};
                    if (curVer >= 0x0100 && curVer <= 0x0FFF &&
                        ExtractSimEntryFromDesc(
                            reinterpret_cast<const uint8_t*>(curDesc),
                            static_cast<uint16_t>(curVer),
                            textStart, textSize, rdataStart, rdataSize, entry)) {
                        outRegions[outCount++] = entry;
                    } else {
                        break;
                    }
                }
            } else {
                // Single descriptor found without registry array
                SimRegion entry{};
                if (ExtractSimEntryFromDesc(simCurrentDesc, simCurrentVer, textStart, textSize, rdataStart, rdataSize, entry)) {
                    outRegions[outCount++] = entry;
                }
            }
        }
    }

    if (outCount > 0) {
        // Sort by minCode ascending to compute exact non-overlapping .text slices
        std::sort(outRegions, outRegions + outCount, [](const SimRegion& a, const SimRegion& b) {
            return a.minCode < b.minCode;
        });
        uint8_t* const textEnd = textStart + textSize;
        for (int i = 0; i < outCount; ++i) {
            outRegions[i].sliceStart = outRegions[i].minCode;
            uint8_t* sliceEnd = (i + 1 < outCount) ? outRegions[i + 1].minCode : textEnd;
            outRegions[i].sliceSize = (sliceEnd > outRegions[i].sliceStart)
                ? static_cast<size_t>(sliceEnd - outRegions[i].sliceStart)
                : 0;
        }
        // Place sim_current at index 0 so it is always the primary/default simulation
        for (int i = 1; i < outCount; ++i) {
            if (std::strcmp(outRegions[i].simName, "sim_current") == 0) {
                std::swap(outRegions[0], outRegions[i]);
                break;
            }
        }
        return;
    }

    // Fallback for legacy single-sim binaries (e.g. ver 1.03): scan entire .text
    SimRegion single{};
    single.simVersion = 0;
    std::snprintf(single.simName, sizeof(single.simName), "single");
    single.descAddr = nullptr;
    single.minCode = textStart;
    single.sliceStart = textStart;
    single.sliceSize = textSize;
    outRegions[0] = single;
    outCount = 1;
}

bool ResolveSingleSimSymbols(
    GameSymbols& sym,
    const SimRegion& reg,
    uint8_t* imageBase,
    uint8_t* fullTextStart,
    size_t fullTextSize) {
    sym = GameSymbols{};
    sym.imageBase = imageBase;
    sym.textStart = fullTextStart;
    sym.textSize = fullTextSize;
    sym.simVersion = reg.simVersion;
    std::memcpy(sym.simName, reg.simName, sizeof(sym.simName));
    sym.simDescAddr = reg.descAddr;
    sym.simTextStart = reg.sliceStart;
    sym.simTextSize = reg.sliceSize;

    uint8_t* const ts = reg.sliceStart;
    const size_t tsz = reg.sliceSize;
    size_t count = 0;

    // 1. Player::RegisterChain -> g_Player
    static constexpr int16_t kPatRegChain[] = {
        0x48, 0x89, 0x5C, 0x24, 0x10,
        0x48, 0x89, 0x74, 0x24, 0x18,
        0x57,
        0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8D, 0x1D, -1, -1, -1, -1,
        0x33, 0xD2,
        0x48, 0x8B, 0xCB,
        0x41, 0xB8, 0x54, 0x78, 0x00, 0x00,
    };
    sym.playerRegisterChainAddr = FindUniquePattern(ts, tsz, kPatRegChain, sizeof(kPatRegChain) / sizeof(kPatRegChain[0]), count);
    if (!sym.playerRegisterChainAddr) {
        WriteLog("[TH06NCMod] ERROR [%s]: Player::RegisterChain pattern not found (matches=%zu).", sym.simName, count);
        return false;
    }
    sym.gPlayer = ResolveRel32(sym.playerRegisterChainAddr + 15, 3, 7);

    // 2. Player::AddedCallback -> g_GameManager.character / shotType / stage / power / mode flags
    static constexpr int16_t kPatAddedCbV110[] = {
        0x48, 0x8B, 0xD9,
        0x0F, 0xB6, 0x0D, -1, -1, -1, -1,
        0x85, 0xC9,
        0x0F, 0x84, -1, -1, -1, -1,
        0x83, 0xF9, 0x01,
    };
    static constexpr int16_t kPatAddedCbLegacy[] = {
        0x48, 0x89, 0x5C, 0x24, 0x10,
        0x48, 0x89, 0x74, 0x24, 0x18,
        0x57,
        0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8B, 0xD9,
        0x33, 0xF6,
        0x0F, 0xB6, 0x0D, -1, -1, -1, -1,
        0x85, 0xC9,
    };
    uint8_t* addedCb = FindUniquePattern(ts, tsz, kPatAddedCbV110, sizeof(kPatAddedCbV110) / sizeof(kPatAddedCbV110[0]), count);
    if (addedCb) {
        sym.gCharacter = ResolveRel32(addedCb + 3, 3, 7);
    } else {
        addedCb = FindUniquePattern(ts, tsz, kPatAddedCbLegacy, sizeof(kPatAddedCbLegacy) / sizeof(kPatAddedCbLegacy[0]), count);
        if (!addedCb) {
            WriteLog("[TH06NCMod] ERROR [%s]: Player::AddedCallback pattern not found (matches=%zu).", sym.simName, count);
            return false;
        }
        sym.gCharacter = ResolveRel32(addedCb + 20, 3, 7);
    }
    sym.gShotType = sym.gCharacter + 1;
    sym.gCurrentStage = reinterpret_cast<int32_t*>(sym.gCharacter + 4);
    sym.gPower = reinterpret_cast<uint16_t*>(sym.gCharacter + 8);
    if (reg.simVersion != 0) {
        // v1.10+ compact GameManager layout (catk moved out of GameManager; base = gCharacter - 0x20)
        sym.gIsReplay = sym.gCharacter + 0x0A;
        sym.gIsPractice = sym.gCharacter + 0x34;
        sym.gIsSpellPractice = sym.gCharacter + 0x35;
        sym.gDifficulty = reinterpret_cast<uint32_t*>(sym.gCharacter + 0x40);
        sym.gIsChallengeMode = sym.gCharacter + 0x44;
    } else {
        // Legacy ver 1.03 single-sim GameManager layout
        sym.gIsReplay = sym.gCharacter + 0x90C;
        sym.gIsPractice = sym.gCharacter + 0x934;
        sym.gIsSpellPractice = sym.gCharacter + 0x935;
        sym.gDifficulty = reinterpret_cast<uint32_t*>(sym.gCharacter + 0x940);
        sym.gIsChallengeMode = sym.gCharacter + 0x944;
    }

    // 3. Bomb callback table lookup -> BombTable (4 x {calc, draw}: ReimuA, ReimuB, MarisaA, MarisaB)
    // Wildcards the SIB base register byte (+23: C5=rbp, C6=rsi, etc.)
    static constexpr int16_t kPatBombTab[] = {
        0x0F, 0xB6, 0x0D, -1, -1, -1, -1,
        0x0F, 0xB6, 0x05, -1, -1, -1, -1,
        0x8D, 0x04, 0x48,
        0x48, 0x03, 0xC0,
        0x48, 0x8B, 0x84, -1, -1, -1, -1, -1,
        0x48, 0x89, 0x83, 0xD0, 0x9E, 0x00, 0x00,
    };
    uint8_t* bombTabInsn = FindUniquePattern(ts, tsz, kPatBombTab, sizeof(kPatBombTab) / sizeof(kPatBombTab[0]), count);
    if (!bombTabInsn) {
        WriteLog("[TH06NCMod] ERROR [%s]: BombTable pattern not found (matches=%zu).", sym.simName, count);
        return false;
    }
    uint32_t bombTabRva = 0;
    std::memcpy(&bombTabRva, bombTabInsn + 24, sizeof(bombTabRva));
    sym.bombTable = reinterpret_cast<BombCallbackEntry*>(sym.imageBase + bombTabRva);
    sym.bombReimuACalc = sym.bombTable[0].calc;
    sym.bombReimuADraw = sym.bombTable[0].draw;
    sym.bombReimuBCalc = sym.bombTable[1].calc;
    sym.bombReimuBDraw = sym.bombTable[1].draw;
    sym.bombMarisaACalc = sym.bombTable[2].calc;
    sym.bombMarisaADraw = sym.bombTable[2].draw;
    sym.bombMarisaBCalc = sym.bombTable[3].calc;
    sym.bombMarisaBDraw = sym.bombTable[3].draw;

    // Resolve g_GuiPtr from BombMarisaACalc (+0x1A: 48 8B 05 <disp32> 66 C7 80 A2 07 00 00 01 00)
    auto* mACalcBytes = reinterpret_cast<uint8_t*>(sym.bombMarisaACalc);
    if (mACalcBytes[0x1A] == 0x48 && mACalcBytes[0x1B] == 0x8B && mACalcBytes[0x1C] == 0x05) {
        sym.gGuiPtr = reinterpret_cast<uint8_t**>(ResolveRel32(mACalcBytes + 0x1A, 3, 7));
    }

    // 4. FireBullet stubs (4 identical stubs inside this sim: ReimuA, ReimuB, MarisaA, MarisaB)
    static constexpr int16_t kPatFireStub[] = {
        0x48, 0x83, 0xEC, 0x38,
        0x48, 0x8D, 0x05, -1, -1, -1, -1,
        0x48, 0x89, 0x44, 0x24, 0x20,
        0xE8, -1, -1, -1, -1,
        0x48, 0x83, 0xC4, 0x38,
        0xC3,
    };
    uint8_t* stubs[4] = {};
    size_t stubFound = 0;
    constexpr size_t kStubLen = sizeof(kPatFireStub) / sizeof(kPatFireStub[0]);
    for (size_t i = 0; i + kStubLen <= tsz; ++i) {
        if (MatchPatternAt(ts + i, kPatFireStub, kStubLen)) {
            if (stubFound < 4) {
                stubs[stubFound] = ts + i;
            }
            ++stubFound;
        }
    }
    if (stubFound != 4) {
        WriteLog("[TH06NCMod] ERROR [%s]: Expected 4 FireBullet stubs, found %zu.", sym.simName, stubFound);
        return false;
    }
    sym.fireSingleBullet = reinterpret_cast<FireSingleBulletFn>(ResolveRel32(stubs[2] + 16, 1, 5));
    sym.reimuAPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[0] + 4, 3, 7));
    sym.reimuBPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[1] + 4, 3, 7));
    sym.marisaAPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[2] + 4, 3, 7));
    sym.marisaBPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[3] + 4, 3, 7));

    // 5a. AnmManager::SetAndExecuteScript & g_AnmManagerPtr
    static constexpr int16_t kPatSetAnm[] = {
        0x48, 0x83, 0xEC, 0x28,
        0x4C, 0x8B, 0x15, -1, -1, -1, -1,
        0x45, 0x33, 0xDB,
        0x66, 0x44, 0x89, 0x42, 0x38,
        0x4C, 0x8B, 0xCA,
        0x4C, 0x89, 0x9A, 0xC8, 0x00, 0x00, 0x00,
    };
    uint8_t* setAnmAddr = FindUniquePattern(ts, tsz, kPatSetAnm, sizeof(kPatSetAnm) / sizeof(kPatSetAnm[0]), count);
    if (!setAnmAddr) {
        WriteLog("[TH06NCMod] ERROR [%s]: AnmManager::SetAndExecuteScript pattern not found (matches=%zu).", sym.simName, count);
        return false;
    }
    sym.anmSetAndExecuteScript = reinterpret_cast<AnmSetAndExecFn>(setAnmAddr);
    sym.gAnmManagerPtr = reinterpret_cast<void**>(ResolveRel32(setAnmAddr + 4, 3, 7));

    // 5b. AnmManager::ExecuteScript (from Player::OnUpdate orb update site)
    static constexpr int16_t kPatOrbUpd[] = {
        0x40, 0x38, 0xB7, 0xF8, 0x79, 0x00, 0x00,
        0x74, 0x26,
        0x48, 0x8B, 0x0D, -1, -1, -1, -1,
        0x48, 0x8D, 0x97, 0x38, 0x9F, 0x00, 0x00,
        0xE8, -1, -1, -1, -1,
    };
    uint8_t* orbUpdSite = FindUniquePattern(ts, tsz, kPatOrbUpd, sizeof(kPatOrbUpd) / sizeof(kPatOrbUpd[0]), count);
    if (!orbUpdSite) {
        WriteLog("[TH06NCMod] ERROR [%s]: Orb ExecuteScript site not found (matches=%zu).", sym.simName, count);
        return false;
    }
    sym.anmExecuteScript = reinterpret_cast<AnmExecFn>(ResolveRel32(orbUpdSite + 23, 1, 5));

    // 5c. AnmManager::Draw2 (from Player::OnDrawHighPrio orb draw site)
    static constexpr int16_t kPatOrbDraw[] = {
        0xC7, 0x87, 0x08, 0xA0, 0x00, 0x00, 0x5A, 0x64, 0xFB, 0x3E,
        0xE8, -1, -1, -1, -1,
        0x48, 0x8D, 0x97, 0x58, 0xA0, 0x00, 0x00,
        0x41, 0xB0, 0x01,
        0xE8, -1, -1, -1, -1,
    };
    uint8_t* orbDrawSite = FindUniquePattern(ts, tsz, kPatOrbDraw, sizeof(kPatOrbDraw) / sizeof(kPatOrbDraw[0]), count);
    if (!orbDrawSite) {
        WriteLog("[TH06NCMod] ERROR [%s]: Orb Draw2 site not found (matches=%zu).", sym.simName, count);
        return false;
    }
    sym.anmDraw2 = reinterpret_cast<AnmDraw2Fn>(ResolveRel32(orbDrawSite + 10, 1, 5));

    // 6. Player::OnUpdate bullet type dispatch (wildcards r12d/r15d in sub ecx, rXXd)
    static constexpr int16_t kPatSwitch[] = {
        0x0F, 0xB7, 0x53, 0x10,
        0x66, 0x85, 0xD2,
        0x0F, 0x84, -1, -1, -1, -1,
        0x0F, 0xBF, 0x6B, 0x12,
        0x8B, 0xCD,
        0x41, 0x2B, -1,
        0x0F, 0x84, -1, -1, -1, -1,
        0x41, 0x2B, -1,
        0x0F, 0x84, -1, -1, -1, -1,
    };
    sym.updateBulletsSwitchAddr = FindUniquePattern(ts, tsz, kPatSwitch, sizeof(kPatSwitch) / sizeof(kPatSwitch[0]), count);
    if (sym.updateBulletsSwitchAddr) {
        // Resolve native laser scaleY divisor (14.0f) from updateBulletsSwitchAddr + 0xBF: F3 0F 5E 05 disp32
        uint8_t* divInsn = sym.updateBulletsSwitchAddr + 0xBF;
        if (divInsn[0] == 0xF3 && divInsn[1] == 0x0F && divInsn[2] == 0x5E && divInsn[3] == 0x05) {
            uint8_t* floatAddr = ResolveRel32(divInsn, 4, 8);
            float val = 0.0f;
            std::memcpy(&val, floatAddr, sizeof(val));
            if (val > 1.0f && val < 128.0f) {
                sym.laserScaleDivisor = val;
                sym.laserScaleDivisorAddr = floatAddr;
            }
        }
    }

    // 7. Player::OnUpdate Marisa-B bomb shot disable check (wildcards r12b/r15b in cmp [rip+...], rXXb)
    static constexpr int16_t kPatBombShot[] = {
        0x40, 0x38, 0xB7, 0xC8, 0x9E, 0x00, 0x00,
        0x74, 0x16,
        0x44, 0x38, -1, -1, -1, -1, -1,
        0x75, 0x0D,
        0x44, 0x38, -1, -1, -1, -1, -1,
        0x0F, 0x84, -1, -1, -1, -1,
    };
    sym.allowShotDuringBombAddr = FindUniquePattern(ts, tsz, kPatBombShot, sizeof(kPatBombShot) / sizeof(kPatBombShot[0]), count);

    // 8. Power 255 unlock & PowerUp SFX priority sites
    const auto* gPowerBytes = reinterpret_cast<const uint8_t*>(sym.gPower);

    // 8a. Enemy drop max-power check: mov eax, 0x80; cmp word ptr [gPower], ax
    static constexpr int16_t kPatEnemyDropP128[] = {
        0xB8, 0x80, 0x00, 0x00, 0x00,
        0x66, 0x39, 0x05, -1, -1, -1, -1,
    };
    sym.enemyDropPower128Addr = FindUniquePatternWithRelTarget(
        ts, tsz, kPatEnemyDropP128, sizeof(kPatEnemyDropP128) / sizeof(kPatEnemyDropP128[0]),
        5, 3, 7, gPowerBytes, count);

    // 8b. Gui::OnDraw power bar comparison #1 (v1.10+ uses r9w vs r15w; legacy uses ax vs r15w)
    static constexpr int16_t kPatGuiPowerCmp1V110[] = {
        0x44, 0x0F, 0xB7, 0x0D, -1, -1, -1, -1,
        0x66, 0x45, 0x3B, 0xCF,
        0x0F, 0x83, -1, -1, 0x00, 0x00,
    };
    static constexpr int16_t kPatGuiPowerCmp1Legacy[] = {
        0x0F, 0xB7, 0x05, -1, -1, -1, -1,
        0x66, 0x41, 0x3B, 0xC7,
        0x0F, 0x83, 0x00, 0x02, 0x00, 0x00,
    };
    sym.guiPowerCmp1Addr = FindUniquePatternWithRelTarget(
        ts, tsz, kPatGuiPowerCmp1V110, sizeof(kPatGuiPowerCmp1V110) / sizeof(kPatGuiPowerCmp1V110[0]),
        0, 4, 8, gPowerBytes, count);
    if (sym.guiPowerCmp1Addr) {
        sym.guiPowerCmp1Off = 8;
    } else {
        sym.guiPowerCmp1Addr = FindUniquePatternWithRelTarget(
            ts, tsz, kPatGuiPowerCmp1Legacy, sizeof(kPatGuiPowerCmp1Legacy) / sizeof(kPatGuiPowerCmp1Legacy[0]),
            0, 3, 7, gPowerBytes, count);
        sym.guiPowerCmp1Off = 7;
    }

    // 8c. Gui::OnDraw power MAX text comparison #2 (ax vs r15w)
    static constexpr int16_t kPatGuiPowerCmp2[] = {
        0x0F, 0xB7, 0x05, -1, -1, -1, -1,
        0x66, 0x41, 0x3B, 0xC7,
        0x73, 0x2C,
        0x44, 0x8B, 0xC8,
    };
    sym.guiPowerCmp2Addr = FindUniquePatternWithRelTarget(
        ts, tsz, kPatGuiPowerCmp2, sizeof(kPatGuiPowerCmp2) / sizeof(kPatGuiPowerCmp2[0]),
        0, 3, 7, gPowerBytes, count);

    // 8d..8g. ItemManager::OnUpdate 4x mov edx, 0x80 cap sites
    static constexpr int16_t kPatItemCap1[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0xF3, 0x44, 0x0F, 0x10, -1, -1, -1, -1, -1,
        0x41, -1, 0x00, 0xFF, 0xFF, 0xFF,
    };
    sym.itemMgrCapAddr[0] = FindUniquePattern(ts, tsz, kPatItemCap1, sizeof(kPatItemCap1) / sizeof(kPatItemCap1[0]), count);

    static constexpr int16_t kPatItemCap2V110[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x41, -1, 0x00, 0xFF, 0xFF, 0xFF,
        0x41, 0xB9, 0x64, 0x00, 0x00, 0x00,
        0xF3, 0x0F, 0x11, 0x46, 0x20,
    };
    static constexpr int16_t kPatItemCap2Legacy[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x41, 0xBA, 0x00, 0xFF, 0xFF, 0xFF,
        0x41, 0xB9, 0x64, 0x00, 0x00, 0x00,
        0xF3, 0x41, 0x0F, 0x11, 0x46, 0x20,
    };
    sym.itemMgrCapAddr[1] = FindUniquePattern(ts, tsz, kPatItemCap2V110, sizeof(kPatItemCap2V110) / sizeof(kPatItemCap2V110[0]), count);
    if (!sym.itemMgrCapAddr[1]) {
        sym.itemMgrCapAddr[1] = FindUniquePattern(ts, tsz, kPatItemCap2Legacy, sizeof(kPatItemCap2Legacy) / sizeof(kPatItemCap2Legacy[0]), count);
    }

    static constexpr int16_t kPatItemCap3V110[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x48, 0x81, 0x05, -1, -1, -1, -1, 0xE8, 0x03, 0x00, 0x00,
        0x41, 0xB9, 0xFF, 0xFF, 0xFF, 0xFF,
        0x66, 0x89, 0x15, -1, -1, -1, -1,
    };
    static constexpr int16_t kPatItemCap3Legacy[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x48, 0x98,
        0x48, 0x8D, 0x0C, 0x80,
        0x41, 0x8B, 0x46, 0x18,
    };
    sym.itemMgrCapAddr[2] = FindUniquePatternWithRelTarget(
        ts, tsz, kPatItemCap3V110, sizeof(kPatItemCap3V110) / sizeof(kPatItemCap3V110[0]),
        22, 3, 7, gPowerBytes, count);
    if (!sym.itemMgrCapAddr[2]) {
        sym.itemMgrCapAddr[2] = FindUniquePattern(ts, tsz, kPatItemCap3Legacy, sizeof(kPatItemCap3Legacy) / sizeof(kPatItemCap3Legacy[0]), count);
    }

    static constexpr int16_t kPatItemCap4[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x41, -1, 0x00, 0xFF, 0xFF, 0xFF,
        0x41, 0xB9, 0x64, 0x00, 0x00, 0x00,
        0x81, 0xFF, 0x00, 0x04, 0x00, 0x00,
    };
    sym.itemMgrCapAddr[3] = FindUniquePattern(ts, tsz, kPatItemCap4, sizeof(kPatItemCap4) / sizeof(kPatItemCap4[0]), count);

    // 8h. ItemManager::OnUpdate PowerUp threshold table lookup
    static constexpr int16_t kPatPowerLevelTabV110[] = {
        0x83, 0xF9, 0x08,
        0x72, 0x12,
        0x0F, 0x1F, 0x00,
        0x48, 0xFF, 0xC7,
        0xFF, 0xC3,
        0x41, 0x3B, 0x8C, 0xBA, -1, -1, -1, -1,
        0x7D, 0xF1,
    };
    static constexpr int16_t kPatPowerLevelTabLegacy[] = {
        0x83, 0xF8, 0x08,
        0x72, 0x15,
        0x0F, 0x1F, 0x80, 0x00, 0x00, 0x00, 0x00,
        0x48, 0xFF, 0xC7,
        0xFF, 0xC3,
        0x3B, 0x84, 0xBE, -1, -1, -1, -1,
        0x7D, 0xF2,
    };
    uint8_t* pwrTabInsn = FindUniquePattern(ts, tsz, kPatPowerLevelTabV110, sizeof(kPatPowerLevelTabV110) / sizeof(kPatPowerLevelTabV110[0]), count);
    if (pwrTabInsn) {
        uint32_t tabRva = 0;
        std::memcpy(&tabRva, pwrTabInsn + 17, sizeof(tabRva));
        sym.powerLevelTableAddr = reinterpret_cast<int32_t*>(sym.imageBase + tabRva);
    } else {
        pwrTabInsn = FindUniquePattern(ts, tsz, kPatPowerLevelTabLegacy, sizeof(kPatPowerLevelTabLegacy) / sizeof(kPatPowerLevelTabLegacy[0]), count);
        if (pwrTabInsn) {
            uint32_t tabRva = 0;
            std::memcpy(&tabRva, pwrTabInsn + 20, sizeof(tabRva));
            sym.powerLevelTableAddr = reinterpret_cast<int32_t*>(sym.imageBase + tabRva);
        }
    }

    // 8i/8j. ItemManager::OnUpdate PowerUp SFX (0x1F) full-queue fallback sites (Small P & Big P)
    static constexpr int16_t kPatSmallPwrSfxV110[] = {
        0xFF, 0xC1, 0x48, 0xFF, 0xC0, 0x83, 0xF9, 0x03, 0x7C, 0xE5,
        0x8B, 0xBC, 0x24, -1, -1, 0x00, 0x00,
        0xB3, 0x01, 0x44, 0x88, 0x36,
        0xE9, -1, -1, -1, -1,
        0x8B, 0xBC, 0x24, -1, -1, 0x00, 0x00,
        0xB3, 0x01,
        0x41, 0xC7, 0x84, 0x82, -1, -1, -1, -1, 0x1F, 0x00, 0x00, 0x00,
    };
    static constexpr int16_t kPatSmallPwrSfxLegacy[] = {
        0xFF, 0xC1, 0x48, 0xFF, 0xC0, 0x83, 0xF9, 0x03, 0x7C, 0xE2,
        0x8B, 0xBC, 0x24, 0xF0, 0x00, 0x00, 0x00,
        0xB3, 0x01, 0x41, 0x88, 0x2E,
        0xE9, -1, -1, -1, -1,
        0x8B, 0xBC, 0x24, 0xF0, 0x00, 0x00, 0x00,
        0xB3, 0x01,
        0xC7, 0x84, 0x86, -1, -1, -1, -1, 0x1F, 0x00, 0x00, 0x00,
    };
    uint8_t* smallPwrSfxInsn = FindUniquePattern(ts, tsz, kPatSmallPwrSfxV110, sizeof(kPatSmallPwrSfxV110) / sizeof(kPatSmallPwrSfxV110[0]), count);
    if (!smallPwrSfxInsn) {
        smallPwrSfxInsn = FindUniquePattern(ts, tsz, kPatSmallPwrSfxLegacy, sizeof(kPatSmallPwrSfxLegacy) / sizeof(kPatSmallPwrSfxLegacy[0]), count);
    }
    if (smallPwrSfxInsn) {
        sym.itemMgrSmallPwrSfxFallbackAddr = smallPwrSfxInsn + 10;
        sym.itemMgrSmallPwrSfxWriteAddr = smallPwrSfxInsn + 27;
    }

    static constexpr int16_t kPatBigPwrSfxV110[] = {
        0x85, 0xD2,
        0x0F, 0x88, -1, -1, -1, -1,
        0x83, 0xFA, 0x1F,
        0x0F, 0x84, -1, -1, -1, -1,
        0xFF, 0xC1, 0x48, 0xFF, 0xC0, 0x83, 0xF9, 0x03, 0x7C, 0xDD,
        0x8B, 0xBC, 0x24, -1, -1, 0x00, 0x00,
        0xB3, 0x01, 0x44, 0x88, 0x36,
        0xE9, -1, -1, -1, -1,
    };
    static constexpr int16_t kPatBigPwrSfxLegacy[] = {
        0x85, 0xD2,
        0x0F, 0x88, -1, -1, -1, -1,
        0x83, 0xFA, 0x1F,
        0x0F, 0x84, -1, -1, -1, -1,
        0xFF, 0xC1, 0x48, 0xFF, 0xC0, 0x83, 0xF9, 0x03, 0x7C, 0xDE,
        0x8B, 0xBC, 0x24, 0xF0, 0x00, 0x00, 0x00,
        0xB3, 0x01, 0x41, 0x88, 0x2E,
        0xE9, -1, -1, -1, -1,
    };
    uint8_t* bigPwrSfxInsn = FindUniquePattern(ts, tsz, kPatBigPwrSfxV110, sizeof(kPatBigPwrSfxV110) / sizeof(kPatBigPwrSfxV110[0]), count);
    if (!bigPwrSfxInsn) {
        bigPwrSfxInsn = FindUniquePattern(ts, tsz, kPatBigPwrSfxLegacy, sizeof(kPatBigPwrSfxLegacy) / sizeof(kPatBigPwrSfxLegacy[0]), count);
    }
    if (bigPwrSfxInsn && sym.itemMgrSmallPwrSfxWriteAddr) {
        // Verify that Big P empty-slot branch (js rel32 at +2) targets the exact same write-0x1F site
        uint8_t* jsTarget = ResolveRel32(bigPwrSfxInsn + 2, 2, 6);
        if (jsTarget == sym.itemMgrSmallPwrSfxWriteAddr) {
            sym.itemMgrBigPwrSfxFallbackAddr = bigPwrSfxInsn + 27;
        }
    }

    return true;
}

}  // namespace

uint8_t* FindUniquePattern(uint8_t* start, size_t size, const int16_t* pattern, size_t patLen, size_t& outCount) {
    outCount = 0;
    uint8_t* found = nullptr;
    if (patLen == 0 || size < patLen) {
        return nullptr;
    }
    const size_t limit = size - patLen + 1;
    for (size_t i = 0; i < limit; ++i) {
        if (MatchPatternAt(start + i, pattern, patLen)) {
            ++outCount;
            found = start + i;
        }
    }
    return (outCount == 1) ? found : nullptr;
}

bool PatchMemory(void* addr, const void* bytes, size_t len) {
    DWORD oldProt = 0;
    if (!VirtualProtect(addr, len, PAGE_EXECUTE_READWRITE, &oldProt)) {
        return false;
    }
    std::memcpy(addr, bytes, len);
    VirtualProtect(addr, len, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), addr, len);
    return true;
}

void* InstallDetour(uint8_t* target, void* detourFn, size_t stolenLen) {
    // Caller must guarantee the first stolenLen (>= 14) bytes of target are complete instructions with zero RIP-relative operands.
    if (!target || !detourFn || stolenLen < 14 || stolenLen > 32) {
        return nullptr;
    }
    auto* trampoline = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, stolenLen + 14, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!trampoline) {
        return nullptr;
    }

    std::memcpy(trampoline, target, stolenLen);
    trampoline[stolenLen + 0] = 0xFF;
    trampoline[stolenLen + 1] = 0x25;
    std::memset(trampoline + stolenLen + 2, 0, 4);
    uint64_t resumeAddr = reinterpret_cast<uint64_t>(target + stolenLen);
    std::memcpy(trampoline + stolenLen + 6, &resumeAddr, sizeof(resumeAddr));
    FlushInstructionCache(GetCurrentProcess(), trampoline, stolenLen + 14);

    uint8_t patch[32] = {};
    patch[0] = 0xFF;
    patch[1] = 0x25;
    uint64_t hookAddr = reinterpret_cast<uint64_t>(detourFn);
    std::memcpy(patch + 6, &hookAddr, sizeof(hookAddr));
    for (size_t i = 14; i < stolenLen; ++i) {
        patch[i] = 0x90;
    }

    if (!PatchMemory(target, patch, stolenLen)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return nullptr;
    }
    return trampoline;
}

void* InstallDetour15(uint8_t* target, void* detourFn) {
    return InstallDetour(target, detourFn, 15);
}

bool ResolveGameSymbols(HMODULE mainMod) {
    g_sym = GameSymbols{};
    for (int i = 0; i < kMaxSims; ++i) {
        g_simSyms[i] = GameSymbols{};
    }
    g_simCount = 0;
    g_activeSimIdx = 0;

    auto* const imageBase = reinterpret_cast<uint8_t*>(mainMod);
    uint8_t* fullTextStart = nullptr;
    size_t fullTextSize = 0;
    if (!GetSectionByName(mainMod, ".text", fullTextStart, fullTextSize)) {
        WriteLog("[TH06NCMod] ERROR: Failed to locate .text section.");
        return false;
    }

    SimRegion regions[kMaxSims] = {};
    int regionCount = 0;
    DiscoverSimRegions(mainMod, fullTextStart, fullTextSize, regions, regionCount);

    for (int i = 0; i < regionCount; ++i) {
        GameSymbols resolved{};
        if (ResolveSingleSimSymbols(resolved, regions[i], imageBase, fullTextStart, fullTextSize)) {
            g_simSyms[g_simCount++] = resolved;
        } else if (i == 0) {
            // Primary sim (sim_current / single) MUST resolve cleanly
            return false;
        } else {
            WriteLog("[TH06NCMod] WARN: Skipping archived sim '%s' (ver=0x%04X) due to symbol mismatch.",
                     regions[i].simName, static_cast<unsigned>(regions[i].simVersion));
        }
    }

    if (g_simCount <= 0) {
        return false;
    }

    // 9. Shared ReplayManager::RegisterChain (lives once in Region 0 in v1.10+, or full .text in legacy)
    size_t count = 0;
    uint8_t* replayRegAddr = nullptr;
    uint8_t** gReplayMgrPtr = nullptr;
    const uint8_t** gActiveSimPtr = nullptr;
    size_t replayDataOff = 0x68;
    size_t replayStageArrOff = 0x60;

    static constexpr int16_t kPatReplayRegV110[] = {
        0x48, 0x89, 0x5C, 0x24, 0x08,
        0x48, 0x89, 0x74, 0x24, 0x10,
        0x48, 0x89, 0x7C, 0x24, 0x18,
        0x55, 0x41, 0x56, 0x41, 0x57,
        0x48, 0x8D, 0xAC, 0x24, -1, -1, -1, -1,
        0x48, 0x81, 0xEC, -1, -1, -1, -1,
        0x48, 0x8B, 0x05, -1, -1, -1, -1,
        0x48, 0x33, 0xC4,
        0x48, 0x89, 0x85, -1, -1, -1, -1,
        0x48, 0x8B, 0x3D, -1, -1, -1, -1,
        0x4C, 0x8B, 0xFA,
        0x44, 0x0F, 0xB6, 0xF1,
    };
    static constexpr int16_t kPatReplayRegLegacy[] = {
        0x48, 0x89, 0x5C, 0x24, 0x10,
        0x48, 0x89, 0x6C, 0x24, 0x20,
        0x57, 0x41, 0x56, 0x41, 0x57,
        0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8B, 0x1D, -1, -1, -1, -1,
        0x4C, 0x8B, 0xFA,
        0x44, 0x0F, 0xB6, 0xF1,
    };
    replayRegAddr = FindUniquePattern(fullTextStart, fullTextSize, kPatReplayRegV110, sizeof(kPatReplayRegV110) / sizeof(kPatReplayRegV110[0]), count);
    if (replayRegAddr) {
        gReplayMgrPtr = reinterpret_cast<uint8_t**>(ResolveRel32(replayRegAddr + 0x34, 3, 7));
        replayDataOff = 0x68;
        replayStageArrOff = 0x60;

        // Dynamically resolve g_ActiveSim pointer from ReplayManager::RegisterChain:
        //   48 8B 05 <disp32> (mov rax, [g_ActiveSim]) immediately followed by LEA reg, [sim_current_desc]
        const uint8_t* simCurDesc = g_simSyms[0].simDescAddr;
        if (simCurDesc) {
            const size_t avail = static_cast<size_t>((fullTextStart + fullTextSize) - replayRegAddr);
            const size_t scanMax = (avail < 0x8A0) ? avail : 0x8A0;
            for (size_t off = 0; off + 14 <= scanMax; ++off) {
                uint8_t* p = replayRegAddr + off;
                if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0x05 &&
                    (p[7] == 0x48 || p[7] == 0x4C) && p[8] == 0x8D && (p[9] & 0xC7) == 0x05) {
                    const uint8_t* leaTarget = ResolveRel32(p + 7, 3, 7);
                    if (leaTarget == simCurDesc) {
                        gActiveSimPtr = reinterpret_cast<const uint8_t**>(ResolveRel32(p, 3, 7));
                        break;
                    }
                }
            }
        }
    } else {
        replayRegAddr = FindUniquePattern(fullTextStart, fullTextSize, kPatReplayRegLegacy, sizeof(kPatReplayRegLegacy) / sizeof(kPatReplayRegLegacy[0]), count);
        if (replayRegAddr) {
            gReplayMgrPtr = reinterpret_cast<uint8_t**>(ResolveRel32(replayRegAddr + 19, 3, 7));
            replayDataOff = 0x70;
            replayStageArrOff = 0x40;
        }
    }

    for (int i = 0; i < g_simCount; ++i) {
        g_simSyms[i].replayRegisterChainAddr = replayRegAddr;
        g_simSyms[i].gReplayManagerPtr = gReplayMgrPtr;
        g_simSyms[i].gActiveSimPtr = gActiveSimPtr;
        g_simSyms[i].replayDataOff = replayDataOff;
        g_simSyms[i].replayStageArrOff = replayStageArrOff;

        const GameSymbols& s = g_simSyms[i];
        WriteLog("[TH06NCMod] Sim[%d] '%s' (ver=0x%04X, slice=0x%zx..0x%zx): RegChain=0x%zx, gPlayer=0x%zx, gChar=0x%zx, ReimuTab=0x%zx/0x%zx, MarisaTab=0x%zx/0x%zx, PowerTab=0x%zx, SfxPrio=%d",
                 i,
                 s.simName,
                 static_cast<unsigned>(s.simVersion),
                 static_cast<size_t>(s.simTextStart - imageBase),
                 static_cast<size_t>((s.simTextStart + s.simTextSize) - imageBase),
                 static_cast<size_t>(s.playerRegisterChainAddr - imageBase),
                 static_cast<size_t>(s.gPlayer - imageBase),
                 static_cast<size_t>(s.gCharacter - imageBase),
                 static_cast<size_t>(reinterpret_cast<const uint8_t*>(s.reimuAPowerTable) - imageBase),
                 static_cast<size_t>(reinterpret_cast<const uint8_t*>(s.reimuBPowerTable) - imageBase),
                 static_cast<size_t>(reinterpret_cast<const uint8_t*>(s.marisaAPowerTable) - imageBase),
                 static_cast<size_t>(reinterpret_cast<const uint8_t*>(s.marisaBPowerTable) - imageBase),
                 s.powerLevelTableAddr
                     ? static_cast<size_t>(reinterpret_cast<const uint8_t*>(s.powerLevelTableAddr) - imageBase)
                     : 0,
                 (s.itemMgrSmallPwrSfxFallbackAddr && s.itemMgrBigPwrSfxFallbackAddr) ? 1 : 0);
    }

    WriteLog("[TH06NCMod] Shared symbols: Sims=%d, ReplayReg=0x%zx, gReplayMgr=0x%zx, gActiveSim=0x%zx (dataOff=0x%zx, stageOff=0x%zx)",
             g_simCount,
             replayRegAddr ? static_cast<size_t>(replayRegAddr - imageBase) : 0,
             gReplayMgrPtr ? static_cast<size_t>(reinterpret_cast<const uint8_t*>(gReplayMgrPtr) - imageBase) : 0,
             gActiveSimPtr ? static_cast<size_t>(reinterpret_cast<const uint8_t*>(gActiveSimPtr) - imageBase) : 0,
             replayDataOff,
             replayStageArrOff);

    g_activeSimIdx = 0;
    g_sym = g_simSyms[0];
    return true;
}

}  // namespace th06mod
