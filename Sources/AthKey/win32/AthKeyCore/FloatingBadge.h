#pragma once

#include <string>
#include <windows.h>

class FloatingBadge {
public:
    static FloatingBadge& getInstance();

    bool init(HINSTANCE hInstance);
    void destroy();
    void show(bool isVietnamese);
    void preview(bool isVietnamese);
    void invalidateCache();

private:
    FloatingBadge() = default;

    void showInternal(bool isVietnamese, bool forceShow);
    bool resolveIsDarkTheme(const std::string& theme);
    bool resolveIsAnimationEnabled();
    void onSystemSettingsChanged(WPARAM wParam, LPARAM lParam);
    void ensureCache(UINT dpi, bool isDark, const std::string& accentColor);
    void renderBadgeBitmap(bool isVietnamese, UINT dpi, bool isDark, const std::string& accentColor, HDC& outDc, HBITMAP& outBmp, HBITMAP& outOldBmp);
    void releaseCache();
    void updateLayered(BYTE alpha, const POINT& pos, bool isVietnamese);
    void hide();
    void onTimer();

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    HINSTANCE appInstance = nullptr;
    HWND badgeWnd = nullptr;
    ULONG_PTR gdiplusToken = 0;

    HDC vietDc = nullptr;
    HBITMAP vietBmp = nullptr;
    HBITMAP vietOldBmp = nullptr;

    HDC engDc = nullptr;
    HBITMAP engBmp = nullptr;
    HBITMAP engOldBmp = nullptr;

    UINT cachedDpi = 0;
    bool cachedIsDark = false;
    std::string cachedAccentColor;
    bool hasCache = false;
    bool cachedSystemIsDark = true;
    bool hasCachedSystemTheme = false;
    bool cachedSystemAnimationEnabled = true;
    bool hasCachedSystemAnimation = false;
    int pixelWidth = 0;
    int pixelHeight = 0;

    bool currentIsVietnamese = true;
    POINT currentPos{ 0, 0 };
    ULONGLONG showStartTick = 0;
    UINT totalDurationMs = 480;
    UINT enterDurationMs = 64;
    UINT holdDurationMs = 264;
    bool isAnimatingCurrentShow = true;
    BYTE lastAppliedAlpha = 0;
    bool isVisible = false;
};
