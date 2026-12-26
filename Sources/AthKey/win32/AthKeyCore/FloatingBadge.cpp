#include <windows.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "FloatingBadge.h"
#include "../AthKey/AthKey/stdafx.h"
#include "../shared/BadgeIconRenderer.h"
#include "../shared/IpcProtocol.h"

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdiplus.lib")

namespace {

constexpr wchar_t kBadgeClassName[] = L"OpenKeyFloatingBadgeClass";
constexpr UINT_PTR kFadeTimerId = 1;
constexpr UINT kFadeIntervalMs = 16;
constexpr BYTE kEnterStartAlpha = 96;
constexpr BYTE kPeakAlpha = 242;
constexpr BYTE kExitCutoffAlpha = 22;
constexpr UINT kMaxEnterDurationMs = 64;
constexpr float kBadgeSizeDip = 42.0f;
constexpr float kCornerRadiusDip = 11.0f;
constexpr float kFontSizeDip = 18.0f;
constexpr float kCanvasPaddingDip = 10.0f;
constexpr float kEdgeMarginDip = 24.0f;
constexpr float kCursorOffsetXDip = 14.0f;
constexpr float kCursorOffsetYDip = 18.0f;
constexpr float kCaretOffsetXDip = 10.0f;
constexpr float kCaretOffsetYDip = 8.0f;
constexpr float kCaretFlipGapDip = 6.0f;

struct ShadowLayer {
    float spreadDip;
    float offsetYDip;
    BYTE lightAlpha;
    BYTE darkAlpha;
};

constexpr ShadowLayer kShadowLayers[] = {
    { 6.0f, 3.5f, 8, 16 },
    { 4.2f, 2.6f, 14, 24 },
    { 2.5f, 1.8f, 20, 34 },
    { 1.0f, 1.0f, 28, 46 },
};

bool querySystemAnimationEnabled() {
    BOOL isEnabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &isEnabled, 0)) {
        return isEnabled != FALSE;
    }
    return true;
}

using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);

UINT queryMonitorDpi(HMONITOR monitor) {
    static GetDpiForMonitorFn getDpiForMonitor = []() -> GetDpiForMonitorFn {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        if (!shcore) {
            return nullptr;
        }
        return reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor"));
    }();

    if (getDpiForMonitor && monitor) {
        UINT dpiX = 96;
        UINT dpiY = 96;
        if (SUCCEEDED(getDpiForMonitor(monitor, 0, &dpiX, &dpiY)) && dpiX > 0) {
            return dpiX;
        }
    }
    return 96;
}

bool querySystemIsDarkTheme() {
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

bool isSettingsUiWindow(HWND hwnd) {
    if (!hwnd) {
        return false;
    }
    wchar_t className[64] = { 0 };
    if (GetClassNameW(hwnd, className, 64) <= 0) {
        return false;
    }
    return _wcsicmp(className, openkey::ipc::kUiWindowClass) == 0;
}

bool isShellOrDesktopWindow(HWND hwnd) {
    if (hwnd == GetDesktopWindow() || hwnd == GetShellWindow()) {
        return true;
    }
    wchar_t className[64] = { 0 };
    if (GetClassNameW(hwnd, className, 64) <= 0) {
        return false;
    }
    return _wcsicmp(className, L"Progman") == 0 ||
        _wcsicmp(className, L"WorkerW") == 0 ||
        _wcsicmp(className, L"Shell_TrayWnd") == 0 ||
        _wcsicmp(className, L"Shell_SecondaryTrayWnd") == 0;
}

bool isFullscreenActive(HWND excludeWnd) {
    QUERY_USER_NOTIFICATION_STATE state{};
    if (SUCCEEDED(SHQueryUserNotificationState(&state))) {
        if (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE) {
            return true;
        }
    }

    HWND fg = GetForegroundWindow();
    if (!fg || fg == excludeWnd || !IsWindowVisible(fg) || IsIconic(fg) || isShellOrDesktopWindow(fg)) {
        return false;
    }

    LONG_PTR style = GetWindowLongPtrW(fg, GWL_STYLE);
    bool hasCaption = (style & WS_CAPTION) == WS_CAPTION;
    if (hasCaption && IsZoomed(fg)) {
        return false;
    }

    RECT winRect{};
    if (FAILED(DwmGetWindowAttribute(fg, DWMWA_EXTENDED_FRAME_BOUNDS, &winRect, sizeof(winRect)))) {
        if (!GetWindowRect(fg, &winRect)) {
            return false;
        }
    }

    HMONITOR monitor = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!monitor || !GetMonitorInfoW(monitor, &mi)) {
        return false;
    }

    return winRect.left <= mi.rcMonitor.left &&
        winRect.top <= mi.rcMonitor.top &&
        winRect.right >= mi.rcMonitor.right &&
        winRect.bottom >= mi.rcMonitor.bottom;
}

