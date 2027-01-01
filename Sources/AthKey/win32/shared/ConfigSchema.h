#pragma once

#include <map>
#include <string>
#include <vector>

#include "json.hpp"

namespace openkey {

inline constexpr int kConfigSchemaVersion = 1;
inline constexpr int kMacrosSchemaVersion = 1;
inline constexpr int kEmptyHotkeyKeyCode = 0xFE;

struct TypingConfig {
    int language = 1;
    int inputType = 0;
    int codeTable = 0;
    bool modernOrthography = true;
    bool freeMark = false;
    bool checkSpelling = true;
    bool restoreIfWrongSpelling = true;
    bool allowConsonantZFWJ = false;
    bool tempOffSpelling = false;
    bool tempOffOpenKey = false;
    bool upperCaseFirstChar = false;
    bool quickTelex = false;
    bool quickStartConsonant = false;
    bool quickEndConsonant = false;
};

struct MacroConfig {
    bool enabled = true;
    bool useInEnglishMode = false;
    bool autoCaps = true;
};

struct CompatibilityConfig {
    bool fixRecommendBrowser = true;
    bool fixChromiumBrowser = false;
    std::vector<std::string> chromiumApps = {
        "chrome.exe",
        "msedge.exe",
        "brave.exe",
        "coccoc.exe",
        "opera.exe",
        "vivaldi.exe",
        "arc.exe"
    };
    bool supportMetroApp = false;
    bool sendKeyStepByStep = true;
    bool restoreClipboard = true;
};

struct HotkeyConfig {
    bool ctrl = true;
    bool shift = true;
    bool alt = false;
    bool win = false;
    int keyCode = kEmptyHotkeyKeyCode;
    bool beep = false;
};

struct HotkeysConfig {
    HotkeyConfig switchLanguage;
    HotkeyConfig quickConvert{ true, true, false, false, 0x78, false };
    std::string customBeepFile;
    std::string customBeepVietFile;
    std::string customBeepEngFile;
    int beepVolume = 80;
};

struct FloatingBadgeConfig {
    bool enabled = true;
    std::string position = "bottom-right";
    int durationMs = 480;
    bool hideInFullscreen = true;
    bool shouldShowOnSmartSwitch = false;
};

struct UiConfig {
    std::string theme = "system";
    std::string accentColor = "blue";
    bool grayTrayIcon = false;
    bool showOnStartup = false;
    FloatingBadgeConfig floatingBadge;
    std::string backgroundImage;
    int backgroundOverlay = 55;
    int backgroundBlur = 4;
    std::string backgroundFit = "cover";
    int backgroundPositionX = 50;
    int backgroundPositionY = 50;
    int backgroundCardOpacity = 82;
    int backgroundBrightness = 100;
};

struct SystemConfig {
    bool runWithWindows = true;
    bool runAsAdmin = false;
};

struct SmartSwitchEntry {
    int language = 1;
    int codeTable = 0;
};

struct SmartSwitchConfig {
    bool enabled = true;
    bool rememberCodeTable = true;
    bool shouldAutoLearn = false;
    std::map<std::string, SmartSwitchEntry> apps;
};

struct ConvertToolConfig {
    int fromCode = 0;
    int toCode = 0;
    std::string caseMode = "none";
    bool removeMark = false;
    bool dontAlert = false;
};

struct AppConfig {
    int schemaVersion = kConfigSchemaVersion;
    TypingConfig typing;
    MacroConfig macro;
    CompatibilityConfig compatibility;
    HotkeysConfig hotkeys;
    UiConfig ui;
    SystemConfig system;
    SmartSwitchConfig smartSwitch;
    ConvertToolConfig convertTool;
};

struct MacroEntry {
    std::string key;
    std::string value;
};

struct MacrosFile {
    int schemaVersion = kMacrosSchemaVersion;
    std::vector<MacroEntry> items;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    TypingConfig,
    language,
    inputType,
    codeTable,
    modernOrthography,
    freeMark,
    checkSpelling,
    restoreIfWrongSpelling,
    allowConsonantZFWJ,
    tempOffSpelling,
    tempOffOpenKey,
    upperCaseFirstChar,
    quickTelex,
    quickStartConsonant,
    quickEndConsonant
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    MacroConfig,
    enabled,
    useInEnglishMode,
    autoCaps
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    CompatibilityConfig,
    fixRecommendBrowser,
    fixChromiumBrowser,
    chromiumApps,
    supportMetroApp,
    sendKeyStepByStep,
    restoreClipboard
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    HotkeyConfig,
    ctrl,
    shift,
    alt,
    win,
    keyCode,
    beep
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    HotkeysConfig,
    switchLanguage,
    quickConvert,
    customBeepFile,
    customBeepVietFile,
    customBeepEngFile,
    beepVolume
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    FloatingBadgeConfig,
    enabled,
    position,
    durationMs,
    hideInFullscreen,
    shouldShowOnSmartSwitch
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    UiConfig,
    theme,
    accentColor,
    grayTrayIcon,
    showOnStartup,
    floatingBadge,
    backgroundImage,
    backgroundOverlay,
    backgroundBlur,
    backgroundFit,
    backgroundPositionX,
    backgroundPositionY,
    backgroundCardOpacity,
    backgroundBrightness
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    SystemConfig,
    runWithWindows,
    runAsAdmin
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    SmartSwitchEntry,
    language,
    codeTable
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    SmartSwitchConfig,
    enabled,
    rememberCodeTable,
    shouldAutoLearn,
    apps
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    ConvertToolConfig,
    fromCode,
    toCode,
    caseMode,
    removeMark,
    dontAlert
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    AppConfig,
    schemaVersion,
    typing,
    macro,
    compatibility,
    hotkeys,
    ui,
    system,
    smartSwitch,
    convertTool
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    MacroEntry,
    key,
    value
)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    MacrosFile,
    schemaVersion,
    items
)

}
