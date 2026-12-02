#include "mod_common.h"

#include <cstdio>
#include <cwchar>

#include "winmm_exports.inc"

extern "C" {
void* g_winmm_procs[kWinmmExportCount] = {};
void EnsureWinmmLoaded();
}

namespace {

HMODULE g_selfModule = nullptr;
HMODULE g_realWinmm = nullptr;
INIT_ONCE g_winmmInitOnce = INIT_ONCE_STATIC_INIT;

BOOL CALLBACK InitRealWinmmCallback(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t sysDir[MAX_PATH] = {};
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH - 16) {
        return FALSE;
    }
    wchar_t realPath[MAX_PATH] = {};
    _snwprintf_s(realPath, _TRUNCATE, L"%s\\winmm.dll", sysDir);

    HMODULE h = LoadLibraryW(realPath);
    if (!h || h == g_selfModule) {
        return FALSE;
    }
    g_realWinmm = h;

    for (size_t i = 0; i < kWinmmExportCount; ++i) {
        FARPROC p = nullptr;
        if (kWinmmExports[i].name != nullptr) {
            p = GetProcAddress(h, kWinmmExports[i].name);
        } else {
            p = GetProcAddress(h, MAKEINTRESOURCEA(kWinmmExports[i].ordinal));
        }
        g_winmm_procs[i] = reinterpret_cast<void*>(p);
    }
    return TRUE;
}

void StartupMod() {
    using namespace th06mod;

    ResetModLog();

    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    const wchar_t* exeName = wcsrchr(exePath, L'\\');
    exeName = exeName ? (exeName + 1) : exePath;

    HMODULE mainMod = GetModuleHandleW(nullptr);
    WriteLog("[TH06NCMod] Loaded into '%ls' (ImageBase=0x%p) | Enabled=%d Marisa[Apply=%d M=%d H=%d R=%d L=%d Bomb=%d] Reimu[Apply=%d N=%d H=%d 2xH=%d FastH=%d SparkMax=%d Spd=%.2f Bomb=%d] Shared[P255=%d OrbEvo=%d Tint=%d Rot=%.2f CntRot=%d]",
             exeName,
             static_cast<void*>(mainMod),
             g_config.enabled ? 1 : 0,
             static_cast<int>(g_config.applyTo),
             g_config.enableMissiles ? 1 : 0,
             g_config.enableMissileHoming ? 1 : 0,
             g_config.rotateMissileSprite ? 1 : 0,
             g_config.enableLasers ? 1 : 0,
             static_cast<int>(g_config.bombMode),
             static_cast<int>(g_config.reimuApplyTo),
             g_config.reimuEnableNeedles ? 1 : 0,
             g_config.reimuEnableHoming ? 1 : 0,
             g_config.reimuDoubleHoming ? 1 : 0,
             g_config.reimuFastHoming ? 1 : 0,
             g_config.reimuHitSparkMaxFrames,
             static_cast<double>(g_config.reimuPrimarySpeedMult),
             static_cast<int>(g_config.reimuBombMode),
             g_config.unlockPower255 ? 1 : 0,
             g_config.enableOrbEvolution ? 1 : 0,
             g_config.tintOrbs ? 1 : 0,
             static_cast<double>(g_config.orbRotationSpeed),
             g_config.outerOrbCounterRotate ? 1 : 0);

    if (!g_config.enabled) {
        WriteLog("[TH06NCMod] Disabled via config; leaving game unmodified.");
        return;
    }

    if (!ResolveGameSymbols(mainMod)) {
        return;
    }
    InstallGameplayMod();
}

}  // namespace

extern "C" void EnsureWinmmLoaded() {
    InitOnceExecuteOnce(&g_winmmInitOnce, InitRealWinmmCallback, nullptr, nullptr);
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_selfModule = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
        th06mod::InitModPaths(hinstDLL);
        th06mod::LoadModConfig();
        StartupMod();
    } else if (fdwReason == DLL_PROCESS_DETACH && lpvReserved == nullptr) {
        if (g_realWinmm) {
            FreeLibrary(g_realWinmm);
            g_realWinmm = nullptr;
        }
    }
    return TRUE;
}
