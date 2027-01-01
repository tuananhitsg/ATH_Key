#include "ConfigStore.h"
#include "MediaStore.h"

#include "../AthKey/AthKey/stdafx.h"
#include <algorithm>
#include <shlobj.h>

namespace {

constexpr DWORD kEmptyHotkeyValue = 0xFE0000FE;
constexpr DWORD kLegacySwitchDefault = 0x7A000206;
constexpr UINT kSmartSwitchDebounceMs = 500;
constexpr wchar_t kLegacyRegPath[] = L"SOFTWARE\\TuyenMai\\OpenKey";
constexpr wchar_t kDataDirName[] = L"AthKey";
constexpr wchar_t kLegacyDataDirName[] = L"OpenKey";
constexpr wchar_t kMediaDirName[] = L"media";

ConfigStore* activeStoreForTimer = nullptr;
UINT_PTR activeTimerId = 0;

bool readFileUtf8(const std::wstring& path, std::string& out) {
    HANDLE file = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart < 0 || fileSize.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }

    out.resize(static_cast<size_t>(fileSize.QuadPart));
    DWORD totalRead = 0;
    while (totalRead < out.size()) {
        DWORD chunkRead = 0;
        if (!ReadFile(file, out.data() + totalRead, static_cast<DWORD>(out.size() - totalRead), &chunkRead, nullptr)) {
            CloseHandle(file);
            out.clear();
            return false;
        }
        if (chunkRead == 0) {
            break;
        }
        totalRead += chunkRead;
    }
    out.resize(totalRead);
    CloseHandle(file);
    return true;
}