bool queryForegroundCaretRect(HWND fg, RECT& outRect) {
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }
    DWORD fgThreadId = GetWindowThreadProcessId(fg, nullptr);
    if (fgThreadId == 0) {
        return false;
    }
    GUITHREADINFO gui{};
    gui.cbSize = sizeof(gui);
    if (!GetGUIThreadInfo(fgThreadId, &gui)) {
        return false;
    }
    if (!gui.hwndCaret || !IsWindowVisible(gui.hwndCaret)) {
        return false;
    }
    bool hasSize = (gui.rcCaret.right > gui.rcCaret.left) || (gui.rcCaret.bottom > gui.rcCaret.top);
    if (!hasSize) {
        return false;
    }

    POINT topLeft{ gui.rcCaret.left, gui.rcCaret.top };
    POINT bottomRight{ gui.rcCaret.right, gui.rcCaret.bottom };
    if (!ClientToScreen(gui.hwndCaret, &topLeft) || !ClientToScreen(gui.hwndCaret, &bottomRight)) {
        return false;
    }

    outRect.left = (std::min)(topLeft.x, bottomRight.x);
    outRect.top = (std::min)(topLeft.y, bottomRight.y);
    outRect.right = (std::max)(topLeft.x, bottomRight.x);
    outRect.bottom = (std::max)(topLeft.y, bottomRight.y);
    return true;
}

POINT computeBadgePosition(
    const std::string& position,
    const RECT& workArea,
    int width,
    int height,
    float scale,
    HWND fg,
    bool hasCaret,
    const RECT& caretRect
) {
    int margin = static_cast<int>(kEdgeMarginDip * scale);
    int x = workArea.right - width - margin;
    int y = workArea.bottom - height - margin;

    if (position == "near-caret") {
        if (hasCaret) {
            x = caretRect.right + static_cast<int>(kCaretOffsetXDip * scale);
            y = caretRect.bottom + static_cast<int>(kCaretOffsetYDip * scale);
            if (y + height > workArea.bottom) {
                y = caretRect.top - height - static_cast<int>(kCaretFlipGapDip * scale);
            }
            if (x + width > workArea.right) {
                x = caretRect.left - width - static_cast<int>(kCaretOffsetXDip * scale);
            }
        } else if (fg != nullptr && !isSettingsUiWindow(fg)) {
            RECT fgRect{};
            POINT cursor{};
            if (GetWindowRect(fg, &fgRect) && GetCursorPos(&cursor) && PtInRect(&fgRect, cursor)) {
                x = cursor.x + static_cast<int>(kCursorOffsetXDip * scale);
                y = cursor.y + static_cast<int>(kCursorOffsetYDip * scale);
            }
        }
    } else if (position == "near-cursor") {
        POINT cursor{};
        if (GetCursorPos(&cursor)) {
            x = cursor.x + static_cast<int>(kCursorOffsetXDip * scale);
            y = cursor.y + static_cast<int>(kCursorOffsetYDip * scale);
        }
    } else if (position == "top-right") {
        x = workArea.right - width - margin;
        y = workArea.top + margin;
    } else if (position == "bottom-center") {
        x = (workArea.left + workArea.right - width) / 2;
        y = workArea.bottom - height - margin;
    }

    int minX = static_cast<int>(workArea.left);
    int maxX = (std::max)(minX, static_cast<int>(workArea.right) - width);
    int minY = static_cast<int>(workArea.top);
    int maxY = (std::max)(minY, static_cast<int>(workArea.bottom) - height);

    POINT clamped{};
    clamped.x = (std::min)((std::max)(x, minX), maxX);
    clamped.y = (std::min)((std::max)(y, minY), maxY);
    return clamped;
}

}

FloatingBadge& FloatingBadge::getInstance() {
    static FloatingBadge instance;
    return instance;
}

