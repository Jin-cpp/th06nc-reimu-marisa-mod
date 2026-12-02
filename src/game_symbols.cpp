#include "mod_common.h"

#include <cstring>

namespace th06mod {

GameSymbols g_sym{};

namespace {

bool GetTextSection(HMODULE mod, uint8_t*& outStart, size_t& outSize) {
    auto* base = reinterpret_cast<uint8_t*>(mod);
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (std::memcmp(sec[i].Name, ".text", 5) == 0) {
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

}  // namespace

uint8_t* FindUniquePattern(uint8_t* start, size_t size, const int16_t* pattern, size_t patLen, size_t& outCount) {
    outCount = 0;
    uint8_t* found = nullptr;
    if (patLen == 0 || size < patLen) {
        return nullptr;
    }
    const size_t limit = size - patLen + 1;
    for (size_t i = 0; i < limit; ++i) {
        bool match = true;
        for (size_t j = 0; j < patLen; ++j) {
            if (pattern[j] >= 0 && start[i + j] != static_cast<uint8_t>(pattern[j])) {
                match = false;
                break;
            }
        }
        if (match) {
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
    g_sym.imageBase = reinterpret_cast<uint8_t*>(mainMod);
    if (!GetTextSection(mainMod, g_sym.textStart, g_sym.textSize)) {
        WriteLog("[TH06NCMod] ERROR: Failed to locate .text section.");
        return false;
    }

    uint8_t* const ts = g_sym.textStart;
    const size_t tsz = g_sym.textSize;
    size_t count = 0;

    // 1. Player::RegisterChain (RVA 0x694d0) -> g_Player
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
    g_sym.playerRegisterChainAddr = FindUniquePattern(ts, tsz, kPatRegChain, sizeof(kPatRegChain) / sizeof(kPatRegChain[0]), count);
    if (!g_sym.playerRegisterChainAddr) {
        WriteLog("[TH06NCMod] ERROR: Player::RegisterChain pattern not found (matches=%zu).", count);
        return false;
    }
    g_sym.gPlayer = ResolveRel32(g_sym.playerRegisterChainAddr + 15, 3, 7);

    // 2. Player::AddedCallback (RVA 0x69870) -> g_GameManager.character / shotType / power
    static constexpr int16_t kPatAddedCb[] = {
        0x48, 0x89, 0x5C, 0x24, 0x10,
        0x48, 0x89, 0x74, 0x24, 0x18,
        0x57,
        0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8B, 0xD9,
        0x33, 0xF6,
        0x0F, 0xB6, 0x0D, -1, -1, -1, -1,
        0x85, 0xC9,
    };
    uint8_t* addedCb = FindUniquePattern(ts, tsz, kPatAddedCb, sizeof(kPatAddedCb) / sizeof(kPatAddedCb[0]), count);
    if (!addedCb) {
        WriteLog("[TH06NCMod] ERROR: Player::AddedCallback pattern not found (matches=%zu).", count);
        return false;
    }
    g_sym.gCharacter = ResolveRel32(addedCb + 20, 3, 7);
    g_sym.gShotType = g_sym.gCharacter + 1;
    g_sym.gCurrentStage = reinterpret_cast<int32_t*>(g_sym.gCharacter + 4);
    g_sym.gPower = reinterpret_cast<uint16_t*>(g_sym.gCharacter + 8);
    g_sym.gIsReplay = g_sym.gCharacter + 0x90C;
    g_sym.gIsPractice = g_sym.gCharacter + 0x934;
    g_sym.gIsSpellPractice = g_sym.gCharacter + 0x935;
    g_sym.gDifficulty = reinterpret_cast<uint32_t*>(g_sym.gCharacter + 0x940);
    g_sym.gIsChallengeMode = g_sym.gCharacter + 0x944;

    // 3. Bomb callback table lookup (RVA 0x69e51) -> BombTable (4 x {calc, draw}: ReimuA, ReimuB, MarisaA, MarisaB)
    static constexpr int16_t kPatBombTab[] = {
        0x0F, 0xB6, 0x0D, -1, -1, -1, -1,
        0x0F, 0xB6, 0x05, -1, -1, -1, -1,
        0x8D, 0x04, 0x48,
        0x48, 0x03, 0xC0,
        0x48, 0x8B, 0x84, 0xC5, -1, -1, -1, -1,
        0x48, 0x89, 0x83, 0xD0, 0x9E, 0x00, 0x00,
    };
    uint8_t* bombTabInsn = FindUniquePattern(ts, tsz, kPatBombTab, sizeof(kPatBombTab) / sizeof(kPatBombTab[0]), count);
    if (!bombTabInsn) {
        WriteLog("[TH06NCMod] ERROR: BombTable pattern not found (matches=%zu).", count);
        return false;
    }
    uint32_t bombTabRva = 0;
    std::memcpy(&bombTabRva, bombTabInsn + 24, sizeof(bombTabRva));
    g_sym.bombTable = reinterpret_cast<BombCallbackEntry*>(g_sym.imageBase + bombTabRva);
    g_sym.bombReimuACalc = g_sym.bombTable[0].calc;
    g_sym.bombReimuADraw = g_sym.bombTable[0].draw;
    g_sym.bombReimuBCalc = g_sym.bombTable[1].calc;
    g_sym.bombReimuBDraw = g_sym.bombTable[1].draw;
    g_sym.bombMarisaACalc = g_sym.bombTable[2].calc;
    g_sym.bombMarisaADraw = g_sym.bombTable[2].draw;
    g_sym.bombMarisaBCalc = g_sym.bombTable[3].calc;
    g_sym.bombMarisaBDraw = g_sym.bombTable[3].draw;

    // Resolve g_GuiPtr from BombMarisaACalc (+0x1A: 48 8B 05 <disp32> 66 C7 80 A2 07 00 00 01 00)
    auto* mACalcBytes = reinterpret_cast<uint8_t*>(g_sym.bombMarisaACalc);
    if (mACalcBytes[0x1A] == 0x48 && mACalcBytes[0x1B] == 0x8B && mACalcBytes[0x1C] == 0x05) {
        g_sym.gGuiPtr = reinterpret_cast<uint8_t**>(ResolveRel32(mACalcBytes + 0x1A, 3, 7));
    }

    // 4. FireBullet stubs (4 identical stubs: ReimuA, ReimuB, MarisaA, MarisaB)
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
        bool ok = true;
        for (size_t j = 0; j < kStubLen; ++j) {
            if (kPatFireStub[j] >= 0 && ts[i + j] != static_cast<uint8_t>(kPatFireStub[j])) {
                ok = false;
                break;
            }
        }
        if (ok) {
            if (stubFound < 4) {
                stubs[stubFound] = ts + i;
            }
            ++stubFound;
        }
    }
    if (stubFound != 4) {
        WriteLog("[TH06NCMod] ERROR: Expected 4 FireBullet stubs, found %zu.", stubFound);
        return false;
    }
    g_sym.fireSingleBullet = reinterpret_cast<FireSingleBulletFn>(ResolveRel32(stubs[2] + 16, 1, 5));
    g_sym.reimuAPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[0] + 4, 3, 7));
    g_sym.reimuBPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[1] + 4, 3, 7));
    g_sym.marisaAPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[2] + 4, 3, 7));
    g_sym.marisaBPowerTable = reinterpret_cast<const CharacterPowerData*>(ResolveRel32(stubs[3] + 4, 3, 7));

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
        WriteLog("[TH06NCMod] ERROR: AnmManager::SetAndExecuteScript pattern not found (matches=%zu).", count);
        return false;
    }
    g_sym.anmSetAndExecuteScript = reinterpret_cast<AnmSetAndExecFn>(setAnmAddr);
    g_sym.gAnmManagerPtr = reinterpret_cast<void**>(ResolveRel32(setAnmAddr + 4, 3, 7));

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
        WriteLog("[TH06NCMod] ERROR: Orb ExecuteScript site not found (matches=%zu).", count);
        return false;
    }
    g_sym.anmExecuteScript = reinterpret_cast<AnmExecFn>(ResolveRel32(orbUpdSite + 23, 1, 5));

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
        WriteLog("[TH06NCMod] ERROR: Orb Draw2 site not found (matches=%zu).", count);
        return false;
    }
    g_sym.anmDraw2 = reinterpret_cast<AnmDraw2Fn>(ResolveRel32(orbDrawSite + 10, 1, 5));

    // 6. Player::OnUpdate bullet type dispatch (RVA 0x6aee0)
    static constexpr int16_t kPatSwitch[] = {
        0x0F, 0xB7, 0x53, 0x10,
        0x66, 0x85, 0xD2,
        0x0F, 0x84, -1, -1, -1, -1,
        0x0F, 0xBF, 0x6B, 0x12,
        0x8B, 0xCD,
        0x41, 0x2B, 0xCC,
        0x0F, 0x84, -1, -1, -1, -1,
        0x41, 0x2B, 0xCC,
        0x0F, 0x84, -1, -1, -1, -1,
    };
    g_sym.updateBulletsSwitchAddr = FindUniquePattern(ts, tsz, kPatSwitch, sizeof(kPatSwitch) / sizeof(kPatSwitch[0]), count);
    if (g_sym.updateBulletsSwitchAddr) {
        // Resolve native laser scaleY divisor from 0x6af9f (updateBulletsSwitchAddr + 0xBF: F3 0F 5E 05 disp32)
        uint8_t* divInsn = g_sym.updateBulletsSwitchAddr + 0xBF;
        if (divInsn[0] == 0xF3 && divInsn[1] == 0x0F && divInsn[2] == 0x5E && divInsn[3] == 0x05) {
            uint8_t* floatAddr = ResolveRel32(divInsn, 4, 8);
            float val = 0.0f;
            std::memcpy(&val, floatAddr, sizeof(val));
            if (val > 1.0f && val < 128.0f) {
                g_sym.laserScaleDivisor = val;
            }
        }
    }

    // 7. Player::OnUpdate Marisa-B bomb shot disable check (RVA 0x6b2d2)
    static constexpr int16_t kPatBombShot[] = {
        0x40, 0x38, 0xB7, 0xC8, 0x9E, 0x00, 0x00,
        0x74, 0x16,
        0x44, 0x38, 0x25, -1, -1, -1, -1,
        0x75, 0x0D,
        0x44, 0x38, 0x25, -1, -1, -1, -1,
        0x0F, 0x84, -1, -1, -1, -1,
    };
    g_sym.allowShotDuringBombAddr = FindUniquePattern(ts, tsz, kPatBombShot, sizeof(kPatBombShot) / sizeof(kPatBombShot[0]), count);

    // 8. Power 255 unlock & PowerUp SFX priority sites (optional, verified unique in th06nc.exe ver 1.03)
    static constexpr int16_t kPatEnemyDropP128[] = {
        0xB8, 0x80, 0x00, 0x00, 0x00,
        0x66, 0x39, 0x05, -1, -1, -1, -1,
        0xF3, 0x0F, 0x11, 0x44,
    };
    g_sym.enemyDropPower128Addr = FindUniquePattern(ts, tsz, kPatEnemyDropP128, sizeof(kPatEnemyDropP128) / sizeof(kPatEnemyDropP128[0]), count);

    static constexpr int16_t kPatGuiPowerCmp1[] = {
        0x0F, 0xB7, 0x05, -1, -1, -1, -1,
        0x66, 0x41, 0x3B, 0xC7,
        0x0F, 0x83, 0x00, 0x02, 0x00, 0x00,
    };
    g_sym.guiPowerCmp1Addr = FindUniquePattern(ts, tsz, kPatGuiPowerCmp1, sizeof(kPatGuiPowerCmp1) / sizeof(kPatGuiPowerCmp1[0]), count);

    static constexpr int16_t kPatGuiPowerCmp2[] = {
        0x0F, 0xB7, 0x05, -1, -1, -1, -1,
        0x66, 0x41, 0x3B, 0xC7,
        0x73, 0x2C,
        0x44, 0x8B, 0xC8,
    };
    g_sym.guiPowerCmp2Addr = FindUniquePattern(ts, tsz, kPatGuiPowerCmp2, sizeof(kPatGuiPowerCmp2) / sizeof(kPatGuiPowerCmp2[0]), count);

    static constexpr int16_t kPatItemCap1[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0xF3, 0x44, 0x0F, 0x10, 0x35, -1, -1, -1, -1,
        0x41, 0xBA, 0x00, 0xFF, 0xFF, 0xFF,
    };
    g_sym.itemMgrCapAddr[0] = FindUniquePattern(ts, tsz, kPatItemCap1, sizeof(kPatItemCap1) / sizeof(kPatItemCap1[0]), count);

    static constexpr int16_t kPatItemCap2[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x41, 0xBA, 0x00, 0xFF, 0xFF, 0xFF,
        0x41, 0xB9, 0x64, 0x00, 0x00, 0x00,
        0xF3, 0x41, 0x0F, 0x11, 0x46, 0x20,
    };
    g_sym.itemMgrCapAddr[1] = FindUniquePattern(ts, tsz, kPatItemCap2, sizeof(kPatItemCap2) / sizeof(kPatItemCap2[0]), count);

    static constexpr int16_t kPatItemCap3[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x48, 0x98,
        0x48, 0x8D, 0x0C, 0x80,
        0x41, 0x8B, 0x46, 0x18,
    };
    g_sym.itemMgrCapAddr[2] = FindUniquePattern(ts, tsz, kPatItemCap3, sizeof(kPatItemCap3) / sizeof(kPatItemCap3[0]), count);

    static constexpr int16_t kPatItemCap4[] = {
        0xBA, 0x80, 0x00, 0x00, 0x00,
        0x41, 0xBA, 0x00, 0xFF, 0xFF, 0xFF,
        0x41, 0xB9, 0x64, 0x00, 0x00, 0x00,
        0x81, 0xFF, 0x00, 0x04, 0x00, 0x00,
    };
    g_sym.itemMgrCapAddr[3] = FindUniquePattern(ts, tsz, kPatItemCap4, sizeof(kPatItemCap4) / sizeof(kPatItemCap4[0]), count);

    // ItemManager::OnUpdate PowerUp threshold table lookup (RVA 0x44684 -> RVA 0x34e150)
    static constexpr int16_t kPatPowerLevelTab[] = {
        0x83, 0xF8, 0x08,
        0x72, 0x15,
        0x0F, 0x1F, 0x80, 0x00, 0x00, 0x00, 0x00,
        0x48, 0xFF, 0xC7,
        0xFF, 0xC3,
        0x3B, 0x84, 0xBE, -1, -1, -1, -1,
        0x7D, 0xF2,
    };
    uint8_t* pwrTabInsn = FindUniquePattern(ts, tsz, kPatPowerLevelTab, sizeof(kPatPowerLevelTab) / sizeof(kPatPowerLevelTab[0]), count);
    if (pwrTabInsn) {
        uint32_t tabRva = 0;
        std::memcpy(&tabRva, pwrTabInsn + 20, sizeof(tabRva));
        g_sym.powerLevelTableAddr = reinterpret_cast<int32_t*>(g_sym.imageBase + tabRva);
    }

    // ItemManager::OnUpdate PowerUp SFX (0x1F) full-queue fallback sites (Small P @ 0x44814, Big P @ 0x44be7)
    static constexpr int16_t kPatSmallPwrSfx[] = {
        0xFF, 0xC1, 0x48, 0xFF, 0xC0, 0x83, 0xF9, 0x03, 0x7C, 0xE2,
        0x8B, 0xBC, 0x24, 0xF0, 0x00, 0x00, 0x00,
        0xB3, 0x01, 0x41, 0x88, 0x2E,
        0xE9, -1, -1, -1, -1,
        0x8B, 0xBC, 0x24, 0xF0, 0x00, 0x00, 0x00,
        0xB3, 0x01,
        0xC7, 0x84, 0x86, -1, -1, -1, -1, 0x1F, 0x00, 0x00, 0x00,
    };
    uint8_t* smallPwrSfxInsn = FindUniquePattern(ts, tsz, kPatSmallPwrSfx, sizeof(kPatSmallPwrSfx) / sizeof(kPatSmallPwrSfx[0]), count);
    if (smallPwrSfxInsn) {
        g_sym.itemMgrSmallPwrSfxFallbackAddr = smallPwrSfxInsn + 10;
        g_sym.itemMgrSmallPwrSfxWriteAddr = smallPwrSfxInsn + 27;
    }

    static constexpr int16_t kPatBigPwrSfx[] = {
        0x85, 0xD2,
        0x0F, 0x88, -1, -1, -1, -1,
        0x83, 0xFA, 0x1F,
        0x0F, 0x84, -1, -1, -1, -1,
        0xFF, 0xC1, 0x48, 0xFF, 0xC0, 0x83, 0xF9, 0x03, 0x7C, 0xDE,
        0x8B, 0xBC, 0x24, 0xF0, 0x00, 0x00, 0x00,
        0xB3, 0x01, 0x41, 0x88, 0x2E,
        0xE9, -1, -1, -1, -1,
    };
    uint8_t* bigPwrSfxInsn = FindUniquePattern(ts, tsz, kPatBigPwrSfx, sizeof(kPatBigPwrSfx) / sizeof(kPatBigPwrSfx[0]), count);
    if (bigPwrSfxInsn && g_sym.itemMgrSmallPwrSfxWriteAddr) {
        // Verify that Big P empty-slot branch (js rel32 at +2) targets the exact same write-0x1F site
        uint8_t* jsTarget = ResolveRel32(bigPwrSfxInsn + 2, 2, 6);
        if (jsTarget == g_sym.itemMgrSmallPwrSfxWriteAddr) {
            g_sym.itemMgrBigPwrSfxFallbackAddr = bigPwrSfxInsn + 27;
        }
    }

    // 9. ReplayManager::RegisterChain (RVA 0x6c920) -> g_ReplayManagerPtr (RVA 0xabae58)
    static constexpr int16_t kPatReplayReg[] = {
        0x48, 0x89, 0x5C, 0x24, 0x10,
        0x48, 0x89, 0x6C, 0x24, 0x20,
        0x57, 0x41, 0x56, 0x41, 0x57,
        0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8B, 0x1D, -1, -1, -1, -1,
        0x4C, 0x8B, 0xFA,
        0x44, 0x0F, 0xB6, 0xF1,
    };
    uint8_t* replayRegAddr = FindUniquePattern(ts, tsz, kPatReplayReg, sizeof(kPatReplayReg) / sizeof(kPatReplayReg[0]), count);
    if (replayRegAddr) {
        g_sym.replayRegisterChainAddr = replayRegAddr;
        g_sym.gReplayManagerPtr = reinterpret_cast<uint8_t**>(ResolveRel32(replayRegAddr + 19, 3, 7));
    }

    WriteLog("[TH06NCMod] Symbols resolved: RegChain=0x%zx, gPlayer=0x%zx, ReimuTab=0x%zx/0x%zx, MarisaTab=0x%zx/0x%zx, PowerTab=0x%zx, SfxPrio=%d, ReplayReg=0x%zx",
             static_cast<size_t>(g_sym.playerRegisterChainAddr - g_sym.imageBase),
             static_cast<size_t>(g_sym.gPlayer - g_sym.imageBase),
             static_cast<size_t>(reinterpret_cast<const uint8_t*>(g_sym.reimuAPowerTable) - g_sym.imageBase),
             static_cast<size_t>(reinterpret_cast<const uint8_t*>(g_sym.reimuBPowerTable) - g_sym.imageBase),
             static_cast<size_t>(reinterpret_cast<const uint8_t*>(g_sym.marisaAPowerTable) - g_sym.imageBase),
             static_cast<size_t>(reinterpret_cast<const uint8_t*>(g_sym.marisaBPowerTable) - g_sym.imageBase),
             g_sym.powerLevelTableAddr
                 ? static_cast<size_t>(reinterpret_cast<const uint8_t*>(g_sym.powerLevelTableAddr) - g_sym.imageBase)
                 : 0,
             (g_sym.itemMgrSmallPwrSfxFallbackAddr && g_sym.itemMgrBigPwrSfxFallbackAddr) ? 1 : 0,
             g_sym.replayRegisterChainAddr
                 ? static_cast<size_t>(g_sym.replayRegisterChainAddr - g_sym.imageBase)
                 : 0);
    return true;
}

}  // namespace th06mod