bool atomicWriteFile(const std::wstring& path, const std::string& content) {
    std::wstring tmpPath = path + L".tmp";
    HANDLE file = CreateFileW(
        tmpPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD totalWritten = 0;
    bool isWriteOk = true;
    while (totalWritten < content.size()) {
        DWORD chunkWritten = 0;
        if (!WriteFile(file, content.data() + totalWritten, static_cast<DWORD>(content.size() - totalWritten), &chunkWritten, nullptr)) {
            isWriteOk = false;
            break;
        }
        totalWritten += chunkWritten;
    }

    if (isWriteOk) {
        isWriteOk = FlushFileBuffers(file) != FALSE;
    }
    CloseHandle(file);

    if (!isWriteOk) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

bool directoryExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool fileExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void migrateLegacyDataFiles(const std::wstring& legacyDir, const std::wstring& targetDir) {
    if (!directoryExists(legacyDir)) {
        return;
    }
    const wchar_t* fileNames[] = { L"config.json", L"macros.json" };
    for (const wchar_t* name : fileNames) {
        std::wstring src = legacyDir + L"\\" + name;
        std::wstring dst = targetDir + L"\\" + name;
        if (fileExists(src) && !fileExists(dst)) {
            CopyFileW(src.c_str(), dst.c_str(), TRUE);
        }
    }
}

int readRegInt(HKEY hKey, const wchar_t* name, int fallback) {
    DWORD val = 0;
    DWORD size = sizeof(val);
    DWORD type = 0;
    if (RegQueryValueExW(hKey, name, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &size) == ERROR_SUCCESS && type == REG_DWORD) {
        return static_cast<int>(val);
    }
    return fallback;
}

bool readRegBinary(HKEY hKey, const wchar_t* name, std::vector<BYTE>& out) {
    DWORD size = 0;
    DWORD type = 0;
    if (RegQueryValueExW(hKey, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS || type != REG_BINARY || size == 0) {
        return false;
    }
    out.resize(size);
    if (RegQueryValueExW(hKey, name, nullptr, &type, out.data(), &size) != ERROR_SUCCESS) {
        out.clear();
        return false;
    }
    out.resize(size);
    return true;
}

void deepMergeJson(nlohmann::json& target, const nlohmann::json& patch) {
    if (!patch.is_object()) {
        target = patch;
        return;
    }
    if (!target.is_object()) {
        target = nlohmann::json::object();
    }
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (it.value().is_object() && target.contains(it.key()) && target[it.key()].is_object()) {
            deepMergeJson(target[it.key()], it.value());
        } else {
            target[it.key()] = it.value();
        }
    }
}

std::string resolveCaseModeFromGlobals() {
    if (convertToolToAllCaps) return "all-caps";
    if (convertToolToAllNonCaps) return "all-lower";
    if (convertToolToCapsFirstLetter) return "first-letter";
    if (convertToolToCapsEachWord) return "each-word";
    return "none";
}

void applyCaseModeToGlobals(const std::string& mode) {
    convertToolToAllCaps = (mode == "all-caps");
    convertToolToAllNonCaps = (mode == "all-lower");
    convertToolToCapsFirstLetter = (mode == "first-letter");
    convertToolToCapsEachWord = (mode == "each-word");
}

void sanitizeHotkeysConfig(openkey::HotkeysConfig& hotkeys) {
    hotkeys.beepVolume = (std::max)(0, (std::min)(100, hotkeys.beepVolume));
}

void sanitizeUiConfig(openkey::UiConfig& ui) {
    if (ui.accentColor != "blue" &&
        ui.accentColor != "teal" &&
        ui.accentColor != "green" &&
        ui.accentColor != "purple" &&
        ui.accentColor != "pink" &&
        ui.accentColor != "red" &&
        ui.accentColor != "orange" &&
        ui.accentColor != "slate") {
        ui.accentColor = "blue";
    }
    ui.backgroundOverlay = (std::max)(0, (std::min)(90, ui.backgroundOverlay));
    ui.backgroundBlur = (std::max)(0, (std::min)(24, ui.backgroundBlur));
    if (ui.backgroundFit != "cover" &&
        ui.backgroundFit != "contain" &&
        ui.backgroundFit != "fill" &&
        ui.backgroundFit != "tile") {
        ui.backgroundFit = "cover";
    }
    ui.backgroundPositionX = (std::max)(0, (std::min)(100, ui.backgroundPositionX));
    ui.backgroundPositionY = (std::max)(0, (std::min)(100, ui.backgroundPositionY));
    ui.backgroundCardOpacity = (std::max)(35, (std::min)(100, ui.backgroundCardOpacity));
    ui.backgroundBrightness = (std::max)(30, (std::min)(160, ui.backgroundBrightness));
    if (ui.floatingBadge.position != "near-caret" &&
        ui.floatingBadge.position != "near-cursor" &&
        ui.floatingBadge.position != "bottom-right" &&
        ui.floatingBadge.position != "bottom-center" &&
        ui.floatingBadge.position != "top-right") {
        ui.floatingBadge.position = "bottom-right";
    }
    ui.floatingBadge.durationMs = (std::max)(160, (std::min)(1500, ui.floatingBadge.durationMs));
}

}

ConfigStore& ConfigStore::getInstance() {
    static ConfigStore instance;
    return instance;
}

ConfigStore::~ConfigStore() {
    std::thread workerToJoin;
    {
        std::lock_guard<std::mutex> lock(writerMutex);
        if (writerThread.joinable()) {
            isWriterStopping = true;
            writerWakeCv.notify_all();
            workerToJoin = std::move(writerThread);
        }
    }
    if (workerToJoin.joinable()) {
        workerToJoin.join();
    }
}

VOID CALLBACK ConfigStore::onDeferredSaveTimer(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime) {
    UNREFERENCED_PARAMETER(hwnd);
    UNREFERENCED_PARAMETER(uMsg);
    UNREFERENCED_PARAMETER(dwTime);
    KillTimer(nullptr, idEvent);
    if (idEvent == activeTimerId) {
        activeTimerId = 0;
    }
    if (activeStoreForTimer != nullptr) {
        activeStoreForTimer->commitDeferredSaveAsync();
    }
}

void ConfigStore::resolvePaths() {
    if (hasResolvedPaths) {
        return;
    }

    wchar_t exePath[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir(exePath);
    size_t slashPos = exeDir.find_last_of(L"\\/");
    if (slashPos != std::wstring::npos) {
        exeDir.resize(slashPos);
    }

    std::wstring portableConfigPath = exeDir + L"\\config.json";
    if (fileExists(portableConfigPath)) {
        isPortable = true;
        dataDir = exeDir;
    } else {
        isPortable = false;
        wchar_t appDataPath[MAX_PATH] = { 0 };
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appDataPath))) {
            std::wstring roamingRoot(appDataPath);
            dataDir = roamingRoot + L"\\" + kDataDirName;
            SHCreateDirectoryExW(nullptr, dataDir.c_str(), nullptr);
            migrateLegacyDataFiles(roamingRoot + L"\\" + kLegacyDataDirName, dataDir);
        } else {
            dataDir = exeDir;
            SHCreateDirectoryExW(nullptr, dataDir.c_str(), nullptr);
        }
    }

    mediaDir = dataDir + L"\\" + kMediaDirName;
    SHCreateDirectoryExW(nullptr, mediaDir.c_str(), nullptr);
    MediaStore::getInstance().setMediaDir(mediaDir);
    configPath = dataDir + L"\\config.json";
    macrosPath = dataDir + L"\\macros.json";
    hasResolvedPaths = true;
}

int ConfigStore::encodeHotkey(const openkey::HotkeyConfig& hk) {
    unsigned int key = static_cast<unsigned int>(hk.keyCode & 0xFF);
    unsigned int status = key | (key << 24);
    if (hk.ctrl) status |= 0x100u;
    if (hk.alt) status |= 0x200u;
    if (hk.win) status |= 0x400u;
    if (hk.shift) status |= 0x800u;
    if (hk.beep) status |= 0x8000u;
    return static_cast<int>(status);
}

