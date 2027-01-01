#include <windows.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <memory>
#include <shellapi.h>
#include <shlobj.h>
#include <string>
#include <vector>

#include "../shared/BadgeIconRenderer.h"
#include "../shared/IpcProtocol.h"
#include "../shared/json.hpp"
#include "IpcClient.h"
#include "WebViewHost.h"
#include "resource.h"

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "gdiplus.lib")

namespace {

constexpr int kDefaultWidthDip = 980;
constexpr int kDefaultHeightDip = 660;
constexpr int kMinWidthDip = 560;
constexpr int kMinHeightDip = 520;
constexpr DWORD kDwmUseImmersiveDarkMode = 20;
constexpr DWORD kDwmCaptionColor = 35;
constexpr DWORD kDwmTextColor = 36;
constexpr UINT_PTR kRevealFallbackTimerId = 0x5201;
constexpr UINT_PTR kRestartRevealTimerId = 0x5202;
constexpr UINT_PTR kRestartFallbackTimerId = 0x5203;
constexpr UINT_PTR kSplashAnimTimerId = 0x5204;
constexpr UINT kRevealFallbackMs = 240;
constexpr UINT kSplashFrameMs = 33;
constexpr UINT kSplashReducedFrameMs = 120;
constexpr UINT kMinRestartHideMs = 280;
constexpr UINT kRestartPaintDelayMs = 40;
constexpr UINT kRestartFallbackMs = 4500;
constexpr int kPrefetchStateRequestId = -1;
constexpr wchar_t kDataDirName[] = L"AthKey";
constexpr wchar_t kLegacyDataDirName[] = L"OpenKey";
constexpr wchar_t kWebView2DownloadUrl[] = L"https://developer.microsoft.com/en-us/microsoft-edge/webview2/";
#ifdef _WIN64
constexpr wchar_t kCoreExeName[] = L"AthKey.exe";
#else
constexpr wchar_t kCoreExeName[] = L"AthKey32.exe";
#endif

WebViewHost gWebViewHost;
IpcClient gIpcClient;
HWND gMainWnd = nullptr;
HINSTANCE gAppInstance = nullptr;
HBRUSH gBgBrush = nullptr;
HICON gIconViSmall = nullptr;
HICON gIconViBig = nullptr;
HICON gIconEnSmall = nullptr;
HICON gIconEnBig = nullptr;
bool gIsVietnamese = true;
bool gHasAppliedLangIcon = false;
bool gIsWindowRevealed = false;
bool gIsWebViewVisible = false;
bool gIsSplashTimerActive = false;
bool gHasWebViewInitFailed = false;
float gSplashAngleDeg = 0.0f;
bool gUiReadyReceived = false;
bool gHasPrefetchedState = false;
bool gIsRestartTransition = false;
bool gHasSeenDisconnectDuringRestart = false;
ULONGLONG gRestartHiddenTick = 0;
std::string gPrefetchedStateJson;
std::string gThemeMode = "system";
std::string gAccentColor = "blue";
ULONG_PTR gGdiplusToken = 0;

struct InitialUiPrefs {
    std::string themeMode = "system";
    std::string accentColor = "blue";
    bool isVietnamese = true;
};

using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
using GetSystemMetricsForDpiFn = int(WINAPI*)(int, UINT);

std::string wideToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return "";
    }
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0) {
        return "";
    }
    std::string out(static_cast<size_t>(sizeNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), sizeNeeded, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return L"";
    }
    int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (sizeNeeded <= 0) {
        return L"";
    }
    std::wstring out(static_cast<size_t>(sizeNeeded), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), sizeNeeded);
    return out;
}

UINT queryWindowDpi(HWND hwnd) {
    static GetDpiForWindowFn fn = []() -> GetDpiForWindowFn {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        return user32 ? reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32, "GetDpiForWindow")) : nullptr;
    }();
    if (fn && hwnd) {
        UINT dpi = fn(hwnd);
        if (dpi > 0) {
            return dpi;
        }
    }
    return 96;
}

UINT queryMonitorDpi(HMONITOR monitor) {
    static GetDpiForMonitorFn fn = []() -> GetDpiForMonitorFn {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        return shcore ? reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor")) : nullptr;
    }();
    if (fn && monitor) {
        UINT dpiX = 96;
        UINT dpiY = 96;
        if (SUCCEEDED(fn(monitor, 0, &dpiX, &dpiY)) && dpiX > 0) {
            return dpiX;
        }
    }
    return 96;
}

int querySystemMetricForDpi(int index, UINT dpi) {
    static GetSystemMetricsForDpiFn fn = []() -> GetSystemMetricsForDpiFn {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        return user32 ? reinterpret_cast<GetSystemMetricsForDpiFn>(GetProcAddress(user32, "GetSystemMetricsForDpi")) : nullptr;
    }();
    if (fn) {
        return fn(index, dpi);
    }
    return GetSystemMetrics(index);
}

void destroyIconSet(HICON& viSmall, HICON& viBig, HICON& enSmall, HICON& enBig) {
    if (viSmall) {
        DestroyIcon(viSmall);
        viSmall = nullptr;
    }
    if (viBig) {
        DestroyIcon(viBig);
        viBig = nullptr;
    }
    if (enSmall) {
        DestroyIcon(enSmall);
        enSmall = nullptr;
    }
    if (enBig) {
        DestroyIcon(enBig);
        enBig = nullptr;
    }
}

