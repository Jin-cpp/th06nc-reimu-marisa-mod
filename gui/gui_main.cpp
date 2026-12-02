#include "gui_common.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>

using std::min;
using std::max;
#include <gdiplus.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {

using namespace Gdiplus;
using namespace th06gui;

constexpr int kLogicalW = 760;
constexpr int kLogicalH = 600;

// Dark Scarlet & Gold modern palette
const Color kColWinBg(255, 19, 20, 26);
const Color kColHeaderTop(255, 31, 24, 34);
const Color kColCardBg(255, 27, 29, 38);
const Color kColCardHover(255, 34, 37, 50);
const Color kColCardBorder(255, 45, 49, 66);
const Color kColWellBg(255, 15, 16, 22);
const Color kColWellBorder(255, 48, 52, 70);
const Color kColDivider(255, 38, 41, 56);

const Color kColTextPri(255, 242, 244, 250);
const Color kColTextSec(255, 156, 163, 186);
const Color kColTextMuted(255, 106, 112, 134);

const Color kColScarlet(255, 226, 72, 92);
const Color kColScarletHi(255, 240, 92, 110);
const Color kColScarletDark(255, 192, 52, 72);
const Color kColGold(255, 234, 169, 68);
const Color kColEmerald(255, 53, 192, 130);
const Color kColSky(255, 91, 164, 245);
const Color kColAmber(255, 230, 156, 74);
const Color kColTrackOff(255, 54, 58, 78);

enum class UiPage {
    Home = 0,      // Tier 1: Install/Uninstall + 4 Preset cards (preset modes lock Advanced to defaults)
    Custom = 1,    // Tier 2: Custom presets bar + Module ON/OFF toggles + Advanced entry
    Advanced = 2,  // Tier 3: Scrollable detailed options & numeric parameters (Custom mode ONLY)
};

enum class ToastTone {
    Info,
    Success,
    Warning,
    Error,
};

enum class HitKind {
    Click,
    Slider,
    ScrollThumb,
};

struct HitItem {
    int id = 0;
    HitKind kind = HitKind::Click;
    RectF rect{};
    bool enabled = true;
    std::function<void()> onClick;
    std::function<void(float normT)> onSlide;
};

struct AppState {
    HWND hwnd = nullptr;
    UINT dpi = 96;
    float scale = 1.0f;

    std::wstring managerIniPath;
    bool persistEnabled = true;  // Disabled during headless --dump-ui

    std::wstring gameDir;
    InstallState installState = InstallState::InvalidDir;
    ManagerState mgr{};

    UiPage page = UiPage::Home;
    int presetStripOffset = 0;
    std::wstring lastCustomPresetNameHint;

    // Tier 3 scroll state
    float advScrollY = 0.0f;
    float advMaxScrollY = 0.0f;
    RectF advViewRect{22.0f, 170.0f, 712.0f, 344.0f};
    RectF advTrackRect{740.0f, 174.0f, 6.0f, 336.0f};
    bool draggingScrollbar = false;
    float scrollDragStartY = 0.0f;
    float scrollDragStartVal = 0.0f;

    std::wstring logTail;
    std::wstring toastText = L"当前为默认设置（完整增强 + 双重符卡），点击右下角即可一键安装。";
    ToastTone toastTone = ToastTone::Info;

    // Visual action feedback animation state (0% CPU when idle; driven by WM_TIMER only while active)
    ULONGLONG toastFlashUntil = 0;
    ULONGLONG ctaFlashUntil = 0;
    std::wstring ctaFlashLabel;
    ULONGLONG badgeFlashUntil = 0;
    bool feedbackTimerActive = false;

    std::vector<HitItem> hits;
    int hoverId = -1;
    int pressedId = -1;
    int draggingSliderId = -1;
    bool mouseTracked = false;

    // Offscreen backbuffer DIB
    HDC memDc = nullptr;
    HBITMAP memBmp = nullptr;
    HBITMAP oldBmp = nullptr;
    void* bmpBits = nullptr;
    int bufW = 0;
    int bufH = 0;
};

AppState g_app{};

void EnableDpiAwareness() {
    using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
            return;
        }
    }
    SetProcessDPIAware();
}

UINT QueryWindowDpi(HWND hwnd) {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 && hwnd) {
        auto fn = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32, "GetDpiForWindow"));
        if (fn) {
            UINT d = fn(hwnd);
            if (d >= 72 && d <= 480) {
                return d;
            }
        }
    }
    HDC hdc = GetDC(hwnd);
    UINT d = hdc ? static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX)) : 96u;
    if (hdc) ReleaseDC(hwnd, hdc);
    return (d >= 72) ? d : 96u;
}

void ApplyDarkTitleBar(HWND hwnd) {
    BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
    COLORREF capCol = RGB(24, 21, 29);
    DwmSetWindowAttribute(hwnd, 35, &capCol, sizeof(capCol));
}

constexpr UINT_PTR kTimerFeedbackId = 1;

void EnsureFeedbackTimer() {
    if (g_app.hwnd && !g_app.feedbackTimerActive) {
        SetTimer(g_app.hwnd, kTimerFeedbackId, 33, nullptr);
        g_app.feedbackTimerActive = true;
    }
}

void SetToast(const std::wstring& msg, ToastTone tone, bool flashBanner = false) {
    g_app.toastText = msg;
    g_app.toastTone = tone;
    if (flashBanner || tone == ToastTone::Success || tone == ToastTone::Error) {
        g_app.toastFlashUntil = GetTickCount64() + 2600ULL;
        EnsureFeedbackTimer();
    }
}

void TriggerActionSuccessFeedback(const std::wstring& ctaLabel, bool pulseBadge) {
    const ULONGLONG now = GetTickCount64();
    g_app.ctaFlashLabel = ctaLabel;
    g_app.ctaFlashUntil = now + 1700ULL;
    g_app.toastFlashUntil = now + 2800ULL;
    if (pulseBadge) {
        g_app.badgeFlashUntil = now + 1800ULL;
    }
    EnsureFeedbackTimer();
}

// Lazily creates & updates <exeDir>\th06nc_mod_manager.ini on first persistent modification
void PersistManagerState() {
    if (!g_app.persistEnabled || g_app.managerIniPath.empty()) {
        return;
    }
    if (IsValidGameDir(g_app.gameDir)) {
        g_app.mgr.savedGameDir = g_app.gameDir;
    }
    std::wstring err;
    if (!SaveManagerState(g_app.managerIniPath, g_app.mgr, err)) {
        SetToast(err, ToastTone::Warning);
    }
}

void OnCustomConfigMutated() {
    g_app.mgr.mode = ActiveMode::Custom;
    g_app.mgr.customCfg.enabled = true;
    SyncActiveCustomPresetMatch(g_app.mgr);
    PersistManagerState();
}

void NavigateToPage(UiPage next) {
    // Enforce: Advanced Settings can ONLY be entered in Custom mode!
    if (next == UiPage::Advanced && g_app.mgr.mode != ActiveMode::Custom) {
        return;
    }
    if (next == UiPage::Advanced) {
        g_app.advScrollY = 0.0f;
    }
    g_app.page = next;
    g_app.hoverId = -1;
    g_app.pressedId = -1;
    g_app.draggingSliderId = -1;
    g_app.draggingScrollbar = false;
}

void RefreshGameStatus() {
    g_app.installState = InspectInstallState(g_app.gameDir);
    g_app.logTail = ReadModLogTail(g_app.gameDir, 6);
}

void SelectGameDirectory(const std::wstring& rawPath, bool userInitiated) {
    std::wstring norm = NormalizeDirPath(rawPath);
    if (norm.empty()) {
        return;
    }
    g_app.gameDir = norm;
    RefreshGameStatus();
    if (userInitiated) {
        if (IsValidGameDir(norm)) {
            g_app.mgr.savedGameDir = norm;
            PersistManagerState();
        }
        if (g_app.installState == InstallState::InvalidDir) {
            SetToast(L"所选文件夹中未找到 th06nc.exe，请重新选择游戏安装目录。", ToastTone::Warning);
        } else if (g_app.installState == InstallState::InstalledCurrent) {
            SetToast(L"已识别游戏目录（已安装最新版 Mod），点击右下角可写入当前方案。", ToastTone::Success);
        } else if (g_app.installState == InstallState::InstalledOutdated) {
            SetToast(L"检测到旧版 Mod，点击右下角可一键升级并写入当前方案。", ToastTone::Warning);
        } else {
            SetToast(L"已识别游戏目录，选好方案后点击右下角即可一键安装。", ToastTone::Info);
        }
    }
}

std::wstring BrowseForFolder(HWND owner, const std::wstring& initialDir) {
    std::wstring result;
    IFileOpenDialog* dlg = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg));
    if (FAILED(hr) || !dlg) {
        return result;
    }
    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    }
    dlg->SetTitle(L"请选择《东方红魔乡: New Classic》游戏目录（包含 th06nc.exe）");
    if (!initialDir.empty()) {
        IShellItem* initItem = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(), nullptr, IID_PPV_ARGS(&initItem))) && initItem) {
            dlg->SetFolder(initItem);
            initItem->Release();
        }
    }
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item) {
            PWSTR pszPath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                result = pszPath;
                CoTaskMemFree(pszPath);
            }
            item->Release();
        }
    }
    dlg->Release();
    return result;
}

bool CopyTextToClipboard(HWND hwnd, const std::wstring& text) {
    if (!OpenClipboard(hwnd)) {
        return false;
    }
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* dst = GlobalLock(hMem);
    if (dst) {
        std::memcpy(dst, text.c_str(), bytes);
        GlobalUnlock(hMem);
        SetClipboardData(CF_UNICODETEXT, hMem);
    } else {
        GlobalFree(hMem);
    }
    CloseClipboard();
    return true;
}

// ============================================================================
// Native Modal Name Input Dialog for Saving Custom Presets
// ============================================================================

struct NamePromptCtx {
    HWND editHwnd = nullptr;
    HFONT hFont = nullptr;
    HFONT hFontSmall = nullptr;
    HBRUSH hBgBrush = nullptr;
    HBRUSH hEditBrush = nullptr;
    std::wstring result;
    bool accepted = false;
    bool done = false;
};

LRESULT CALLBACK NamePromptWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* ctx = reinterpret_cast<NamePromptCtx*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return 0;
        }
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(230, 234, 246));
            SetBkColor(hdc, RGB(26, 28, 37));
            return reinterpret_cast<LRESULT>(ctx ? ctx->hBgBrush : GetStockObject(BLACK_BRUSH));
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(242, 244, 250));
            SetBkColor(hdc, RGB(16, 18, 24));
            return reinterpret_cast<LRESULT>(ctx ? ctx->hEditBrush : GetStockObject(BLACK_BRUSH));
        }
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (id == IDOK && ctx) {
                wchar_t buf[64] = {};
                GetWindowTextW(ctx->editHwnd, buf, 64);
                ctx->result = buf;
                ctx->accepted = true;
                ctx->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDCANCEL && ctx) {
                ctx->accepted = false;
                ctx->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (ctx) {
                ctx->accepted = false;
                ctx->done = true;
            }
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool PromptCustomPresetName(HWND owner, const std::wstring& defaultName, std::wstring& outName) {
    static bool s_registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!s_registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = NamePromptWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(RGB(26, 28, 37));
        wc.lpszClassName = L"Th06ncPresetNamePrompt";
        RegisterClassExW(&wc);
        s_registered = true;
    }

    const float sc = g_app.scale;
    auto S = [sc](int v) { return static_cast<int>(std::lround(v * sc)); };

    const int cw = S(360);
    const int ch = S(156);
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{0, 0, cw, ch};
    AdjustWindowRectEx(&wr, style, FALSE, WS_EX_DLGMODALFRAME);
    const int ww = wr.right - wr.left;
    const int wh = wr.bottom - wr.top;

    RECT ownerRc{};
    GetWindowRect(owner, &ownerRc);
    const int wx = ownerRc.left + ((ownerRc.right - ownerRc.left) - ww) / 2;
    const int wy = ownerRc.top + ((ownerRc.bottom - ownerRc.top) - wh) / 2;

    NamePromptCtx ctx{};
    ctx.hBgBrush = CreateSolidBrush(RGB(26, 28, 37));
    ctx.hEditBrush = CreateSolidBrush(RGB(16, 18, 24));
    ctx.hFont = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    ctx.hFontSmall = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");

    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        L"Th06ncPresetNamePrompt",
        L"保存自定义预设",
        style,
        wx, wy, ww, wh,
        owner, nullptr, hInst, &ctx);
    if (!dlg) {
        DeleteObject(ctx.hFont);
        DeleteObject(ctx.hFontSmall);
        DeleteObject(ctx.hBgBrush);
        DeleteObject(ctx.hEditBrush);
        return false;
    }

    ApplyDarkTitleBar(dlg);

    HWND lbl = CreateWindowExW(0, L"STATIC", L"请输入预设名称（输入已有名称可覆盖更新）：",
                               WS_CHILD | WS_VISIBLE, S(18), S(16), S(324), S(22),
                               dlg, nullptr, hInst, nullptr);
    ctx.editHwnd = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", defaultName.c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                   S(18), S(44), S(324), S(30),
                                   dlg, reinterpret_cast<HMENU>(1001), hInst, nullptr);
    HWND hint = CreateWindowExW(0, L"STATIC", L"将同时保存当前所有功能开关与高级参数（最多 8 套）",
                                WS_CHILD | WS_VISIBLE, S(18), S(80), S(324), S(20),
                                dlg, nullptr, hInst, nullptr);
    HWND btnOk = CreateWindowExW(0, L"BUTTON", L"保存",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                 S(172), S(112), S(80), S(30),
                                 dlg, reinterpret_cast<HMENU>(IDOK), hInst, nullptr);
    HWND btnCancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                     S(262), S(112), S(80), S(30),
                                     dlg, reinterpret_cast<HMENU>(IDCANCEL), hInst, nullptr);

    SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(ctx.hFont), TRUE);
    SendMessageW(ctx.editHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(ctx.hFont), TRUE);
    SendMessageW(ctx.editHwnd, EM_SETLIMITTEXT, 24, 0);
    SendMessageW(hint, WM_SETFONT, reinterpret_cast<WPARAM>(ctx.hFontSmall), TRUE);
    SendMessageW(btnOk, WM_SETFONT, reinterpret_cast<WPARAM>(ctx.hFont), TRUE);
    SendMessageW(btnCancel, WM_SETFONT, reinterpret_cast<WPARAM>(ctx.hFont), TRUE);

    EnableWindow(owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetFocus(ctx.editHwnd);
    SendMessageW(ctx.editHwnd, EM_SETSEL, 0, -1);

    MSG msg{};
    while (!ctx.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessageW(dlg, WM_COMMAND, IDOK, 0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);

    DeleteObject(ctx.hFont);
    DeleteObject(ctx.hFontSmall);
    DeleteObject(ctx.hBgBrush);
    DeleteObject(ctx.hEditBrush);

    if (ctx.accepted) {
        outName = ctx.result;
        return true;
    }
    return false;
}

// ============================================================================
// GDI+ Vector Drawing Helpers
// ============================================================================

void AddRoundedRectPath(GraphicsPath& path, const RectF& r, float radius) {
    const float d = std::min(radius * 2.0f, std::min(r.Width, r.Height));
    if (d <= 0.5f) {
        path.AddRectangle(r);
        return;
    }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Graphics& g, const RectF& r, float radius, const Brush& brush) {
    GraphicsPath path;
    AddRoundedRectPath(path, r, radius);
    g.FillPath(&brush, &path);
}

void DrawRoundRect(Graphics& g, const RectF& r, float radius, const Color& col, float width = 1.0f) {
    GraphicsPath path;
    AddRoundedRectPath(path, r, radius);
    Pen pen(col, width);
    g.DrawPath(&pen, &path);
}

void DrawCard(Graphics& g, const RectF& r, const wchar_t* title, const Color& accentCol) {
    SolidBrush bg(kColCardBg);
    FillRoundRect(g, r, 10.0f, bg);
    DrawRoundRect(g, r, 10.0f, kColCardBorder, 1.0f);

    if (title && title[0] != L'\0') {
        SolidBrush dotBrush(accentCol);
        g.FillEllipse(&dotBrush, r.X + 14.0f, r.Y + 12.5f, 7.0f, 7.0f);

        Font fTitle(L"Microsoft YaHei UI", 13.0f, FontStyleBold, UnitPixel);
        SolidBrush tb(kColTextPri);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentNear);
        sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        sf.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(title, -1, &fTitle, RectF(r.X + 27.0f, r.Y + 5.0f, r.Width - 40.0f, 22.0f), &sf, &tb);

        Pen divPen(kColDivider, 1.0f);
        g.DrawLine(&divPen, r.X + 14.0f, r.Y + 32.0f, r.X + r.Width - 14.0f, r.Y + 32.0f);
    }
}