openkey::HotkeyConfig ConfigStore::decodeHotkey(int status) {
    openkey::HotkeyConfig hk;
    unsigned int raw = static_cast<unsigned int>(status);
    if (raw == 0 || raw == kEmptyHotkeyValue) {
        hk.ctrl = false;
        hk.shift = false;
        hk.alt = false;
        hk.win = false;
        hk.keyCode = openkey::kEmptyHotkeyKeyCode;
        hk.beep = false;
        return hk;
    }

    int lowKey = static_cast<int>(raw & 0xFFu);
    int highKey = static_cast<int>((raw >> 24) & 0xFFu);
    if (lowKey == 0x06 && highKey == 0x7A) {
        hk.keyCode = 0x5A;
    } else if (highKey != 0) {
        hk.keyCode = highKey;
    } else {
        hk.keyCode = lowKey;
    }

    hk.ctrl = (raw & 0x100u) != 0;
    hk.alt = (raw & 0x200u) != 0;
    hk.win = (raw & 0x400u) != 0;
    hk.shift = (raw & 0x800u) != 0;
    hk.beep = (raw & 0x8000u) != 0;
    return hk;
}

bool ConfigStore::migrateFromLegacyRegistry() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kLegacyRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }

    openkey::AppConfig nextConfig;
    nextConfig.typing.language = readRegInt(hKey, L"vLanguage", 1);
    nextConfig.typing.inputType = readRegInt(hKey, L"vInputType", 0);
    nextConfig.typing.codeTable = readRegInt(hKey, L"vCodeTable", 0);
    nextConfig.typing.freeMark = readRegInt(hKey, L"vFreeMark", 0) != 0;
    nextConfig.typing.checkSpelling = readRegInt(hKey, L"vCheckSpelling", 1) != 0;
    nextConfig.typing.modernOrthography = readRegInt(hKey, L"vUseModernOrthography", 0) != 0;
    nextConfig.typing.quickTelex = readRegInt(hKey, L"vQuickTelex", 0) != 0;
    nextConfig.typing.restoreIfWrongSpelling = readRegInt(hKey, L"vRestoreIfWrongSpelling", 1) != 0;
    nextConfig.typing.upperCaseFirstChar = readRegInt(hKey, L"vUpperCaseFirstChar", 0) != 0;
    nextConfig.typing.allowConsonantZFWJ = readRegInt(hKey, L"vAllowConsonantZFWJ", 0) != 0;
    nextConfig.typing.tempOffSpelling = readRegInt(hKey, L"vTempOffSpelling", 0) != 0;
    nextConfig.typing.tempOffOpenKey = readRegInt(hKey, L"vTempOffOpenKey", 0) != 0;
    nextConfig.typing.quickStartConsonant = readRegInt(hKey, L"vQuickStartConsonant", 0) != 0;
    nextConfig.typing.quickEndConsonant = readRegInt(hKey, L"vQuickEndConsonant", 0) != 0;

    nextConfig.macro.enabled = readRegInt(hKey, L"vUseMacro", 1) != 0;
    nextConfig.macro.useInEnglishMode = readRegInt(hKey, L"vUseMacroInEnglishMode", 0) != 0;
    nextConfig.macro.autoCaps = readRegInt(hKey, L"vAutoCapsMacro", 0) != 0;

    nextConfig.compatibility.fixRecommendBrowser = readRegInt(hKey, L"vFixRecommendBrowser", 1) != 0;
    nextConfig.compatibility.fixChromiumBrowser = readRegInt(hKey, L"vFixChromiumBrowser", 0) != 0;
    nextConfig.compatibility.supportMetroApp = readRegInt(hKey, L"vSupportMetroApp", 0) != 0;
    nextConfig.compatibility.sendKeyStepByStep = readRegInt(hKey, L"vSendKeyStepByStep", 1) != 0;
    nextConfig.compatibility.restoreClipboard = readRegInt(hKey, L"vRestoreClipboard", 1) != 0;

    int switchStatus = readRegInt(hKey, L"vSwitchKeyStatus", static_cast<int>(kLegacySwitchDefault));
    nextConfig.hotkeys.switchLanguage = decodeHotkey(switchStatus);

    int convertHotkey = readRegInt(hKey, L"convertToolHotKey", static_cast<int>(kEmptyHotkeyValue));
    nextConfig.hotkeys.quickConvert = decodeHotkey(convertHotkey);
    nextConfig.hotkeys.quickConvert.beep = false;

    nextConfig.ui.grayTrayIcon = readRegInt(hKey, L"vUseGrayIcon", 0) != 0;
    nextConfig.ui.showOnStartup = readRegInt(hKey, L"vShowOnStartUp", 1) != 0;

    nextConfig.system.runWithWindows = readRegInt(hKey, L"vRunWithWindows", 1) != 0;
    nextConfig.system.runAsAdmin = readRegInt(hKey, L"vRunAsAdmin", 0) != 0;

    nextConfig.smartSwitch.enabled = readRegInt(hKey, L"vUseSmartSwitchKey", 1) != 0;
    nextConfig.smartSwitch.rememberCodeTable = readRegInt(hKey, L"vRememberCode", 1) != 0;

    nextConfig.convertTool.fromCode = readRegInt(hKey, L"convertToolFromCode", 0);
    nextConfig.convertTool.toCode = readRegInt(hKey, L"convertToolToCode", 0);
    nextConfig.convertTool.removeMark = readRegInt(hKey, L"convertToolRemoveMark", 0) != 0;
    nextConfig.convertTool.dontAlert = readRegInt(hKey, L"convertToolDontAlertWhenCompleted", 0) != 0;

    if (readRegInt(hKey, L"convertToolToAllCaps", 0) != 0) {
        nextConfig.convertTool.caseMode = "all-caps";
    } else if (readRegInt(hKey, L"convertToolToAllNonCaps", 0) != 0) {
        nextConfig.convertTool.caseMode = "all-lower";
    } else if (readRegInt(hKey, L"convertToolToCapsFirstLetter", 0) != 0) {
        nextConfig.convertTool.caseMode = "first-letter";
    } else if (readRegInt(hKey, L"convertToolToCapsEachWord", 0) != 0) {
        nextConfig.convertTool.caseMode = "each-word";
    } else {
        nextConfig.convertTool.caseMode = "none";
    }

    std::vector<BYTE> smartSwitchBytes;
    if (readRegBinary(hKey, L"smartSwitchKey", smartSwitchBytes)) {
        initSmartSwitchKey(smartSwitchBytes.data(), static_cast<int>(smartSwitchBytes.size()));
        std::map<std::string, Int8> apps;
        getAllSmartSwitchApps(apps);
        nextConfig.smartSwitch.apps.clear();
        for (const auto& entry : apps) {
            unsigned char rawVal = static_cast<unsigned char>(entry.second);
            openkey::SmartSwitchEntry parsed;
            parsed.language = rawVal & 0x01;
            parsed.codeTable = (rawVal >> 1) & 0x7F;
            nextConfig.smartSwitch.apps[entry.first] = parsed;
        }
    }

    openkey::MacrosFile nextMacros;
    std::vector<BYTE> macroBytes;
    if (readRegBinary(hKey, L"macroData", macroBytes)) {
        initMacroMap(macroBytes.data(), static_cast<int>(macroBytes.size()));
        std::vector<std::vector<Uint32>> keys;
        std::vector<std::string> texts;
        std::vector<std::string> contents;
        getAllMacro(keys, texts, contents);
        for (size_t i = 0; i < texts.size(); ++i) {
            nextMacros.items.push_back(openkey::MacroEntry{ texts[i], contents[i] });
        }
    }

    RegCloseKey(hKey);

    config = std::move(nextConfig);
    macros = std::move(nextMacros);
    shouldSaveLoadedConfig = true;
    shouldSaveLoadedMacros = true;
    return true;
}