HICON loadSizedIcon(HINSTANCE hInstance, int resourceId, int width, int height) {
    return static_cast<HICON>(LoadImageW(
        hInstance,
        MAKEINTRESOURCEW(resourceId),
        IMAGE_ICON,
        width,
        height,
        LR_DEFAULTCOLOR
    ));
}

void applyLanguageIcon(HWND hwnd, bool isVietnamese, bool force = false) {
    if (!hwnd) {
        return;
    }
    if (!force && gHasAppliedLangIcon && gIsVietnamese == isVietnamese) {
        return;
    }
    gIsVietnamese = isVietnamese;
    gHasAppliedLangIcon = true;

    HICON smallIcon = isVietnamese ? gIconViSmall : gIconEnSmall;
    HICON bigIcon = isVietnamese ? gIconViBig : gIconEnBig;
    if (smallIcon) {
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
    }
    if (bigIcon) {
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon));
    }
}

void reloadLanguageIcons(HWND hwnd, HINSTANCE hInstance, UINT dpi) {
    if (!hInstance) {
        return;
    }
    int smallW = querySystemMetricForDpi(SM_CXSMICON, dpi);
    int smallH = querySystemMetricForDpi(SM_CYSMICON, dpi);
    int bigW = querySystemMetricForDpi(SM_CXICON, dpi);
    int bigH = querySystemMetricForDpi(SM_CYICON, dpi);
    bool isDark = openkey::badge::resolveThemeIsDark(gThemeMode);

    HICON prevViSmall = gIconViSmall;
    HICON prevViBig = gIconViBig;
    HICON prevEnSmall = gIconEnSmall;
    HICON prevEnBig = gIconEnBig;

    gIconViSmall = gGdiplusToken ? openkey::badge::createSquircleBadgeIcon(smallW, smallH, true, gAccentColor, isDark) : nullptr;
    gIconViBig = gGdiplusToken ? openkey::badge::createSquircleBadgeIcon(bigW, bigH, true, gAccentColor, isDark) : nullptr;
    gIconEnSmall = gGdiplusToken ? openkey::badge::createSquircleBadgeIcon(smallW, smallH, false, gAccentColor, isDark) : nullptr;
    gIconEnBig = gGdiplusToken ? openkey::badge::createSquircleBadgeIcon(bigW, bigH, false, gAccentColor, isDark) : nullptr;

    if (!gIconViSmall) gIconViSmall = loadSizedIcon(hInstance, IDI_UI_ICON_VI, smallW, smallH);
    if (!gIconViBig) gIconViBig = loadSizedIcon(hInstance, IDI_UI_ICON_VI, bigW, bigH);
    if (!gIconEnSmall) gIconEnSmall = loadSizedIcon(hInstance, IDI_UI_ICON_EN, smallW, smallH);
    if (!gIconEnBig) gIconEnBig = loadSizedIcon(hInstance, IDI_UI_ICON_EN, bigW, bigH);

    if (hwnd) {
        applyLanguageIcon(hwnd, gIsVietnamese, true);
    }
    destroyIconSet(prevViSmall, prevViBig, prevEnSmall, prevEnBig);
}

void syncIconPrefsFromConfig(HWND hwnd, const nlohmann::json& cfg) {
    bool shouldReload = false;
    if (cfg.contains("ui") && cfg["ui"].is_object()) {
        const auto& ui = cfg["ui"];
        if (ui.contains("accentColor") && ui["accentColor"].is_string()) {
            std::string nextAccent = ui["accentColor"].get<std::string>();
            if (nextAccent != gAccentColor) {
                gAccentColor = nextAccent;
                shouldReload = true;
            }
        }
        if (ui.contains("theme") && ui["theme"].is_string()) {
            std::string nextTheme = ui["theme"].get<std::string>();
            if ((nextTheme == "dark" || nextTheme == "light" || nextTheme == "system") && nextTheme != gThemeMode) {
                gThemeMode = nextTheme;
                shouldReload = true;
            }
        }
    }
    if (cfg.contains("typing") && cfg["typing"].is_object()) {
        const auto& typing = cfg["typing"];
        if (typing.contains("language") && typing["language"].is_number_integer()) {
            bool nextVi = typing["language"].get<int>() == 1;
            if (shouldReload) {
                gIsVietnamese = nextVi;
            } else {
                applyLanguageIcon(hwnd, nextVi);
            }
        }
    }
    if (shouldReload && hwnd) {
        reloadLanguageIcons(hwnd, gAppInstance, queryWindowDpi(hwnd));
    }
}

bool isSystemAnimationEnabled() {
    BOOL isEnabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &isEnabled, 0)) {
        return isEnabled != FALSE;
    }
    return true;
}

Gdiplus::Color resolveSplashAccentColor(const std::string& accentColor, bool isDark) {
    if (accentColor == "teal") {
        return isDark ? Gdiplus::Color(255, 79, 209, 197) : Gdiplus::Color(255, 0, 122, 122);
    }
    if (accentColor == "green") {
        return isDark ? Gdiplus::Color(255, 108, 203, 95) : Gdiplus::Color(255, 15, 123, 15);
    }
    if (accentColor == "purple") {
        return isDark ? Gdiplus::Color(255, 180, 160, 255) : Gdiplus::Color(255, 107, 71, 220);
    }
    if (accentColor == "pink") {
        return isDark ? Gdiplus::Color(255, 255, 128, 181) : Gdiplus::Color(255, 194, 24, 91);
    }
    if (accentColor == "red") {
        return isDark ? Gdiplus::Color(255, 255, 138, 128) : Gdiplus::Color(255, 196, 43, 28);
    }
    if (accentColor == "orange") {
        return isDark ? Gdiplus::Color(255, 255, 179, 107) : Gdiplus::Color(255, 184, 74, 0);
    }
    if (accentColor == "slate") {
        return isDark ? Gdiplus::Color(255, 229, 228, 226) : Gdiplus::Color(255, 87, 83, 78);
    }
    return isDark ? Gdiplus::Color(255, 96, 205, 255) : Gdiplus::Color(255, 0, 103, 192);
}