void DrawEmblem(Graphics& g, float x, float y, float size) {
    const float r = size * 0.5f;
    const float cx = x + r;
    const float cy = y + r;

    SolidBrush scarletBr(kColScarlet);
    SolidBrush goldBr(kColGold);
    g.FillEllipse(&goldBr, x + 2.0f, y + 2.0f, size - 4.0f, size - 4.0f);

    GraphicsPath half;
    half.AddArc(x + 2.0f, y + 2.0f, size - 4.0f, size - 4.0f, -90.0f, 180.0f);
    half.AddArc(cx - (r - 2.0f) * 0.5f, cy, r - 2.0f, r - 2.0f, 90.0f, 180.0f);
    half.AddArc(cx - (r - 2.0f) * 0.5f, y + 2.0f, r - 2.0f, r - 2.0f, 90.0f, -180.0f);
    half.CloseFigure();
    g.FillPath(&scarletBr, &half);

    // Contrasting yin-yang twin eyes: scarlet on gold top, gold on scarlet bottom
    const float eyeD = size * 0.17f;
    g.FillEllipse(&scarletBr, cx - eyeD * 0.5f, y + size * 0.25f - eyeD * 0.5f, eyeD, eyeD);
    g.FillEllipse(&goldBr, cx - eyeD * 0.5f, y + size * 0.75f - eyeD * 0.5f, eyeD, eyeD);

    Pen rim(Color(235, 245, 200, 112), 1.6f);
    g.DrawEllipse(&rim, x + 1.5f, y + 1.5f, size - 3.0f, size - 3.0f);
}

RectF IntersectRectF(const RectF& a, const RectF& b) {
    const float x1 = std::max(a.X, b.X);
    const float y1 = std::max(a.Y, b.Y);
    const float x2 = std::min(a.X + a.Width, b.X + b.Width);
    const float y2 = std::min(a.Y + a.Height, b.Y + b.Height);
    if (x2 <= x1 || y2 <= y1) {
        return RectF(0.0f, 0.0f, 0.0f, 0.0f);
    }
    return RectF(x1, y1, x2 - x1, y2 - y1);
}

struct DrawCtx {
    Graphics& g;
    int nextId = 1;
    bool hasClip = false;
    RectF clipRect{};

    int RegisterClick(const RectF& r, bool enabled, std::function<void()> cb) {
        int id = nextId++;
        RectF hitR = hasClip ? IntersectRectF(r, clipRect) : r;
        if (hitR.Width > 0.5f && hitR.Height > 0.5f) {
            g_app.hits.push_back(HitItem{id, HitKind::Click, hitR, enabled, std::move(cb), nullptr});
        }
        return id;
    }

    int RegisterSlider(const RectF& r, bool enabled, std::function<void(float)> cb) {
        int id = nextId++;
        RectF hitR = hasClip ? IntersectRectF(r, clipRect) : r;
        if (hitR.Width > 0.5f && hitR.Height > 0.5f) {
            const float origX = r.X;
            const float origW = std::max(1.0f, r.Width);
            const float clippedX = hitR.X;
            const float clippedW = std::max(1.0f, hitR.Width);
            g_app.hits.push_back(HitItem{
                id, HitKind::Slider, hitR, enabled, nullptr,
                [cb = std::move(cb), origX, origW, clippedX, clippedW](float normClipped) {
                    float lx = clippedX + normClipped * clippedW;
                    cb((lx - origX) / origW);
                }});
        }
        return id;
    }

    void DrawButton(const RectF& r, const wchar_t* label, int style, bool enabled, std::function<void()> onClick, float fontSize = 0.0f) {
        // style: 0=primary scarlet gradient, 1=secondary elevated, 2=outline neutral, 3=outline danger, 4=subtle pill accent
        int id = RegisterClick(r, enabled, std::move(onClick));
        const bool hov = enabled && (g_app.hoverId == id);
        const bool prs = enabled && (g_app.pressedId == id);
        const float rad = (style == 4) ? 6.0f : 8.0f;

        if (style == 0) {
            if (!enabled) {
                SolidBrush br(Color(255, 66, 46, 54));
                FillRoundRect(g, r, rad, br);
            } else {
                Color c1 = prs ? kColScarletDark : (hov ? kColScarletHi : kColScarlet);
                Color c2 = prs ? Color(255, 168, 42, 62) : (hov ? Color(255, 224, 96, 86) : Color(255, 206, 62, 82));
                LinearGradientBrush lg(PointF(r.X, r.Y), PointF(r.X + r.Width, r.Y + r.Height), c1, c2);
                FillRoundRect(g, r, rad, lg);
                DrawRoundRect(g, r, rad, Color(90, 255, 220, 200), 1.0f);
            }
        } else if (style == 1) {
            SolidBrush br(!enabled ? Color(255, 25, 27, 35) : (prs ? Color(255, 42, 46, 62) : (hov ? Color(255, 50, 56, 76) : Color(255, 38, 42, 58))));
            FillRoundRect(g, r, rad, br);
            DrawRoundRect(g, r, rad, enabled ? Color(255, 76, 84, 112) : kColCardBorder, 1.0f);
        } else if (style == 3) {
            SolidBrush br(!enabled ? Color(255, 24, 24, 30) : (prs ? Color(255, 86, 30, 38) : (hov ? Color(255, 64, 26, 34) : Color(255, 34, 22, 27))));
            FillRoundRect(g, r, rad, br);
            DrawRoundRect(g, r, rad, enabled ? Color(255, 165, 58, 72) : Color(255, 54, 42, 46), 1.0f);
        } else if (style == 4) {
            SolidBrush br(prs ? Color(255, 54, 48, 36) : (hov ? Color(255, 48, 44, 38) : Color(255, 34, 34, 44)));
            FillRoundRect(g, r, rad, br);
            DrawRoundRect(g, r, rad, hov ? Color(200, kColGold.GetR(), kColGold.GetG(), kColGold.GetB()) : Color(120, kColGold.GetR(), kColGold.GetG(), kColGold.GetB()), 1.0f);
        } else {
            SolidBrush br(!enabled ? Color(255, 22, 24, 31) : (prs ? Color(255, 36, 40, 52) : (hov ? Color(255, 34, 38, 50) : Color(255, 25, 27, 37))));
            FillRoundRect(g, r, rad, br);
            DrawRoundRect(g, r, rad, enabled ? Color(255, 58, 63, 84) : kColCardBorder, 1.0f);
        }

        Color textCol = kColTextPri;
        if (!enabled) {
            textCol = kColTextMuted;
        } else if (style == 3) {
            textCol = Color(255, 248, 152, 164);
        } else if (style == 4) {
            textCol = kColGold;
        }

        const float fs = (fontSize > 0.1f) ? fontSize : (style == 0 ? 13.0f : (style == 4 ? 11.0f : 11.8f));
        Font font(L"Microsoft YaHei UI", fs, (style == 0 || style == 4) ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush tb(textCol);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        sf.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(label, -1, &font, r, &sf, &tb);
    }

    void DrawMiniSwitch(float x, float y, float w, float h, bool on, const Color& accent, bool enabled) {
        RectF swRect(x, y, w, h);
        Color trackCol = kColTrackOff;
        if (on) {
            trackCol = enabled ? accent : Color(120, accent.GetR(), accent.GetG(), accent.GetB());
        } else if (!enabled) {
            trackCol = Color(255, 38, 41, 54);
        }
        SolidBrush trBr(trackCol);
        FillRoundRect(g, swRect, h * 0.5f, trBr);

        const float pad = 3.0f;
        const float knobD = h - pad * 2.0f;
        const float knobX = on ? (x + w - knobD - pad) : (x + pad);
        const float knobY = y + pad;
        SolidBrush knobBr(enabled ? Color(255, 250, 252, 255) : Color(255, 160, 166, 184));
        g.FillEllipse(&knobBr, knobX, knobY, knobD, knobD);
    }

    void DrawToggleRowCustom(
        const RectF& r,
        const wchar_t* title,
        const wchar_t* sub,
        bool value,
        const Color& accent,
        bool enabled,
        std::function<void()> onToggle) {
        int id = RegisterClick(r, enabled, std::move(onToggle));
        const bool hov = enabled && (g_app.hoverId == id);
        if (hov) {
            SolidBrush hb(Color(38, 255, 255, 255));
            FillRoundRect(g, r, 7.0f, hb);
        }

        const float swW = 38.0f;
        const float swH = 20.0f;
        const float swX = r.X + r.Width - swW - 8.0f;
        const float swY = r.Y + (r.Height - swH) * 0.5f;
        DrawMiniSwitch(swX, swY, swW, swH, value, accent, enabled);

        const float textW = swX - r.X - 14.0f;
        Font fTitle(L"Microsoft YaHei UI", 12.6f, FontStyleRegular, UnitPixel);
        SolidBrush tbPri(enabled ? kColTextPri : kColTextMuted);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentNear);
        sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetTrimming(StringTrimmingEllipsisCharacter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);

        if (sub && sub[0] != L'\0') {
            g.DrawString(title, -1, &fTitle, RectF(r.X + 8.0f, r.Y + 3.0f, textW, 18.0f), &sf, &tbPri);
            Font fSub(L"Microsoft YaHei UI", 10.6f, FontStyleRegular, UnitPixel);
            SolidBrush tbSec(enabled ? kColTextSec : kColTextMuted);
            g.DrawString(sub, -1, &fSub, RectF(r.X + 8.0f, r.Y + 21.0f, textW, 15.0f), &sf, &tbSec);
        } else {
            g.DrawString(title, -1, &fTitle, RectF(r.X + 8.0f, r.Y, textW, r.Height), &sf, &tbPri);
        }
    }

    void DrawToggleRow(
        const RectF& r,
        const wchar_t* title,
        const wchar_t* sub,
        bool* valuePtr,
        const Color& accent,
        bool enabled = true) {
        DrawToggleRowCustom(r, title, sub, *valuePtr, accent, enabled, [valuePtr]() {
            *valuePtr = !(*valuePtr);
            OnCustomConfigMutated();
        });
    }

    void DrawSegmented(
        const RectF& r,
        const wchar_t* const* labels,
        int count,
        int selectedIdx,
        const Color& accent,
        bool enabled,
        std::function<void(int)> onSelect) {
        SolidBrush wellBr(kColWellBg);
        FillRoundRect(g, r, 8.0f, wellBr);
        DrawRoundRect(g, r, 8.0f, kColWellBorder, 1.0f);

        const float pad = 3.0f;
        const float segW = (r.Width - pad * 2.0f) / static_cast<float>(count);
        for (int i = 0; i < count; ++i) {
            RectF sr(r.X + pad + segW * static_cast<float>(i), r.Y + pad, segW, r.Height - pad * 2.0f);
            int id = RegisterClick(sr, enabled, [onSelect, i]() { onSelect(i); });
            const bool active = (i == selectedIdx);
            const bool hov = enabled && (g_app.hoverId == id);

            if (active) {
                Color bg = enabled ? Color(54, accent.GetR(), accent.GetG(), accent.GetB()) : Color(36, 120, 125, 145);
                SolidBrush sb(bg);
                FillRoundRect(g, sr, 6.0f, sb);
                DrawRoundRect(g, sr, 6.0f, enabled ? Color(190, accent.GetR(), accent.GetG(), accent.GetB()) : kColCardBorder, 1.0f);
            } else if (hov) {
                SolidBrush hb(Color(28, 255, 255, 255));
                FillRoundRect(g, sr, 6.0f, hb);
            }

            Font font(L"Microsoft YaHei UI", 11.8f, active ? FontStyleBold : FontStyleRegular, UnitPixel);
            SolidBrush tb(!enabled ? kColTextMuted : (active ? kColTextPri : kColTextSec));
            StringFormat sf;
            sf.SetAlignment(StringAlignmentCenter);
            sf.SetLineAlignment(StringAlignmentCenter);
            sf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(labels[i], -1, &font, sr, &sf, &tb);
        }
    }