bool ConfigStore::loadOnly() {
    resolvePaths();

    bool isConfigLoaded = false;
    bool didMigrate = false;
    std::string content;

    if (fileExists(configPath)) {
        if (readFileUtf8(configPath, content) && !content.empty()) {
            try {
                nlohmann::json parsed = nlohmann::json::parse(content);
                config = parsed.get<openkey::AppConfig>();
                config.schemaVersion = openkey::kConfigSchemaVersion;
                sanitizeUiConfig(config.ui);
                sanitizeHotkeysConfig(config.hotkeys);
                bool shouldResave = false;
                if (!config.hotkeys.customBeepFile.empty() &&
                    config.hotkeys.customBeepVietFile.empty() &&
                    config.hotkeys.customBeepEngFile.empty()) {
                    config.hotkeys.customBeepVietFile = config.hotkeys.customBeepFile;
                    config.hotkeys.customBeepEngFile = config.hotkeys.customBeepFile;
                    config.hotkeys.customBeepFile.clear();
                    shouldResave = true;
                }
                for (auto it = config.smartSwitch.apps.begin(); it != config.smartSwitch.apps.end();) {
                    if (!OpenKeyHelper::isValidSmartSwitchTarget(it->first)) {
                        it = config.smartSwitch.apps.erase(it);
                        shouldResave = true;
                    } else {
                        ++it;
                    }
                }
                if (shouldResave) {
                    shouldSaveLoadedConfig = true;
                }
                isConfigLoaded = true;
            } catch (const nlohmann::json::exception&) {
                config = openkey::AppConfig{};
            }
        }
    } else if (migrateFromLegacyRegistry()) {
        isConfigLoaded = true;
        didMigrate = true;
    }

    if (!isConfigLoaded) {
        config = openkey::AppConfig{};
        shouldSaveLoadedConfig = true;
    }

    if (!didMigrate) {
        if (fileExists(macrosPath)) {
            std::string macrosContent;
            if (readFileUtf8(macrosPath, macrosContent) && !macrosContent.empty()) {
                try {
                    nlohmann::json parsed = nlohmann::json::parse(macrosContent);
                    macros = parsed.get<openkey::MacrosFile>();
                    macros.schemaVersion = openkey::kMacrosSchemaVersion;
                } catch (const nlohmann::json::exception&) {
                    macros = openkey::MacrosFile{};
                }
            }
        } else {
            macros = openkey::MacrosFile{};
            shouldSaveLoadedMacros = true;
        }
    }

    hasLoaded = true;
    return true;
}