void startSplashAnimation(HWND hwnd) {
    if (!hwnd || gIsWebViewVisible || gIsSplashTimerActive) {
        return;
    }
    UINT intervalMs = isSystemAnimationEnabled() ? kSplashFrameMs : kSplashReducedFrameMs;
    if (SetTimer(hwnd, kSplashAnimTimerId, intervalMs, nullptr) != 0) {
        gIsSplashTimerActive = true;
    }
}

void stopSplashAnimation(HWND hwnd) {
    if (!hwnd || !gIsSplashTimerActive) {
        return;
    }
    KillTimer(hwnd, kSplashAnimTimerId);
    gIsSplashTimerActive = false;
}

void paintStartupSplash(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    if (!hdc) {
        return;
    }

    RECT clientRect{};
    GetClientRect(hwnd, &clientRect);
    int width = clientRect.right - clientRect.left;
    int height = clientRect.bottom - clientRect.top;
    if (width <= 0 || height <= 0) {
        EndPaint(hwnd, &ps);
        return;
    }

    if (gIsWebViewVisible || gGdiplusToken == 0) {
        if (gBgBrush) {
            FillRect(hdc, &clientRect, gBgBrush);
        }
        EndPaint(hwnd, &ps);
        return;
    }

    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = memDc ? CreateCompatibleBitmap(hdc, width, height) : nullptr;
    if (!memDc || !memBmp) {
        if (memBmp) DeleteObject(memBmp);
        if (memDc) DeleteDC(memDc);
        if (gBgBrush) {
            FillRect(hdc, &clientRect, gBgBrush);
        }
        EndPaint(hwnd, &ps);
        return;
    }

    HGDIOBJ oldBmp = SelectObject(memDc, memBmp);
    bool isDark = openkey::badge::resolveThemeIsDark(gThemeMode);
    float scale = static_cast<float>(queryWindowDpi(hwnd)) / 96.0f;

    {
        Gdiplus::Graphics g(memDc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        Gdiplus::Color bgColor = isDark
            ? Gdiplus::Color(255, 32, 32, 32)
            : Gdiplus::Color(255, 243, 243, 243);
        g.Clear(bgColor);

        Gdiplus::FontFamily primaryFamily(L"Segoe UI Variable Display");
        Gdiplus::FontFamily fallbackFamily(L"Segoe UI");
        const Gdiplus::FontFamily& fontFamily =
            primaryFamily.GetLastStatus() == Gdiplus::Ok ? primaryFamily : fallbackFamily;

        Gdiplus::Font titleFont(&fontFamily, 20.0f * scale, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font statusFont(&fallbackFamily, 13.0f * scale, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

        const wchar_t* titleText = L"AthKey";
        const wchar_t* statusText = L"Đang khởi động giao diện...";

        Gdiplus::RectF titleBounds{};
        Gdiplus::RectF statusBounds{};
        Gdiplus::StringFormat measureFmt(Gdiplus::StringFormat::GenericTypographic());
        g.MeasureString(titleText, -1, &titleFont, Gdiplus::PointF(0.0f, 0.0f), &measureFmt, &titleBounds);
        g.MeasureString(statusText, -1, &statusFont, Gdiplus::PointF(0.0f, 0.0f), &measureFmt, &statusBounds);

        float badgeSize = 60.0f * scale;
        float gapTitle = 14.0f * scale;
        float gapStatus = 14.0f * scale;
        float spinnerSize = 15.0f * scale;
        float spinnerGap = 9.0f * scale;
        float statusRowHeight = (std::max)(spinnerSize, statusBounds.Height);
        float totalHeight = badgeSize + gapTitle + titleBounds.Height + gapStatus + statusRowHeight;

        float centerX = static_cast<float>(width) * 0.5f;
        float startY = static_cast<float>(height) * 0.48f - totalHeight * 0.5f;
        if (startY < 24.0f * scale) {
            startY = 24.0f * scale;
        }

        float badgeX = centerX - badgeSize * 0.5f;
        float badgeY = startY;
        float badgeRadius = badgeSize * 0.26f;
        openkey::badge::paintSquircleBadge(
            g,
            badgeX,
            badgeY,
            badgeSize,
            badgeRadius,
            gIsVietnamese,
            gAccentColor,
            isDark
        );

        Gdiplus::SolidBrush titleBrush(
            isDark ? Gdiplus::Color(255, 245, 245, 245) : Gdiplus::Color(255, 26, 26, 26)
        );
        float titleX = centerX - titleBounds.Width * 0.5f;
        float titleY = badgeY + badgeSize + gapTitle;
        g.DrawString(titleText, -1, &titleFont, Gdiplus::PointF(titleX, titleY), &measureFmt, &titleBrush);

        float statusRowWidth = spinnerSize + spinnerGap + statusBounds.Width;
        float statusRowX = centerX - statusRowWidth * 0.5f;
        float statusRowY = titleY + titleBounds.Height + gapStatus;

        float strokeWidth = (std::max)(1.8f, 2.0f * scale);
        float spinnerX = statusRowX;
        float spinnerY = statusRowY + (statusRowHeight - spinnerSize) * 0.5f;

        Gdiplus::Pen trackPen(
            isDark ? Gdiplus::Color(42, 255, 255, 255) : Gdiplus::Color(30, 0, 0, 0),
            strokeWidth
        );
        g.DrawEllipse(&trackPen, spinnerX, spinnerY, spinnerSize, spinnerSize);

        Gdiplus::Pen arcPen(resolveSplashAccentColor(gAccentColor, isDark), strokeWidth);
        arcPen.SetStartCap(Gdiplus::LineCapRound);
        arcPen.SetEndCap(Gdiplus::LineCapRound);
        float sweepAngle = isSystemAnimationEnabled() ? 112.0f : 145.0f;
        g.DrawArc(&arcPen, spinnerX, spinnerY, spinnerSize, spinnerSize, gSplashAngleDeg, sweepAngle);

        Gdiplus::SolidBrush statusBrush(
            isDark ? Gdiplus::Color(255, 176, 176, 176) : Gdiplus::Color(255, 92, 92, 92)
        );
        float statusTextX = statusRowX + spinnerSize + spinnerGap;
        float statusTextY = statusRowY + (statusRowHeight - statusBounds.Height) * 0.5f;
        g.DrawString(statusText, -1, &statusFont, Gdiplus::PointF(statusTextX, statusTextY), &measureFmt, &statusBrush);
    }

    BitBlt(hdc, 0, 0, width, height, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
    EndPaint(hwnd, &ps);
}

void revealMainWindow() {
    if (!gMainWnd || gHasWebViewInitFailed) {
        return;
    }
    if (gIsWindowRevealed) {
        return;
    }
    gIsWindowRevealed = true;
    KillTimer(gMainWnd, kRevealFallbackTimerId);
    ShowWindow(gMainWnd, SW_SHOW);
    UpdateWindow(gMainWnd);
    SetForegroundWindow(gMainWnd);
    if (!gIsWebViewVisible) {
        startSplashAnimation(gMainWnd);
    }
}

void showWebViewContent() {
    if (!gMainWnd || gHasWebViewInitFailed) {
        return;
    }
    if (!gIsWebViewVisible) {
        gIsWebViewVisible = true;
        stopSplashAnimation(gMainWnd);
        gWebViewHost.setVisible(true);
    }
    revealMainWindow();
}

void handleWebViewInitFailed(HRESULT hr) {
    gHasWebViewInitFailed = true;
    if (gMainWnd) {
        KillTimer(gMainWnd, kRevealFallbackTimerId);
        stopSplashAnimation(gMainWnd);
    }

    bool isMissingRuntime =
        hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ||
        hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND) ||
        hr == REGDB_E_CLASSNOTREG;

    std::wstring prompt;
    if (isMissingRuntime) {
        prompt =
            L"Không tìm thấy Microsoft Edge WebView2 Runtime trên máy tính.\n\n"
            L"Bảng điều khiển AthKey cần thành phần này để hiển thị giao diện "
            L"(bộ gõ tiếng Việt ở khay hệ thống vẫn hoạt động bình thường).\n\n"
            L"Bạn có muốn mở trang tải WebView2 Runtime chính thức từ Microsoft không?";
    } else {
        wchar_t codeBuf[32] = { 0 };
        swprintf_s(codeBuf, L"0x%08X", static_cast<unsigned int>(hr));
        prompt =
            L"Không thể khởi tạo giao diện cài đặt AthKey (mã lỗi: " + std::wstring(codeBuf) + L").\n\n"
            L"Máy tính cần Microsoft Edge WebView2 Runtime hoạt động bình thường để mở bảng điều khiển "
            L"(bộ gõ tiếng Việt ở khay hệ thống vẫn tiếp tục chạy).\n\n"
            L"Bạn có muốn mở trang tải WebView2 Runtime chính thức từ Microsoft không?";
    }

    int choice = MessageBoxW(
        nullptr,
        prompt.c_str(),
        L"AthKey — Cần cài đặt WebView2 Runtime",
        MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND
    );
    if (choice == IDYES) {
        ShellExecuteW(nullptr, L"open", kWebView2DownloadUrl, nullptr, nullptr, SW_SHOWNORMAL);
    }

    if (gMainWnd) {
        PostMessageW(gMainWnd, WM_CLOSE, 0, 0);
    } else {
        PostQuitMessage(0);
    }
}

void beginRestartTransition(HWND hwnd) {
    if (!hwnd) {
        return;
    }
    gIsRestartTransition = true;
    gHasSeenDisconnectDuringRestart = false;
    gRestartHiddenTick = GetTickCount64();
    gIpcClient.requestFastReconnect();
    KillTimer(hwnd, kRestartRevealTimerId);
    SetTimer(hwnd, kRestartFallbackTimerId, kRestartFallbackMs, nullptr);
    ShowWindow(hwnd, SW_HIDE);
}

void scheduleRestartReveal(HWND hwnd) {
    if (!hwnd || !gIsRestartTransition) {
        return;
    }
    ULONGLONG elapsed = GetTickCount64() - gRestartHiddenTick;
    ULONGLONG remaining = elapsed < kMinRestartHideMs ? (kMinRestartHideMs - elapsed) : 0;
    UINT delayMs = static_cast<UINT>(remaining > kRestartPaintDelayMs ? remaining : kRestartPaintDelayMs);
    SetTimer(hwnd, kRestartRevealTimerId, delayMs, nullptr);
}

void finishRestartTransition(HWND hwnd) {
    if (!gIsRestartTransition) {
        return;
    }
    gIsRestartTransition = false;
    gHasSeenDisconnectDuringRestart = false;
    if (!hwnd) {
        return;
    }
    KillTimer(hwnd, kRestartRevealTimerId);
    KillTimer(hwnd, kRestartFallbackTimerId);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
}

bool handlePipeMessageForHost(HWND hwnd, const std::string& jsonText) {
    try {
        nlohmann::json msg = nlohmann::json::parse(jsonText);
        if (!msg.is_object()) {
            return false;
        }
        std::string eventName = msg.value("event", "");
        if (eventName == "core_connected") {
            gHasPrefetchedState = false;
            gPrefetchedStateJson.clear();
            gIpcClient.sendJsonLine("{\"id\":-1,\"cmd\":\"get_state\"}");
            return false;
        }
        if (eventName == "core_disconnected") {
            gHasPrefetchedState = false;
            gPrefetchedStateJson.clear();
            if (gIsRestartTransition) {
                gHasSeenDisconnectDuringRestart = true;
            }
            return false;
        }
        if (eventName == "language_changed" && msg.contains("data") && msg["data"].is_object()) {
            if (msg["data"].contains("language") && msg["data"]["language"].is_number_integer()) {
                applyLanguageIcon(hwnd, msg["data"]["language"].get<int>() == 1);
            }
            return false;
        }
        if (msg.contains("id") && msg["id"].is_number_integer() && msg["id"].get<int>() == kPrefetchStateRequestId) {
            if (msg.value("ok", false) && msg.contains("data") && msg["data"].is_object()) {
                const auto& data = msg["data"];
                if (data.contains("config") && data["config"].is_object()) {
                    syncIconPrefsFromConfig(hwnd, data["config"]);
                }
                gPrefetchedStateJson = data.dump();
                gHasPrefetchedState = true;
                gWebViewHost.setInitialStateJson(gPrefetchedStateJson);
                if (gUiReadyReceived) {
                    gWebViewHost.postJson("{\"event\":\"initial_state\",\"data\":" + gPrefetchedStateJson + "}");
                }
                if (gIsRestartTransition && gHasSeenDisconnectDuringRestart) {
                    scheduleRestartReveal(hwnd);
                }
            }
            return true;
        }
        if (msg.value("ok", false) && msg.contains("data") && msg["data"].is_object()) {
            const auto& data = msg["data"];
            if (data.value("exiting", false)) {
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                return true;
            }
            if (data.value("restarting", false)) {
                beginRestartTransition(hwnd);
            }
            if (data.contains("config") && data["config"].is_object()) {
                syncIconPrefsFromConfig(hwnd, data["config"]);
            }
        }
    } catch (const nlohmann::json::exception&) {
    }
    return false;
}

bool readSystemIsDark() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0,
            KEY_READ,
            &hKey
        ) == ERROR_SUCCESS) {
        DWORD appsUseLightTheme = 1;
        DWORD size = sizeof(appsUseLightTheme);
        DWORD type = 0;
        if (RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<LPBYTE>(&appsUseLightTheme), &size) == ERROR_SUCCESS && type == REG_DWORD) {
            RegCloseKey(hKey);
            return appsUseLightTheme == 0;
        }
        RegCloseKey(hKey);
    }
    return true;
}

