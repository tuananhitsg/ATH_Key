#pragma once

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>

class MediaStore {
public:
    static MediaStore& getInstance();

    void setMediaDir(const std::wstring& dir);
    bool saveBeepSound(const std::wstring& srcPath, bool isVietnamese, std::string& outFileName, std::string& outError);
    void clearBeepSound(bool isVietnamese);
    void playSoundFile(const std::string& fileName, int volumePercent);
    bool saveBackgroundImage(const std::wstring& srcPath, std::string& outFileName, std::string& outError);
    void clearBackgroundImage();
    void clearAllMedia();
    void shutdown();

private:
    MediaStore() = default;
    ~MediaStore();

    void ensureAudioWorkerLocked();
    void closeMciSync();
    void runAudioWorker();

    std::wstring mediaDir;
    std::mutex audioMutex;
    std::condition_variable audioCv;
    std::condition_variable closeCv;
    std::thread audioWorker;
    std::wstring pendingMp3Path;
    int pendingMp3Volume = 80;
    bool hasPendingMp3 = false;
    bool shouldCloseMci = false;
    bool isStopping = false;

    std::mutex wavMutex;
    std::vector<BYTE> activeWavBuffer;
};