bool ConfigStore::peekRunAsAdmin() {
    if (!hasLoaded) {
        loadOnly();
    }
    return config.system.runAsAdmin;
}

bool ConfigStore::loadAndApply() {
    if (!hasLoaded) {
        loadOnly();
    }
    if (shouldSaveLoadedConfig) {
        enqueueCurrentConfigSnapshot();
    }
    if (shouldSaveLoadedMacros) {
        saveMacrosNow();
    }
    applyToGlobals();
    applyMacrosToEngine();
    return true;
}

void ConfigStore::applyToGlobals() {
    vLanguage = config.typing.language ? 1 : 0;
    vInputType = config.typing.inputType;
    vCodeTable = config.typing.codeTable;
    vUseModernOrthography = config.typing.modernOrthography ? 1 : 0;
    vFreeMark = config.typing.freeMark ? 1 : 0;
    vCheckSpelling = config.typing.checkSpelling ? 1 : 0;
    vRestoreIfWrongSpelling = config.typing.restoreIfWrongSpelling ? 1 : 0;
    vAllowConsonantZFWJ = config.typing.allowConsonantZFWJ ? 1 : 0;
    vTempOffSpelling = config.typing.tempOffSpelling ? 1 : 0;
    vTempOffOpenKey = config.typing.tempOffOpenKey ? 1 : 0;
    vUpperCaseFirstChar = config.typing.upperCaseFirstChar ? 1 : 0;
    vQuickTelex = config.typing.quickTelex ? 1 : 0;
    vQuickStartConsonant = config.typing.quickStartConsonant ? 1 : 0;
    vQuickEndConsonant = config.typing.quickEndConsonant ? 1 : 0;

    vUseMacro = config.macro.enabled ? 1 : 0;
    vUseMacroInEnglishMode = config.macro.useInEnglishMode ? 1 : 0;
    vAutoCapsMacro = config.macro.autoCaps ? 1 : 0;

    vFixRecommendBrowser = config.compatibility.fixRecommendBrowser ? 1 : 0;
    vFixChromiumBrowser = config.compatibility.fixChromiumBrowser ? 1 : 0;
    vChromiumApps = config.compatibility.chromiumApps;
    vSupportMetroApp = config.compatibility.supportMetroApp ? 1 : 0;
    vSendKeyStepByStep = config.compatibility.sendKeyStepByStep ? 1 : 0;
    vRestoreClipboard = config.compatibility.restoreClipboard ? 1 : 0;

    vSwitchKeyStatus = encodeHotkey(config.hotkeys.switchLanguage);
    openkey::HotkeyConfig convertHk = config.hotkeys.quickConvert;
    convertHk.beep = false;
    if (!convertHk.ctrl && !convertHk.shift && !convertHk.alt && !convertHk.win && convertHk.keyCode == openkey::kEmptyHotkeyKeyCode) {
        convertToolHotKey = static_cast<int>(kEmptyHotkeyValue);
    } else {
        convertToolHotKey = encodeHotkey(convertHk);
    }

    vUseGrayIcon = config.ui.grayTrayIcon ? 1 : 0;
    vShowOnStartUp = config.ui.showOnStartup ? 1 : 0;

    vRunWithWindows = config.system.runWithWindows ? 1 : 0;
    vRunAsAdmin = config.system.runAsAdmin ? 1 : 0;

    vUseSmartSwitchKey = config.smartSwitch.enabled ? 1 : 0;
    vRememberCode = config.smartSwitch.rememberCodeTable ? 1 : 0;
    shouldAutoLearnApp = config.smartSwitch.shouldAutoLearn;

    std::map<std::string, Int8> apps;
    for (const auto& entry : config.smartSwitch.apps) {
        int val = (entry.second.language ? 1 : 0) | ((entry.second.codeTable & 0x7F) << 1);
        apps[entry.first] = static_cast<Int8>(val);
    }
    setSmartSwitchApps(apps);
    syncSmartSwitchConfiguration();

    convertToolFromCode = static_cast<Uint8>(config.convertTool.fromCode);
    convertToolToCode = static_cast<Uint8>(config.convertTool.toCode);
    applyCaseModeToGlobals(config.convertTool.caseMode);
    convertToolRemoveMark = config.convertTool.removeMark;
    convertToolDontAlertWhenCompleted = config.convertTool.dontAlert;

    vSetCheckSpelling();
    onTableCodeChange();

    if (config.hotkeys.switchLanguage.beep) {
        MediaStore::getInstance().preloadBeepSounds(
            config.hotkeys.customBeepVietFile,
            config.hotkeys.customBeepEngFile
        );
    }

    bool isRunWithWindows = vRunWithWindows != 0;
    bool isRunAsAdmin = vRunAsAdmin != 0;
    bool shouldUpdateStartup = !hasAppliedStartup ||
        lastRunWithWindows != isRunWithWindows ||
        lastRunAsAdmin != isRunAsAdmin;
    hasAppliedStartup = true;
    lastRunWithWindows = isRunWithWindows;
    lastRunAsAdmin = isRunAsAdmin;
    if (shouldUpdateStartup) {
        enqueueStartupSync(isRunWithWindows, isRunAsAdmin);
    }
}