std::wstring getExecutableDir() {
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path);
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) {
        dir.resize(pos);
    }
    return dir;
}

std::wstring getParentDir(const std::wstring& dir) {
    std::wstring normalized = dir;
    while (normalized.size() > 3 && (normalized.back() == L'\\' || normalized.back() == L'/')) {
        normalized.pop_back();
    }
    size_t pos = normalized.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return normalized;
    }
    if (pos == 2 && normalized.size() >= 3 && normalized[1] == L':') {
        return normalized.substr(0, 3);
    }
    return normalized.substr(0, pos);
}

std::wstring getDirName(const std::wstring& dir) {
    std::wstring normalized = dir;
    while (normalized.size() > 1 && (normalized.back() == L'\\' || normalized.back() == L'/')) {
        normalized.pop_back();
    }
    size_t pos = normalized.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return normalized;
    }
    return normalized.substr(pos + 1);
}

bool directoryExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool fileExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring resolveCoreExePath(const std::wstring& exeDir) {
    std::wstring parentDir = getParentDir(exeDir);
    if (parentDir != exeDir) {
        std::wstring parentCore = parentDir + L"\\" + kCoreExeName;
        if (fileExists(parentCore)) {
            return parentCore;
        }
    }
    std::wstring localCore = exeDir + L"\\" + kCoreExeName;
    if (fileExists(localCore)) {
        return localCore;
    }
    return L"";
}

