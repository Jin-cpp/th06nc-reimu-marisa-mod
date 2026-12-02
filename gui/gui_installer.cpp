#include "gui_common.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <map>

namespace th06gui {

namespace {

constexpr const wchar_t* kPrimaryIniName = L"th06nc_mod.ini";
constexpr const wchar_t* kPrimaryLogName = L"th06nc_mod.log";
constexpr const wchar_t* kLegacyModIniName = L"marisa_mod.ini";
constexpr const wchar_t* kLegacyModLogName = L"marisa_mod.log";
constexpr const wchar_t* kLegacyHomingIniName = L"marisa_homing.ini";
constexpr const wchar_t* kLegacyHomingLogName = L"marisa_homing.log";
constexpr const wchar_t* kManagerIniName = L"th06nc_mod_manager.ini";

bool FileExistsW(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirExistsW(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool EqualsIgnoreCaseW(const wchar_t* a, const wchar_t* b) {
    return _wcsicmp(a, b) == 0;
}

bool EqualsIgnoreCaseA(const std::string& a, const char* b) {
    return _stricmp(a.c_str(), b) == 0;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) {
        len = MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        if (len <= 0) {
            return {};
        }
        std::wstring out(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
        return out;
    }
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::string WideToUtf8(const std::wstring& ws) {
    if (ws.empty()) {
        return {};
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring TrimWide(const std::wstring& s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n')) {
        ++b;
    }
    size_t e = s.size();
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n')) {
        --e;
    }
    return s.substr(b, e - b);
}

std::string TrimAscii(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) {
        ++b;
    }
    size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) {
        --e;
    }
    return s.substr(b, e - b);
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& outBytes) {
    outBytes.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 64LL * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    outBytes.resize(static_cast<size_t>(sz.QuadPart));
    size_t total = 0;
    while (total < outBytes.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(outBytes.size() - total, 1024 * 1024));
        DWORD got = 0;
        if (!ReadFile(h, outBytes.data() + total, chunk, &got, nullptr) || got == 0) {
            CloseHandle(h);
            outBytes.clear();
            return false;
        }
        total += got;
    }
    CloseHandle(h);
    return true;
}

bool WriteFileBytes(const std::wstring& path, const void* data, size_t size, DWORD& outErr) {
    outErr = ERROR_SUCCESS;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                           nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        outErr = GetLastError();
        return false;
    }
    const auto* ptr = static_cast<const uint8_t*>(data);
    size_t writtenTotal = 0;
    while (writtenTotal < size) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(size - writtenTotal, 1024 * 1024));
        DWORD wrote = 0;
        if (!WriteFile(h, ptr + writtenTotal, chunk, &wrote, nullptr) || wrote == 0) {
            outErr = GetLastError();
            CloseHandle(h);
            return false;
        }
        writtenTotal += wrote;
    }
    CloseHandle(h);
    return true;
}

std::wstring ReadRegistryString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD type = 0;
    DWORD cb = sizeof(buf) - sizeof(wchar_t);
    std::wstring res;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) {
        res = buf;
    }
    RegCloseKey(hKey);
    return res;
}

std::wstring FormatWin32IoHint(const wchar_t* fileName, DWORD err) {
    if (err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION) {
        return std::wstring(L"无法写入 ") + fileName + L"：文件正在被占用，请先关闭游戏后重试。";
    }
    if (err == ERROR_ACCESS_DENIED) {
        return std::wstring(L"无法写入 ") + fileName + L"：权限不足或文件被占用，请检查目录权限或先关闭游戏。";
    }
    wchar_t buf[160] = {};
    _snwprintf_s(buf, _TRUNCATE, L"写入 %s 失败（系统错误码 %lu）。", fileName, static_cast<unsigned long>(err));
    return buf;
}

void CleanupLegacyFiles(const std::wstring& gameDir) {
    const wchar_t* const legacyNames[] = {
        kLegacyModIniName,
        kLegacyModLogName,
        kLegacyHomingIniName,
        kLegacyHomingLogName,
    };
    for (const wchar_t* name : legacyNames) {
        std::wstring p = gameDir + L"\\" + name;
        if (FileExistsW(p)) {
            DeleteFileW(p.c_str());
        }
    }
}

bool FloatNear(float a, float b) {
    return std::fabs(a - b) < 1e-3f;
}

const char* MarisaApplyToStr(MarisaApplyTarget t) {
    switch (t) {
        case MarisaApplyTarget::MarisaA: return "MarisaA";
        case MarisaApplyTarget::MarisaB: return "MarisaB";
        case MarisaApplyTarget::None: return "None";
        case MarisaApplyTarget::Both:
        default: return "Both";
    }
}

MarisaApplyTarget ParseMarisaApply(const std::string& s) {
    if (EqualsIgnoreCaseA(s, "MarisaA") || EqualsIgnoreCaseA(s, "A")) return MarisaApplyTarget::MarisaA;
    if (EqualsIgnoreCaseA(s, "MarisaB") || EqualsIgnoreCaseA(s, "B")) return MarisaApplyTarget::MarisaB;
    if (EqualsIgnoreCaseA(s, "None") || EqualsIgnoreCaseA(s, "Off") || EqualsIgnoreCaseA(s, "0")) return MarisaApplyTarget::None;
    return MarisaApplyTarget::Both;
}

const char* ReimuApplyToStr(ReimuApplyTarget t) {
    switch (t) {
        case ReimuApplyTarget::ReimuA: return "ReimuA";
        case ReimuApplyTarget::ReimuB: return "ReimuB";
        case ReimuApplyTarget::None: return "None";
        case ReimuApplyTarget::Both:
        default: return "Both";
    }
}

ReimuApplyTarget ParseReimuApply(const std::string& s) {
    if (EqualsIgnoreCaseA(s, "ReimuA") || EqualsIgnoreCaseA(s, "A")) return ReimuApplyTarget::ReimuA;
    if (EqualsIgnoreCaseA(s, "ReimuB") || EqualsIgnoreCaseA(s, "B")) return ReimuApplyTarget::ReimuB;
    if (EqualsIgnoreCaseA(s, "None") || EqualsIgnoreCaseA(s, "Off") || EqualsIgnoreCaseA(s, "0")) return ReimuApplyTarget::None;
    return ReimuApplyTarget::Both;
}

const char* MarisaBombToStr(MarisaBombMode m) {
    switch (m) {
        case MarisaBombMode::Default: return "default";
        case MarisaBombMode::Stardust: return "stardust";
        case MarisaBombMode::MasterSpark: return "masterspark";
        case MarisaBombMode::Both:
        default: return "both";
    }
}