bool FloatingBadge::init(HINSTANCE hInstance) {
    if (badgeWnd != nullptr) {
        return true;
    }

    appInstance = hInstance;

    Gdiplus::GdiplusStartupInput startupInput;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &startupInput, nullptr) != Gdiplus::Ok) {
        gdiplusToken = 0;
        return false;
    }

    WNDCLASSEXW wcex{};
    wcex.cbSize = sizeof(wcex);
    wcex.lpfnWndProc = wndProc;
    wcex.hInstance = appInstance;
    wcex.lpszClassName = kBadgeClassName;
    if (!RegisterClassExW(&wcex) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        gdiplusToken = 0;
        return false;
    }

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    badgeWnd = CreateWindowExW(
        exStyle,
        kBadgeClassName,
        L"",
        WS_POPUP,
        0,
        0,
        1,
        1,
        nullptr,
        nullptr,
        appInstance,
        nullptr
    );
    if (badgeWnd == nullptr) {
        UnregisterClassW(kBadgeClassName, appInstance);
        Gdiplus::GdiplusShutdown(gdiplusToken);
        gdiplusToken = 0;
        return false;
    }

    ShowWindow(badgeWnd, SW_HIDE);
    return true;
}

void FloatingBadge::destroy() {
    if (badgeWnd != nullptr) {
        KillTimer(badgeWnd, kFadeTimerId);
        DestroyWindow(badgeWnd);
        badgeWnd = nullptr;
    }
    releaseCache();
    if (appInstance != nullptr) {
        UnregisterClassW(kBadgeClassName, appInstance);
        appInstance = nullptr;
    }
    if (gdiplusToken != 0) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        gdiplusToken = 0;
    }
    hasCachedSystemTheme = false;
    hasCachedSystemAnimation = false;
    lastAppliedAlpha = 0;
    isVisible = false;
}

bool FloatingBadge::resolveIsDarkTheme(const std::string& theme) {
    if (theme == "dark") {
        return true;
    }
    if (theme == "light") {
        return false;
    }
    if (!hasCachedSystemTheme) {
        cachedSystemIsDark = querySystemIsDarkTheme();
        hasCachedSystemTheme = true;
    }
    return cachedSystemIsDark;
}

bool FloatingBadge::resolveIsAnimationEnabled() {
    if (!hasCachedSystemAnimation) {
        cachedSystemAnimationEnabled = querySystemAnimationEnabled();
        hasCachedSystemAnimation = true;
    }
    return cachedSystemAnimationEnabled;
}

void FloatingBadge::onSystemSettingsChanged(WPARAM wParam, LPARAM lParam) {
    hasCachedSystemAnimation = false;
    if (wParam == SPI_SETCLIENTAREAANIMATION) {
        return;
    }
    if (lParam == 0 || _wcsicmp(reinterpret_cast<LPCWSTR>(lParam), L"ImmersiveColorSet") == 0) {
        hasCachedSystemTheme = false;
        releaseCache();
    }
}

void FloatingBadge::invalidateCache() {
    releaseCache();
}

void FloatingBadge::show(bool isVietnamese) {
    showInternal(isVietnamese, false);
}

void FloatingBadge::preview(bool isVietnamese) {
    showInternal(isVietnamese, true);
}