std::wstring resolveCoreDir(const std::wstring& exeDir) {
    std::wstring coreExePath = resolveCoreExePath(exeDir);
    if (!coreExePath.empty()) {
        return getParentDir(coreExePath);
    }
    std::wstring parentDir = getParentDir(exeDir);
    if (parentDir != exeDir && _wcsicmp(getDirName(exeDir).c_str(), L"app") == 0) {
        return parentDir;
    }
    return exeDir;
}

void ensureCoreRunning(const std::wstring& exeDir) {
    if (FindWindowW(openkey::ipc::kCoreWindowClass, nullptr) != nullptr) {
        return;
    }
    std::wstring corePath = resolveCoreExePath(exeDir);
    if (corePath.empty()) {
        return;
    }
    std::wstring coreDir = getParentDir(corePath);
    std::wstring cmdLine = L"\"" + corePath + L"\" --silent";
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(
            corePath.c_str(),
            mutableCmd.data(),
            nullptr,
            nullptr,
            FALSE,
            0,
            nullptr,
            coreDir.c_str(),
            &si,
            &pi
        )) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

std::string readFileUtf8(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return "";
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(file);
        return "";
    }
    std::string out(static_cast<size_t>(size.QuadPart), '\0');
    DWORD totalRead = 0;
    while (totalRead < out.size()) {
        DWORD chunk = 0;
        if (!ReadFile(file, out.data() + totalRead, static_cast<DWORD>(out.size() - totalRead), &chunk, nullptr) || chunk == 0) {
            break;
        }
        totalRead += chunk;
    }
    CloseHandle(file);
    out.resize(totalRead);
    return out;
}