MarisaBombMode ParseMarisaBomb(const std::string& s) {
    if (EqualsIgnoreCaseA(s, "default") || EqualsIgnoreCaseA(s, "vanilla")) return MarisaBombMode::Default;
    if (EqualsIgnoreCaseA(s, "stardust") || EqualsIgnoreCaseA(s, "a") || EqualsIgnoreCaseA(s, "marisaa")) return MarisaBombMode::Stardust;
    if (EqualsIgnoreCaseA(s, "masterspark") || EqualsIgnoreCaseA(s, "spark") || EqualsIgnoreCaseA(s, "b") || EqualsIgnoreCaseA(s, "marisab")) return MarisaBombMode::MasterSpark;
    return MarisaBombMode::Both;
}

const char* ReimuBombToStr(ReimuBombMode m) {
    switch (m) {
        case ReimuBombMode::Default: return "default";
        case ReimuBombMode::FantasySeal: return "fantasyseal";
        case ReimuBombMode::DreamSeal: return "dreamseal";
        case ReimuBombMode::Both:
        default: return "both";
    }
}

ReimuBombMode ParseReimuBomb(const std::string& s) {
    if (EqualsIgnoreCaseA(s, "default") || EqualsIgnoreCaseA(s, "vanilla")) return ReimuBombMode::Default;
    if (EqualsIgnoreCaseA(s, "fantasyseal") || EqualsIgnoreCaseA(s, "fantasy") || EqualsIgnoreCaseA(s, "a") || EqualsIgnoreCaseA(s, "reimua")) return ReimuBombMode::FantasySeal;
    if (EqualsIgnoreCaseA(s, "dreamseal") || EqualsIgnoreCaseA(s, "dream") || EqualsIgnoreCaseA(s, "b") || EqualsIgnoreCaseA(s, "reimub")) return ReimuBombMode::DreamSeal;
    return ReimuBombMode::Both;
}

const char* ActiveModeToStr(ActiveMode m) {
    switch (m) {
        case ActiveMode::MarisaAHomingOnly: return "marisa_a_homing";
        case ActiveMode::Paused: return "paused";
        case ActiveMode::Custom: return "custom";
        case ActiveMode::FullEnhanced:
        default: return "full";
    }
}

ActiveMode ParseActiveMode(const std::string& s) {
    if (EqualsIgnoreCaseA(s, "marisa_a_homing") || EqualsIgnoreCaseA(s, "marisaa")) return ActiveMode::MarisaAHomingOnly;
    if (EqualsIgnoreCaseA(s, "paused") || EqualsIgnoreCaseA(s, "vanilla")) return ActiveMode::Paused;
    if (EqualsIgnoreCaseA(s, "custom")) return ActiveMode::Custom;
    return ActiveMode::FullEnhanced;
}

using SectionMap = std::map<std::string, std::map<std::string, std::string>>;

SectionMap ParseUtf8Ini(const std::string& text) {
    SectionMap out;
    std::string curSec;
    size_t pos = 0;
    // Strip optional UTF-8 BOM
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        pos = 3;
    }
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) {
            nl = text.size();
        }
        std::string line = TrimAscii(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            curSec = TrimAscii(line.substr(1, line.size() - 2));
            continue;
        }
        size_t eq = line.find('=');
        if (eq != std::string::npos && !curSec.empty()) {
            std::string k = TrimAscii(line.substr(0, eq));
            std::string v = TrimAscii(line.substr(eq + 1));
            if (!k.empty()) {
                out[curSec][k] = v;
            }
        }
    }
    return out;
}

bool GetBoolKey(const std::map<std::string, std::string>& kv, const char* key, bool defVal) {
    auto it = kv.find(key);
    if (it == kv.end() || it->second.empty()) {
        return defVal;
    }
    return std::atoi(it->second.c_str()) != 0;
}

int GetIntKey(const std::map<std::string, std::string>& kv, const char* key, int defVal) {
    auto it = kv.find(key);
    if (it == kv.end() || it->second.empty()) {
        return defVal;
    }
    return std::atoi(it->second.c_str());
}

float GetFloatKey(const std::map<std::string, std::string>& kv, const char* key, float defVal, float minVal, float maxVal) {
    auto it = kv.find(key);
    if (it == kv.end() || it->second.empty()) {
        return defVal;
    }
    char* endPtr = nullptr;
    double v = std::strtod(it->second.c_str(), &endPtr);
    if (endPtr == it->second.c_str() || v < static_cast<double>(minVal) || v > static_cast<double>(maxVal)) {
        return defVal;
    }
    return static_cast<float>(v);
}

std::string GetStrKey(const std::map<std::string, std::string>& kv, const char* key, const char* defVal) {
    auto it = kv.find(key);
    if (it == kv.end()) {
        return defVal;
    }
    return it->second;
}

void AppendFlatConfigSection(std::string& out, const char* secName, const std::wstring* optionalName, const GuiConfig& cfg) {
    char numSpd[32] = {};
    snprintf(numSpd, sizeof(numSpd), "%.2f", static_cast<double>(std::clamp(cfg.reimuPrimarySpeedMult, 0.5f, 4.0f)));
    char numRot[32] = {};
    snprintf(numRot, sizeof(numRot), "%.1f", static_cast<double>(std::clamp(cfg.orbRotationSpeed, -30.0f, 30.0f)));

    char buf[2048] = {};
    out += "[";
    out += secName;
    out += "]\r\n";
    if (optionalName != nullptr) {
        out += "Name=";
        out += WideToUtf8(*optionalName);
        out += "\r\n";
    }
    snprintf(
        buf, sizeof(buf),
        "Enabled=%d\r\n"
        "ApplyTo=%s\r\n"
        "EnableLog=%d\r\n"
        "EnableMissiles=%d\r\n"
        "EnableMissileHoming=%d\r\n"
        "RotateMissileSprite=%d\r\n"
        "EnableLasers=%d\r\n"
        "ReimuApplyTo=%s\r\n"
        "ReimuEnableNeedles=%d\r\n"
        "ReimuEnableHoming=%d\r\n"
        "ReimuDoubleHoming=%d\r\n"
        "ReimuFastHoming=%d\r\n"
        "ReimuHitSparkMaxFrames=%d\r\n"
        "ReimuPrimarySpeedMult=%s\r\n"
        "ReimuBombMode=%s\r\n"
        "UnlockPower255=%d\r\n"
        "EnableOrbEvolution=%d\r\n"
        "TintOrbs=%d\r\n"
        "OrbRotationSpeed=%s\r\n"
        "OuterOrbCounterRotate=%d\r\n"
        "BombMode=%s\r\n"
        "MasterSparkSlowdown=%d\r\n"
        "AllowShotDuringBomb=%d\r\n\r\n",
        cfg.enabled ? 1 : 0,
        MarisaApplyToStr(cfg.applyTo),
        cfg.enableLog ? 1 : 0,
        cfg.enableMissiles ? 1 : 0,
        cfg.enableMissileHoming ? 1 : 0,
        cfg.rotateMissileSprite ? 1 : 0,
        cfg.enableLasers ? 1 : 0,
        ReimuApplyToStr(cfg.reimuApplyTo),
        cfg.reimuEnableNeedles ? 1 : 0,
        cfg.reimuEnableHoming ? 1 : 0,
        cfg.reimuDoubleHoming ? 1 : 0,
        cfg.reimuFastHoming ? 1 : 0,
        std::clamp(cfg.reimuHitSparkMaxFrames, 0, 30),
        numSpd,
        ReimuBombToStr(cfg.reimuBombMode),
        cfg.unlockPower255 ? 1 : 0,
        cfg.enableOrbEvolution ? 1 : 0,
        cfg.tintOrbs ? 1 : 0,
        numRot,
        cfg.outerOrbCounterRotate ? 1 : 0,
        MarisaBombToStr(cfg.bombMode),
        cfg.masterSparkSlowdown ? 1 : 0,
        cfg.allowShotDuringBomb ? 1 : 0);
    out += buf;
}

