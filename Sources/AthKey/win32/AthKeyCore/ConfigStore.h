#pragma once

#include <string>
#include <windows.h>

#include "../shared/ConfigSchema.h"

class ConfigStore {
public:
    static ConfigStore& getInstance();

    bool loadAndApply();
    bool peekRunAsAdmin();

    const openkey::AppConfig& getConfig() const;
    const openkey::MacrosFile& getMacros() const;
    const std::wstring& getDataDir() const;
    bool isPortableMode() const;

    bool saveConfigNow();
    bool saveMacrosNow();
    void scheduleDeferredSave();
    void scheduleSaveSmartSwitch();
    void flushPendingSaves();

    void syncFromGlobalsAndSave();
    void syncMacrosFromEngineAndSave();
    void applyConfigAndSave(const openkey::AppConfig& nextConfig);
    bool patchConfig(const nlohmann::json& patch);
    void resetDefaultsAndSave();

    bool setBeepSoundFromFile(const std::wstring& srcPath, bool isVietnamese, std::string& outError);
    void clearBeepSound(bool isVietnamese);
    void playSwitchSound(bool isVietnamese) const;

    bool setBackgroundImageFromFile(const std::wstring& srcPath, std::string& outError);
    void clearBackgroundImage();

    static int encodeHotkey(const openkey::HotkeyConfig& hk);
    static openkey::HotkeyConfig decodeHotkey(int status);

private:
    ConfigStore() = default;

    void resolvePaths();
    bool loadOnly();
    bool migrateFromLegacyRegistry();
    void applyToGlobals();
    void applyMacrosToEngine();
    void captureFromGlobals();
    void captureSmartSwitchFromEngine();

    openkey::AppConfig config;
    openkey::MacrosFile macros;
    std::wstring dataDir;
    std::wstring mediaDir;
    std::wstring configPath;
    std::wstring macrosPath;
    bool isPortable = false;
    bool hasResolvedPaths = false;
    bool hasLoaded = false;
    bool hasPendingSmartSwitchSave = false;
    UINT_PTR smartSwitchTimerId = 0;
    bool hasAppliedStartup = false;
    bool lastRunWithWindows = false;
    bool lastRunAsAdmin = false;
};
