#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#define IDI_APP_ICON   101
#define IDR_WINMM_DLL  201

namespace th06gui {

enum class MarisaApplyTarget : int {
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

enum class MarisaBombMode : int {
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

enum class ActiveMode : int {
    FullEnhanced = 0,       // Card 1: Full Enhanced (with inline Dual Bomb switch)
    MarisaAHomingOnly = 1,  // Card 2: Marisa-A homing missiles only (no laser, vanilla Reimu/Power/Bomb)
    Paused = 2,             // Card 3: Paused (vanilla game)
    Custom = 3,             // Card 4: Custom mode (full toggles + saved presets + Advanced settings)
};

// Mirrors th06mod::ModConfig 1:1 with identical all-enabled factory defaults
struct GuiConfig {
    // [General]
    bool enabled = true;
    MarisaApplyTarget applyTo = MarisaApplyTarget::Both;
    bool enableLog = true;

    // [Weapons] (Marisa)
    bool enableMissiles = true;
    bool enableMissileHoming = true;
    bool rotateMissileSprite = true;
    bool enableLasers = true;

    // [Reimu]
    ReimuApplyTarget reimuApplyTo = ReimuApplyTarget::Both;
    bool reimuEnableNeedles = true;
    bool reimuEnableHoming = true;
    bool reimuDoubleHoming = true;
    bool reimuFastHoming = true;
    int reimuHitSparkMaxFrames = 2;
    float reimuPrimarySpeedMult = 1.5f;
    ReimuBombMode reimuBombMode = ReimuBombMode::Both;

    // [Power]
    bool unlockPower255 = true;
    bool enableOrbEvolution = true;

    // [Orbs]
    bool tintOrbs = true;
    float orbRotationSpeed = 2.0f;
    bool outerOrbCounterRotate = true;

    // [Bomb] (Marisa)
    MarisaBombMode bombMode = MarisaBombMode::Both;
    bool masterSparkSlowdown = true;
    bool allowShotDuringBomb = false;
};

constexpr size_t kMaxCustomPresets = 8;

struct SavedCustomPreset {
    std::wstring name;
    GuiConfig cfg{};
};

// Complete persistent state of the portable GUI manager (stored in <exeDir>\th06nc_mod_manager.ini on first edit)
struct ManagerState {
    ActiveMode mode = ActiveMode::FullEnhanced;
    bool fullDualBomb = true;        // Inline toggle inside Card 1 (default ON)
    GuiConfig customCfg{};           // Working configuration for Custom mode
    int activeCustomPresetIdx = -1;  // -1 if unsaved/modified, or 0..customPresets.size()-1
    std::vector<SavedCustomPreset> customPresets;
    std::wstring savedGameDir;       // Persisted only after first user modification
};

enum class InstallState : int {
    InvalidDir = 0,
    NotInstalled = 1,
    InstalledCurrent = 2,
    InstalledOutdated = 3,
};

// Path & Steam auto-detection
std::wstring NormalizeDirPath(const std::wstring& path);
bool IsValidGameDir(const std::wstring& dir);
std::vector<std::wstring> ParseSteamLibraryPathsFromVdf(const std::string& vdfText);
std::wstring DetectGameDirectory();

// Embedded winmm.dll resource & status inspection
bool GetEmbeddedWinmmDll(const uint8_t*& outPtr, size_t& outSize, HMODULE module = nullptr);
InstallState InspectInstallState(const std::wstring& gameDir, HMODULE module = nullptr);

// Game-folder Mod INI read/write (UTF-8 without BOM, 100% compatible with Win32 GetPrivateProfile*W)
bool LoadIniConfig(const std::wstring& iniPath, GuiConfig& outCfg);
bool LoadGameDirConfig(const std::wstring& gameDir, GuiConfig& outCfg, bool* outFromLegacy = nullptr);
std::string FormatIniUtf8(const GuiConfig& cfg);
bool SaveIniConfig(const std::wstring& iniPath, const GuiConfig& cfg, std::wstring& outErr);

// Install / Save / Uninstall / Log
bool InstallOrUpdateMod(const std::wstring& gameDir, const GuiConfig& cfg, std::wstring& outMsg, HMODULE module = nullptr);
bool SaveConfigOnly(const std::wstring& gameDir, const GuiConfig& cfg, std::wstring& outMsg);
bool UninstallMod(const std::wstring& gameDir, std::wstring& outMsg);
std::wstring ReadModLogTail(const std::wstring& gameDir, size_t maxLines = 10);

// Preset factories (all advanced settings strictly locked to factory defaults)
GuiConfig MakePresetFullEnhanced(bool dualBomb = true);
GuiConfig MakePresetMarisaAHomingOnly();
GuiConfig MakePresetPaused();
bool ConfigsEqual(const GuiConfig& a, const GuiConfig& b);

// Manager state & custom preset operations
GuiConfig GetEffectiveConfig(const ManagerState& state);
void CopyPresetToCustom(ManagerState& state, ActiveMode sourcePreset);
int SaveOrUpdateCustomPreset(ManagerState& state, const std::wstring& rawName, std::wstring& outErr);
bool DeleteCustomPreset(ManagerState& state, int index);
bool ApplySavedCustomPreset(ManagerState& state, int index);
void SyncActiveCustomPresetMatch(ManagerState& state);

// Portable manager config (<exeDir>\th06nc_mod_manager.ini), UTF-8 lossless, lazy-created on first modification
std::wstring GetManagerConfigPath();
bool LoadManagerState(const std::wstring& path, ManagerState& outState);
bool SaveManagerState(const std::wstring& path, const ManagerState& state, std::wstring& outErr);

}  // namespace th06gui