GuiConfig ParseFlatConfigSection(const std::map<std::string, std::string>& kv) {
    GuiConfig cfg{};
    cfg.enabled = GetBoolKey(kv, "Enabled", true);
    cfg.applyTo = ParseMarisaApply(GetStrKey(kv, "ApplyTo", "Both"));
    cfg.enableLog = GetBoolKey(kv, "EnableLog", true);
    cfg.enableMissiles = GetBoolKey(kv, "EnableMissiles", true);
    cfg.enableMissileHoming = GetBoolKey(kv, "EnableMissileHoming", true);
    cfg.rotateMissileSprite = GetBoolKey(kv, "RotateMissileSprite", true);
    cfg.enableLasers = GetBoolKey(kv, "EnableLasers", true);

    cfg.reimuApplyTo = ParseReimuApply(GetStrKey(kv, "ReimuApplyTo", "Both"));
    cfg.reimuEnableNeedles = GetBoolKey(kv, "ReimuEnableNeedles", true);
    cfg.reimuEnableHoming = GetBoolKey(kv, "ReimuEnableHoming", true);
    cfg.reimuDoubleHoming = GetBoolKey(kv, "ReimuDoubleHoming", true);
    cfg.reimuFastHoming = GetBoolKey(kv, "ReimuFastHoming", true);
    cfg.reimuHitSparkMaxFrames = std::clamp(GetIntKey(kv, "ReimuHitSparkMaxFrames", 2), 0, 30);
    cfg.reimuPrimarySpeedMult = GetFloatKey(kv, "ReimuPrimarySpeedMult", 1.5f, 0.5f, 4.0f);
    cfg.reimuBombMode = ParseReimuBomb(GetStrKey(kv, "ReimuBombMode", "both"));

    cfg.unlockPower255 = GetBoolKey(kv, "UnlockPower255", true);
    cfg.enableOrbEvolution = GetBoolKey(kv, "EnableOrbEvolution", true);
    cfg.tintOrbs = GetBoolKey(kv, "TintOrbs", true);
    cfg.orbRotationSpeed = GetFloatKey(kv, "OrbRotationSpeed", 2.0f, -30.0f, 30.0f);
    cfg.outerOrbCounterRotate = GetBoolKey(kv, "OuterOrbCounterRotate", true);

    cfg.bombMode = ParseMarisaBomb(GetStrKey(kv, "BombMode", "both"));
    cfg.masterSparkSlowdown = GetBoolKey(kv, "MasterSparkSlowdown", true);
    cfg.allowShotDuringBomb = GetBoolKey(kv, "AllowShotDuringBomb", false);
    return cfg;
}

}  // namespace

bool ConfigsEqual(const GuiConfig& a, const GuiConfig& b) {
    return a.enabled == b.enabled &&
           a.applyTo == b.applyTo &&
           a.enableLog == b.enableLog &&
           a.enableMissiles == b.enableMissiles &&
           a.enableMissileHoming == b.enableMissileHoming &&
           a.rotateMissileSprite == b.rotateMissileSprite &&
           a.enableLasers == b.enableLasers &&
           a.reimuApplyTo == b.reimuApplyTo &&
           a.reimuEnableNeedles == b.reimuEnableNeedles &&
           a.reimuEnableHoming == b.reimuEnableHoming &&
           a.reimuDoubleHoming == b.reimuDoubleHoming &&
           a.reimuFastHoming == b.reimuFastHoming &&
           a.reimuHitSparkMaxFrames == b.reimuHitSparkMaxFrames &&
           FloatNear(a.reimuPrimarySpeedMult, b.reimuPrimarySpeedMult) &&
           a.reimuBombMode == b.reimuBombMode &&
           a.unlockPower255 == b.unlockPower255 &&
           a.enableOrbEvolution == b.enableOrbEvolution &&
           a.tintOrbs == b.tintOrbs &&
           FloatNear(a.orbRotationSpeed, b.orbRotationSpeed) &&
           a.outerOrbCounterRotate == b.outerOrbCounterRotate &&
           a.bombMode == b.bombMode &&
           a.masterSparkSlowdown == b.masterSparkSlowdown &&
           a.allowShotDuringBomb == b.allowShotDuringBomb;
}

std::wstring NormalizeDirPath(const std::wstring& path) {
    if (path.empty()) {
        return {};
    }
    std::wstring out = path;
    for (wchar_t& ch : out) {
        if (ch == L'/') {
            ch = L'\\';
        }
    }
    while (!out.empty() && (out.front() == L'"' || out.front() == L' ')) {
        out.erase(out.begin());
    }
    while (!out.empty() && (out.back() == L'"' || out.back() == L' ')) {
        out.pop_back();
    }
    if (FileExistsW(out)) {
        size_t pos = out.find_last_of(L'\\');
        if (pos != std::wstring::npos) {
            out.resize(pos);
        }
    }
    while (out.size() > 3 && out.back() == L'\\') {
        out.pop_back();
    }
    return out;
}

bool IsValidGameDir(const std::wstring& dir) {
    if (dir.empty() || !DirExistsW(dir)) {
        return false;
    }
    return FileExistsW(dir + L"\\th06nc.exe");
}