    void DrawFloatSlider(
        const RectF& r,
        const wchar_t* title,
        const wchar_t* valueLabel,
        float* valPtr,
        float minVal,
        float maxVal,
        float step,
        const Color& accent,
        bool enabled) {
        Font fTitle(L"Microsoft YaHei UI", 12.4f, FontStyleRegular, UnitPixel);
        Font fVal(L"Microsoft YaHei UI", 12.2f, FontStyleBold, UnitPixel);
        SolidBrush tbPri(enabled ? kColTextPri : kColTextMuted);
        SolidBrush tbVal(enabled ? accent : kColTextMuted);

        StringFormat sfL, sfR;
        sfL.SetAlignment(StringAlignmentNear);
        sfL.SetLineAlignment(StringAlignmentCenter);
        sfL.SetFormatFlags(StringFormatFlagsNoWrap);
        sfR.SetAlignment(StringAlignmentFar);
        sfR.SetLineAlignment(StringAlignmentCenter);
        sfR.SetFormatFlags(StringFormatFlagsNoWrap);

        g.DrawString(title, -1, &fTitle, RectF(r.X, r.Y, r.Width * 0.56f, 20.0f), &sfL, &tbPri);
        g.DrawString(valueLabel, -1, &fVal, RectF(r.X + r.Width * 0.44f, r.Y, r.Width * 0.56f, 20.0f), &sfR, &tbVal);

        const float btnS = 24.0f;
        const float barY = r.Y + 25.0f;
        RectF minusR(r.X, barY, btnS, btnS);
        RectF plusR(r.X + r.Width - btnS, barY, btnS, btnS);

        DrawButton(minusR, L"-", 2, enabled, [valPtr, minVal, maxVal, step]() {
            float nv = std::round((*valPtr - step) / step) * step;
            *valPtr = std::clamp(nv, minVal, maxVal);
            OnCustomConfigMutated();
        });
        DrawButton(plusR, L"+", 2, enabled, [valPtr, minVal, maxVal, step]() {
            float nv = std::round((*valPtr + step) / step) * step;
            *valPtr = std::clamp(nv, minVal, maxVal);
            OnCustomConfigMutated();
        });

        RectF hitR(r.X + btnS + 10.0f, barY, r.Width - (btnS + 10.0f) * 2.0f, btnS);
        int sid = RegisterSlider(hitR, enabled, [valPtr, minVal, maxVal, step](float t) {
            float raw = minVal + std::clamp(t, 0.0f, 1.0f) * (maxVal - minVal);
            float snapped = std::round(raw / step) * step;
            *valPtr = std::clamp(snapped, minVal, maxVal);
            g_app.mgr.mode = ActiveMode::Custom;
            g_app.mgr.customCfg.enabled = true;
            SyncActiveCustomPresetMatch(g_app.mgr);
        });

        const float tNorm = std::clamp((*valPtr - minVal) / (maxVal - minVal), 0.0f, 1.0f);
        const float trH = 6.0f;
        RectF trR(hitR.X, barY + (btnS - trH) * 0.5f, hitR.Width, trH);
        SolidBrush trBg(kColWellBg);
        FillRoundRect(g, trR, 3.0f, trBg);
        DrawRoundRect(g, trR, 3.0f, kColWellBorder, 1.0f);

        if (tNorm > 0.001f) {
            RectF fillR(trR.X, trR.Y, std::max(6.0f, trR.Width * tNorm), trH);
            SolidBrush fillBr(enabled ? accent : kColTrackOff);
            FillRoundRect(g, fillR, 3.0f, fillBr);
        }

        const bool hov = enabled && (g_app.hoverId == sid || g_app.draggingSliderId == sid);
        const float thumbD = hov ? 16.0f : 14.0f;
        const float thumbX = trR.X + trR.Width * tNorm - thumbD * 0.5f;
        const float thumbY = barY + (btnS - thumbD) * 0.5f;
        SolidBrush thumbBr(enabled ? Color(255, 250, 252, 255) : kColTextMuted);
        g.FillEllipse(&thumbBr, thumbX, thumbY, thumbD, thumbD);
        Pen thumbRing(enabled ? accent : kColCardBorder, 2.0f);
        g.DrawEllipse(&thumbRing, thumbX, thumbY, thumbD, thumbD);
    }

    void DrawIntSlider(
        const RectF& r,
        const wchar_t* title,
        const wchar_t* valueLabel,
        int* valPtr,
        int minVal,
        int maxVal,
        const Color& accent,
        bool enabled) {
        Font fTitle(L"Microsoft YaHei UI", 12.4f, FontStyleRegular, UnitPixel);
        Font fVal(L"Microsoft YaHei UI", 12.2f, FontStyleBold, UnitPixel);
        SolidBrush tbPri(enabled ? kColTextPri : kColTextMuted);
        SolidBrush tbVal(enabled ? accent : kColTextMuted);

        StringFormat sfL, sfR;
        sfL.SetAlignment(StringAlignmentNear);
        sfL.SetLineAlignment(StringAlignmentCenter);
        sfL.SetFormatFlags(StringFormatFlagsNoWrap);
        sfR.SetAlignment(StringAlignmentFar);
        sfR.SetLineAlignment(StringAlignmentCenter);
        sfR.SetFormatFlags(StringFormatFlagsNoWrap);

        g.DrawString(title, -1, &fTitle, RectF(r.X, r.Y, r.Width * 0.54f, 20.0f), &sfL, &tbPri);
        g.DrawString(valueLabel, -1, &fVal, RectF(r.X + r.Width * 0.44f, r.Y, r.Width * 0.56f, 20.0f), &sfR, &tbVal);

        const float btnS = 24.0f;
        const float barY = r.Y + 25.0f;
        RectF minusR(r.X, barY, btnS, btnS);
        RectF plusR(r.X + r.Width - btnS, barY, btnS, btnS);

        DrawButton(minusR, L"-", 2, enabled, [valPtr, minVal, maxVal]() {
            *valPtr = std::clamp(*valPtr - 1, minVal, maxVal);
            OnCustomConfigMutated();
        });
        DrawButton(plusR, L"+", 2, enabled, [valPtr, minVal, maxVal]() {
            *valPtr = std::clamp(*valPtr + 1, minVal, maxVal);
            OnCustomConfigMutated();
        });

        RectF hitR(r.X + btnS + 10.0f, barY, r.Width - (btnS + 10.0f) * 2.0f, btnS);
        int sid = RegisterSlider(hitR, enabled, [valPtr, minVal, maxVal](float t) {
            int nv = minVal + static_cast<int>(std::lround(std::clamp(t, 0.0f, 1.0f) * static_cast<float>(maxVal - minVal)));
            *valPtr = std::clamp(nv, minVal, maxVal);
            g_app.mgr.mode = ActiveMode::Custom;
            g_app.mgr.customCfg.enabled = true;
            SyncActiveCustomPresetMatch(g_app.mgr);
        });

        const float tNorm = std::clamp(static_cast<float>(*valPtr - minVal) / static_cast<float>(maxVal - minVal), 0.0f, 1.0f);
        const float trH = 6.0f;
        RectF trR(hitR.X, barY + (btnS - trH) * 0.5f, hitR.Width, trH);
        SolidBrush trBg(kColWellBg);
        FillRoundRect(g, trR, 3.0f, trBg);
        DrawRoundRect(g, trR, 3.0f, kColWellBorder, 1.0f);

        if (tNorm > 0.001f) {
            RectF fillR(trR.X, trR.Y, std::max(6.0f, trR.Width * tNorm), trH);
            SolidBrush fillBr(enabled ? accent : kColTrackOff);
            FillRoundRect(g, fillR, 3.0f, fillBr);
        }

        const bool hov = enabled && (g_app.hoverId == sid || g_app.draggingSliderId == sid);
        const float thumbD = hov ? 16.0f : 14.0f;
        const float thumbX = trR.X + trR.Width * tNorm - thumbD * 0.5f;
        const float thumbY = barY + (btnS - thumbD) * 0.5f;
        SolidBrush thumbBr(enabled ? Color(255, 250, 252, 255) : kColTextMuted);
        g.FillEllipse(&thumbBr, thumbX, thumbY, thumbD, thumbD);
        Pen thumbRing(enabled ? accent : kColCardBorder, 2.0f);
        g.DrawEllipse(&thumbRing, thumbX, thumbY, thumbD, thumbD);
    }
};

// ============================================================================
// Common Header & Footer
// ============================================================================

void RenderHeader(DrawCtx& ctx) {
    Graphics& g = ctx.g;

    LinearGradientBrush hdrBg(PointF(0.0f, 0.0f), PointF(static_cast<float>(kLogicalW), 68.0f),
                              kColHeaderTop, Color(255, 22, 23, 31));
    g.FillRectangle(&hdrBg, 0.0f, 0.0f, static_cast<float>(kLogicalW), 68.0f);

    DrawEmblem(g, 22.0f, 14.0f, 40.0f);

    Font fTitle(L"Microsoft YaHei UI", 17.0f, FontStyleBold, UnitPixel);
    Font fSub(L"Microsoft YaHei UI", 11.4f, FontStyleRegular, UnitPixel);
    SolidBrush brPri(kColTextPri);
    SolidBrush brSec(kColTextSec);
    StringFormat sfL;
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);
    sfL.SetTrimming(StringTrimmingEllipsisCharacter);

    g.DrawString(L"东方红魔乡新典 · 自机强化 Mod", -1, &fTitle, RectF(74.0f, 13.0f, 476.0f, 24.0f), &sfL, &brPri);
    g.DrawString(L"灵梦与魔理沙双武器融合 · 双重符卡 · 255 火力进化", -1, &fSub, RectF(74.0f, 39.0f, 476.0f, 18.0f), &sfL, &brSec);

    const wchar_t* badgeText = L"未选择有效目录";
    Color badgeCol = kColScarlet;
    switch (g_app.installState) {
        case InstallState::InstalledCurrent:
            badgeText = L"已安装（最新版）";
            badgeCol = kColEmerald;
            break;
        case InstallState::InstalledOutdated:
            badgeText = L"可升级至最新版";
            badgeCol = kColGold;
            break;
        case InstallState::NotInstalled:
            badgeText = L"尚未安装";
            badgeCol = kColSky;
            break;
        case InstallState::InvalidDir:
        default:
            badgeText = L"未选择有效目录";
            badgeCol = kColScarlet;
            break;
    }

    RectF badgeR(566.0f, 20.0f, 172.0f, 28.0f);
    const ULONGLONG nowTick = GetTickCount64();
    float badgePulse = 0.0f;
    if (g_app.badgeFlashUntil > nowTick) {
        badgePulse = std::clamp(static_cast<float>(g_app.badgeFlashUntil - nowTick) / 1800.0f, 0.0f, 1.0f);
    }
    const BYTE badgeBgA = static_cast<BYTE>(34 + static_cast<int>(badgePulse * 56.0f));
    const BYTE badgeBdA = static_cast<BYTE>(145 + static_cast<int>(badgePulse * 110.0f));
    SolidBrush badgeBg(Color(badgeBgA, badgeCol.GetR(), badgeCol.GetG(), badgeCol.GetB()));
    FillRoundRect(g, badgeR, 14.0f, badgeBg);
    DrawRoundRect(g, badgeR, 14.0f, Color(badgeBdA, badgeCol.GetR(), badgeCol.GetG(), badgeCol.GetB()),
                  badgePulse > 0.05f ? 1.8f : 1.0f);

    SolidBrush dotBr(badgeCol);
    g.FillEllipse(&dotBr, badgeR.X + 13.0f, badgeR.Y + 10.5f, 7.0f, 7.0f);

    Font fBadge(L"Microsoft YaHei UI", 11.6f, FontStyleBold, UnitPixel);
    SolidBrush brBadgeTxt(badgeCol);
    g.DrawString(badgeText, -1, &fBadge, RectF(badgeR.X + 26.0f, badgeR.Y, badgeR.Width - 32.0f, badgeR.Height), &sfL, &brBadgeTxt);

    // Compact game folder bar (y = 74 .. 112)
    RectF pathWell(22.0f, 74.0f, 526.0f, 38.0f);
    SolidBrush wellBg(kColWellBg);
    FillRoundRect(g, pathWell, 8.0f, wellBg);
    DrawRoundRect(g, pathWell, 8.0f,
                  (g_app.installState == InstallState::InvalidDir && !g_app.gameDir.empty())
                      ? Color(180, kColScarlet.GetR(), kColScarlet.GetG(), kColScarlet.GetB())
                      : kColWellBorder,
                  1.0f);

    RectF tagR(pathWell.X + 8.0f, pathWell.Y + 7.0f, 62.0f, 24.0f);
    SolidBrush tagBg(Color(255, 32, 35, 48));
    FillRoundRect(g, tagR, 5.0f, tagBg);
    Font fTag(L"Microsoft YaHei UI", 11.0f, FontStyleBold, UnitPixel);
    StringFormat sfC;
    sfC.SetAlignment(StringAlignmentCenter);
    sfC.SetLineAlignment(StringAlignmentCenter);
    sfC.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(L"游戏目录", -1, &fTag, tagR, &sfC, &brSec);

    Font fPath(L"Microsoft YaHei UI", 12.0f, FontStyleRegular, UnitPixel);
    StringFormat sfPath;
    sfPath.SetAlignment(StringAlignmentNear);
    sfPath.SetLineAlignment(StringAlignmentCenter);
    sfPath.SetFormatFlags(StringFormatFlagsNoWrap);
    sfPath.SetTrimming(StringTrimmingEllipsisPath);

    const std::wstring displayPath = g_app.gameDir.empty()
                                         ? L"请选择或直接拖入红魔乡新典安装目录（含 th06nc.exe）"
                                         : g_app.gameDir;
    SolidBrush brPath(g_app.gameDir.empty() ? kColTextMuted : kColTextPri);
    g.DrawString(displayPath.c_str(), -1, &fPath,
                 RectF(pathWell.X + 78.0f, pathWell.Y, pathWell.Width - 88.0f, pathWell.Height),
                 &sfPath, &brPath);

    ctx.DrawButton(RectF(556.0f, 74.0f, 84.0f, 38.0f), L"自动识别", 2, true, []() {
        std::wstring d = DetectGameDirectory();
        if (d.empty()) {
            SetToast(L"未能自动找到游戏目录，请点击右侧“选择文件夹”手动指定。", ToastTone::Warning);
        } else {
            SelectGameDirectory(d, true);
        }
    });

    ctx.DrawButton(RectF(648.0f, 74.0f, 90.0f, 38.0f), L"选择文件夹", 1, true, []() {
        std::wstring picked = BrowseForFolder(g_app.hwnd, g_app.gameDir);
        if (!picked.empty()) {
            SelectGameDirectory(picked, true);
        }
    });

    Pen divPen(kColDivider, 1.0f);
    g.DrawLine(&divPen, 22.0f, 121.0f, static_cast<float>(kLogicalW - 22), 121.0f);
}

