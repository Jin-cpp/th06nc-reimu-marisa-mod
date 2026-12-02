#include "mod_common.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace th06mod {

ModConfig g_config{};

namespace {

wchar_t g_modDir[MAX_PATH] = {};
wchar_t g_logPath[MAX_PATH] = {};

bool FileExistsW(const wchar_t* path) {
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool EqualsIgnoreCaseW(const wchar_t* a, const wchar_t* b) {
    return _wcsicmp(a, b) == 0;
}

}  // namespace

void InitModPaths(HMODULE hModule) {
    DWORD len = GetModuleFileNameW(hModule, g_modDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        g_modDir[0] = L'\0';
        return;
    }
    wchar_t* slash = wcsrchr(g_modDir, L'\\');
    if (slash) {
        *(slash + 1) = L'\0';
    }
    _snwprintf_s(g_logPath, _TRUNCATE, L"%sth06nc_mod.log", g_modDir);
}

void ResetModLog() {
    if (!g_config.enableLog || g_logPath[0] == L'\0') {
        return;
    }
    HANDLE hFile = CreateFileW(
        g_logPath,
        GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(hFile);
    }
}

void WriteLog(const char* fmt, ...) {
    if (!g_config.enableLog || g_logPath[0] == L'\0') {
        return;
    }
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 2, fmt, args);
    va_end(args);
    if (n <= 0) {
        return;
    }
    if (static_cast<size_t>(n) > sizeof(buf) - 2) {
        n = static_cast<int>(sizeof(buf) - 2);
    }
    buf[n++] = '\r';
    buf[n++] = '\n';

    HANDLE hFile = CreateFileW(
        g_logPath,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hFile, buf, static_cast<DWORD>(n), &written, nullptr);
        CloseHandle(hFile);
    }
}