std::vector<std::wstring> ParseSteamLibraryPathsFromVdf(const std::string& vdfText) {
    std::vector<std::wstring> result;
    std::vector<std::string> tokens;
    tokens.reserve(128);

    size_t i = 0;
    const size_t n = vdfText.size();
    while (i < n) {
        if (vdfText[i] == '"') {
            ++i;
            std::string tok;
            while (i < n && vdfText[i] != '"') {
                if (vdfText[i] == '\\' && i + 1 < n) {
                    ++i;
                }
                tok.push_back(vdfText[i++]);
            }
            if (i < n && vdfText[i] == '"') {
                ++i;
            }
            tokens.push_back(std::move(tok));
        } else if (vdfText[i] == '/' && i + 1 < n && vdfText[i + 1] == '/') {
            while (i < n && vdfText[i] != '\n') {
                ++i;
            }
        } else {
            ++i;
        }
    }

    auto addUnique = [&](const std::string& raw) {
        std::wstring p = NormalizeDirPath(Utf8ToWide(raw));
        if (p.size() < 3) {
            return;
        }
        for (const auto& existing : result) {
            if (_wcsicmp(existing.c_str(), p.c_str()) == 0) {
                return;
            }
        }
        result.push_back(std::move(p));
    };

    for (size_t k = 0; k + 1 < tokens.size(); ++k) {
        const std::string& key = tokens[k];
        const std::string& val = tokens[k + 1];
        if (_stricmp(key.c_str(), "path") == 0) {
            addUnique(val);
            ++k;
        } else if (!key.empty() &&
                   std::all_of(key.begin(), key.end(), [](unsigned char c) { return c >= '0' && c <= '9'; }) &&
                   val.size() >= 3 && val[1] == ':') {
            addUnique(val);
            ++k;
        }
    }
    return result;
}