InitialUiPrefs readInitialUiPrefs(const std::wstring& exeDir) {
    InitialUiPrefs prefs;
    std::wstring coreDir = resolveCoreDir(exeDir);
    std::wstring configPath = coreDir + L"\\config.json";
    if (!fileExists(configPath)) {
        wchar_t appData[MAX_PATH] = { 0 };
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData))) {
            std::wstring roamingRoot(appData);
            configPath = roamingRoot + L"\\" + kDataDirName + L"\\config.json";
            if (!fileExists(configPath)) {
                configPath = roamingRoot + L"\\" + kLegacyDataDirName + L"\\config.json";
            }
        }
    }
    if (!fileExists(configPath)) {
        return prefs;
    }
    std::string raw = readFileUtf8(configPath);
    if (raw.empty()) {
        return prefs;
    }
    try {
        nlohmann::json parsed = nlohmann::json::parse(raw);
        if (parsed.contains("ui") && parsed["ui"].is_object()) {
            std::string theme = parsed["ui"].value("theme", "system");
            if (theme == "dark" || theme == "light" || theme == "system") {
                prefs.themeMode = theme;
            }
            std::string accent = parsed["ui"].value("accentColor", "blue");
            if (!accent.empty()) {
                prefs.accentColor = accent;
            }
        }
        if (parsed.contains("typing") && parsed["typing"].is_object()) {
            prefs.isVietnamese = parsed["typing"].value("language", 1) == 1;
        }
    } catch (const nlohmann::json::exception&) {
    }
    return prefs;
}

bool resolveIsDark(const std::string& mode) {
    if (mode == "dark") return true;
    if (mode == "light") return false;
    return readSystemIsDark();
}

void applyWindowTheme(HWND hwnd, bool isDark) {
    BOOL useDark = isDark ? TRUE : FALSE;
    COLORREF captionColor = isDark ? RGB(32, 32, 32) : RGB(243, 243, 243);
    COLORREF textColor = isDark ? RGB(245, 245, 245) : RGB(26, 26, 26);

    DwmSetWindowAttribute(hwnd, kDwmUseImmersiveDarkMode, &useDark, sizeof(useDark));
    DwmSetWindowAttribute(hwnd, kDwmCaptionColor, &captionColor, sizeof(captionColor));
    DwmSetWindowAttribute(hwnd, kDwmTextColor, &textColor, sizeof(textColor));

    HBRUSH nextBrush = CreateSolidBrush(captionColor);
    if (gBgBrush) {
        DeleteObject(gBgBrush);
    }
    gBgBrush = nextBrush;
    SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(gBgBrush));
    gWebViewHost.setDarkMode(isDark);

    SetWindowPos(
        hwnd,
        nullptr,
        0,
        0,
        0,
        0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED
    );
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW);
    reloadLanguageIcons(hwnd, gAppInstance, queryWindowDpi(hwnd));
}

int tabNameToIndex(const std::wstring& tab) {
    if (tab == L"general") return 0;
    if (tab == L"smart-switch") return 1;
    if (tab == L"macros") return 2;
    if (tab == L"convert") return 3;
    if (tab == L"system") return 4;
    return -1;
}

std::string tabIndexToName(int index) {
    switch (index) {
    case 0: return "general";
    case 1: return "smart-switch";
    case 2: return "macros";
    case 3: return "convert";
    case 4: return "system";
    default: return "general";
    }
}

std::wstring resolveMediaDir(const std::wstring& exeDir) {
    std::wstring coreDir = resolveCoreDir(exeDir);
    std::wstring mediaDir;
    if (fileExists(coreDir + L"\\config.json")) {
        mediaDir = coreDir + L"\\media";
    } else {
        wchar_t appData[MAX_PATH] = { 0 };
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData))) {
            mediaDir = std::wstring(appData) + L"\\" + kDataDirName + L"\\media";
        } else {
            mediaDir = coreDir + L"\\media";
        }
    }
    SHCreateDirectoryExW(nullptr, mediaDir.c_str(), nullptr);
    return mediaDir;
}