void ConfigStore::applyMacrosToEngine() {
    clearAllMacro();
    for (const auto& item : macros.items) {
        if (!item.key.empty()) {
            addMacro(item.key, item.value);
        }
    }
}

void ConfigStore::captureFromGlobals() {
    config.schemaVersion = openkey::kConfigSchemaVersion;

    config.typing.language = vLanguage ? 1 : 0;
    config.typing.inputType = vInputType;
    config.typing.codeTable = vCodeTable;
    config.typing.modernOrthography = vUseModernOrthography != 0;
    config.typing.freeMark = vFreeMark != 0;
    config.typing.checkSpelling = vCheckSpelling != 0;
    config.typing.restoreIfWrongSpelling = vRestoreIfWrongSpelling != 0;
    config.typing.allowConsonantZFWJ = vAllowConsonantZFWJ != 0;
    config.typing.tempOffSpelling = vTempOffSpelling != 0;
    config.typing.tempOffOpenKey = vTempOffOpenKey != 0;
    config.typing.upperCaseFirstChar = vUpperCaseFirstChar != 0;
    config.typing.quickTelex = vQuickTelex != 0;
    config.typing.quickStartConsonant = vQuickStartConsonant != 0;
    config.typing.quickEndConsonant = vQuickEndConsonant != 0;

    config.macro.enabled = vUseMacro != 0;
    config.macro.useInEnglishMode = vUseMacroInEnglishMode != 0;
    config.macro.autoCaps = vAutoCapsMacro != 0;

    config.compatibility.fixRecommendBrowser = vFixRecommendBrowser != 0;
    config.compatibility.fixChromiumBrowser = vFixChromiumBrowser != 0;
    config.compatibility.chromiumApps = vChromiumApps;
    config.compatibility.supportMetroApp = vSupportMetroApp != 0;
    config.compatibility.sendKeyStepByStep = vSendKeyStepByStep != 0;
    config.compatibility.restoreClipboard = vRestoreClipboard != 0;

    config.hotkeys.switchLanguage = decodeHotkey(vSwitchKeyStatus);
    config.hotkeys.quickConvert = decodeHotkey(convertToolHotKey);
    config.hotkeys.quickConvert.beep = false;

    config.ui.grayTrayIcon = vUseGrayIcon != 0;
    config.ui.showOnStartup = vShowOnStartUp != 0;

    config.system.runWithWindows = vRunWithWindows != 0;
    config.system.runAsAdmin = vRunAsAdmin != 0;

    config.smartSwitch.enabled = vUseSmartSwitchKey != 0;
    config.smartSwitch.rememberCodeTable = vRememberCode != 0;
    config.smartSwitch.shouldAutoLearn = shouldAutoLearnApp;
    captureSmartSwitchFromEngine();

    config.convertTool.fromCode = convertToolFromCode;
    config.convertTool.toCode = convertToolToCode;
    config.convertTool.caseMode = resolveCaseModeFromGlobals();
    config.convertTool.removeMark = convertToolRemoveMark;
    config.convertTool.dontAlert = convertToolDontAlertWhenCompleted;
}

void ConfigStore::captureSmartSwitchFromEngine() {
    std::map<std::string, Int8> apps;
    getAllSmartSwitchApps(apps);
    config.smartSwitch.apps.clear();
    for (const auto& entry : apps) {
        if (!OpenKeyHelper::isValidSmartSwitchTarget(entry.first)) {
            continue;
        }
        unsigned char rawVal = static_cast<unsigned char>(entry.second);
        openkey::SmartSwitchEntry parsed;
        parsed.language = rawVal & 0x01;
        parsed.codeTable = (rawVal >> 1) & 0x7F;
        config.smartSwitch.apps[entry.first] = parsed;
    }
}

const openkey::AppConfig& ConfigStore::getConfig() const {
    return config;
}

const openkey::MacrosFile& ConfigStore::getMacros() const {
    return macros;
}

const std::wstring& ConfigStore::getDataDir() const {
    return dataDir;
}

bool ConfigStore::isPortableMode() const {
    return isPortable;
}