std::wstring DetectGameDirectory() {
    auto checkCandidate = [](const std::wstring& dir) -> std::wstring {
        std::wstring norm = NormalizeDirPath(dir);
        return IsValidGameDir(norm) ? norm : std::wstring{};
    };

    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) > 0) {
        std::wstring selfDir = NormalizeDirPath(exePath);
        if (auto found = checkCandidate(selfDir); !found.empty()) {
            return found;
        }
    }

    std::vector<std::wstring> steamRoots;
    auto pushSteamRoot = [&](const std::wstring& raw) {
        std::wstring norm = NormalizeDirPath(raw);
        if (norm.empty()) return;
        for (const auto& s : steamRoots) {
            if (_wcsicmp(s.c_str(), norm.c_str()) == 0) return;
        }
        steamRoots.push_back(std::move(norm));
    };
    pushSteamRoot(ReadRegistryString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"));
    pushSteamRoot(ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"));
    pushSteamRoot(ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"));

    for (const auto& steamRoot : steamRoots) {
        if (auto found = checkCandidate(steamRoot + L"\\steamapps\\common\\th06nc"); !found.empty()) {
            return found;
        }
        std::vector<uint8_t> vdfBytes;
        if (ReadFileBytes(steamRoot + L"\\steamapps\\libraryfolders.vdf", vdfBytes) && !vdfBytes.empty()) {
            std::string vdfText(reinterpret_cast<const char*>(vdfBytes.data()), vdfBytes.size());
            auto libs = ParseSteamLibraryPathsFromVdf(vdfText);
            for (const auto& lib : libs) {
                if (auto found = checkCandidate(lib + L"\\steamapps\\common\\th06nc"); !found.empty()) {
                    return found;
                }
            }
        }
    }

    static constexpr const wchar_t* kCommonSuffixes[] = {
        L":\\SteamLibrary\\steamapps\\common\\th06nc",
        L":\\Steam\\steamapps\\common\\th06nc",
        L":\\Program Files (x86)\\Steam\\steamapps\\common\\th06nc",
        L":\\Games\\Steam\\steamapps\\common\\th06nc",
    };
    for (wchar_t drive = L'C'; drive <= L'H'; ++drive) {
        for (const wchar_t* suf : kCommonSuffixes) {
            std::wstring cand(1, drive);
            cand += suf;
            if (auto found = checkCandidate(cand); !found.empty()) {
                return found;
            }
        }
    }

    return {};
}

bool GetEmbeddedWinmmDll(const uint8_t*& outPtr, size_t& outSize, HMODULE module) {
    outPtr = nullptr;
    outSize = 0;
    HMODULE hMod = module ? module : GetModuleHandleW(nullptr);
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(IDR_WINMM_DLL), RT_RCDATA);
    if (!hRes) {
        return false;
    }
    DWORD sz = SizeofResource(hMod, hRes);
    if (sz == 0) {
        return false;
    }
    HGLOBAL hMem = LoadResource(hMod, hRes);
    if (!hMem) {
        return false;
    }
    const void* ptr = LockResource(hMem);
    if (!ptr) {
        return false;
    }
    outPtr = static_cast<const uint8_t*>(ptr);
    outSize = static_cast<size_t>(sz);
    return true;
}

InstallState InspectInstallState(const std::wstring& gameDir, HMODULE module) {
    if (!IsValidGameDir(gameDir)) {
        return InstallState::InvalidDir;
    }
    const std::wstring dllPath = gameDir + L"\\winmm.dll";
    if (!FileExistsW(dllPath)) {
        return InstallState::NotInstalled;
    }
    const uint8_t* embPtr = nullptr;
    size_t embSize = 0;
    if (!GetEmbeddedWinmmDll(embPtr, embSize, module)) {
        return InstallState::InstalledCurrent;
    }
    std::vector<uint8_t> diskBytes;
    if (!ReadFileBytes(dllPath, diskBytes)) {
        return InstallState::InstalledOutdated;
    }
    if (diskBytes.size() == embSize && std::memcmp(diskBytes.data(), embPtr, embSize) == 0) {
        return InstallState::InstalledCurrent;
    }
    return InstallState::InstalledOutdated;
}

bool LoadIniConfig(const std::wstring& iniPath, GuiConfig& outCfg) {
    outCfg = GuiConfig{};
    if (!FileExistsW(iniPath)) {
        return false;
    }
    const wchar_t* ini = iniPath.c_str();
    wchar_t strBuf[64] = {};

    outCfg.enabled = GetPrivateProfileIntW(L"General", L"Enabled", 1, ini) != 0;
    outCfg.enableLog = GetPrivateProfileIntW(L"General", L"EnableLog", 1, ini) != 0;

    GetPrivateProfileStringW(L"General", L"ApplyTo", L"Both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"MarisaA") || EqualsIgnoreCaseW(strBuf, L"A")) {
        outCfg.applyTo = MarisaApplyTarget::MarisaA;
    } else if (EqualsIgnoreCaseW(strBuf, L"MarisaB") || EqualsIgnoreCaseW(strBuf, L"B")) {
        outCfg.applyTo = MarisaApplyTarget::MarisaB;
    } else if (EqualsIgnoreCaseW(strBuf, L"None") || EqualsIgnoreCaseW(strBuf, L"Off") || EqualsIgnoreCaseW(strBuf, L"0")) {
        outCfg.applyTo = MarisaApplyTarget::None;
    } else {
        outCfg.applyTo = MarisaApplyTarget::Both;
    }

    outCfg.enableMissiles = GetPrivateProfileIntW(L"Weapons", L"EnableMissiles", 1, ini) != 0;
    outCfg.enableMissileHoming = GetPrivateProfileIntW(L"Weapons", L"EnableMissileHoming", 1, ini) != 0;
    outCfg.rotateMissileSprite = GetPrivateProfileIntW(L"Weapons", L"RotateMissileSprite", 1, ini) != 0;
    outCfg.enableLasers = GetPrivateProfileIntW(L"Weapons", L"EnableLasers", 1, ini) != 0;

    GetPrivateProfileStringW(L"Reimu", L"ApplyTo", L"Both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"ReimuA") || EqualsIgnoreCaseW(strBuf, L"A")) {
        outCfg.reimuApplyTo = ReimuApplyTarget::ReimuA;
    } else if (EqualsIgnoreCaseW(strBuf, L"ReimuB") || EqualsIgnoreCaseW(strBuf, L"B")) {
        outCfg.reimuApplyTo = ReimuApplyTarget::ReimuB;
    } else if (EqualsIgnoreCaseW(strBuf, L"None") || EqualsIgnoreCaseW(strBuf, L"Off") || EqualsIgnoreCaseW(strBuf, L"0")) {
        outCfg.reimuApplyTo = ReimuApplyTarget::None;
    } else {
        outCfg.reimuApplyTo = ReimuApplyTarget::Both;
    }

    outCfg.reimuEnableNeedles = GetPrivateProfileIntW(L"Reimu", L"EnableNeedles", 1, ini) != 0;
    outCfg.reimuEnableHoming = GetPrivateProfileIntW(L"Reimu", L"EnableHoming", 1, ini) != 0;
    outCfg.reimuDoubleHoming = GetPrivateProfileIntW(L"Reimu", L"DoubleHomingBullets", 1, ini) != 0;
    outCfg.reimuFastHoming = GetPrivateProfileIntW(L"Reimu", L"FastHomingSpeed", 1, ini) != 0;
    {
        int spark = static_cast<int>(GetPrivateProfileIntW(L"Reimu", L"HitSparkMaxFrames", 2, ini));
        outCfg.reimuHitSparkMaxFrames = std::clamp(spark, 0, 30);
    }

    GetPrivateProfileStringW(L"Reimu", L"PrimarySpeedMultiplier", L"1.5", strBuf, 64, ini);
    wchar_t* endPtr = nullptr;
    double parsedSpd = wcstod(strBuf, &endPtr);
    if (endPtr != strBuf && parsedSpd >= 0.5 && parsedSpd <= 4.0) {
        outCfg.reimuPrimarySpeedMult = static_cast<float>(parsedSpd);
    } else {
        outCfg.reimuPrimarySpeedMult = 1.5f;
    }

    GetPrivateProfileStringW(L"Reimu", L"BombMode", L"both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"default") || EqualsIgnoreCaseW(strBuf, L"vanilla")) {
        outCfg.reimuBombMode = ReimuBombMode::Default;
    } else if (EqualsIgnoreCaseW(strBuf, L"fantasyseal") || EqualsIgnoreCaseW(strBuf, L"fantasy") ||
               EqualsIgnoreCaseW(strBuf, L"a") || EqualsIgnoreCaseW(strBuf, L"reimua")) {
        outCfg.reimuBombMode = ReimuBombMode::FantasySeal;
    } else if (EqualsIgnoreCaseW(strBuf, L"dreamseal") || EqualsIgnoreCaseW(strBuf, L"dream") ||
               EqualsIgnoreCaseW(strBuf, L"b") || EqualsIgnoreCaseW(strBuf, L"reimub")) {
        outCfg.reimuBombMode = ReimuBombMode::DreamSeal;
    } else {
        outCfg.reimuBombMode = ReimuBombMode::Both;
    }

    const int pwr255 = static_cast<int>(GetPrivateProfileIntW(L"Power", L"UnlockPower255", -1, ini));
    if (pwr255 >= 0) {
        outCfg.unlockPower255 = (pwr255 != 0);
    } else {
        outCfg.unlockPower255 = GetPrivateProfileIntW(L"Power", L"UnlockPower256", 1, ini) != 0;
    }
    outCfg.enableOrbEvolution = GetPrivateProfileIntW(L"Power", L"EnableOrbEvolution", 1, ini) != 0;

    outCfg.tintOrbs = GetPrivateProfileIntW(L"Orbs", L"TintOrbs", 1, ini) != 0;
    GetPrivateProfileStringW(L"Orbs", L"OrbRotationSpeed", L"2.0", strBuf, 64, ini);
    endPtr = nullptr;
    double parsedRot = wcstod(strBuf, &endPtr);
    if (endPtr != strBuf && parsedRot >= -30.0 && parsedRot <= 30.0) {
        outCfg.orbRotationSpeed = static_cast<float>(parsedRot);
    } else {
        outCfg.orbRotationSpeed = 2.0f;
    }
    outCfg.outerOrbCounterRotate = GetPrivateProfileIntW(L"Orbs", L"OuterOrbCounterRotate", 1, ini) != 0;

    GetPrivateProfileStringW(L"Bomb", L"BombMode", L"both", strBuf, 64, ini);
    if (EqualsIgnoreCaseW(strBuf, L"default") || EqualsIgnoreCaseW(strBuf, L"vanilla")) {
        outCfg.bombMode = MarisaBombMode::Default;
    } else if (EqualsIgnoreCaseW(strBuf, L"stardust") || EqualsIgnoreCaseW(strBuf, L"a") || EqualsIgnoreCaseW(strBuf, L"marisaa")) {
        outCfg.bombMode = MarisaBombMode::Stardust;
    } else if (EqualsIgnoreCaseW(strBuf, L"masterspark") || EqualsIgnoreCaseW(strBuf, L"spark") ||
               EqualsIgnoreCaseW(strBuf, L"b") || EqualsIgnoreCaseW(strBuf, L"marisab")) {
        outCfg.bombMode = MarisaBombMode::MasterSpark;
    } else {
        outCfg.bombMode = MarisaBombMode::Both;
    }

    outCfg.masterSparkSlowdown = GetPrivateProfileIntW(L"Bomb", L"MasterSparkSlowdown", 1, ini) != 0;
    outCfg.allowShotDuringBomb = GetPrivateProfileIntW(L"Bomb", L"AllowShotDuringBomb", 0, ini) != 0;
    return true;
}

bool LoadGameDirConfig(const std::wstring& gameDir, GuiConfig& outCfg, bool* outFromLegacy) {
    if (outFromLegacy) {
        *outFromLegacy = false;
    }
    if (gameDir.empty()) {
        outCfg = GuiConfig{};
        return false;
    }
    const std::wstring primaryPath = gameDir + L"\\" + kPrimaryIniName;
    if (LoadIniConfig(primaryPath, outCfg)) {
        return true;
    }
    const std::wstring legacyPath = gameDir + L"\\" + kLegacyModIniName;
    if (LoadIniConfig(legacyPath, outCfg)) {
        if (outFromLegacy) {
            *outFromLegacy = true;
        }
        return true;
    }
    outCfg = GuiConfig{};
    return false;
}

std::string FormatIniUtf8(const GuiConfig& cfg) {
    char numSpd[32] = {};
    snprintf(numSpd, sizeof(numSpd), "%.2f", static_cast<double>(std::clamp(cfg.reimuPrimarySpeedMult, 0.5f, 4.0f)));
    char numRot[32] = {};
    snprintf(numRot, sizeof(numRot), "%.1f", static_cast<double>(std::clamp(cfg.orbRotationSpeed, -30.0f, 30.0f)));

    char buf[4096] = {};
    snprintf(
        buf, sizeof(buf),
        "[General]\r\n"
        "; 东方红魔乡新典 · 自机强化 Mod 配置文件\r\n"
        "; 总开关：1 = 启用强化，0 = 暂停 Mod（恢复原版体验）\r\n"
        "Enabled=%d\r\n"
        "; 魔理沙生效机体：Both | MarisaA | MarisaB | None\r\n"
        "ApplyTo=%s\r\n"
        "; 1 = 记录运行日志 th06nc_mod.log，0 = 关闭日志\r\n"
        "EnableLog=%d\r\n"
        "\r\n"
        "[Weapons]\r\n"
        "; === 雾雨魔理沙武器 ===\r\n"
        "EnableMissiles=%d\r\n"
        "EnableMissileHoming=%d\r\n"
        "RotateMissileSprite=%d\r\n"
        "EnableLasers=%d\r\n"
        "\r\n"
        "[Reimu]\r\n"
        "; === 博丽灵梦武器与符卡 ===\r\n"
        "ApplyTo=%s\r\n"
        "EnableNeedles=%d\r\n"
        "EnableHoming=%d\r\n"
        "DoubleHomingBullets=%d\r\n"
        "FastHomingSpeed=%d\r\n"
        "HitSparkMaxFrames=%d\r\n"
        "PrimarySpeedMultiplier=%s\r\n"
        "BombMode=%s\r\n"
        "\r\n"
        "[Power]\r\n"
        "; === 通用 255 火力上限与子机进化（190 / 255） ===\r\n"
        "UnlockPower255=%d\r\n"
        "EnableOrbEvolution=%d\r\n"
        "\r\n"
        "[Orbs]\r\n"
        "; === 通用子机外观与公转 ===\r\n"
        "TintOrbs=%d\r\n"
        "OrbRotationSpeed=%s\r\n"
        "OuterOrbCounterRotate=%d\r\n"
        "\r\n"
        "[Bomb]\r\n"
        "; === 魔理沙符卡 ===\r\n"
        "BombMode=%s\r\n"
        "MasterSparkSlowdown=%d\r\n"
        "AllowShotDuringBomb=%d\r\n",
        cfg.enabled ? 1 : 0,
        MarisaApplyToStr(cfg.applyTo),
        cfg.enableLog ? 1 : 0,
        cfg.enableMissiles ? 1 : 0,
        cfg.enableMissileHoming ? 1 : 0,
        cfg.rotateMissileSprite ? 1 : 0,
        cfg.enableLasers ? 1 : 0,
        ReimuApplyToStr(cfg.reimuApplyTo),
        cfg.reimuEnableNeedles ? 1 : 0,
        cfg.reimuEnableHoming ? 1 : 0,
        cfg.reimuDoubleHoming ? 1 : 0,
        cfg.reimuFastHoming ? 1 : 0,
        std::clamp(cfg.reimuHitSparkMaxFrames, 0, 30),
        numSpd,
        ReimuBombToStr(cfg.reimuBombMode),
        cfg.unlockPower255 ? 1 : 0,
        cfg.enableOrbEvolution ? 1 : 0,
        cfg.tintOrbs ? 1 : 0,
        numRot,
        cfg.outerOrbCounterRotate ? 1 : 0,
        MarisaBombToStr(cfg.bombMode),
        cfg.masterSparkSlowdown ? 1 : 0,
        cfg.allowShotDuringBomb ? 1 : 0);

    return std::string(buf);
}

bool SaveIniConfig(const std::wstring& iniPath, const GuiConfig& cfg, std::wstring& outErr) {
    std::string content = FormatIniUtf8(cfg);
    DWORD err = ERROR_SUCCESS;
    if (!WriteFileBytes(iniPath, content.data(), content.size(), err)) {
        outErr = FormatWin32IoHint(kPrimaryIniName, err);
        return false;
    }
    return true;
}

bool InstallOrUpdateMod(const std::wstring& gameDir, const GuiConfig& cfg, std::wstring& outMsg, HMODULE module) {
    if (!IsValidGameDir(gameDir)) {
        outMsg = L"所选目录中未找到 th06nc.exe，请先选择红魔乡新典游戏文件夹。";
        return false;
    }
    const uint8_t* dllPtr = nullptr;
    size_t dllSize = 0;
    if (!GetEmbeddedWinmmDll(dllPtr, dllSize, module)) {
        outMsg = L"程序内部资源缺失，无法释放 winmm.dll。";
        return false;
    }

    const std::wstring dllPath = gameDir + L"\\winmm.dll";
    const std::wstring iniPath = gameDir + L"\\" + kPrimaryIniName;

    DWORD err = ERROR_SUCCESS;
    if (!WriteFileBytes(dllPath, dllPtr, dllSize, err)) {
        outMsg = FormatWin32IoHint(L"winmm.dll", err);
        return false;
    }

    std::wstring iniErr;
    if (!SaveIniConfig(iniPath, cfg, iniErr)) {
        outMsg = iniErr;
        return false;
    }

    CleanupLegacyFiles(gameDir);

    outMsg = L"安装成功！直接从 Steam 启动游戏即可生效。";
    return true;
}

bool SaveConfigOnly(const std::wstring& gameDir, const GuiConfig& cfg, std::wstring& outMsg) {
    if (!IsValidGameDir(gameDir)) {
        outMsg = L"所选目录中未找到 th06nc.exe，请先选择正确的游戏文件夹。";
        return false;
    }
    const std::wstring iniPath = gameDir + L"\\" + kPrimaryIniName;
    std::wstring iniErr;
    if (!SaveIniConfig(iniPath, cfg, iniErr)) {
        outMsg = iniErr;
        return false;
    }
    CleanupLegacyFiles(gameDir);
    outMsg = L"配置已写入游戏目录，下次启动游戏时生效。";
    return true;
}

bool UninstallMod(const std::wstring& gameDir, std::wstring& outMsg) {
    if (!IsValidGameDir(gameDir)) {
        outMsg = L"请先选择有效的游戏目录。";
        return false;
    }
    const std::wstring dllPath = gameDir + L"\\winmm.dll";
    const std::wstring iniPath = gameDir + L"\\" + kPrimaryIniName;
    const std::wstring logPath = gameDir + L"\\" + kPrimaryLogName;

    if (FileExistsW(dllPath)) {
        if (!DeleteFileW(dllPath.c_str())) {
            DWORD err = GetLastError();
            if (err == ERROR_SHARING_VIOLATION || err == ERROR_ACCESS_DENIED) {
                outMsg = L"无法删除 winmm.dll：游戏可能正在运行，请先关闭游戏再卸载。";
            } else {
                wchar_t buf[160] = {};
                _snwprintf_s(buf, _TRUNCATE, L"删除 winmm.dll 失败（错误码 %lu）。", static_cast<unsigned long>(err));
                outMsg = buf;
            }
            return false;
        }
    }
    if (FileExistsW(iniPath)) {
        DeleteFileW(iniPath.c_str());
    }
    if (FileExistsW(logPath)) {
        DeleteFileW(logPath.c_str());
    }
    CleanupLegacyFiles(gameDir);

    outMsg = L"已卸载 Mod，游戏目录已完全还原为原版。";
    return true;
}

std::wstring ReadModLogTail(const std::wstring& gameDir, size_t maxLines) {
    if (gameDir.empty()) {
        return L"尚未选择游戏目录。";
    }
    std::wstring logPath = gameDir + L"\\" + kPrimaryLogName;
    if (!FileExistsW(logPath)) {
        std::wstring legacyLog = gameDir + L"\\" + kLegacyModLogName;
        if (FileExistsW(legacyLog)) {
            logPath = legacyLog;
        }
    }
    std::vector<uint8_t> raw;
    if (!ReadFileBytes(logPath, raw) || raw.empty()) {
        return L"尚未生成运行日志（安装并启动一次游戏后会在此显示记录）。";
    }

    std::string text(reinterpret_cast<const char*>(raw.data()), raw.size());
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty()) {
            lines.push_back(std::move(line));
        }
        start = end + 1;
    }

    if (lines.empty()) {
        return L"日志文件当前为空。";
    }
    size_t begin = (lines.size() > maxLines) ? (lines.size() - maxLines) : 0;
    std::wstring out;
    for (size_t i = begin; i < lines.size(); ++i) {
        if (!out.empty()) {
            out += L"\n";
        }
        out += Utf8ToWide(lines[i]);
    }
    return out;
}

