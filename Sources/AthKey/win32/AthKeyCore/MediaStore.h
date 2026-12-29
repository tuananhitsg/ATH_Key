#pragma once

#include <memory>
#include <string>

class MediaStore {
public:
    static MediaStore& getInstance();

    void setMediaDir(const std::wstring& dir);
    void preloadBeepSounds(const std::string& vietFileName, const std::string& engFileName);
    bool saveBeepSound(const std::wstring& srcPath, bool isVietnamese, std::string& outFileName, std::string& outError);
    void clearBeepSound(bool isVietnamese);
    void playSoundFile(const std::string& fileName, int volumePercent, bool isVietnamese = true);
    bool saveBackgroundImage(const std::wstring& srcPath, std::string& outFileName, std::string& outError);
    void clearBackgroundImage();
    void clearAllMedia();
    void shutdown();

private:
    struct AudioEngine;

    MediaStore();
    ~MediaStore();

    std::wstring mediaDir;
    std::unique_ptr<AudioEngine> engine;
};