void FloatingBadge::showInternal(bool isVietnamese, bool forceShow) {
    if (badgeWnd == nullptr || gdiplusToken == 0) {
        return;
    }

    const auto& uiCfg = ConfigStore::getInstance().getConfig().ui;
    const auto& badgeCfg = uiCfg.floatingBadge;

    if (!forceShow) {
        if (!badgeCfg.enabled) {
            return;
        }
        if (badgeCfg.hideInFullscreen && isFullscreenActive(badgeWnd)) {
            return;
        }
    }

    HWND fg = GetForegroundWindow();
    RECT caretRect{};
    bool hasCaret = (badgeCfg.position == "near-caret") && queryForegroundCaretRect(fg, caretRect);

    HMONITOR monitor = nullptr;
    if (badgeCfg.position == "near-caret") {
        if (hasCaret) {
            POINT caretPt{ caretRect.left, caretRect.bottom };
            monitor = MonitorFromPoint(caretPt, MONITOR_DEFAULTTONEAREST);
        } else if (fg != nullptr) {
            monitor = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
        }
    } else if (badgeCfg.position == "near-cursor") {
        POINT cursor{};
        if (GetCursorPos(&cursor)) {
            monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
        }
    }
    if (monitor == nullptr) {
        monitor = MonitorFromWindow(fg ? fg : badgeWnd, MONITOR_DEFAULTTONEAREST);
    }

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(monitor, &mi)) {
        return;
    }

    UINT dpi = queryMonitorDpi(monitor);
    bool isDark = resolveIsDarkTheme(uiCfg.theme);
    ensureCache(dpi, isDark, uiCfg.accentColor);
    if (!hasCache) {
        return;
    }

    float scale = static_cast<float>(dpi) / 96.0f;
    currentPos = computeBadgePosition(badgeCfg.position, mi.rcWork, pixelWidth, pixelHeight, scale, fg, hasCaret, caretRect);
    currentIsVietnamese = isVietnamese;

    int clampedDuration = (std::min)((std::max)(badgeCfg.durationMs, 160), 1500);
    totalDurationMs = static_cast<UINT>(clampedDuration);
    isAnimatingCurrentShow = resolveIsAnimationEnabled();
    enterDurationMs = (std::min)(kMaxEnterDurationMs, totalDurationMs * 15u / 100u);
    holdDurationMs = totalDurationMs * 55u / 100u;
    showStartTick = GetTickCount64();

    BYTE initialAlpha = (isAnimatingCurrentShow && enterDurationMs > 0) ? kEnterStartAlpha : kPeakAlpha;
    lastAppliedAlpha = initialAlpha;
    updateLayered(initialAlpha, currentPos, currentIsVietnamese);
    SetWindowPos(badgeWnd, HWND_TOPMOST, currentPos.x, currentPos.y, pixelWidth, pixelHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOMOVE);
    isVisible = true;

    KillTimer(badgeWnd, kFadeTimerId);
    UINT timerInterval = isAnimatingCurrentShow ? kFadeIntervalMs : totalDurationMs;
    SetTimer(badgeWnd, kFadeTimerId, timerInterval, nullptr);
}

void FloatingBadge::ensureCache(UINT dpi, bool isDark, const std::string& accentColor) {
    if (hasCache && cachedDpi == dpi && cachedIsDark == isDark && cachedAccentColor == accentColor) {
        return;
    }
    releaseCache();

    float scale = static_cast<float>(dpi) / 96.0f;
    int canvasSize = static_cast<int>(std::ceil((kBadgeSizeDip + kCanvasPaddingDip * 2.0f) * scale));
    pixelWidth = canvasSize;
    pixelHeight = canvasSize;

    renderBadgeBitmap(true, dpi, isDark, accentColor, vietDc, vietBmp, vietOldBmp);
    renderBadgeBitmap(false, dpi, isDark, accentColor, engDc, engBmp, engOldBmp);

    if (vietDc && engDc) {
        cachedDpi = dpi;
        cachedIsDark = isDark;
        cachedAccentColor = accentColor;
        hasCache = true;
    } else {
        releaseCache();
    }
}