std::wstring openNativeFileDialog(bool isSave, const std::wstring& defaultName, const std::string& filterKind = "macro") {
    wchar_t filePath[MAX_PATH] = { 0 };
    if (isSave && !defaultName.empty()) {
        wcsncpy_s(filePath, defaultName.c_str(), MAX_PATH - 1);
    }
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = gMainWnd;
    if (filterKind == "audio") {
        ofn.lpstrFilter = L"Audio Files (*.mp3;*.wav;*.ogg)\0*.mp3;*.wav;*.ogg\0MP3 (*.mp3)\0*.mp3\0WAV (*.wav)\0*.wav\0OGG (*.ogg)\0*.ogg\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"mp3";
    } else if (filterKind == "image") {
        ofn.lpstrFilter = L"Image Files (*.png;*.jpg;*.jpeg;*.webp;*.bmp)\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"png";
    } else {
        ofn.lpstrFilter = L"Macro Files (*.txt;*.json)\0*.txt;*.json\0UniKey Text (*.txt)\0*.txt\0JSON (*.json)\0*.json\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"json";
    }
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    if (isSave) {
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&ofn)) {
            return std::wstring(filePath);
        }
    } else {
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            return std::wstring(filePath);
        }
    }
    return L"";
}

void handleWebMessage(const std::string& jsonText) {
    try {
        nlohmann::json msg = nlohmann::json::parse(jsonText);
        if (!msg.is_object()) {
            return;
        }
        std::string msgType = msg.value("type", "");
        if (msgType == "ui_ready") {
            gUiReadyReceived = true;
            gWebViewHost.postJson(
                gIpcClient.isConnected()
                    ? "{\"event\":\"core_connected\",\"data\":{}}"
                    : "{\"event\":\"core_disconnected\",\"data\":{}}"
            );
            if (gHasPrefetchedState && !gPrefetchedStateJson.empty()) {
                gWebViewHost.postJson("{\"event\":\"initial_state\",\"data\":" + gPrefetchedStateJson + "}");
            }
            showWebViewContent();
            return;
        }
        if (msgType == "theme_changed") {
            std::string nextMode = msg.value("theme", "system");
            if (nextMode == "dark" || nextMode == "light" || nextMode == "system") {
                gThemeMode = nextMode;
                if (gMainWnd) {
                    applyWindowTheme(gMainWnd, resolveIsDark(gThemeMode));
                }
            }
            return;
        }
        if (msgType == "pick_open_file" || msgType == "pick_save_file") {
            std::wstring defaultName = utf8ToWide(msg.value("defaultName", "AthKeyMacros.json"));
            std::string filterKind = msg.value("kind", "macro");
            std::wstring selected = openNativeFileDialog(msgType == "pick_save_file", defaultName, filterKind);
            nlohmann::json reply = {
                { "ok", true },
                { "data", { { "path", wideToUtf8(selected) } } }
            };
            if (msg.contains("id")) {
                reply["id"] = msg["id"];
            }
            gWebViewHost.postJson(reply.dump());
            return;
        }
        if (msg.contains("cmd")) {
            if (!gIpcClient.sendJsonLine(jsonText)) {
                nlohmann::json reply = {
                    { "ok", false },
                    { "error", "core_disconnected" }
                };
                if (msg.contains("id")) {
                    reply["id"] = msg["id"];
                }
                gWebViewHost.postJson(reply.dump());
            }
        }
    } catch (const nlohmann::json::exception&) {
    }
}

std::wstring resolveUiDistDir(const std::wstring& exeDir) {
    std::wstring localDist = exeDir + L"\\ui-dist";
    if (directoryExists(localDist)) {
        return localDist;
    }
    std::wstring devDist = exeDir + L"\\..\\..\\..\\..\\ui-web\\dist";
    if (directoryExists(devDist)) {
        return devDist;
    }
    return localDist;
}

std::wstring resolveUserDataDir() {
    wchar_t localAppData[MAX_PATH] = { 0 };
    std::wstring baseDir;
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localAppData))) {
        baseDir = std::wstring(localAppData) + L"\\" + kDataDirName + L"\\WebView2";
    } else {
        baseDir = getExecutableDir() + L"\\WebView2Data";
    }
    SHCreateDirectoryExW(nullptr, baseDir.c_str(), nullptr);
    return baseDir;
}