void RenderFooter(DrawCtx& ctx) {
    Graphics& g = ctx.g;
    Pen divPen(kColDivider, 1.0f);
    g.DrawLine(&divPen, 22.0f, 522.0f, static_cast<float>(kLogicalW - 22), 522.0f);

    Color dotCol = kColSky;
    if (g_app.toastTone == ToastTone::Success) dotCol = kColEmerald;
    else if (g_app.toastTone == ToastTone::Warning) dotCol = kColGold;
    else if (g_app.toastTone == ToastTone::Error) dotCol = kColScarlet;

    const ULONGLONG nowTick = GetTickCount64();
    float toastFlash = 0.0f;
    if (g_app.toastFlashUntil > nowTick) {
        // Hold full highlight for first ~1.5s, then fade smoothly over last ~1.1s
        const float rem = static_cast<float>(g_app.toastFlashUntil - nowTick);
        toastFlash = std::clamp(rem / 1100.0f, 0.0f, 1.0f);
    }

    RectF toastBar(22.0f, 525.0f, 716.0f, 24.0f);
    if (toastFlash > 0.01f) {
        const BYTE bgA = static_cast<BYTE>(static_cast<int>(toastFlash * 46.0f));
        const BYTE bdA = static_cast<BYTE>(static_cast<int>(toastFlash * 150.0f));
        SolidBrush flashBg(Color(bgA, dotCol.GetR(), dotCol.GetG(), dotCol.GetB()));
        FillRoundRect(g, toastBar, 6.0f, flashBg);
        DrawRoundRect(g, toastBar, 6.0f, Color(bdA, dotCol.GetR(), dotCol.GetG(), dotCol.GetB()), 1.0f);
    }

    SolidBrush dotBr(dotCol);
    g.FillEllipse(&dotBr, 30.0f, 533.5f, 7.0f, 7.0f);

    const bool boldToast = (toastFlash > 0.15f);
    Font fToast(L"Microsoft YaHei UI", 11.6f, boldToast ? FontStyleBold : FontStyleRegular, UnitPixel);
    Color toastTxtCol = kColTextSec;
    if (g_app.toastTone == ToastTone::Error) {
        toastTxtCol = Color(255, 252, 168, 176);
    } else if (boldToast && g_app.toastTone == ToastTone::Success) {
        toastTxtCol = Color(255, 160, 240, 202);
    } else if (boldToast && g_app.toastTone == ToastTone::Warning) {
        toastTxtCol = Color(255, 246, 206, 128);
    } else if (boldToast) {
        toastTxtCol = kColTextPri;
    }
    SolidBrush brToast(toastTxtCol);
    StringFormat sfL;
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);
    sfL.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(g_app.toastText.c_str(), -1, &fToast, RectF(43.0f, 525.0f, 686.0f, 24.0f), &sfL, &brToast);

    const bool validDir = IsValidGameDir(g_app.gameDir);
    const bool isInstalled = (g_app.installState == InstallState::InstalledCurrent ||
                              g_app.installState == InstallState::InstalledOutdated);

    ctx.DrawButton(RectF(22.0f, 553.0f, 96.0f, 36.0f), L"卸载 Mod", 3, isInstalled, []() {
        int res = MessageBoxW(
            g_app.hwnd,
            L"确定要卸载 Mod 吗？\n这将移除游戏目录中的 Mod 文件，完整还原为原版游戏（不会影响你的存档与录像）。",
            L"确认卸载",
            MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
        if (res != IDYES) {
            return;
        }
        std::wstring msg;
        if (UninstallMod(g_app.gameDir, msg)) {
            RefreshGameStatus();
            g_app.badgeFlashUntil = GetTickCount64() + 1800ULL;
            SetToast(msg, ToastTone::Success, true);
        } else {
            SetToast(msg, ToastTone::Error, true);
        }
    });

    // Enforce: NO Advanced Settings button on Tier 1 Home (presets lock advanced settings to defaults)!
    if (g_app.page == UiPage::Custom) {
        ctx.DrawButton(RectF(128.0f, 553.0f, 102.0f, 36.0f), L"高级设置 ›", 2, true, []() {
            g_app.mgr.mode = ActiveMode::Custom;
            NavigateToPage(UiPage::Advanced);
        });
    } else if (g_app.page == UiPage::Advanced) {
        ctx.DrawButton(RectF(128.0f, 553.0f, 102.0f, 36.0f), L"← 返回自定义", 2, true, []() {
            NavigateToPage(UiPage::Custom);
        });
    }

    const bool ctaFlashing = (g_app.ctaFlashUntil > nowTick && !g_app.ctaFlashLabel.empty());
    const wchar_t* ctaLabel = L"一键安装并应用";
    if (ctaFlashing) {
        ctaLabel = g_app.ctaFlashLabel.c_str();
    } else if (g_app.installState == InstallState::InstalledOutdated) {
        ctaLabel = L"升级并应用配置";
    } else if (g_app.installState == InstallState::InstalledCurrent) {
        ctaLabel = L"保存并应用配置";
    }

    RectF ctaR(546.0f, 553.0f, 192.0f, 36.0f);
    if (ctaFlashing) {
        // Crisp Emerald success button state while flashing (still clickable if user wants to re-apply)
        ctx.RegisterClick(ctaR, validDir, []() {
            const GuiConfig effective = GetEffectiveConfig(g_app.mgr);
            std::wstring msg;
            bool ok = SaveConfigOnly(g_app.gameDir, effective, msg);
            if (ok) {
                PersistManagerState();
                RefreshGameStatus();
                TriggerActionSuccessFeedback(L"✓ 已保存生效！", false);
                SetToast(msg, ToastTone::Success, true);
            } else {
                SetToast(msg, ToastTone::Error, true);
            }
        });
        LinearGradientBrush lg(PointF(ctaR.X, ctaR.Y), PointF(ctaR.X + ctaR.Width, ctaR.Y + ctaR.Height),
                               Color(255, 42, 184, 122), Color(255, 32, 152, 104));
        FillRoundRect(g, ctaR, 8.0f, lg);
        DrawRoundRect(g, ctaR, 8.0f, Color(140, 185, 255, 220), 1.2f);
        Font fCta(L"Microsoft YaHei UI", 13.2f, FontStyleBold, UnitPixel);
        SolidBrush brCta(Color(255, 248, 255, 250));
        StringFormat sfC;
        sfC.SetAlignment(StringAlignmentCenter);
        sfC.SetLineAlignment(StringAlignmentCenter);
        sfC.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(ctaLabel, -1, &fCta, ctaR, &sfC, &brCta);
    } else {
        ctx.DrawButton(ctaR, ctaLabel, 0, validDir, []() {
            const InstallState prevState = g_app.installState;
            const GuiConfig effective = GetEffectiveConfig(g_app.mgr);
            std::wstring msg;
            bool ok = false;
            if (prevState == InstallState::InstalledCurrent) {
                ok = SaveConfigOnly(g_app.gameDir, effective, msg);
            } else {
                ok = InstallOrUpdateMod(g_app.gameDir, effective, msg);
            }
            if (ok) {
                PersistManagerState();
                RefreshGameStatus();
                const wchar_t* okBtn = (prevState == InstallState::InstalledCurrent)
                                           ? L"✓ 已保存生效！"
                                           : (prevState == InstallState::InstalledOutdated ? L"✓ 升级成功！" : L"✓ 安装成功！");
                TriggerActionSuccessFeedback(okBtn, prevState != g_app.installState);
                SetToast(msg, ToastTone::Success, true);
            } else {
                SetToast(msg, ToastTone::Error, true);
            }
        });
    }
}

// ============================================================================
// Tier 1: Home Page (4 Preset Cards — Presets Strictly Lock Advanced Defaults)
// ============================================================================

void DrawPresetCardFrame(
    DrawCtx& ctx,
    const RectF& r,
    const wchar_t* title,
    const wchar_t* badge,
    float badgeW,
    const Color& accent,
    bool selected,
    std::function<void()> onClick) {
    Graphics& g = ctx.g;
    int id = ctx.RegisterClick(r, true, std::move(onClick));
    const bool hov = (g_app.hoverId == id);
    const bool prs = (g_app.pressedId == id);

    if (selected) {
        Color bg1(255, 34, 33, 45);
        Color bg2(255, 27, 28, 39);
        LinearGradientBrush lg(PointF(r.X, r.Y), PointF(r.X + r.Width, r.Y + r.Height), bg1, bg2);
        FillRoundRect(g, r, 12.0f, lg);
        SolidBrush glow(Color(22, accent.GetR(), accent.GetG(), accent.GetB()));
        FillRoundRect(g, r, 12.0f, glow);
        DrawRoundRect(g, r, 12.0f, Color(215, accent.GetR(), accent.GetG(), accent.GetB()), 1.8f);
    } else {
        SolidBrush bg(prs ? Color(255, 35, 38, 52) : (hov ? kColCardHover : kColCardBg));
        FillRoundRect(g, r, 12.0f, bg);
        DrawRoundRect(g, r, 12.0f, hov ? Color(255, 72, 78, 104) : kColCardBorder, 1.0f);
    }

    // Selection radio circle
    const float radX = r.X + 16.0f;
    const float radY = r.Y + 18.0f;
    if (selected) {
        SolidBrush fill(accent);
        g.FillEllipse(&fill, radX, radY, 18.0f, 18.0f);
        Pen chk(Color(255, 20, 22, 28), 2.1f);
        chk.SetStartCap(LineCapRound);
        chk.SetEndCap(LineCapRound);
        chk.SetLineJoin(LineJoinRound);
        g.DrawLine(&chk, radX + 4.5f, radY + 9.2f, radX + 7.8f, radY + 12.5f);
        g.DrawLine(&chk, radX + 7.8f, radY + 12.5f, radX + 13.6f, radY + 5.8f);
    } else {
        Pen ring(Color(255, 84, 90, 116), 1.6f);
        g.DrawEllipse(&ring, radX + 1.0f, radY + 1.0f, 16.0f, 16.0f);
    }

    // Title
    Font fTitle(L"Microsoft YaHei UI", 14.8f, FontStyleBold, UnitPixel);
    SolidBrush brPri(kColTextPri);
    StringFormat sfL;
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(title, -1, &fTitle, RectF(r.X + 42.0f, r.Y + 15.0f, r.Width - badgeW - 66.0f, 24.0f), &sfL, &brPri);

    // Right pill badge
    if (badge && badge[0] != L'\0') {
        RectF tagR(r.X + r.Width - badgeW - 14.0f, r.Y + 16.0f, badgeW, 22.0f);
        SolidBrush tagBg(selected ? Color(48, accent.GetR(), accent.GetG(), accent.GetB()) : Color(255, 36, 39, 52));
        FillRoundRect(g, tagR, 11.0f, tagBg);
        DrawRoundRect(g, tagR, 11.0f, selected ? Color(165, accent.GetR(), accent.GetG(), accent.GetB()) : kColWellBorder, 1.0f);

        Font fTag(L"Microsoft YaHei UI", 10.6f, FontStyleBold, UnitPixel);
        SolidBrush brTag(selected ? accent : kColTextSec);
        StringFormat sfC;
        sfC.SetAlignment(StringAlignmentCenter);
        sfC.SetLineAlignment(StringAlignmentCenter);
        sfC.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(badge, -1, &fTag, tagR, &sfC, &brTag);
    }
}