void FloatingBadge::renderBadgeBitmap(bool isVietnamese, UINT dpi, bool isDark, const std::string& accentColor, HDC& outDc, HBITMAP& outBmp, HBITMAP& outOldBmp) {
    outDc = nullptr;
    outBmp = nullptr;
    outOldBmp = nullptr;

    float scale = static_cast<float>(dpi) / 96.0f;
    float padding = kCanvasPaddingDip * scale;
    float badgeSize = kBadgeSizeDip * scale;
    float cornerRadius = kCornerRadiusDip * scale;

    Gdiplus::Bitmap canvas(pixelWidth, pixelHeight, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&canvas);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));

    for (const auto& layer : kShadowLayers) {
        float spread = layer.spreadDip * scale;
        float offsetY = layer.offsetYDip * scale;
        Gdiplus::GraphicsPath shadowPath;
        openkey::badge::addRoundedRectPath(
            shadowPath,
            padding - spread,
            padding - spread + offsetY,
            badgeSize + spread * 2.0f,
            badgeSize + spread * 2.0f,
            cornerRadius + spread
        );
        Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(isDark ? layer.darkAlpha : layer.lightAlpha, 0, 0, 0));
        g.FillPath(&shadowBrush, &shadowPath);
    }

    Gdiplus::GraphicsPath bodyPath;
    openkey::badge::addRoundedRectPath(bodyPath, padding, padding, badgeSize, badgeSize, cornerRadius);

    Gdiplus::Color borderColor;
    Gdiplus::Color textColor;
    const wchar_t* label = L"V";

    if (isVietnamese) {
        const openkey::badge::AccentBadgePalette& pal = openkey::badge::resolveAccentPalette(accentColor);
        Gdiplus::LinearGradientBrush fillBrush(
            Gdiplus::PointF(padding, padding),
            Gdiplus::PointF(padding, padding + badgeSize),
            Gdiplus::Color(255, pal.topR, pal.topG, pal.topB),
            Gdiplus::Color(255, pal.botR, pal.botG, pal.botB)
        );
        g.FillPath(&fillBrush, &bodyPath);
        borderColor = Gdiplus::Color(pal.rimA, pal.rimR, pal.rimG, pal.rimB);
        textColor = Gdiplus::Color(255, 255, 255, 255);
        label = L"V";
    } else if (isDark) {
        Gdiplus::SolidBrush fillBrush(Gdiplus::Color(255, 38, 38, 38));
        g.FillPath(&fillBrush, &bodyPath);
        borderColor = Gdiplus::Color(255, 142, 142, 142);
        textColor = Gdiplus::Color(255, 245, 245, 245);
        label = L"E";
    } else {
        Gdiplus::SolidBrush fillBrush(Gdiplus::Color(255, 255, 255, 255));
        g.FillPath(&fillBrush, &bodyPath);
        borderColor = Gdiplus::Color(255, 138, 138, 138);
        textColor = Gdiplus::Color(255, 26, 26, 26);
        label = L"E";
    }

    float strokeWidth = (std::max)(1.0f, 1.2f * scale);
    float strokeInset = strokeWidth * 0.5f;
    Gdiplus::GraphicsPath borderPath;
    openkey::badge::addRoundedRectPath(
        borderPath,
        padding + strokeInset,
        padding + strokeInset,
        badgeSize - strokeWidth,
        badgeSize - strokeWidth,
        (std::max)(0.0f, cornerRadius - strokeInset)
    );
    Gdiplus::Pen borderPen(borderColor, strokeWidth);
    g.DrawPath(&borderPen, &borderPath);

    Gdiplus::FontFamily fontFamily(L"Segoe UI");
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic());
    Gdiplus::GraphicsPath textPath;
    textPath.AddString(
        label,
        -1,
        &fontFamily,
        Gdiplus::FontStyleBold,
        kFontSizeDip * scale,
        Gdiplus::PointF(0.0f, 0.0f),
        &format
    );

    Gdiplus::RectF glyphBounds{};
    if (textPath.GetBounds(&glyphBounds) == Gdiplus::Ok) {
        float centerX = padding + badgeSize * 0.5f;
        float centerY = padding + badgeSize * 0.5f;
        float offsetX = centerX - (glyphBounds.X + glyphBounds.Width * 0.5f);
        float offsetY = centerY - (glyphBounds.Y + glyphBounds.Height * 0.5f);
        Gdiplus::Matrix translate;
        translate.Translate(offsetX, offsetY);
        textPath.Transform(&translate);
    }

    Gdiplus::SolidBrush textBrush(textColor);
    g.FillPath(&textBrush, &textPath);

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) {
        return;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = pixelWidth;
    bmi.bmiHeader.biHeight = -pixelHeight;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* dibBits = nullptr;
    HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &dibBits, nullptr, 0);
    HDC memDc = CreateCompatibleDC(screenDc);
    ReleaseDC(nullptr, screenDc);

    if (!dib || !memDc || !dibBits) {
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
        return;
    }

    Gdiplus::BitmapData bmpData{};
    Gdiplus::Rect lockRect(0, 0, pixelWidth, pixelHeight);
    if (canvas.LockBits(&lockRect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &bmpData) == Gdiplus::Ok) {
        const BYTE* src = static_cast<const BYTE*>(bmpData.Scan0);
        BYTE* dst = static_cast<BYTE*>(dibBits);
        size_t rowBytes = static_cast<size_t>(pixelWidth) * 4;
        for (int y = 0; y < pixelHeight; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * rowBytes, src + static_cast<size_t>(y) * static_cast<size_t>(bmpData.Stride), rowBytes);
        }
        canvas.UnlockBits(&bmpData);
    }

    outDc = memDc;
    outBmp = dib;
    outOldBmp = static_cast<HBITMAP>(SelectObject(memDc, dib));
}