void ConfigStore::syncRuntimeInputState() {
    int nextLang = vLanguage ? 1 : 0;
    if (config.typing.language != nextLang || config.typing.codeTable != vCodeTable) {
        config.typing.language = nextLang;
        config.typing.codeTable = vCodeTable;
        hasDirtyRuntimeState = true;
    }
}

void ConfigStore::commitDeferredSaveAsync(bool shouldFlushRuntimeState) {
    if (smartSwitchTimerId != 0) {
        KillTimer(nullptr, smartSwitchTimerId);
        smartSwitchTimerId = 0;
        activeTimerId = 0;
    }
    if (hasPendingSmartSwitchSave || (shouldFlushRuntimeState && hasDirtyRuntimeState)) {
        hasPendingSmartSwitchSave = false;
        hasDirtyRuntimeState = false;
        captureFromGlobals();
        enqueueCurrentConfigSnapshot();
    }
}

void ConfigStore::enqueueCurrentConfigSnapshot() {
    resolvePaths();
    shouldSaveLoadedConfig = false;
    hasDirtyRuntimeState = false;
    nlohmann::json serialized = config;
    enqueueConfigSnapshot(configPath, serialized.dump(2) + "\n");
}

void ConfigStore::enqueueConfigSnapshot(std::wstring targetPath, std::string snapshot) {
    {
        std::lock_guard<std::mutex> lock(writerMutex);
        if (!isWriterStopping) {
            if (!writerThread.joinable()) {
                writerThread = std::thread(&ConfigStore::runWriterLoop, this);
            }
            pendingWritePath = std::move(targetPath);
            pendingSnapshot = std::move(snapshot);
            ++queuedGeneration;
            writerWakeCv.notify_one();
            return;
        }
    }
    atomicWriteFile(targetPath, snapshot);
}

void ConfigStore::enqueueStartupSync(bool shouldRunWithWindows, bool shouldRunAsAdmin) {
    {
        std::lock_guard<std::mutex> lock(writerMutex);
        if (!isWriterStopping) {
            if (!writerThread.joinable()) {
                writerThread = std::thread(&ConfigStore::runWriterLoop, this);
            }
            hasPendingStartupSync = true;
            pendingStartupRunWithWindows = shouldRunWithWindows;
            pendingStartupRunAsAdmin = shouldRunAsAdmin;
            ++queuedGeneration;
            writerWakeCv.notify_one();
            return;
        }
    }
    OpenKeyHelper::syncRunOnStartup(shouldRunWithWindows, shouldRunAsAdmin);
}

void ConfigStore::runWriterLoop() {
    while (true) {
        uint64_t targetGen = 0;
        std::wstring targetPath;
        std::string snapshot;
        bool shouldSyncStartup = false;
        bool targetRunWithWindows = false;
        bool targetRunAsAdmin = false;
        {
            std::unique_lock<std::mutex> lock(writerMutex);
            writerWakeCv.wait(lock, [this]() {
                return isWriterStopping || completedGeneration < queuedGeneration;
            });
            if (completedGeneration >= queuedGeneration && isWriterStopping) {
                break;
            }
            targetGen = queuedGeneration;
            targetPath = pendingWritePath;
            snapshot = std::move(pendingSnapshot);
            pendingSnapshot.clear();
            shouldSyncStartup = hasPendingStartupSync;
            targetRunWithWindows = pendingStartupRunWithWindows;
            targetRunAsAdmin = pendingStartupRunAsAdmin;
            hasPendingStartupSync = false;
        }

        if (!snapshot.empty() && !targetPath.empty()) {
            atomicWriteFile(targetPath, snapshot);
        }
        if (shouldSyncStartup) {
            OpenKeyHelper::syncRunOnStartup(targetRunWithWindows, targetRunAsAdmin);
        }

        {
            std::lock_guard<std::mutex> lock(writerMutex);
            completedGeneration = targetGen;
            writerDoneCv.notify_all();
            if (isWriterStopping && completedGeneration >= queuedGeneration) {
                break;
            }
        }
    }
}

bool ConfigStore::saveConfigNow() {
    enqueueCurrentConfigSnapshot();
    flush();
    return true;
}

bool ConfigStore::saveMacrosNow() {
    resolvePaths();
    shouldSaveLoadedMacros = false;
    macros.schemaVersion = openkey::kMacrosSchemaVersion;
    nlohmann::json serialized = macros;
    return atomicWriteFile(macrosPath, serialized.dump(2) + "\n");
}

void ConfigStore::scheduleDeferredSave() {
    captureFromGlobals();
    hasPendingSmartSwitchSave = true;
    activeStoreForTimer = this;
    if (smartSwitchTimerId != 0) {
        KillTimer(nullptr, smartSwitchTimerId);
    }
    smartSwitchTimerId = SetTimer(nullptr, 0, kSmartSwitchDebounceMs, &ConfigStore::onDeferredSaveTimer);
    activeTimerId = smartSwitchTimerId;
}

void ConfigStore::scheduleSaveSmartSwitch() {
    scheduleDeferredSave();
}