void RenderHomePage(DrawCtx& ctx) {
    Graphics& g = ctx.g;
    const ActiveMode mode = g_app.mgr.mode;

    Font fHead(L"Microsoft YaHei UI", 14.0f, FontStyleBold, UnitPixel);
    Font fSub(L"Microsoft YaHei UI", 11.2f, FontStyleRegular, UnitPixel);
    Font fDesc(L"Microsoft YaHei UI", 12.0f, FontStyleRegular, UnitPixel);
    SolidBrush brPri(kColTextPri);
    SolidBrush brSec(kColTextSec);
    SolidBrush brMuted(kColTextMuted);

    StringFormat sfL, sfR, sfWrap;
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);
    sfL.SetTrimming(StringTrimmingEllipsisCharacter);
    sfR.SetAlignment(StringAlignmentFar);
    sfR.SetLineAlignment(StringAlignmentCenter);
    sfR.SetFormatFlags(StringFormatFlagsNoWrap);
    sfWrap.SetAlignment(StringAlignmentNear);
    sfWrap.SetLineAlignment(StringAlignmentNear);
    sfWrap.SetTrimming(StringTrimmingEllipsisWord);

    g.DrawString(L"选择强化方案", -1, &fHead, RectF(22.0f, 129.0f, 200.0f, 24.0f), &sfL, &brPri);
    g.DrawString(L"预设模式锁定默认高级参数 · 如需微调请使用自定义功能", -1, &fSub,
                 RectF(250.0f, 129.0f, 488.0f, 24.0f), &sfR, &brMuted);

    // ------------------------------------------------------------------
    // Card 1: 完整增强 (replaces Full + Weapons-Only via inline Dual Bomb toggle!)
    // ------------------------------------------------------------------
    {
        RectF r(22.0f, 160.0f, 350.0f, 158.0f);
        const bool sel = (mode == ActiveMode::FullEnhanced);
        DrawPresetCardFrame(ctx, r, L"完整增强", L"推荐", 54.0f, kColScarlet, sel, []() {
            g_app.mgr.mode = ActiveMode::FullEnhanced;
            PersistManagerState();
            SetToast(g_app.mgr.fullDualBomb
                         ? L"已选择“完整增强（含双重符卡）”，高级参数采用默认值。"
                         : L"已选择“完整增强（原版单符卡）”，高级参数采用默认值。",
                     ToastTone::Info);
        });

        SolidBrush descBr(sel ? Color(255, 206, 211, 228) : kColTextSec);
        g.DrawString(L"灵梦与魔理沙双武器融合，解锁 255 火力上限并开启 6 / 8 子机旋转进化。",
                     -1, &fDesc, RectF(r.X + 16.0f, r.Y + 46.0f, r.Width - 32.0f, 38.0f), &sfWrap, &descBr);

        // Inline Dual Bomb switch strip inside Card 1
        RectF dbR(r.X + 14.0f, r.Y + 88.0f, r.Width - 28.0f, 30.0f);
        int dbId = ctx.RegisterClick(dbR, true, []() {
            g_app.mgr.fullDualBomb = !g_app.mgr.fullDualBomb;
            g_app.mgr.mode = ActiveMode::FullEnhanced;
            PersistManagerState();
            SetToast(g_app.mgr.fullDualBomb
                         ? L"已开启完整增强的“双重符卡”（同时释放双符卡）。"
                         : L"已关闭完整增强的“双重符卡”（仅强化弹幕，保留原版符卡）。",
                     ToastTone::Info);
        });
        const bool dbHov = (g_app.hoverId == dbId);
        SolidBrush dbBg(dbHov ? Color(255, 34, 36, 48) : Color(255, 21, 22, 30));
        FillRoundRect(g, dbR, 7.0f, dbBg);
        DrawRoundRect(g, dbR, 7.0f,
                      g_app.mgr.fullDualBomb ? Color(120, kColScarlet.GetR(), kColScarlet.GetG(), kColScarlet.GetB()) : kColWellBorder,
                      1.0f);

        Font fDb(L"Microsoft YaHei UI", 11.6f, FontStyleBold, UnitPixel);
        Font fDbSub(L"Microsoft YaHei UI", 10.4f, FontStyleRegular, UnitPixel);
        g.DrawString(L"双重符卡", -1, &fDb, RectF(dbR.X + 10.0f, dbR.Y, 64.0f, dbR.Height), &sfL, &brPri);
        g.DrawString(g_app.mgr.fullDualBomb ? L"同时释放双符卡" : L"保留原版单符卡",
                     -1, &fDbSub, RectF(dbR.X + 70.0f, dbR.Y, 190.0f, dbR.Height), &sfL, &brSec);
        ctx.DrawMiniSwitch(dbR.X + dbR.Width - 42.0f, dbR.Y + 6.0f, 34.0f, 18.0f, g_app.mgr.fullDualBomb, kColScarlet, true);

        // Footer row: status + "复制至自定义 ›"
        Font fHint(L"Microsoft YaHei UI", 11.0f, sel ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brHint(sel ? kColScarlet : kColTextMuted);
        g.DrawString(sel ? L"✓ 当前已选择" : L"点击切换", -1, &fHint,
                     RectF(r.X + 16.0f, r.Y + 126.0f, 160.0f, 22.0f), &sfL, &brHint);

        ctx.DrawButton(RectF(r.X + r.Width - 114.0f, r.Y + 125.0f, 100.0f, 24.0f), L"复制至自定义 ›", 4, true, []() {
            CopyPresetToCustom(g_app.mgr, ActiveMode::FullEnhanced);
            PersistManagerState();
            NavigateToPage(UiPage::Custom);
            SetToast(L"已复制“完整增强”至自定义模式，可自由增减功能或进入高级设置。", ToastTone::Success);
        });
    }

    // ------------------------------------------------------------------
    // Card 2: 魔理沙 A 追踪导弹 (Marisa-A homing missiles ONLY, no laser)
    // ------------------------------------------------------------------
    {
        RectF r(388.0f, 160.0f, 350.0f, 158.0f);
        const bool sel = (mode == ActiveMode::MarisaAHomingOnly);
        DrawPresetCardFrame(ctx, r, L"魔理沙 A 追踪导弹", L"仅魔理沙 A", 76.0f, kColSky, sel, []() {
            g_app.mgr.mode = ActiveMode::MarisaAHomingOnly;
            PersistManagerState();
            SetToast(L"已选择“魔理沙 A 追踪导弹”预设（仅魔理沙 A 导弹追踪，其余保持原版）。", ToastTone::Info);
        });

        SolidBrush descBr(sel ? Color(255, 206, 211, 228) : kColTextSec);
        g.DrawString(L"仅给魔理沙 A 的导弹增加自动追踪与转向效果，不添加激光；灵梦、魔理沙 B、火力上限与符卡全部保持原版。",
                     -1, &fDesc, RectF(r.X + 16.0f, r.Y + 48.0f, r.Width - 32.0f, 66.0f), &sfWrap, &descBr);

        Font fHint(L"Microsoft YaHei UI", 11.0f, sel ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brHint(sel ? kColSky : kColTextMuted);
        g.DrawString(sel ? L"✓ 当前已选择" : L"点击切换", -1, &fHint,
                     RectF(r.X + 16.0f, r.Y + 126.0f, 160.0f, 22.0f), &sfL, &brHint);

        ctx.DrawButton(RectF(r.X + r.Width - 114.0f, r.Y + 125.0f, 100.0f, 24.0f), L"复制至自定义 ›", 4, true, []() {
            CopyPresetToCustom(g_app.mgr, ActiveMode::MarisaAHomingOnly);
            PersistManagerState();
            NavigateToPage(UiPage::Custom);
            SetToast(L"已复制“魔理沙 A 追踪导弹”至自定义模式，可在此基础上继续调整。", ToastTone::Success);
        });
    }

    // ------------------------------------------------------------------
    // Card 3: 暂停 Mod (Vanilla Mode)
    // ------------------------------------------------------------------
    {
        RectF r(22.0f, 330.0f, 350.0f, 158.0f);
        const bool sel = (mode == ActiveMode::Paused);
        DrawPresetCardFrame(ctx, r, L"暂停 Mod", L"原版模式", 68.0f, kColAmber, sel, []() {
            g_app.mgr.mode = ActiveMode::Paused;
            PersistManagerState();
            SetToast(L"已切换为“暂停 Mod（原版模式）”，点击右下角保存后恢复原版体验。", ToastTone::Warning);
        });

        SolidBrush descBr(sel ? Color(255, 206, 211, 228) : kColTextSec);
        g.DrawString(L"暂时关闭所有强化效果，完整恢复原版游戏体验，无需卸载文件，随时可一键切回强化方案。",
                     -1, &fDesc, RectF(r.X + 16.0f, r.Y + 48.0f, r.Width - 32.0f, 66.0f), &sfWrap, &descBr);

        Font fHint(L"Microsoft YaHei UI", 11.0f, sel ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brHint(sel ? kColAmber : kColTextMuted);
        g.DrawString(sel ? L"✓ 当前处于暂停状态（原版游戏）" : L"点击暂停 Mod 恢复原版", -1, &fHint,
                     RectF(r.X + 16.0f, r.Y + 126.0f, r.Width - 32.0f, 22.0f), &sfL, &brHint);
    }

    // ------------------------------------------------------------------
    // Card 4: 自定义功能 › (Tier 2 + Saved Custom Presets + Tier 3 Advanced)
    // ------------------------------------------------------------------
    {
        RectF r(388.0f, 330.0f, 350.0f, 158.0f);
        const bool sel = (mode == ActiveMode::Custom);
        const wchar_t* tagText = sel ? L"已启用" : L"自由定制";
        DrawPresetCardFrame(ctx, r, L"自定义功能  ›", tagText, 68.0f, kColGold, sel, []() {
            if (g_app.mgr.mode != ActiveMode::Custom) {
                g_app.mgr.mode = ActiveMode::Custom;
                g_app.mgr.customCfg.enabled = true;
                SyncActiveCustomPresetMatch(g_app.mgr);
                PersistManagerState();
            }
            NavigateToPage(UiPage::Custom);
        });

        SolidBrush descBr(sel ? Color(255, 206, 211, 228) : kColTextSec);
        g.DrawString(L"自由开关魔理沙、灵梦与火力进化各项功能，支持保存多套自定义预设并调整全部高级参数。",
                     -1, &fDesc, RectF(r.X + 16.0f, r.Y + 48.0f, r.Width - 32.0f, 66.0f), &sfWrap, &descBr);

        std::wstring customHint;
        if (sel) {
            if (g_app.mgr.activeCustomPresetIdx >= 0 &&
                static_cast<size_t>(g_app.mgr.activeCustomPresetIdx) < g_app.mgr.customPresets.size()) {
                customHint = L"✓ 当前自定义：" +
                             g_app.mgr.customPresets[static_cast<size_t>(g_app.mgr.activeCustomPresetIdx)].name +
                             L" · 点击编辑 ›";
            } else {
                customHint = L"✓ 当前使用自定义组合 · 点击调整或保存 ›";
            }
        } else if (!g_app.mgr.customPresets.empty()) {
            wchar_t buf[64] = {};
            _snwprintf_s(buf, _TRUNCATE, L"已有 %zu 套自定义预设 · 点击进入 ›", g_app.mgr.customPresets.size());
            customHint = buf;
        } else {
            customHint = L"点击进入功能开关与高级设置 ›";
        }

        Font fHint(L"Microsoft YaHei UI", 11.0f, sel ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brHint(sel ? kColGold : kColTextMuted);
        g.DrawString(customHint.c_str(), -1, &fHint,
                     RectF(r.X + 16.0f, r.Y + 126.0f, r.Width - 32.0f, 22.0f), &sfL, &brHint);
    }

    g.DrawString(L"提示：支持拖入游戏文件夹或 th06nc.exe；单文件本身永不被修改，首次改动时将在本目录自动保存配置。",
                 -1, &fSub, RectF(22.0f, 495.0f, 716.0f, 20.0f), &sfL, &brMuted);
}

// ============================================================================
// Tier 2: Custom Features Page (Saved Presets Strip + Pure Module ON/OFF)
// ============================================================================

void RenderCustomPresetsStrip(DrawCtx& ctx) {
    Graphics& g = ctx.g;
    RectF strip(22.0f, 166.0f, 716.0f, 38.0f);
    SolidBrush wellBg(kColWellBg);
    FillRoundRect(g, strip, 8.0f, wellBg);
    DrawRoundRect(g, strip, 8.0f, kColWellBorder, 1.0f);

    // Label tag on left
    RectF lblR(strip.X + 8.0f, strip.Y + 7.0f, 68.0f, 24.0f);
    SolidBrush lblBg(Color(255, 32, 35, 48));
    FillRoundRect(g, lblR, 5.0f, lblBg);
    Font fLbl(L"Microsoft YaHei UI", 10.8f, FontStyleBold, UnitPixel);
    SolidBrush brSec(kColTextSec);
    StringFormat sfC, sfL;
    sfC.SetAlignment(StringAlignmentCenter);
    sfC.SetLineAlignment(StringAlignmentCenter);
    sfC.SetFormatFlags(StringFormatFlagsNoWrap);
    sfC.SetTrimming(StringTrimmingEllipsisCharacter);
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);
    sfL.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(L"自定义预设", -1, &fLbl, lblR, &sfC, &brSec);

    // Right action buttons: "保存预设" + "删除"
    const bool hasActiveSaved = (g_app.mgr.activeCustomPresetIdx >= 0 &&
                                 static_cast<size_t>(g_app.mgr.activeCustomPresetIdx) < g_app.mgr.customPresets.size());

    ctx.DrawButton(RectF(strip.X + strip.Width - 134.0f, strip.Y + 6.0f, 72.0f, 26.0f), L"保存预设", 1, true, []() {
        std::wstring defName;
        if (g_app.mgr.activeCustomPresetIdx >= 0 &&
            static_cast<size_t>(g_app.mgr.activeCustomPresetIdx) < g_app.mgr.customPresets.size()) {
            defName = g_app.mgr.customPresets[static_cast<size_t>(g_app.mgr.activeCustomPresetIdx)].name;
        } else if (!g_app.lastCustomPresetNameHint.empty()) {
            defName = g_app.lastCustomPresetNameHint;
        } else {
            wchar_t sug[32] = {};
            _snwprintf_s(sug, _TRUNCATE, L"自定义方案 %zu", g_app.mgr.customPresets.size() + 1);
            defName = sug;
        }
        std::wstring chosen;
        if (!PromptCustomPresetName(g_app.hwnd, defName, chosen)) {
            return;
        }
        std::wstring err;
        int savedIdx = SaveOrUpdateCustomPreset(g_app.mgr, chosen, err);
        if (savedIdx >= 0) {
            g_app.lastCustomPresetNameHint = g_app.mgr.customPresets[static_cast<size_t>(savedIdx)].name;
            if (savedIdx < g_app.presetStripOffset) {
                g_app.presetStripOffset = savedIdx;
            } else if (savedIdx >= g_app.presetStripOffset + 4) {
                g_app.presetStripOffset = savedIdx - 3;
            }
            PersistManagerState();
            SetToast(L"已保存自定义预设“" + g_app.lastCustomPresetNameHint + L"”至当前目录配置文件。", ToastTone::Success);
        } else {
            SetToast(err, ToastTone::Warning);
        }
    }, 11.2f);

    ctx.DrawButton(RectF(strip.X + strip.Width - 56.0f, strip.Y + 6.0f, 48.0f, 26.0f), L"删除", 3, hasActiveSaved, []() {
        const int idx = g_app.mgr.activeCustomPresetIdx;
        if (idx < 0 || static_cast<size_t>(idx) >= g_app.mgr.customPresets.size()) {
            return;
        }
        std::wstring removedName = g_app.mgr.customPresets[static_cast<size_t>(idx)].name;
        if (DeleteCustomPreset(g_app.mgr, idx)) {
            if (g_app.presetStripOffset > 0 &&
                static_cast<size_t>(g_app.presetStripOffset) >= g_app.mgr.customPresets.size()) {
                --g_app.presetStripOffset;
            }
            PersistManagerState();
            SetToast(L"已删除自定义预设“" + removedName + L"”。", ToastTone::Info);
        }
    }, 11.2f);

    // Middle preset chips area
    const float chipsX = strip.X + 84.0f;
    const float chipsW = strip.Width - 84.0f - 144.0f;  // 488px
    const size_t totalPresets = g_app.mgr.customPresets.size();

    if (totalPresets == 0) {
        Font fEmpty(L"Microsoft YaHei UI", 11.2f, FontStyleRegular, UnitPixel);
        SolidBrush brMuted(kColTextMuted);
        g.DrawString(L"暂无已保存预设，调整好下方开关或高级参数后可点击右侧“保存预设”",
                     -1, &fEmpty, RectF(chipsX, strip.Y, chipsW, strip.Height), &sfL, &brMuted);
        return;
    }

    const int maxVisible = 4;
    const bool needPaging = (static_cast<int>(totalPresets) > maxVisible);
    const int maxOffset = std::max(0, static_cast<int>(totalPresets) - maxVisible);
    g_app.presetStripOffset = std::clamp(g_app.presetStripOffset, 0, maxOffset);

    float availX = chipsX;
    float availW = chipsW;
    if (needPaging) {
        ctx.DrawButton(RectF(chipsX, strip.Y + 6.0f, 22.0f, 26.0f), L"‹", 2, g_app.presetStripOffset > 0, []() {
            if (g_app.presetStripOffset > 0) --g_app.presetStripOffset;
        }, 13.0f);
        ctx.DrawButton(RectF(chipsX + chipsW - 22.0f, strip.Y + 6.0f, 22.0f, 26.0f), L"›", 2, g_app.presetStripOffset < maxOffset, []() {
            ++g_app.presetStripOffset;
        }, 13.0f);
        availX += 26.0f;
        availW -= 52.0f;
    }

    const int showCount = std::min<int>(maxVisible, static_cast<int>(totalPresets) - g_app.presetStripOffset);
    const float chipGap = 6.0f;
    const float chipW = std::min(126.0f, (availW - chipGap * static_cast<float>(maxVisible - 1)) / static_cast<float>(maxVisible));

    for (int k = 0; k < showCount; ++k) {
        const int idx = g_app.presetStripOffset + k;
        const auto& preset = g_app.mgr.customPresets[static_cast<size_t>(idx)];
        RectF cr(availX + static_cast<float>(k) * (chipW + chipGap), strip.Y + 6.0f, chipW, 26.0f);
        const bool isActive = (idx == g_app.mgr.activeCustomPresetIdx);

        int cid = ctx.RegisterClick(cr, true, [idx]() {
            if (ApplySavedCustomPreset(g_app.mgr, idx)) {
                g_app.lastCustomPresetNameHint = g_app.mgr.customPresets[static_cast<size_t>(idx)].name;
                PersistManagerState();
                SetToast(L"已载入自定义预设“" + g_app.lastCustomPresetNameHint + L"”（含其全部高级参数）。", ToastTone::Info);
            }
        });
        const bool hov = (g_app.hoverId == cid);

        if (isActive) {
            SolidBrush bg(Color(52, kColGold.GetR(), kColGold.GetG(), kColGold.GetB()));
            FillRoundRect(g, cr, 6.0f, bg);
            DrawRoundRect(g, cr, 6.0f, Color(200, kColGold.GetR(), kColGold.GetG(), kColGold.GetB()), 1.2f);
        } else {
            SolidBrush bg(hov ? Color(255, 40, 44, 58) : Color(255, 28, 30, 42));
            FillRoundRect(g, cr, 6.0f, bg);
            DrawRoundRect(g, cr, 6.0f, hov ? Color(255, 76, 82, 108) : kColCardBorder, 1.0f);
        }

        Font fChip(L"Microsoft YaHei UI", 11.2f, isActive ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brChip(isActive ? kColGold : kColTextPri);
        g.DrawString(preset.name.c_str(), -1, &fChip, RectF(cr.X + 6.0f, cr.Y, cr.Width - 12.0f, cr.Height), &sfC, &brChip);
    }
}

void RenderCustomPage(DrawCtx& ctx) {
    Graphics& g = ctx.g;
    GuiConfig& c = g_app.mgr.customCfg;

    ctx.DrawButton(RectF(22.0f, 128.0f, 92.0f, 30.0f), L"← 返回主页", 2, true, []() {
        NavigateToPage(UiPage::Home);
    });

    Font fTitle(L"Microsoft YaHei UI", 14.5f, FontStyleBold, UnitPixel);
    Font fSub(L"Microsoft YaHei UI", 11.2f, FontStyleRegular, UnitPixel);
    SolidBrush brPri(kColTextPri);
    SolidBrush brSec(kColTextSec);
    StringFormat sfL;
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);

    g.DrawString(L"自定义功能", -1, &fTitle, RectF(124.0f, 129.0f, 92.0f, 28.0f), &sfL, &brPri);
    g.DrawString(L"独立控制各模块开关，细节数值请点右侧高级设置", -1, &fSub,
                 RectF(212.0f, 130.0f, 306.0f, 26.0f), &sfL, &brSec);

    const bool canImport = IsValidGameDir(g_app.gameDir);
    ctx.DrawButton(RectF(526.0f, 128.0f, 110.0f, 30.0f), L"读取游戏配置", 2, canImport, []() {
        GuiConfig loaded{};
        if (LoadGameDirConfig(g_app.gameDir, loaded)) {
            g_app.mgr.customCfg = loaded;
            g_app.mgr.customCfg.enabled = true;
            OnCustomConfigMutated();
            SetToast(L"已从游戏目录读取现有配置到自定义工作区。", ToastTone::Success);
        } else {
            SetToast(L"游戏目录中尚未找到配置文件（th06nc_mod.ini）。", ToastTone::Warning);
        }
    });

    ctx.DrawButton(RectF(644.0f, 128.0f, 94.0f, 30.0f), L"高级设置 ›", 1, true, []() {
        g_app.mgr.mode = ActiveMode::Custom;
        NavigateToPage(UiPage::Advanced);
    });

    // Saved Custom Presets management bar (y = 166 .. 204)
    RenderCustomPresetsStrip(ctx);

    // Left Card: Marisa (y = 212 .. 412, h = 200)
    RectF leftCard(22.0f, 212.0f, 350.0f, 200.0f);
    DrawCard(g, leftCard, L"雾雨魔理沙", kColGold);

    const bool marisaOn = (c.applyTo != MarisaApplyTarget::None);
    float y = leftCard.Y + 37.0f;
    ctx.DrawToggleRowCustom(
        RectF(leftCard.X + 10.0f, y, leftCard.Width - 20.0f, 39.0f),
        L"启用魔理沙强化",
        L"开启后对魔理沙生效以下全部强化",
        marisaOn,
        kColGold,
        true,
        []() {
            g_app.mgr.customCfg.applyTo = (g_app.mgr.customCfg.applyTo == MarisaApplyTarget::None)
                                              ? MarisaApplyTarget::Both
                                              : MarisaApplyTarget::None;
            OnCustomConfigMutated();
        });
    y += 39.0f;
    ctx.DrawToggleRow(
        RectF(leftCard.X + 10.0f, y, leftCard.Width - 20.0f, 39.0f),
        L"追踪导弹",
        L"副武器发射会自动追踪敌人的导弹",
        &c.enableMissiles,
        kColGold,
        marisaOn);
    y += 39.0f;
    ctx.DrawToggleRow(
        RectF(leftCard.X + 10.0f, y, leftCard.Width - 20.0f, 39.0f),
        L"穿透激光",
        L"同时发射贯穿敌人的强力激光",
        &c.enableLasers,
        kColSky,
        marisaOn);
    y += 39.0f;
    ctx.DrawToggleRowCustom(
        RectF(leftCard.X + 10.0f, y, leftCard.Width - 20.0f, 39.0f),
        L"双重符卡",
        L"同时释放星尘幻想与魔炮",
        c.bombMode == MarisaBombMode::Both,
        kColGold,
        marisaOn,
        []() {
            g_app.mgr.customCfg.bombMode = (g_app.mgr.customCfg.bombMode == MarisaBombMode::Both)
                                               ? MarisaBombMode::Default
                                               : MarisaBombMode::Both;
            OnCustomConfigMutated();
        });

    // Right Card: Reimu (y = 212 .. 412, h = 200)
    RectF rightCard(388.0f, 212.0f, 350.0f, 200.0f);
    DrawCard(g, rightCard, L"博丽灵梦", kColScarlet);

    const bool reimuOn = (c.reimuApplyTo != ReimuApplyTarget::None);
    y = rightCard.Y + 37.0f;
    ctx.DrawToggleRowCustom(
        RectF(rightCard.X + 10.0f, y, rightCard.Width - 20.0f, 39.0f),
        L"启用灵梦强化",
        L"开启后对灵梦生效以下全部强化",
        reimuOn,
        kColScarlet,
        true,
        []() {
            g_app.mgr.customCfg.reimuApplyTo = (g_app.mgr.customCfg.reimuApplyTo == ReimuApplyTarget::None)
                                                   ? ReimuApplyTarget::Both
                                                   : ReimuApplyTarget::None;
            OnCustomConfigMutated();
        });
    y += 39.0f;
    ctx.DrawToggleRow(
        RectF(rightCard.X + 10.0f, y, rightCard.Width - 20.0f, 39.0f),
        L"封魔针",
        L"副武器发射高威力直线封魔针",
        &c.reimuEnableNeedles,
        kColScarlet,
        reimuOn);
    y += 39.0f;
    ctx.DrawToggleRow(
        RectF(rightCard.X + 10.0f, y, rightCard.Width - 20.0f, 39.0f),
        L"双倍诱导符札",
        L"同时发射大范围自动追踪的诱导符札",
        &c.reimuEnableHoming,
        kColSky,
        reimuOn);
    y += 39.0f;
    ctx.DrawToggleRowCustom(
        RectF(rightCard.X + 10.0f, y, rightCard.Width - 20.0f, 39.0f),
        L"双重符卡",
        L"同时释放梦想封印与封魔阵",
        c.reimuBombMode == ReimuBombMode::Both,
        kColScarlet,
        reimuOn,
        []() {
            g_app.mgr.customCfg.reimuBombMode = (g_app.mgr.customCfg.reimuBombMode == ReimuBombMode::Both)
                                                    ? ReimuBombMode::Default
                                                    : ReimuBombMode::Both;
            OnCustomConfigMutated();
        });

    // Bottom Card: Shared Power & Orb Evolution (y = 420 .. 514, h = 94)
    RectF botCard(22.0f, 420.0f, 716.0f, 94.0f);
    DrawCard(g, botCard, L"通用火力与子机进化", kColEmerald);

    ctx.DrawToggleRow(
        RectF(botCard.X + 10.0f, botCard.Y + 40.0f, 340.0f, 44.0f),
        L"解锁 255 火力上限",
        L"128 / 190 火力触发升级，满火力移至 255",
        &c.unlockPower255,
        kColEmerald,
        true);

    ctx.DrawToggleRow(
        RectF(botCard.X + 364.0f, botCard.Y + 40.0f, 342.0f, 44.0f),
        L"子机阵型进化",
        L"190 火力进化 6 子机，255 火力进化 8 子机",
        &c.enableOrbEvolution,
        kColEmerald,
        c.unlockPower255);
}

// ============================================================================
// Tier 3: Advanced Settings Page (Custom Mode ONLY, Strictly Easy -> Hard)
// ============================================================================

void RenderAdvancedPage(DrawCtx& ctx) {
    Graphics& g = ctx.g;
    GuiConfig& c = g_app.mgr.customCfg;

    ctx.DrawButton(RectF(22.0f, 128.0f, 104.0f, 30.0f), L"← 返回自定义", 2, true, []() {
        NavigateToPage(UiPage::Custom);
    });

    Font fTitle(L"Microsoft YaHei UI", 14.5f, FontStyleBold, UnitPixel);
    Font fSub(L"Microsoft YaHei UI", 11.2f, FontStyleRegular, UnitPixel);
    SolidBrush brPri(kColTextPri);
    SolidBrush brSec(kColTextSec);
    SolidBrush brMuted(kColTextMuted);
    StringFormat sfL;
    sfL.SetAlignment(StringAlignmentNear);
    sfL.SetLineAlignment(StringAlignmentCenter);
    sfL.SetFormatFlags(StringFormatFlagsNoWrap);

    g.DrawString(L"高级设置", -1, &fTitle, RectF(136.0f, 129.0f, 84.0f, 28.0f), &sfL, &brPri);
    g.DrawString(L"仅在自定义模式生效（由易到难排列，滚轮浏览更多）", -1, &fSub,
                 RectF(214.0f, 130.0f, 422.0f, 26.0f), &sfL, &brSec);

    ctx.DrawButton(RectF(644.0f, 128.0f, 94.0f, 30.0f), L"恢复默认", 2, true, []() {
        g_app.mgr.customCfg = MakePresetFullEnhanced(true);
        OnCustomConfigMutated();
        SetToast(L"已将自定义模式的所有高级参数恢复为默认值。", ToastTone::Info);
    });

    const float cardW = 708.0f;
    const float cardX = 22.0f;
    constexpr float kH1 = 190.0f;
    constexpr float kH2 = 190.0f;
    constexpr float kH3 = 356.0f;
    constexpr float kH4 = 120.0f;
    constexpr float kH5 = 234.0f;
    constexpr float kGap = 12.0f;
    const float totalH = kH1 + kH2 + kH3 + kH4 + kH5 + kGap * 4.0f + 6.0f;

    g_app.advMaxScrollY = std::max(0.0f, totalH - g_app.advViewRect.Height);
    g_app.advScrollY = std::clamp(g_app.advScrollY, 0.0f, g_app.advMaxScrollY);

    GraphicsState savedG = g.Save();
    g.SetClip(g_app.advViewRect);
    ctx.hasClip = true;
    ctx.clipRect = g_app.advViewRect;

    float curY = g_app.advViewRect.Y - g_app.advScrollY;
    Font fFieldLbl(L"Microsoft YaHei UI", 12.0f, FontStyleRegular, UnitPixel);

    // Card 1: 生效机体与符卡细分
    {
        RectF r(cardX, curY, cardW, kH1);
        DrawCard(g, r, L"生效机体与符卡细分", kColScarlet);

        static constexpr const wchar_t* kMarisaTargets[4] = {L"A+B 全部", L"仅魔理沙 A", L"仅魔理沙 B", L"关闭"};
        static constexpr const wchar_t* kMarisaBombs[4] = {L"双重符卡", L"仅星尘", L"仅魔炮", L"原版"};
        static constexpr const wchar_t* kReimuTargets[4] = {L"A+B 全部", L"仅灵梦 A", L"仅灵梦 B", L"关闭"};
        static constexpr const wchar_t* kReimuBombs[4] = {L"双重符卡", L"仅梦想封印", L"仅封魔阵", L"原版"};

        const float colL = r.X + 14.0f;
        const float colR = r.X + 362.0f;
        const float segW = 332.0f;

        g.DrawString(L"魔理沙生效机体", -1, &fFieldLbl, RectF(colL, r.Y + 40.0f, segW, 18.0f), &sfL, &brSec);
        ctx.DrawSegmented(RectF(colL, r.Y + 61.0f, segW, 32.0f), kMarisaTargets, 4, static_cast<int>(c.applyTo), kColGold, true,
                          [](int idx) {
                              g_app.mgr.customCfg.applyTo = static_cast<MarisaApplyTarget>(idx);
                              OnCustomConfigMutated();
                          });

        int mBombUi = (c.bombMode == MarisaBombMode::Both) ? 0
                      : (c.bombMode == MarisaBombMode::Stardust) ? 1
                      : (c.bombMode == MarisaBombMode::MasterSpark) ? 2 : 3;
        g.DrawString(L"魔理沙符卡模式", -1, &fFieldLbl, RectF(colR, r.Y + 40.0f, segW, 18.0f), &sfL, &brSec);
        ctx.DrawSegmented(RectF(colR, r.Y + 61.0f, segW, 32.0f), kMarisaBombs, 4, mBombUi, kColGold,
                          c.applyTo != MarisaApplyTarget::None,
                          [](int idx) {
                              static constexpr MarisaBombMode kMap[4] = {
                                  MarisaBombMode::Both, MarisaBombMode::Stardust, MarisaBombMode::MasterSpark, MarisaBombMode::Default};
                              g_app.mgr.customCfg.bombMode = kMap[idx];
                              OnCustomConfigMutated();
                          });

        g.DrawString(L"灵梦生效机体", -1, &fFieldLbl, RectF(colL, r.Y + 110.0f, segW, 18.0f), &sfL, &brSec);
        ctx.DrawSegmented(RectF(colL, r.Y + 131.0f, segW, 32.0f), kReimuTargets, 4, static_cast<int>(c.reimuApplyTo), kColScarlet, true,
                          [](int idx) {
                              g_app.mgr.customCfg.reimuApplyTo = static_cast<ReimuApplyTarget>(idx);
                              OnCustomConfigMutated();
                          });

        int rBombUi = (c.reimuBombMode == ReimuBombMode::Both) ? 0
                      : (c.reimuBombMode == ReimuBombMode::FantasySeal) ? 1
                      : (c.reimuBombMode == ReimuBombMode::DreamSeal) ? 2 : 3;
        g.DrawString(L"灵梦符卡模式", -1, &fFieldLbl, RectF(colR, r.Y + 110.0f, segW, 18.0f), &sfL, &brSec);
        ctx.DrawSegmented(RectF(colR, r.Y + 131.0f, segW, 32.0f), kReimuBombs, 4, rBombUi, kColScarlet,
                          c.reimuApplyTo != ReimuApplyTarget::None,
                          [](int idx) {
                              static constexpr ReimuBombMode kMap[4] = {
                                  ReimuBombMode::Both, ReimuBombMode::FantasySeal, ReimuBombMode::DreamSeal, ReimuBombMode::Default};
                              g_app.mgr.customCfg.reimuBombMode = kMap[idx];
                              OnCustomConfigMutated();
                          });
    }
    curY += kH1 + kGap;

    // Card 2: 子机外观与旋转
    {
        RectF r(cardX, curY, cardW, kH2);
        DrawCard(g, r, L"子机外观与旋转", kColGold);

        float ry = r.Y + 40.0f;
        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 42.0f),
            L"按武器区分子机颜色",
            L"双副武器同时开启时，用不同色调区分内外两圈子机",
            &c.tintOrbs,
            kColGold,
            true);
        ry += 44.0f;

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 42.0f),
            L"外圈子机反向旋转",
            L"进化为 6 / 8 子机旋转阵型时，外圈与内圈反向公转（默认开启）",
            &c.outerOrbCounterRotate,
            kColGold,
            c.enableOrbEvolution);
        ry += 48.0f;

        wchar_t rotBuf[64] = {};
        if (std::fabs(c.orbRotationSpeed) < 0.05f) {
            wcscpy_s(rotBuf, L"0.0° / 帧（静止）");
        } else if (c.orbRotationSpeed > 0.0f) {
            _snwprintf_s(rotBuf, _TRUNCATE, L"+%.1f° / 帧（顺时针）", static_cast<double>(c.orbRotationSpeed));
        } else {
            _snwprintf_s(rotBuf, _TRUNCATE, L"%.1f° / 帧（逆时针）", static_cast<double>(c.orbRotationSpeed));
        }
        ctx.DrawFloatSlider(
            RectF(r.X + 18.0f, ry, r.Width - 36.0f, 50.0f),
            L"子机旋转速度",
            rotBuf,
            &c.orbRotationSpeed,
            -10.0f, 10.0f, 0.5f,
            kColGold,
            c.enableOrbEvolution);
    }
    curY += kH2 + kGap;

    // Card 3: 武器与符卡手感微调
    {
        RectF r(cardX, curY, cardW, kH3);
        DrawCard(g, r, L"武器与符卡手感微调", kColSky);

        float ry = r.Y + 40.0f;
        const bool mOn = (c.applyTo != MarisaApplyTarget::None);
        const bool rOn = (c.reimuApplyTo != ReimuApplyTarget::None);

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 40.0f),
            L"魔理沙导弹自动追踪",
            L"开启后导弹自动锁定敌人；关闭则改为原版直线加速导弹",
            &c.enableMissileHoming,
            kColSky,
            mOn && c.enableMissiles);
        ry += 41.0f;

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 40.0f),
            L"导弹朝向随目标旋转",
            L"追踪飞行时导弹贴图实时转向目标方向",
            &c.rotateMissileSprite,
            kColSky,
            mOn && c.enableMissiles && c.enableMissileHoming);
        ry += 41.0f;

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 40.0f),
            L"魔炮保留移动减速",
            L"关闭后释放魔炮时可保持正常移动速度",
            &c.masterSparkSlowdown,
            kColGold,
            mOn && (c.bombMode == MarisaBombMode::Both || c.bombMode == MarisaBombMode::MasterSpark));
        ry += 41.0f;

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 40.0f),
            L"放符卡期间允许射击",
            L"开启后魔理沙释放符卡时仍可继续开火",
            &c.allowShotDuringBomb,
            kColGold,
            mOn);
        ry += 41.0f;

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 40.0f),
            L"灵梦诱导符札数量翻倍",
            L"每枚诱导子机一次发射双倍符札（关闭恢复原版数量）",
            &c.reimuDoubleHoming,
            kColScarlet,
            rOn && c.reimuEnableHoming);
        ry += 41.0f;

        ctx.DrawToggleRow(
            RectF(r.X + 10.0f, ry, r.Width - 20.0f, 40.0f),
            L"灵梦诱导高速锁敌",
            L"加快诱导符札追踪速度，命中更迅速、实战伤害更稳定",
            &c.reimuFastHoming,
            kColScarlet,
            rOn && c.reimuEnableHoming);
        ry += 48.0f;

        wchar_t spdBuf[48] = {};
        if (std::fabs(c.reimuPrimarySpeedMult - 1.5f) < 0.02f) {
            wcscpy_s(spdBuf, L"1.50x（推荐默认）");
        } else if (std::fabs(c.reimuPrimarySpeedMult - 1.0f) < 0.02f) {
            wcscpy_s(spdBuf, L"1.00x（原版弹速）");
        } else {
            _snwprintf_s(spdBuf, _TRUNCATE, L"%.2fx", static_cast<double>(c.reimuPrimarySpeedMult));
        }
        ctx.DrawFloatSlider(
            RectF(r.X + 18.0f, ry, r.Width - 36.0f, 50.0f),
            L"灵梦主武器弹速倍率",
            spdBuf,
            &c.reimuPrimarySpeedMult,
            0.5f, 4.0f, 0.1f,
            kColScarlet,
            rOn);
    }
    curY += kH3 + kGap;

    // Card 4: 弹幕防吞细项
    {
        RectF r(cardX, curY, cardW, kH4);
        DrawCard(g, r, L"弹幕防吞细项", kColEmerald);

        wchar_t sparkBuf[48] = {};
        if (c.reimuHitSparkMaxFrames == 2) {
            wcscpy_s(sparkBuf, L"2 帧（推荐默认）");
        } else if (c.reimuHitSparkMaxFrames >= 30) {
            wcscpy_s(sparkBuf, L"30 帧（原版行为）");
        } else {
            _snwprintf_s(sparkBuf, _TRUNCATE, L"%d 帧", c.reimuHitSparkMaxFrames);
        }

        ctx.DrawIntSlider(
            RectF(r.X + 18.0f, r.Y + 42.0f, r.Width - 36.0f, 50.0f),
            L"灵梦命中残影保留时间",
            sparkBuf,
            &c.reimuHitSparkMaxFrames,
            0, 30,
            kColEmerald,
            c.reimuApplyTo != ReimuApplyTarget::None);

        Font fNote(L"Microsoft YaHei UI", 10.8f, FontStyleRegular, UnitPixel);
        g.DrawString(L"数值越小，满屏密集弹幕时越不易丢子弹（30 为原版），不影响命中火花视觉效果。",
                     -1, &fNote, RectF(r.X + 18.0f, r.Y + 94.0f, r.Width - 36.0f, 18.0f), &sfL, &brMuted);
    }
    curY += kH4 + kGap;

    // Card 5: 排障与跨平台工具
    {
        RectF r(cardX, curY, cardW, kH5);
        DrawCard(g, r, L"排障与跨平台工具", kColTextSec);

        ctx.DrawToggleRowCustom(
            RectF(r.X + 10.0f, r.Y + 40.0f, r.Width - 20.0f, 40.0f),
            L"记录运行日志",
            L"在游戏目录生成 th06nc_mod.log，排查问题时建议保持开启",
            c.enableLog,
            kColSky,
            true,
            []() {
                g_app.mgr.customCfg.enableLog = !g_app.mgr.customCfg.enableLog;
                OnCustomConfigMutated();
            });

        const bool validDir = IsValidGameDir(g_app.gameDir);
        const float btnY = r.Y + 86.0f;
        ctx.DrawButton(RectF(r.X + 16.0f, btnY, 118.0f, 30.0f), L"打开游戏目录", 2, validDir, []() {
            ShellExecuteW(g_app.hwnd, L"open", g_app.gameDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        });
        ctx.DrawButton(RectF(r.X + 144.0f, btnY, 96.0f, 30.0f), L"刷新日志", 2, validDir, []() {
            g_app.logTail = ReadModLogTail(g_app.gameDir, 6);
            SetToast(L"已刷新运行日志预览。", ToastTone::Info);
        });
        ctx.DrawButton(RectF(r.X + 250.0f, btnY, 226.0f, 30.0f), L"复制 Steam Deck / Linux 启动项", 2, true, []() {
            const std::wstring opt = L"WINEDLLOVERRIDES=\"winmm=n,b\" %command%";
            if (CopyTextToClipboard(g_app.hwnd, opt)) {
                SetToast(L"已复制启动项，粘贴到 Steam 游戏属性的“启动选项”即可。", ToastTone::Success);
            } else {
                SetToast(L"复制失败，请手动填写：WINEDLLOVERRIDES=\"winmm=n,b\" %command%", ToastTone::Warning);
            }
        });

        RectF logWell(r.X + 16.0f, r.Y + 124.0f, r.Width - 32.0f, 96.0f);
        SolidBrush wellBg(kColWellBg);
        FillRoundRect(g, logWell, 7.0f, wellBg);
        DrawRoundRect(g, logWell, 7.0f, kColWellBorder, 1.0f);

        Font fLog(L"Consolas", 10.2f, FontStyleRegular, UnitPixel);
        SolidBrush brLog(kColTextSec);
        StringFormat sfLog;
        sfLog.SetAlignment(StringAlignmentNear);
        sfLog.SetLineAlignment(StringAlignmentNear);
        sfLog.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(g_app.logTail.c_str(), -1, &fLog,
                     RectF(logWell.X + 10.0f, logWell.Y + 7.0f, logWell.Width - 20.0f, logWell.Height - 14.0f),
                     &sfLog, &brLog);
    }

    ctx.hasClip = false;
    g.Restore(savedG);

    if (g_app.advMaxScrollY > 1.0f) {
        const RectF& tr = g_app.advTrackRect;
        SolidBrush trBg(Color(255, 28, 30, 40));
        FillRoundRect(g, tr, 3.0f, trBg);

        const float ratio = g_app.advViewRect.Height / totalH;
        const float thumbH = std::max(34.0f, tr.Height * ratio);
        const float scrollT = g_app.advScrollY / g_app.advMaxScrollY;
        const float thumbY = tr.Y + (tr.Height - thumbH) * scrollT;
        RectF thumbR(tr.X - 1.0f, thumbY, tr.Width + 2.0f, thumbH);

        int sbId = ctx.nextId++;
        g_app.hits.push_back(HitItem{
            sbId, HitKind::ScrollThumb,
            RectF(tr.X - 6.0f, tr.Y, tr.Width + 12.0f, tr.Height),
            true, nullptr, nullptr});

        const bool activeSb = g_app.draggingScrollbar || (g_app.hoverId == sbId);
        SolidBrush thumbBr(activeSb ? Color(255, 130, 138, 168) : Color(255, 76, 82, 108));
        FillRoundRect(g, thumbR, 3.5f, thumbBr);
    }
}

