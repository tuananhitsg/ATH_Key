#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <string>

namespace openkey::badge {

struct AccentBadgePalette {
    const char* name;
    BYTE startR;
    BYTE startG;
    BYTE startB;
    BYTE endR;
    BYTE endG;
    BYTE endB;
    BYTE rimR;
    BYTE rimG;
    BYTE rimB;
    BYTE glyphR;
    BYTE glyphG;
    BYTE glyphB;
    bool hasLightFill;
};

constexpr AccentBadgePalette kAccentBadgePalettes[] = {
    { "blue",   20,  132, 224, 0,   95,  184, 155, 212, 255, 255, 255, 255, false },
    { "teal",   20,  163, 150, 13,  118, 110, 153, 246, 228, 255, 255, 255, false },
    { "green",  30,  150, 34,  15,  109, 19,  167, 243, 167, 255, 255, 255, false },
    { "purple", 131, 100, 236, 89,  59,  196, 216, 198, 255, 255, 255, 255, false },
    { "pink",   222, 51,  125, 168, 24,  82,  255, 192, 220, 255, 255, 255, false },
    { "red",    223, 67,  51,  176, 37,  23,  255, 196, 190, 255, 255, 255, false },
    { "orange", 224, 107, 11,  174, 72,  0,   255, 214, 170, 255, 255, 255, false },
    { "slate",  236, 235, 232, 212, 210, 206, 255, 255, 255, 24,  24,  27,  true  },
};

inline const AccentBadgePalette& resolveAccentPalette(const std::string& accentColor) {
    for (const auto& entry : kAccentBadgePalettes) {
        if (accentColor == entry.name) {
            return entry;
        }
    }
    return kAccentBadgePalettes[0];
}

inline void addRoundedRectPath(
    Gdiplus::GraphicsPath& path,
    float x,
    float y,
    float width,
    float height,
    float radius
) {
    float clampedRadius = (std::min)(radius, (std::min)(width, height) * 0.5f);
    float diameter = clampedRadius * 2.0f;
    if (diameter <= 0.0f) {
        path.AddRectangle(Gdiplus::RectF(x, y, width, height));
        return;
    }

    path.AddArc(x, y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(x + width - diameter, y, diameter, diameter, 270.0f, 90.0f);
    path.AddArc(x + width - diameter, y + height - diameter, diameter, diameter, 0.0f, 90.0f);
    path.AddArc(x, y + height - diameter, diameter, diameter, 90.0f, 90.0f);
    path.CloseFigure();
}

inline void addBadgeGlyphPath(
    Gdiplus::GraphicsPath& path,
    float x,
    float y,
    float size,
    bool isVietnamese
) {
    auto mapX = [x, size](float coordX) -> float {
        return x + ((coordX - 2.0f) / 96.0f) * size;
    };
    auto mapY = [y, size](float coordY) -> float {
        return y + ((coordY - 2.0f) / 96.0f) * size;
    };

    if (isVietnamese) {
        const Gdiplus::PointF points[] = {
            Gdiplus::PointF(mapX(76.5f), mapY(24.5f)),
            Gdiplus::PointF(mapX(56.8f), mapY(77.5f)),
            Gdiplus::PointF(mapX(43.2f), mapY(77.5f)),
            Gdiplus::PointF(mapX(23.5f), mapY(24.5f)),
            Gdiplus::PointF(mapX(37.2f), mapY(24.5f)),
            Gdiplus::PointF(mapX(50.0f), mapY(62.9f)),
            Gdiplus::PointF(mapX(62.8f), mapY(24.5f)),
        };
        path.AddPolygon(points, 7);
    } else {
        const Gdiplus::PointF points[] = {
            Gdiplus::PointF(mapX(69.0f), mapY(77.0f)),
            Gdiplus::PointF(mapX(32.0f), mapY(77.0f)),
            Gdiplus::PointF(mapX(32.0f), mapY(23.0f)),
            Gdiplus::PointF(mapX(67.5f), mapY(23.0f)),
            Gdiplus::PointF(mapX(67.5f), mapY(34.2f)),
            Gdiplus::PointF(mapX(45.2f), mapY(34.2f)),
            Gdiplus::PointF(mapX(45.2f), mapY(44.4f)),
            Gdiplus::PointF(mapX(65.2f), mapY(44.4f)),
            Gdiplus::PointF(mapX(65.2f), mapY(55.2f)),
            Gdiplus::PointF(mapX(45.2f), mapY(55.2f)),
            Gdiplus::PointF(mapX(45.2f), mapY(65.8f)),
            Gdiplus::PointF(mapX(69.0f), mapY(65.8f)),
        };
        path.AddPolygon(points, 12);
    }
}

inline void paintSquircleBadge(
    Gdiplus::Graphics& g,
    float x,
    float y,
    float size,
    float radius,
    bool isVietnamese,
    const std::string& accentColor,
    bool isDark
) {
    Gdiplus::GraphicsPath bodyPath;
    addRoundedRectPath(bodyPath, x, y, size, size, radius);

    Gdiplus::PointF gradStart(x - 0.5f, y - 0.5f);
    Gdiplus::PointF gradEnd(x + size + 0.5f, y + size + 0.5f);

    float strokeWidth = size >= 64.0f ? size * 0.021f : (size >= 28.0f ? 1.15f : 1.0f);
    float strokeInset = strokeWidth * 0.5f;
    Gdiplus::GraphicsPath borderPath;
    addRoundedRectPath(
        borderPath,
        x + strokeInset,
        y + strokeInset,
        size - strokeWidth,
        size - strokeWidth,
        (std::max)(0.0f, radius - strokeInset)
    );

    Gdiplus::Color glyphColor;

    if (isVietnamese) {
        const AccentBadgePalette& pal = resolveAccentPalette(accentColor);
        Gdiplus::LinearGradientBrush fillBrush(
            gradStart,
            gradEnd,
            Gdiplus::Color(255, pal.startR, pal.startG, pal.startB),
            Gdiplus::Color(255, pal.endR, pal.endG, pal.endB)
        );
        fillBrush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
        g.FillPath(&fillBrush, &bodyPath);

        Gdiplus::Color rimStartColor = (pal.hasLightFill && !isDark)
            ? Gdiplus::Color(size <= 20.0f ? 72 : 48, 0, 0, 0)
            : Gdiplus::Color(pal.hasLightFill ? 166 : 122, pal.rimR, pal.rimG, pal.rimB);
        Gdiplus::Color rimEndColor = (pal.hasLightFill && !isDark)
            ? Gdiplus::Color(size <= 20.0f ? 42 : 24, 0, 0, 0)
            : Gdiplus::Color(pal.hasLightFill ? 36 : 20, pal.rimR, pal.rimG, pal.rimB);

        Gdiplus::LinearGradientBrush rimBrush(
            gradStart,
            gradEnd,
            rimStartColor,
            rimEndColor
        );
        rimBrush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
        Gdiplus::Pen borderPen(&rimBrush, strokeWidth);
        g.DrawPath(&borderPen, &borderPath);

        glyphColor = Gdiplus::Color(255, pal.glyphR, pal.glyphG, pal.glyphB);
    } else if (isDark) {
        Gdiplus::SolidBrush fillBrush(Gdiplus::Color(255, 42, 42, 44));
        g.FillPath(&fillBrush, &bodyPath);

        Gdiplus::LinearGradientBrush rimBrush(
            gradStart,
            gradEnd,
            Gdiplus::Color(size <= 20.0f ? 88 : 62, 255, 255, 255),
            Gdiplus::Color(size <= 20.0f ? 48 : 32, 255, 255, 255)
        );
        rimBrush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
        Gdiplus::Pen borderPen(&rimBrush, strokeWidth);
        g.DrawPath(&borderPen, &borderPath);

        glyphColor = Gdiplus::Color(255, 243, 244, 246);
    } else {
        Gdiplus::SolidBrush fillBrush(Gdiplus::Color(255, 255, 255, 255));
        g.FillPath(&fillBrush, &bodyPath);

        Gdiplus::LinearGradientBrush rimBrush(
            gradStart,
            gradEnd,
            Gdiplus::Color(size <= 20.0f ? 68 : 46, 0, 0, 0),
            Gdiplus::Color(size <= 20.0f ? 40 : 28, 0, 0, 0)
        );
        rimBrush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
        Gdiplus::Pen borderPen(&rimBrush, strokeWidth);
        g.DrawPath(&borderPen, &borderPath);

        glyphColor = Gdiplus::Color(255, 31, 41, 55);
    }

    Gdiplus::GraphicsPath glyphPath;
    addBadgeGlyphPath(glyphPath, x, y, size, isVietnamese);
    Gdiplus::SolidBrush glyphBrush(glyphColor);
    g.FillPath(&glyphBrush, &glyphPath);
}

inline bool querySystemAppsDarkTheme() {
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
        if (RegQueryValueExW(
                hKey,
                L"AppsUseLightTheme",
                nullptr,
                &type,
                reinterpret_cast<LPBYTE>(&appsUseLightTheme),
                &size
            ) == ERROR_SUCCESS && type == REG_DWORD) {
            RegCloseKey(hKey);
            return appsUseLightTheme == 0;
        }
        RegCloseKey(hKey);
    }
    return true;
}

inline bool resolveThemeIsDark(const std::string& themeMode) {
    if (themeMode == "dark") {
        return true;
    }
    if (themeMode == "light") {
        return false;
    }
    return querySystemAppsDarkTheme();
}

inline HICON createSquircleBadgeIcon(
    int width,
    int height,
    bool isVietnamese,
    const std::string& accentColor,
    bool isDark
) {
    if (width <= 0 || height <= 0) {
        return nullptr;
    }

    Gdiplus::Bitmap canvas(width, height, PixelFormat32bppPARGB);
    if (canvas.GetLastStatus() != Gdiplus::Ok) {
        return nullptr;
    }

    Gdiplus::Graphics g(&canvas);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));

    float minDim = static_cast<float>((std::min)(width, height));
    float inset = minDim >= 24.0f ? 1.0f : 0.5f;
    float size = minDim - inset * 2.0f;
    float offsetX = (static_cast<float>(width) - size) * 0.5f;
    float offsetY = (static_cast<float>(height) - size) * 0.5f;
    float radius = (std::max)(3.0f, size * 0.26f);

    paintSquircleBadge(g, offsetX, offsetY, size, radius, isVietnamese, accentColor, isDark);

    HICON result = nullptr;
    if (canvas.GetHICON(&result) != Gdiplus::Ok) {
        return nullptr;
    }
    return result;
}

}
