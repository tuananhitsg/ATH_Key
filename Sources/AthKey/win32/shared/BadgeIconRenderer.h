#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <string>

namespace openkey::badge {

struct AccentBadgePalette {
    const char* name;
    BYTE topR;
    BYTE topG;
    BYTE topB;
    BYTE botR;
    BYTE botG;
    BYTE botB;
    BYTE rimR;
    BYTE rimG;
    BYTE rimB;
    BYTE rimA;
};

constexpr AccentBadgePalette kAccentBadgePalettes[] = {
    { "blue",   11,  120, 212, 0,   90,  158, 130, 210, 255, 96 },
    { "teal",   13,  148, 136, 15,  118, 110, 153, 246, 228, 92 },
    { "green",  21,  140, 21,  15,  107, 15,  167, 243, 167, 92 },
    { "purple", 124, 92,  230, 91,  60,  196, 216, 198, 255, 96 },
    { "pink",   214, 40,  114, 168, 20,  78,  255, 192, 220, 92 },
    { "red",    214, 56,  40,  181, 35,  22,  255, 196, 190, 92 },
    { "orange", 217, 98,  0,   168, 68,  0,   255, 214, 170, 92 },
    { "slate",  82,  98,  122, 51,  65,  85,  203, 213, 225, 92 },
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
    float bodyW = static_cast<float>(width) - inset * 2.0f;
    float bodyH = static_cast<float>(height) - inset * 2.0f;
    float radius = (std::max)(3.0f, minDim * 0.26f);

    Gdiplus::GraphicsPath bodyPath;
    addRoundedRectPath(bodyPath, inset, inset, bodyW, bodyH, radius);

    Gdiplus::Color borderColor;
    Gdiplus::Color textColor;
    const wchar_t* label = L"V";

    if (isVietnamese) {
        const AccentBadgePalette& pal = resolveAccentPalette(accentColor);
        Gdiplus::LinearGradientBrush fillBrush(
            Gdiplus::PointF(inset, inset),
            Gdiplus::PointF(inset, inset + bodyH),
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

    float strokeWidth = minDim >= 28.0f ? 1.2f : 1.0f;
    float strokeInset = strokeWidth * 0.5f;
    Gdiplus::GraphicsPath borderPath;
    addRoundedRectPath(
        borderPath,
        inset + strokeInset,
        inset + strokeInset,
        bodyW - strokeWidth,
        bodyH - strokeWidth,
        (std::max)(0.0f, radius - strokeInset)
    );
    Gdiplus::Pen borderPen(borderColor, strokeWidth);
    g.DrawPath(&borderPen, &borderPath);

    Gdiplus::FontFamily fontFamily(L"Segoe UI");
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic());
    Gdiplus::GraphicsPath textPath;
    float fontSize = minDim * 0.62f;
    textPath.AddString(
        label,
        -1,
        &fontFamily,
        Gdiplus::FontStyleBold,
        fontSize,
        Gdiplus::PointF(0.0f, 0.0f),
        &format
    );

    Gdiplus::RectF glyphBounds{};
    if (textPath.GetBounds(&glyphBounds) == Gdiplus::Ok) {
        float centerX = static_cast<float>(width) * 0.5f;
        float centerY = static_cast<float>(height) * 0.5f;
        float offsetX = centerX - (glyphBounds.X + glyphBounds.Width * 0.5f);
        float offsetY = centerY - (glyphBounds.Y + glyphBounds.Height * 0.5f);
        Gdiplus::Matrix translate;
        translate.Translate(offsetX, offsetY);
        textPath.Transform(&translate);
    }

    Gdiplus::SolidBrush textBrush(textColor);
    g.FillPath(&textBrush, &textPath);

    HICON result = nullptr;
    if (canvas.GetHICON(&result) != Gdiplus::Ok) {
        return nullptr;
    }
    return result;
}

}