void RenderAll(Graphics& g) {
    g_app.hits.clear();
    DrawCtx ctx{g};

    SolidBrush winBg(kColWinBg);
    g.FillRectangle(&winBg, 0.0f, 0.0f, static_cast<float>(kLogicalW), static_cast<float>(kLogicalH));

    RenderHeader(ctx);

    switch (g_app.page) {
        case UiPage::Custom:
            RenderCustomPage(ctx);
            break;
        case UiPage::Advanced:
            RenderAdvancedPage(ctx);
            break;
        case UiPage::Home:
        default:
            RenderHomePage(ctx);
            break;
    }

    RenderFooter(ctx);
}

// ============================================================================
// Offscreen Double-Buffered Painting & Win32 Events
// ============================================================================

void EnsureBackbuffer(int w, int h) {
    if (w <= 0 || h <= 0) return;
    if (g_app.memDc && g_app.bufW == w && g_app.bufH == h) return;

    if (g_app.memDc) {
        if (g_app.oldBmp) SelectObject(g_app.memDc, g_app.oldBmp);
        if (g_app.memBmp) DeleteObject(g_app.memBmp);
        DeleteDC(g_app.memDc);
        g_app.memDc = nullptr;
        g_app.memBmp = nullptr;
        g_app.oldBmp = nullptr;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screenDc = GetDC(nullptr);
    g_app.memDc = CreateCompatibleDC(screenDc);
    g_app.memBmp = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &g_app.bmpBits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (g_app.memDc && g_app.memBmp) {
        g_app.oldBmp = static_cast<HBITMAP>(SelectObject(g_app.memDc, g_app.memBmp));
        g_app.bufW = w;
        g_app.bufH = h;
    }
}

void PaintToDc(HDC hdc, int physW, int physH) {
    EnsureBackbuffer(physW, physH);
    if (!g_app.memDc) return;

    Graphics g(g_app.memDc);
    g.SetSmoothingMode(SmoothingModeHighQuality);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.ScaleTransform(g_app.scale, g_app.scale);

    RenderAll(g);

    BitBlt(hdc, 0, 0, physW, physH, g_app.memDc, 0, 0, SRCCOPY);
}

int FindHitAt(float lx, float ly) {
    for (int i = static_cast<int>(g_app.hits.size()) - 1; i >= 0; --i) {
        const auto& h = g_app.hits[static_cast<size_t>(i)];
        if (h.enabled && h.rect.Contains(lx, ly)) {
            return h.id;
        }
    }
    return -1;
}

const HitItem* FindHitById(int id) {
    for (const auto& h : g_app.hits) {
        if (h.id == id) return &h;
    }
    return nullptr;
}

void ResizeWindowForDpi(HWND hwnd, UINT newDpi, const RECT* suggested) {
    g_app.dpi = newDpi;
    g_app.scale = static_cast<float>(newDpi) / 96.0f;

    const int physW = static_cast<int>(std::lround(kLogicalW * g_app.scale));
    const int physH = static_cast<int>(std::lround(kLogicalH * g_app.scale));
    RECT rc{0, 0, physW, physH};
    DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));

    using AdjustWindowRectExForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto adjDpi = user32 ? reinterpret_cast<AdjustWindowRectExForDpiFn>(GetProcAddress(user32, "AdjustWindowRectExForDpi")) : nullptr;
    if (adjDpi) {
        adjDpi(&rc, style, FALSE, exStyle, newDpi);
    } else {
        AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    }

    const int winW = rc.right - rc.left;
    const int winH = rc.bottom - rc.top;
    if (suggested) {
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        RECT wa{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int x = wa.left + ((wa.right - wa.left) - winW) / 2;
        int y = wa.top + ((wa.bottom - wa.top) - winH) / 2;
        SetWindowPos(hwnd, nullptr, x, y, winW, winH, SWP_NOZORDER);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr{};
            GetClientRect(hwnd, &cr);
            PaintToDc(hdc, cr.right - cr.left, cr.bottom - cr.top);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (g_app.page == UiPage::Advanced && g_app.advMaxScrollY > 0.0f) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wp);
                const float step = -static_cast<float>(delta) / 120.0f * 48.0f;
                const float nextY = std::clamp(g_app.advScrollY + step, 0.0f, g_app.advMaxScrollY);
                if (std::fabs(nextY - g_app.advScrollY) > 0.1f) {
                    g_app.advScrollY = nextY;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (!g_app.mouseTracked) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                g_app.mouseTracked = true;
            }
            const float lx = static_cast<float>(static_cast<short>(LOWORD(lp))) / g_app.scale;
            const float ly = static_cast<float>(static_cast<short>(HIWORD(lp))) / g_app.scale;

            if (g_app.draggingScrollbar && g_app.advMaxScrollY > 0.0f) {
                const float trackH = std::max(1.0f, g_app.advTrackRect.Height - 40.0f);
                const float dy = ly - g_app.scrollDragStartY;
                g_app.advScrollY = std::clamp(
                    g_app.scrollDragStartVal + (dy / trackH) * g_app.advMaxScrollY,
                    0.0f, g_app.advMaxScrollY);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (g_app.draggingSliderId >= 0) {
                if (const HitItem* h = FindHitById(g_app.draggingSliderId); h && h->onSlide) {
                    float t = (lx - h->rect.X) / std::max(1.0f, h->rect.Width);
                    h->onSlide(t);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            int newHover = FindHitAt(lx, ly);
            if (newHover != g_app.hoverId) {
                g_app.hoverId = newHover;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_SETCURSOR: {
            if (LOWORD(lp) == HTCLIENT) {
                const bool hand = (g_app.hoverId >= 0 || g_app.draggingSliderId >= 0 || g_app.draggingScrollbar);
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        }

        case WM_MOUSELEAVE:
            g_app.mouseTracked = false;
            if (g_app.hoverId != -1) {
                g_app.hoverId = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONDOWN: {
            const float lx = static_cast<float>(static_cast<short>(LOWORD(lp))) / g_app.scale;
            const float ly = static_cast<float>(static_cast<short>(HIWORD(lp))) / g_app.scale;
            int id = FindHitAt(lx, ly);
            g_app.pressedId = id;
            if (const HitItem* h = FindHitById(id)) {
                if (h->kind == HitKind::Slider && h->onSlide) {
                    g_app.draggingSliderId = id;
                    SetCapture(hwnd);
                    float t = (lx - h->rect.X) / std::max(1.0f, h->rect.Width);
                    h->onSlide(t);
                } else if (h->kind == HitKind::ScrollThumb && g_app.advMaxScrollY > 0.0f) {
                    g_app.draggingScrollbar = true;
                    g_app.scrollDragStartY = ly;
                    const float normY = std::clamp(
                        (ly - g_app.advTrackRect.Y) / std::max(1.0f, g_app.advTrackRect.Height),
                        0.0f, 1.0f);
                    g_app.advScrollY = normY * g_app.advMaxScrollY;
                    g_app.scrollDragStartVal = g_app.advScrollY;
                    SetCapture(hwnd);
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            const float lx = static_cast<float>(static_cast<short>(LOWORD(lp))) / g_app.scale;
            const float ly = static_cast<float>(static_cast<short>(HIWORD(lp))) / g_app.scale;
            if (g_app.draggingScrollbar) {
                g_app.draggingScrollbar = false;
                ReleaseCapture();
                g_app.pressedId = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (g_app.draggingSliderId >= 0) {
                g_app.draggingSliderId = -1;
                ReleaseCapture();
                g_app.pressedId = -1;
                PersistManagerState();  // Save once slider drag completes
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int upId = FindHitAt(lx, ly);
            int prsId = g_app.pressedId;
            g_app.pressedId = -1;
            if (prsId >= 0 && upId == prsId) {
                if (const HitItem* h = FindHitById(prsId); h && h->kind == HitKind::Click && h->onClick) {
                    auto cb = h->onClick;
                    cb();
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_DROPFILES: {
            HDROP hDrop = reinterpret_cast<HDROP>(wp);
            wchar_t pathBuf[MAX_PATH * 2] = {};
            if (DragQueryFileW(hDrop, 0, pathBuf, MAX_PATH * 2) > 0) {
                SelectGameDirectory(pathBuf, true);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            DragFinish(hDrop);
            return 0;
        }

        case WM_DPICHANGED: {
            UINT newDpi = HIWORD(wp);
            const auto* suggested = reinterpret_cast<const RECT*>(lp);
            ResizeWindowForDpi(hwnd, newDpi, suggested);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_TIMER: {
            if (wp == kTimerFeedbackId) {
                const ULONGLONG now = GetTickCount64();
                const bool anyActive = (g_app.toastFlashUntil > now) ||
                                       (g_app.ctaFlashUntil > now) ||
                                       (g_app.badgeFlashUntil > now);
                if (!anyActive) {
                    KillTimer(hwnd, kTimerFeedbackId);
                    g_app.feedbackTimerActive = false;
                    g_app.ctaFlashLabel.clear();
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_DESTROY:
            if (g_app.feedbackTimerActive) {
                KillTimer(hwnd, kTimerFeedbackId);
                g_app.feedbackTimerActive = false;
            }
            if (g_app.memDc) {
                if (g_app.oldBmp) SelectObject(g_app.memDc, g_app.oldBmp);
                if (g_app.memBmp) DeleteObject(g_app.memBmp);
                DeleteDC(g_app.memDc);
                g_app.memDc = nullptr;
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Headless PNG export for automated visual QA (`--dump-ui <outDir>`), never writes manager INI
bool GetPngEncoderClsid(CLSID& outClsid) {
    UINT num = 0, size = 0;
    GetImageEncodersSize(&num, &size);
    if (size == 0) return false;
    std::vector<uint8_t> buf(size);
    auto* info = reinterpret_cast<ImageCodecInfo*>(buf.data());
    GetImageEncoders(num, size, info);
    for (UINT i = 0; i < num; ++i) {
        if (wcscmp(info[i].MimeType, L"image/png") == 0) {
            outClsid = info[i].Clsid;
            return true;
        }
    }
    return false;
}

int RunDumpUiScreenshots(const std::wstring& outDir) {
    CLSID pngClsid{};
    if (!GetPngEncoderClsid(pngClsid)) {
        return 2;
    }
    g_app.persistEnabled = false;
    CreateDirectoryW(outDir.c_str(), nullptr);
    g_app.scale = 1.5f;
    const int pw = static_cast<int>(kLogicalW * g_app.scale);
    const int ph = static_cast<int>(kLogicalH * g_app.scale);

    auto savePng = [&](const wchar_t* name) -> bool {
        Bitmap bmp(pw, ph, PixelFormat32bppARGB);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeHighQuality);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.ScaleTransform(g_app.scale, g_app.scale);
        RenderAll(g);

        wchar_t path[MAX_PATH] = {};
        _snwprintf_s(path, _TRUNCATE, L"%s\\%s", outDir.c_str(), name);
        return bmp.Save(path, &pngClsid, nullptr) == Ok;
    };

    // 1. Fresh default home screen (FullEnhanced + DualBomb=ON, zero custom presets, no Advanced button!)
    g_app.page = UiPage::Home;
    if (!savePng(L"home.png")) return 3;

    // 1b. Home screen immediately after clicking Install/Upgrade (Emerald button + glowing toast + badge pulse)
    g_app.installState = InstallState::InstalledCurrent;
    TriggerActionSuccessFeedback(L"✓ 安装成功！", true);
    SetToast(L"安装成功！直接从 Steam 启动游戏即可生效。", ToastTone::Success, true);
    if (!savePng(L"home_success.png")) return 3;
    g_app.ctaFlashUntil = 0;
    g_app.toastFlashUntil = 0;
    g_app.badgeFlashUntil = 0;

    // 2. Tier 2 Custom screen with 2 sample in-memory saved presets (never written to disk)
    g_app.mgr.mode = ActiveMode::Custom;
    std::wstring dummyErr;
    SaveOrUpdateCustomPreset(g_app.mgr, L"灵梦高弹速", dummyErr);
    CopyPresetToCustom(g_app.mgr, ActiveMode::MarisaAHomingOnly);
    SaveOrUpdateCustomPreset(g_app.mgr, L"魔理沙轻改", dummyErr);
    g_app.page = UiPage::Custom;
    if (!savePng(L"custom.png")) return 3;

    // 3. Tier 3 Advanced screen (top & bottom)
    g_app.page = UiPage::Advanced;
    g_app.advScrollY = 0.0f;
    if (!savePng(L"advanced_top.png")) return 3;
    g_app.advScrollY = 9999.0f;
    if (!savePng(L"advanced_bottom.png")) return 3;

    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    EnableDpiAwareness();

    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    GdiplusStartupInput gdipIn{};
    ULONG_PTR gdipToken = 0;
    if (GdiplusStartup(&gdipToken, &gdipIn, nullptr) != Ok) {
        if (SUCCEEDED(comHr)) CoUninitialize();
        return 1;
    }

    // Strict portable startup rule:
    // - Never touch the EXE itself.
    // - Load <exeDir>\th06nc_mod_manager.ini ONLY if it already exists; NEVER create it on startup.
    // - When absent, start with 100% pure factory defaults (FullEnhanced + DualBomb=ON).
    g_app.managerIniPath = GetManagerConfigPath();
    const bool loadedMgrIni = LoadManagerState(g_app.managerIniPath, g_app.mgr);

    if (loadedMgrIni && IsValidGameDir(g_app.mgr.savedGameDir)) {
        g_app.gameDir = g_app.mgr.savedGameDir;
    } else {
        std::wstring detected = DetectGameDirectory();
        if (!detected.empty()) {
            g_app.gameDir = detected;
        }
    }
    RefreshGameStatus();

    if (loadedMgrIni) {
        SetToast(L"已载入本目录保存的管理器配置（th06nc_mod_manager.ini）。", ToastTone::Info);
    } else if (!g_app.gameDir.empty()) {
        if (g_app.installState == InstallState::InstalledCurrent) {
            SetToast(L"已自动定位游戏目录；当前使用全部默认设置（完整增强），点击右下角可应用。", ToastTone::Info);
        } else if (g_app.installState == InstallState::InstalledOutdated) {
            SetToast(L"已定位游戏目录（检测到旧版 Mod）；当前使用全部默认设置，点击右下角可升级。", ToastTone::Warning);
        } else {
            SetToast(L"已自动定位游戏目录；当前使用全部默认设置（完整增强），点击右下角一键安装。", ToastTone::Info);
        }
    }

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        if (argc >= 3 && _wcsicmp(argv[1], L"--dump-ui") == 0) {
            int rc = RunDumpUiScreenshots(argv[2]);
            LocalFree(argv);
            GdiplusShutdown(gdipToken);
            if (SUCCEEDED(comHr)) CoUninitialize();
            return rc;
        }
        LocalFree(argv);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"Th06ncModManagerWnd";
    RegisterClassExW(&wc);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    HWND hwnd = CreateWindowExW(
        WS_EX_ACCEPTFILES,
        wc.lpszClassName,
        L"东方红魔乡新典 · 自机强化 Mod",
        style,
        CW_USEDEFAULT, CW_USEDEFAULT, kLogicalW, kLogicalH,
        nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        GdiplusShutdown(gdipToken);
        if (SUCCEEDED(comHr)) CoUninitialize();
        return 1;
    }

    g_app.hwnd = hwnd;
    ApplyDarkTitleBar(hwnd);
    ResizeWindowForDpi(hwnd, QueryWindowDpi(hwnd), nullptr);
    DragAcceptFiles(hwnd, TRUE);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    GdiplusShutdown(gdipToken);
    if (SUCCEEDED(comHr)) CoUninitialize();
    return static_cast<int>(msg.wParam);
}