void FloatingBadge::releaseCache() {
    if (vietDc) {
        if (vietOldBmp) SelectObject(vietDc, vietOldBmp);
        DeleteDC(vietDc);
        vietDc = nullptr;
        vietOldBmp = nullptr;
    }
    if (vietBmp) {
        DeleteObject(vietBmp);
        vietBmp = nullptr;
    }
    if (engDc) {
        if (engOldBmp) SelectObject(engDc, engOldBmp);
        DeleteDC(engDc);
        engDc = nullptr;
        engOldBmp = nullptr;
    }
    if (engBmp) {
        DeleteObject(engBmp);
        engBmp = nullptr;
    }
    hasCache = false;
    cachedDpi = 0;
    cachedAccentColor.clear();
}

void FloatingBadge::updateLayered(BYTE alpha, const POINT& pos, bool isVietnamese) {
    HDC srcDc = isVietnamese ? vietDc : engDc;
    if (!badgeWnd || !srcDc) {
        return;
    }

    SIZE size{ pixelWidth, pixelHeight };
    POINT srcPos{ 0, 0 };
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = alpha;
    blend.AlphaFormat = AC_SRC_ALPHA;

    POINT dstPos = pos;
    UpdateLayeredWindow(badgeWnd, nullptr, &dstPos, &size, srcDc, &srcPos, 0, &blend, ULW_ALPHA);
}

void FloatingBadge::hide() {
    if (badgeWnd != nullptr) {
        KillTimer(badgeWnd, kFadeTimerId);
        ShowWindow(badgeWnd, SW_HIDE);
    }
    isVisible = false;
    lastAppliedAlpha = 0;
}

void FloatingBadge::onTimer() {
    if (!isVisible) {
        KillTimer(badgeWnd, kFadeTimerId);
        return;
    }

    if (!isAnimatingCurrentShow) {
        hide();
        return;
    }

    ULONGLONG elapsed = GetTickCount64() - showStartTick;
    if (elapsed >= totalDurationMs) {
        hide();
        return;
    }

    if (elapsed < enterDurationMs) {
        float progress = static_cast<float>(elapsed) / static_cast<float>(enterDurationMs);
        float inv = 1.0f - progress;
        float eased = 1.0f - inv * inv;
        BYTE alpha = static_cast<BYTE>(std::lround(
            static_cast<float>(kEnterStartAlpha) + static_cast<float>(kPeakAlpha - kEnterStartAlpha) * eased
        ));
        if (alpha != lastAppliedAlpha) {
            lastAppliedAlpha = alpha;
            updateLayered(alpha, currentPos, currentIsVietnamese);
        }
        return;
    }

    UINT holdEndMs = enterDurationMs + holdDurationMs;
    if (elapsed < holdEndMs) {
        if (lastAppliedAlpha != kPeakAlpha) {
            lastAppliedAlpha = kPeakAlpha;
            updateLayered(kPeakAlpha, currentPos, currentIsVietnamese);
        }
        return;
    }

    UINT exitSpan = (std::max)(1u, totalDurationMs - holdEndMs);
    float progress = (std::min)(1.0f, static_cast<float>(elapsed - holdEndMs) / static_cast<float>(exitSpan));
    float inv = 1.0f - progress;
    float remaining = inv * inv;
    BYTE alpha = static_cast<BYTE>(std::lround(static_cast<float>(kPeakAlpha) * remaining));
    if (alpha < kExitCutoffAlpha) {
        hide();
        return;
    }
    if (alpha != lastAppliedAlpha) {
        lastAppliedAlpha = alpha;
        updateLayered(alpha, currentPos, currentIsVietnamese);
    }
}

LRESULT CALLBACK FloatingBadge::wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_TIMER && wParam == kFadeTimerId) {
        FloatingBadge::getInstance().onTimer();
        return 0;
    }
    if (message == WM_SETTINGCHANGE) {
        FloatingBadge::getInstance().onSystemSettingsChanged(wParam, lParam);
        return 0;
    }
    if (message == WM_MOUSEACTIVATE) {
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