LRESULT CALLBACK mainWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_ERASEBKGND: {
        if (!gIsWebViewVisible) {
            return 1;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    case WM_PAINT: {
        paintStartupSplash(hwnd);
        return 0;
    }
    case WM_SIZE: {
        RECT rect{};
        GetClientRect(hwnd, &rect);
        gWebViewHost.resize(rect);
        if (!gIsWebViewVisible) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        float scale = static_cast<float>(queryWindowDpi(hwnd)) / 96.0f;
        mmi->ptMinTrackSize.x = static_cast<LONG>(kMinWidthDip * scale);
        mmi->ptMinTrackSize.y = static_cast<LONG>(kMinHeightDip * scale);
        return 0;
    }
    case WM_DPICHANGED: {
        UINT nextDpi = HIWORD(wParam);
        auto* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(
            hwnd,
            nullptr,
            suggested->left,
            suggested->top,
            suggested->right - suggested->left,
            suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE
        );
        if (nextDpi > 0) {
            reloadLanguageIcons(hwnd, gAppInstance, nextDpi);
        }
        RECT clientRect{};
        GetClientRect(hwnd, &clientRect);
        gWebViewHost.resize(clientRect);
        return 0;
    }
    case WM_SETTINGCHANGE: {
        if (gThemeMode == "system") {
            applyWindowTheme(hwnd, resolveIsDark(gThemeMode));
        }
        return 0;
    }
    case WM_TIMER: {
        if (wParam == kRevealFallbackTimerId) {
            revealMainWindow();
            return 0;
        }
        if (wParam == kSplashAnimTimerId) {
            if (gIsWebViewVisible) {
                stopSplashAnimation(hwnd);
            } else {
                gSplashAngleDeg += isSystemAnimationEnabled() ? 11.0f : 7.2f;
                if (gSplashAngleDeg >= 360.0f) {
                    gSplashAngleDeg -= 360.0f;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        if (wParam == kRestartRevealTimerId || wParam == kRestartFallbackTimerId) {
            finishRestartTransition(hwnd);
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    case kMsgUiPipeMessage: {
        std::unique_ptr<std::string> payload(reinterpret_cast<std::string*>(lParam));
        if (payload) {
            bool consumed = handlePipeMessageForHost(hwnd, *payload);
            if (!consumed) {
                gWebViewHost.postJson(*payload);
            }
        }
        return 0;
    }
    case openkey::ipc::kMsgUiNavigateTab: {
        gWebViewHost.navigateTab(tabIndexToName(static_cast<int>(wParam)));
        return 0;
    }
    case WM_CLOSE: {
        stopSplashAnimation(hwnd);
        gIpcClient.stop();
        gWebViewHost.close();
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_DESTROY: {
        stopSplashAnimation(hwnd);
        gMainWnd = nullptr;
        destroyIconSet(gIconViSmall, gIconViBig, gIconEnSmall, gIconEnBig);
        if (gBgBrush) {
            DeleteObject(gBgBrush);
            gBgBrush = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

}

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    bool isDevMode = false;
    std::wstring devUrl = L"http://localhost:5173";
    std::wstring initialTab;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg(argv[i]);
            if (arg == L"--dev") {
                isDevMode = true;
            } else if (arg.rfind(L"--dev-url=", 0) == 0) {
                isDevMode = true;
                devUrl = arg.substr(10);
            } else if (arg.rfind(L"--tab=", 0) == 0) {
                initialTab = arg.substr(6);
            }
        }
        LocalFree(argv);
    }

    HWND existing = FindWindowW(openkey::ipc::kUiWindowClass, nullptr);
    if (existing) {
        if (IsIconic(existing)) {
            ShowWindow(existing, SW_RESTORE);
        }
        SetForegroundWindow(existing);
        int tabIdx = tabNameToIndex(initialTab);
        if (tabIdx >= 0) {
            PostMessageW(existing, openkey::ipc::kMsgUiNavigateTab, static_cast<WPARAM>(tabIdx), 0);
        }
        CoUninitialize();
        return 0;
    }

    gAppInstance = hInstance;
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    if (Gdiplus::GdiplusStartup(&gGdiplusToken, &gdiplusStartupInput, nullptr) != Gdiplus::Ok) {
        gGdiplusToken = 0;
    }
    std::wstring exeDir = getExecutableDir();
    InitialUiPrefs initialPrefs = readInitialUiPrefs(exeDir);
    gThemeMode = initialPrefs.themeMode;
    gAccentColor = initialPrefs.accentColor;
    gIsVietnamese = initialPrefs.isVietnamese;
    bool isDark = resolveIsDark(gThemeMode);
    gBgBrush = CreateSolidBrush(isDark ? RGB(32, 32, 32) : RGB(243, 243, 243));

    WNDCLASSEXW wcex{};
    wcex.cbSize = sizeof(wcex);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = mainWndProc;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(gIsVietnamese ? IDI_UI_ICON_VI : IDI_UI_ICON_EN));
    wcex.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(gIsVietnamese ? IDI_UI_ICON_VI : IDI_UI_ICON_EN));
    wcex.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcex.hbrBackground = gBgBrush;
    wcex.lpszClassName = openkey::ipc::kUiWindowClass;

    if (!RegisterClassExW(&wcex)) {
        if (gBgBrush) DeleteObject(gBgBrush);
        CoUninitialize();
        return 1;
    }

    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(monitor, &mi);
    UINT monitorDpi = queryMonitorDpi(monitor);
    float scale = static_cast<float>(monitorDpi) / 96.0f;

    int width = static_cast<int>(kDefaultWidthDip * scale);
    int height = static_cast<int>(kDefaultHeightDip * scale);
    int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - width) / 2;
    int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - height) / 2;

    gMainWnd = CreateWindowExW(
        0,
        openkey::ipc::kUiWindowClass,
        L"AthKey",
        WS_OVERLAPPEDWINDOW,
        x,
        y,
        width,
        height,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );
    if (!gMainWnd) {
        if (gBgBrush) DeleteObject(gBgBrush);
        CoUninitialize();
        return 1;
    }

    ChangeWindowMessageFilterEx(gMainWnd, WM_CLOSE, MSGFLT_ALLOW, nullptr);
    applyWindowTheme(gMainWnd, isDark);

    WebViewOptions options;
    options.userDataDir = resolveUserDataDir();
    options.uiDistDir = resolveUiDistDir(exeDir);
    options.mediaDir = resolveMediaDir(exeDir);
    options.devUrl = devUrl;
    options.initialTab = initialTab;
    options.isDevMode = isDevMode;
    options.isDarkTheme = isDark;

    SetTimer(gMainWnd, kRevealFallbackTimerId, kRevealFallbackMs, nullptr);
    ensureCoreRunning(exeDir);
    gIpcClient.start(gMainWnd);
    gWebViewHost.init(gMainWnd, options, handleWebMessage, showWebViewContent, handleWebViewInitFailed);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    gIpcClient.stop();
    if (gGdiplusToken != 0) {
        Gdiplus::GdiplusShutdown(gGdiplusToken);
        gGdiplusToken = 0;
    }
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