void ConfigStore::flush() {
    commitDeferredSaveAsync(true);
    std::unique_lock<std::mutex> lock(writerMutex);
    uint64_t waitGen = queuedGeneration;
    if (writerThread.joinable() && completedGeneration < waitGen) {
        writerDoneCv.wait(lock, [this, waitGen]() {
            return completedGeneration >= waitGen;
        });
    }
}

void ConfigStore::flushPendingSaves() {
    flush();
}

void ConfigStore::shutdown() {
    flush();
    std::thread workerToJoin;
    {
        std::lock_guard<std::mutex> lock(writerMutex);
        if (writerThread.joinable()) {
            isWriterStopping = true;
            writerWakeCv.notify_all();
            workerToJoin = std::move(writerThread);
        }
    }
    if (workerToJoin.joinable()) {
        workerToJoin.join();
    }
}

void ConfigStore::syncFromGlobalsAndSave() {
    if (smartSwitchTimerId != 0) {
        KillTimer(nullptr, smartSwitchTimerId);
        smartSwitchTimerId = 0;
        activeTimerId = 0;
    }
    hasPendingSmartSwitchSave = false;
    captureFromGlobals();
    enqueueCurrentConfigSnapshot();
}

void ConfigStore::syncMacrosFromEngineAndSave() {
    std::vector<std::vector<Uint32>> keys;
    std::vector<std::string> texts;
    std::vector<std::string> contents;
    getAllMacro(keys, texts, contents);
    macros.items.clear();
    macros.items.reserve(texts.size());
    for (size_t i = 0; i < texts.size(); ++i) {
        macros.items.push_back(openkey::MacroEntry{ texts[i], contents[i] });
    }
    saveMacrosNow();
}

void ConfigStore::applyConfigAndSave(const openkey::AppConfig& nextConfig) {
    if (smartSwitchTimerId != 0) {
        KillTimer(nullptr, smartSwitchTimerId);
        smartSwitchTimerId = 0;
        activeTimerId = 0;
    }
    hasPendingSmartSwitchSave = false;
    config = nextConfig;
    config.schemaVersion = openkey::kConfigSchemaVersion;
    sanitizeUiConfig(config.ui);
    sanitizeHotkeysConfig(config.hotkeys);
    applyToGlobals();
    enqueueCurrentConfigSnapshot();
}

bool ConfigStore::patchConfig(const nlohmann::json& patch) {
    if (!patch.is_object()) {
        return false;
    }
    try {
        nlohmann::json current = config;
        deepMergeJson(current, patch);
        openkey::AppConfig nextConfig = current.get<openkey::AppConfig>();
        applyConfigAndSave(nextConfig);
        return true;
    } catch (const nlohmann::json::exception&) {
        return false;
    }
}

void ConfigStore::resetDefaultsAndSave() {
    resolvePaths();
    MediaStore::getInstance().clearAllMedia();
    config = openkey::AppConfig{};
    applyToGlobals();
    enqueueCurrentConfigSnapshot();
}

bool ConfigStore::setBeepSoundFromFile(const std::wstring& srcPath, bool isVietnamese, std::string& outError) {
    resolvePaths();
    std::string savedName;
    if (!MediaStore::getInstance().saveBeepSound(srcPath, isVietnamese, savedName, outError)) {
        return false;
    }
    if (isVietnamese) {
        config.hotkeys.customBeepVietFile = savedName;
    } else {
        config.hotkeys.customBeepEngFile = savedName;
    }
    config.hotkeys.customBeepFile.clear();
    enqueueCurrentConfigSnapshot();
    return true;
}

void ConfigStore::clearBeepSound(bool isVietnamese) {
    resolvePaths();
    MediaStore::getInstance().clearBeepSound(isVietnamese);
    if (isVietnamese) {
        config.hotkeys.customBeepVietFile.clear();
    } else {
        config.hotkeys.customBeepEngFile.clear();
    }
    config.hotkeys.customBeepFile.clear();
    enqueueCurrentConfigSnapshot();
}

void ConfigStore::playSwitchSound(bool isVietnamese) const {
    const std::string& targetFile = isVietnamese
        ? config.hotkeys.customBeepVietFile
        : config.hotkeys.customBeepEngFile;
    MediaStore::getInstance().playSoundFile(targetFile, config.hotkeys.beepVolume, isVietnamese);
}

bool ConfigStore::setBackgroundImageFromFile(const std::wstring& srcPath, std::string& outError) {
    resolvePaths();
    std::string savedName;
    if (!MediaStore::getInstance().saveBackgroundImage(srcPath, savedName, outError)) {
        return false;
    }
    config.ui.backgroundImage = savedName;
    enqueueCurrentConfigSnapshot();
    return true;
}

void ConfigStore::clearBackgroundImage() {
    resolvePaths();
    MediaStore::getInstance().clearBackgroundImage();
    config.ui.backgroundImage.clear();
    enqueueCurrentConfigSnapshot();
}