// ============================================================================
// Presets (ALL advanced settings strictly locked to factory defaults)
// ============================================================================

GuiConfig MakePresetFullEnhanced(bool dualBomb) {
    GuiConfig cfg{};  // All advanced params at pure factory defaults
    cfg.enabled = true;
    cfg.bombMode = dualBomb ? MarisaBombMode::Both : MarisaBombMode::Default;
    cfg.reimuBombMode = dualBomb ? ReimuBombMode::Both : ReimuBombMode::Default;
    return cfg;
}

GuiConfig MakePresetMarisaAHomingOnly() {
    GuiConfig cfg{};  // All advanced params at pure factory defaults
    cfg.enabled = true;
    cfg.applyTo = MarisaApplyTarget::MarisaA;
    cfg.enableMissiles = true;
    cfg.enableMissileHoming = true;
    cfg.rotateMissileSprite = true;
    cfg.enableLasers = false;
    cfg.bombMode = MarisaBombMode::Default;

    cfg.reimuApplyTo = ReimuApplyTarget::None;
    cfg.reimuBombMode = ReimuBombMode::Default;

    cfg.unlockPower255 = false;
    cfg.enableOrbEvolution = false;
    return cfg;
}

GuiConfig MakePresetPaused() {
    GuiConfig cfg{};
    cfg.enabled = false;
    return cfg;
}