void LoadModConfig() {
    g_config = ModConfig{};

    wchar_t primaryIni[MAX_PATH] = {};
    wchar_t legacyModIni[MAX_PATH] = {};
    wchar_t legacyHomingIni[MAX_PATH] = {};
    _snwprintf_s(primaryIni, _TRUNCATE, L"%sth06nc_mod.ini", g_modDir);
    _snwprintf_s(legacyModIni, _TRUNCATE, L"%smarisa_mod.ini", g_modDir);
    _snwprintf_s(legacyHomingIni, _TRUNCATE, L"%smarisa_homing.ini", g_modDir);

    const bool hasPrimary = FileExistsW(primaryIni);
    const bool hasLegacyMod = !hasPrimary && FileExistsW(legacyModIni);
    const bool hasLegacyHoming = !hasPrimary && !hasLegacyMod && FileExistsW(legacyHomingIni);

    if (hasLegacyHoming) {
        // Backward compatibility with legacy marisa_homing.ini
        g_config.enabled = GetPrivateProfileIntW(L"MarisaAHoming", L"Enabled", 1, legacyHomingIni) != 0;
        g_config.rotateMissileSprite = GetPrivateProfileIntW(L"MarisaAHoming", L"RotateMissileSprite", 1, legacyHomingIni) != 0;
        g_config.enableLog = GetPrivateProfileIntW(L"MarisaAHoming", L"EnableLog", 1, legacyHomingIni) != 0;
        return;
    }

    const wchar_t* ini = hasLegacyMod ? legacyModIni : primaryIni;

    g_config.enabled = GetPrivateProfileIntW(L"General", L"Enabled", 1, ini) != 0;
    g_config.enableLog = GetPrivateProfileIntW(L"General", L"EnableLog", 1, ini) != 0;

    wchar_t strBuf[64] = {};
    GetPrivateProfileStringW(L"General", L"ApplyTo", L"Both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"MarisaA") || EqualsIgnoreCaseW(strBuf, L"A")) {
        g_config.applyTo = ApplyTarget::MarisaA;
    } else if (EqualsIgnoreCaseW(strBuf, L"MarisaB") || EqualsIgnoreCaseW(strBuf, L"B")) {
        g_config.applyTo = ApplyTarget::MarisaB;
    } else if (EqualsIgnoreCaseW(strBuf, L"None") || EqualsIgnoreCaseW(strBuf, L"Off") || EqualsIgnoreCaseW(strBuf, L"0")) {
        g_config.applyTo = ApplyTarget::None;
    } else {
        g_config.applyTo = ApplyTarget::Both;
    }

    // Marisa weapons
    g_config.enableMissiles = GetPrivateProfileIntW(L"Weapons", L"EnableMissiles", 1, ini) != 0;
    g_config.enableMissileHoming = GetPrivateProfileIntW(L"Weapons", L"EnableMissileHoming", 1, ini) != 0;
    g_config.rotateMissileSprite = GetPrivateProfileIntW(L"Weapons", L"RotateMissileSprite", 1, ini) != 0;
    g_config.enableLasers = GetPrivateProfileIntW(L"Weapons", L"EnableLasers", 1, ini) != 0;

    // Reimu weapons & bomb
    GetPrivateProfileStringW(L"Reimu", L"ApplyTo", L"Both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"ReimuA") || EqualsIgnoreCaseW(strBuf, L"A")) {
        g_config.reimuApplyTo = ReimuApplyTarget::ReimuA;
    } else if (EqualsIgnoreCaseW(strBuf, L"ReimuB") || EqualsIgnoreCaseW(strBuf, L"B")) {
        g_config.reimuApplyTo = ReimuApplyTarget::ReimuB;
    } else if (EqualsIgnoreCaseW(strBuf, L"None") || EqualsIgnoreCaseW(strBuf, L"Off") || EqualsIgnoreCaseW(strBuf, L"0")) {
        g_config.reimuApplyTo = ReimuApplyTarget::None;
    } else {
        g_config.reimuApplyTo = ReimuApplyTarget::Both;
    }

    g_config.reimuEnableNeedles = GetPrivateProfileIntW(L"Reimu", L"EnableNeedles", 1, ini) != 0;
    g_config.reimuEnableHoming = GetPrivateProfileIntW(L"Reimu", L"EnableHoming", 1, ini) != 0;
    g_config.reimuDoubleHoming = GetPrivateProfileIntW(L"Reimu", L"DoubleHomingBullets", 1, ini) != 0;
    g_config.reimuFastHoming = GetPrivateProfileIntW(L"Reimu", L"FastHomingSpeed", 1, ini) != 0;
    {
        int sparkMax = static_cast<int>(GetPrivateProfileIntW(L"Reimu", L"HitSparkMaxFrames", 2, ini));
        if (sparkMax < 0) {
            sparkMax = 0;
        } else if (sparkMax > 30) {
            sparkMax = 30;
        }
        g_config.reimuHitSparkMaxFrames = sparkMax;
    }

    GetPrivateProfileStringW(L"Reimu", L"PrimarySpeedMultiplier", L"1.5", strBuf, 64, ini);
    wchar_t* endPtr = nullptr;
    const double parsedSpd = wcstod(strBuf, &endPtr);
    if (endPtr != strBuf && parsedSpd >= 0.5 && parsedSpd <= 4.0) {
        g_config.reimuPrimarySpeedMult = static_cast<float>(parsedSpd);
    } else {
        g_config.reimuPrimarySpeedMult = 1.5f;
    }

    GetPrivateProfileStringW(L"Reimu", L"BombMode", L"both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"default") || EqualsIgnoreCaseW(strBuf, L"vanilla")) {
        g_config.reimuBombMode = ReimuBombMode::Default;
    } else if (EqualsIgnoreCaseW(strBuf, L"fantasyseal") || EqualsIgnoreCaseW(strBuf, L"fantasy") ||
               EqualsIgnoreCaseW(strBuf, L"a") || EqualsIgnoreCaseW(strBuf, L"reimua")) {
        g_config.reimuBombMode = ReimuBombMode::FantasySeal;
    } else if (EqualsIgnoreCaseW(strBuf, L"dreamseal") || EqualsIgnoreCaseW(strBuf, L"dream") ||
               EqualsIgnoreCaseW(strBuf, L"b") || EqualsIgnoreCaseW(strBuf, L"reimub")) {
        g_config.reimuBombMode = ReimuBombMode::DreamSeal;
    } else {
        g_config.reimuBombMode = ReimuBombMode::Both;
    }

    // Shared Power & Orbs (read UnlockPower255 with fallback to legacy UnlockPower256)
    const int pwr255 = static_cast<int>(GetPrivateProfileIntW(L"Power", L"UnlockPower255", -1, ini));
    if (pwr255 >= 0) {
        g_config.unlockPower255 = (pwr255 != 0);
    } else {
        g_config.unlockPower255 = GetPrivateProfileIntW(L"Power", L"UnlockPower256", 1, ini) != 0;
    }
    g_config.enableOrbEvolution = GetPrivateProfileIntW(L"Power", L"EnableOrbEvolution", 1, ini) != 0;

    g_config.tintOrbs = GetPrivateProfileIntW(L"Orbs", L"TintOrbs", 1, ini) != 0;
    GetPrivateProfileStringW(L"Orbs", L"OrbRotationSpeed", L"2.0", strBuf, 64, ini);
    endPtr = nullptr;
    const double parsedRot = wcstod(strBuf, &endPtr);
    if (endPtr != strBuf && parsedRot >= -30.0 && parsedRot <= 30.0) {
        g_config.orbRotationSpeed = static_cast<float>(parsedRot);
    } else {
        g_config.orbRotationSpeed = 2.0f;
    }
    g_config.outerOrbCounterRotate = GetPrivateProfileIntW(L"Orbs", L"OuterOrbCounterRotate", 1, ini) != 0;

    // Marisa Bomb
    GetPrivateProfileStringW(L"Bomb", L"BombMode", L"both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"default") || EqualsIgnoreCaseW(strBuf, L"vanilla")) {
        g_config.bombMode = BombMode::Default;
    } else if (EqualsIgnoreCaseW(strBuf, L"stardust") || EqualsIgnoreCaseW(strBuf, L"a") || EqualsIgnoreCaseW(strBuf, L"marisaa")) {
        g_config.bombMode = BombMode::Stardust;
    } else if (EqualsIgnoreCaseW(strBuf, L"masterspark") || EqualsIgnoreCaseW(strBuf, L"spark") || EqualsIgnoreCaseW(strBuf, L"b") || EqualsIgnoreCaseW(strBuf, L"marisab")) {
        g_config.bombMode = BombMode::MasterSpark;
    } else {
        g_config.bombMode = BombMode::Both;
    }

    g_config.masterSparkSlowdown = GetPrivateProfileIntW(L"Bomb", L"MasterSparkSlowdown", 1, ini) != 0;
    g_config.allowShotDuringBomb = GetPrivateProfileIntW(L"Bomb", L"AllowShotDuringBomb", 0, ini) != 0;
}

}  // namespace th06mod
