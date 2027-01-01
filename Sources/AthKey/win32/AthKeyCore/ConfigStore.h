#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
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
    void syncRuntimeInputState();
    void flush();
    void flushPendingSaves();
    void shutdown();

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
    ~ConfigStore();

    static VOID CALLBACK onDeferredSaveTimer(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime);

    void resolvePaths();
    bool loadOnly();
    bool migrateFromLegacyRegistry();
    void applyToGlobals();
    void applyMacrosToEngine();
    void captureFromGlobals();
    void captureSmartSwitchFromEngine();
    void commitDeferredSaveAsync(bool shouldFlushRuntimeState = false);
    void enqueueCurrentConfigSnapshot();
    void enqueueConfigSnapshot(std::wstring targetPath, std::string snapshot);
    void enqueueStartupSync(bool shouldRunWithWindows, bool shouldRunAsAdmin);
    void runWriterLoop();

    openkey::AppConfig config;
    openkey::MacrosFile macros;
    std::wstring dataDir;
    std::wstring mediaDir;
    std::wstring configPath;
    std::wstring macrosPath;
    bool isPortable = false;
    bool hasResolvedPaths = false;
    bool hasLoaded = false;
    bool shouldSaveLoadedConfig = false;
    bool shouldSaveLoadedMacros = false;
    bool hasPendingSmartSwitchSave = false;
    bool hasDirtyRuntimeState = false;
    UINT_PTR smartSwitchTimerId = 0;
    bool hasAppliedStartup = false;
    bool lastRunWithWindows = false;
    bool lastRunAsAdmin = false;
    std::mutex writerMutex;
    std::condition_variable writerWakeCv;
    std::condition_variable writerDoneCv;
    std::thread writerThread;
    std::wstring pendingWritePath;
    std::string pendingSnapshot;
    bool hasPendingStartupSync = false;
    bool pendingStartupRunWithWindows = false;
    bool pendingStartupRunAsAdmin = false;
    uint64_t queuedGeneration = 0;
    uint64_t completedGeneration = 0;
    bool isWriterStopping = false;
};