GuiConfig GetEffectiveConfig(const ManagerState& state) {
    switch (state.mode) {
        case ActiveMode::FullEnhanced:
            return MakePresetFullEnhanced(state.fullDualBomb);
        case ActiveMode::MarisaAHomingOnly:
            return MakePresetMarisaAHomingOnly();
        case ActiveMode::Paused:
            return MakePresetPaused();
        case ActiveMode::Custom:
        default: {
            GuiConfig out = state.customCfg;
            out.enabled = true;
            return out;
        }
    }
}

void CopyPresetToCustom(ManagerState& state, ActiveMode sourcePreset) {
    switch (sourcePreset) {
        case ActiveMode::MarisaAHomingOnly:
            state.customCfg = MakePresetMarisaAHomingOnly();
            break;
        case ActiveMode::FullEnhanced:
        default:
            state.customCfg = MakePresetFullEnhanced(state.fullDualBomb);
            break;
    }
    state.customCfg.enabled = true;
    state.mode = ActiveMode::Custom;
    state.activeCustomPresetIdx = -1;
    SyncActiveCustomPresetMatch(state);
}

void SyncActiveCustomPresetMatch(ManagerState& state) {
    GuiConfig norm = state.customCfg;
    norm.enabled = true;
    if (state.activeCustomPresetIdx >= 0 &&
        static_cast<size_t>(state.activeCustomPresetIdx) < state.customPresets.size()) {
        GuiConfig cmp = state.customPresets[static_cast<size_t>(state.activeCustomPresetIdx)].cfg;
        cmp.enabled = true;
        if (ConfigsEqual(norm, cmp)) {
            return;
        }
    }
    state.activeCustomPresetIdx = -1;
    for (size_t i = 0; i < state.customPresets.size(); ++i) {
        GuiConfig cmp = state.customPresets[i].cfg;
        cmp.enabled = true;
        if (ConfigsEqual(norm, cmp)) {
            state.activeCustomPresetIdx = static_cast<int>(i);
            return;
        }
    }
}

int SaveOrUpdateCustomPreset(ManagerState& state, const std::wstring& rawName, std::wstring& outErr) {
    std::wstring name = TrimWide(rawName);
    if (name.empty()) {
        outErr = L"预设名称不能为空。";
        return -1;
    }
    if (name.size() > 24) {
        name.resize(24);
    }

    GuiConfig toSave = state.customCfg;
    toSave.enabled = true;

    // Overwrite if a preset with the same name already exists
    for (size_t i = 0; i < state.customPresets.size(); ++i) {
        if (_wcsicmp(state.customPresets[i].name.c_str(), name.c_str()) == 0) {
            state.customPresets[i].name = name;
            state.customPresets[i].cfg = toSave;
            state.activeCustomPresetIdx = static_cast<int>(i);
            state.mode = ActiveMode::Custom;
            return static_cast<int>(i);
        }
    }

    if (state.customPresets.size() >= kMaxCustomPresets) {
        outErr = L"已达到自定义预设数量上限（最多 8 个），请先删除不需要的预设或输入已有名称覆盖。";
        return -1;
    }

    state.customPresets.push_back(SavedCustomPreset{name, toSave});
    state.activeCustomPresetIdx = static_cast<int>(state.customPresets.size()) - 1;
    state.mode = ActiveMode::Custom;
    return state.activeCustomPresetIdx;
}

bool DeleteCustomPreset(ManagerState& state, int index) {
    if (index < 0 || static_cast<size_t>(index) >= state.customPresets.size()) {
        return false;
    }
    state.customPresets.erase(state.customPresets.begin() + index);
    if (state.activeCustomPresetIdx == index) {
        state.activeCustomPresetIdx = -1;
    } else if (state.activeCustomPresetIdx > index) {
        --state.activeCustomPresetIdx;
    }
    SyncActiveCustomPresetMatch(state);
    return true;
}

bool ApplySavedCustomPreset(ManagerState& state, int index) {
    if (index < 0 || static_cast<size_t>(index) >= state.customPresets.size()) {
        return false;
    }
    state.customCfg = state.customPresets[static_cast<size_t>(index)].cfg;
    state.customCfg.enabled = true;
    state.activeCustomPresetIdx = index;
    state.mode = ActiveMode::Custom;
    return true;
}

// ============================================================================
// Portable Manager Config (<exeDir>\th06nc_mod_manager.ini) — Lossless UTF-8
// ============================================================================

std::wstring GetManagerConfigPath() {
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) {
        return kManagerIniName;
    }
    std::wstring dir = NormalizeDirPath(exePath);
    if (dir.empty()) {
        return kManagerIniName;
    }
    return dir + L"\\" + kManagerIniName;
}

bool LoadManagerState(const std::wstring& path, ManagerState& outState) {
    outState = ManagerState{};  // Pure factory defaults
    std::vector<uint8_t> raw;
    if (!ReadFileBytes(path, raw) || raw.empty()) {
        return false;
    }
    std::string text(reinterpret_cast<const char*>(raw.data()), raw.size());
    SectionMap secs = ParseUtf8Ini(text);

    if (auto it = secs.find("Manager"); it != secs.end()) {
        const auto& kv = it->second;
        outState.mode = ParseActiveMode(GetStrKey(kv, "ActiveMode", "full"));
        outState.fullDualBomb = GetBoolKey(kv, "FullDualBomb", true);
        outState.savedGameDir = NormalizeDirPath(Utf8ToWide(GetStrKey(kv, "GameDir", "")));
        const int presetCount = std::clamp(GetIntKey(kv, "CustomPresetCount", 0), 0, static_cast<int>(kMaxCustomPresets));
        for (int i = 0; i < presetCount; ++i) {
            char secName[32] = {};
            snprintf(secName, sizeof(secName), "CustomPreset.%d", i);
            auto pit = secs.find(secName);
            if (pit == secs.end()) {
                continue;
            }
            std::wstring pName = TrimWide(Utf8ToWide(GetStrKey(pit->second, "Name", "")));
            if (pName.empty()) {
                wchar_t fb[32] = {};
                _snwprintf_s(fb, _TRUNCATE, L"自定义 %d", i + 1);
                pName = fb;
            }
            GuiConfig pCfg = ParseFlatConfigSection(pit->second);
            pCfg.enabled = true;
            outState.customPresets.push_back(SavedCustomPreset{pName, pCfg});
        }
        outState.activeCustomPresetIdx = GetIntKey(kv, "ActiveCustomPreset", -1);
        if (outState.activeCustomPresetIdx < -1 ||
            outState.activeCustomPresetIdx >= static_cast<int>(outState.customPresets.size())) {
            outState.activeCustomPresetIdx = -1;
        }
    }

    if (auto it = secs.find("CustomWorking"); it != secs.end()) {
        outState.customCfg = ParseFlatConfigSection(it->second);
        outState.customCfg.enabled = true;
    }

    SyncActiveCustomPresetMatch(outState);
    return true;
}

bool SaveManagerState(const std::wstring& path, const ManagerState& state, std::wstring& outErr) {
    std::string out;
    out.reserve(4096);
    out += "; 东方红魔乡新典 · 自机强化 Mod 管理器配置文件（自动生成，删除此文件可恢复全部默认设置）\r\n";
    out += "[Manager]\r\n";
    out += "ActiveMode=";
    out += ActiveModeToStr(state.mode);
    out += "\r\n";
    out += state.fullDualBomb ? "FullDualBomb=1\r\n" : "FullDualBomb=0\r\n";
    {
        char buf[128] = {};
        snprintf(buf, sizeof(buf), "ActiveCustomPreset=%d\r\nCustomPresetCount=%zu\r\n",
                 state.activeCustomPresetIdx,
                 std::min<size_t>(state.customPresets.size(), kMaxCustomPresets));
        out += buf;
    }
    if (!state.savedGameDir.empty()) {
        out += "GameDir=";
        out += WideToUtf8(state.savedGameDir);
        out += "\r\n";
    }
    out += "\r\n";

    GuiConfig work = state.customCfg;
    work.enabled = true;
    AppendFlatConfigSection(out, "CustomWorking", nullptr, work);

    const size_t n = std::min<size_t>(state.customPresets.size(), kMaxCustomPresets);
    for (size_t i = 0; i < n; ++i) {
        char secName[32] = {};
        snprintf(secName, sizeof(secName), "CustomPreset.%zu", i);
        GuiConfig pCfg = state.customPresets[i].cfg;
        pCfg.enabled = true;
        AppendFlatConfigSection(out, secName, &state.customPresets[i].name, pCfg);
    }

    DWORD err = ERROR_SUCCESS;
    if (!WriteFileBytes(path, out.data(), out.size(), err)) {
        outErr = FormatWin32IoHint(kManagerIniName, err);
        return false;
    }
    return true;
}

}  // namespace th06gui
