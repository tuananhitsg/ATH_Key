#include "MediaStore.h"

#include "../AthKey/AthKey/stdafx.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <mmsystem.h>
#include <shlobj.h>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace {

constexpr LONGLONG kMaxAudioFileBytes = 5LL * 1024 * 1024;
constexpr LONGLONG kMaxImageFileBytes = 15LL * 1024 * 1024;
constexpr wchar_t kBeepPrefix[] = L"switch-sound-";
constexpr wchar_t kBeepVietPrefix[] = L"switch-sound-viet-";
constexpr wchar_t kBeepEngPrefix[] = L"switch-sound-eng-";
constexpr wchar_t kBackgroundPrefix[] = L"background-";
constexpr wchar_t kMciAlias[] = L"athkey_beep";

bool directoryExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool fileExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring getLowerExtension(const std::wstring& path) {
    size_t dotPos = path.find_last_of(L'.');
    size_t slashPos = path.find_last_of(L"\\/");
    if (dotPos == std::wstring::npos || (slashPos != std::wstring::npos && dotPos < slashPos)) {
        return L"";
    }
    std::wstring ext = path.substr(dotPos);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return ext;
}

bool isSafeMediaFileName(const std::string& name) {
    if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
        return false;
    }
    return name.find("..") == std::string::npos;
}

void deleteMediaByPrefix(const std::wstring& dir, const wchar_t* prefix, const std::wstring& keepFileName = L"") {
    if (dir.empty() || !directoryExists(dir)) {
        return;
    }
    std::wstring pattern = dir + L"\\" + prefix + L"*";
    WIN32_FIND_DATAW fd{};
    HANDLE findHandle = FindFirstFileW(pattern.c_str(), &fd);
    if (findHandle == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            if (!keepFileName.empty() && _wcsicmp(fd.cFileName, keepFileName.c_str()) == 0) {
                continue;
            }
            std::wstring target = dir + L"\\" + fd.cFileName;
            DeleteFileW(target.c_str());
        }
    } while (FindNextFileW(findHandle, &fd));
    FindClose(findHandle);
}

bool getFileSizeBytes(const std::wstring& path, LONGLONG& outSize) {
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
    LARGE_INTEGER size{};
    bool isOk = GetFileSizeEx(file, &size) != FALSE;
    CloseHandle(file);
    if (!isOk) {
        return false;
    }
    outSize = size.QuadPart;
    return true;
}

bool hasValidMagicBytes(const std::wstring& path, const std::wstring& ext) {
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
    std::array<unsigned char, 16> header{};
    DWORD bytesRead = 0;
    BOOL readOk = ReadFile(file, header.data(), static_cast<DWORD>(header.size()), &bytesRead, nullptr);
    CloseHandle(file);
    if (!readOk || bytesRead == 0) {
        return false;
    }

    if (ext == L".wav") {
        return bytesRead >= 12 &&
            std::memcmp(header.data(), "RIFF", 4) == 0 &&
            std::memcmp(header.data() + 8, "WAVE", 4) == 0;
    }
    if (ext == L".mp3") {
        bool hasId3 = bytesRead >= 3 &&
            header[0] == 'I' && header[1] == 'D' && header[2] == '3';
        bool hasFrameSync = bytesRead >= 2 &&
            header[0] == 0xFF &&
            (header[1] & 0xE0) == 0xE0 &&
            (header[1] & 0x18) != 0x08 &&
            (header[1] & 0x06) != 0x00;
        return hasId3 || hasFrameSync;
    }
    if (ext == L".png") {
        static constexpr unsigned char kPngSig[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
        return bytesRead >= 8 && std::memcmp(header.data(), kPngSig, sizeof(kPngSig)) == 0;
    }
    if (ext == L".jpg" || ext == L".jpeg") {
        return bytesRead >= 3 && header[0] == 0xFF && header[1] == 0xD8 && header[2] == 0xFF;
    }
    if (ext == L".webp") {
        return bytesRead >= 12 &&
            std::memcmp(header.data(), "RIFF", 4) == 0 &&
            std::memcmp(header.data() + 8, "WEBP", 4) == 0;
    }
    if (ext == L".bmp") {
        return bytesRead >= 2 && header[0] == 'B' && header[1] == 'M';
    }
    return false;
}

std::wstring buildUniqueTimestamp() {
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER ui{};
    ui.LowPart = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;
    return std::to_wstring(ui.QuadPart);
}

bool copyValidatedMedia(
    const std::wstring& srcPath,
    const std::wstring& mediaDir,
    const wchar_t* prefix,
    const std::vector<std::wstring>& allowedExts,
    LONGLONG maxBytes,
    std::string& outFileName,
    std::string& outError
) {
    if (srcPath.empty() || !fileExists(srcPath)) {
        outError = "file_not_found";
        return false;
    }

    std::wstring ext = getLowerExtension(srcPath);
    bool isExtAllowed = std::find(allowedExts.begin(), allowedExts.end(), ext) != allowedExts.end();
    if (!isExtAllowed) {
        outError = "unsupported_file_type";
        return false;
    }

    LONGLONG fileBytes = 0;
    if (!getFileSizeBytes(srcPath, fileBytes) || fileBytes <= 0 || fileBytes > maxBytes) {
        outError = "file_too_large";
        return false;
    }

    if (!hasValidMagicBytes(srcPath, ext)) {
        outError = "invalid_file_content";
        return false;
    }

    SHCreateDirectoryExW(nullptr, mediaDir.c_str(), nullptr);
    std::wstring nextName = std::wstring(prefix) + buildUniqueTimestamp() + ext;
    std::wstring dstPath = mediaDir + L"\\" + nextName;
    if (!CopyFileW(srcPath.c_str(), dstPath.c_str(), FALSE)) {
        outError = "copy_failed";
        return false;
    }

    deleteMediaByPrefix(mediaDir, prefix, nextName);
    outFileName = wideStringToUtf8(nextName);
    return true;
}

void closeMciAlias() {
    std::wstring closeCmd = std::wstring(L"close ") + kMciAlias;
    mciSendStringW(closeCmd.c_str(), nullptr, 0, nullptr);
}

bool readBinaryFile(const std::wstring& path, LONGLONG maxBytes, std::vector<BYTE>& outBytes) {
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
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > maxBytes) {
        CloseHandle(file);
        return false;
    }
    outBytes.resize(static_cast<size_t>(fileSize.QuadPart));
    DWORD totalRead = 0;
    while (totalRead < outBytes.size()) {
        DWORD chunkRead = 0;
        if (!ReadFile(file, outBytes.data() + totalRead, static_cast<DWORD>(outBytes.size() - totalRead), &chunkRead, nullptr)) {
            CloseHandle(file);
            outBytes.clear();
            return false;
        }
        if (chunkRead == 0) {
            break;
        }
        totalRead += chunkRead;
    }
    outBytes.resize(totalRead);
    CloseHandle(file);
    return !outBytes.empty();
}

uint16_t readLe16(const BYTE* data) {
    return static_cast<uint16_t>(data[0]) | (static_cast<uint16_t>(data[1]) << 8);
}

uint32_t readLe32(const BYTE* data) {
    return static_cast<uint32_t>(data[0]) |
        (static_cast<uint32_t>(data[1]) << 8) |
        (static_cast<uint32_t>(data[2]) << 16) |
        (static_cast<uint32_t>(data[3]) << 24);
}

bool scalePcmWavInPlace(std::vector<BYTE>& wavBytes, int volumePercent) {
    if (wavBytes.size() < 44) {
        return false;
    }
    if (std::memcmp(wavBytes.data(), "RIFF", 4) != 0 || std::memcmp(wavBytes.data() + 8, "WAVE", 4) != 0) {
        return false;
    }

    uint16_t audioFormat = 0;
    uint16_t bitsPerSample = 0;
    size_t dataOffset = 0;
    size_t dataSize = 0;
    size_t offset = 12;

    while (offset + 8 <= wavBytes.size()) {
        const BYTE* chunkHeader = wavBytes.data() + offset;
        uint32_t chunkSize = readLe32(chunkHeader + 4);
        size_t payloadOffset = offset + 8;
        if (payloadOffset + chunkSize > wavBytes.size()) {
            break;
        }
        if (std::memcmp(chunkHeader, "fmt ", 4) == 0 && chunkSize >= 16) {
            audioFormat = readLe16(wavBytes.data() + payloadOffset);
            bitsPerSample = readLe16(wavBytes.data() + payloadOffset + 14);
        } else if (std::memcmp(chunkHeader, "data", 4) == 0) {
            dataOffset = payloadOffset;
            dataSize = chunkSize;
        }
        offset = payloadOffset + chunkSize + (chunkSize & 1u);
    }

    if (audioFormat != 1 || dataOffset == 0 || dataSize == 0) {
        return false;
    }

    float gain = static_cast<float>(volumePercent) / 100.0f;
    if (bitsPerSample == 16) {
        size_t sampleCount = dataSize / 2;
        for (size_t i = 0; i < sampleCount; ++i) {
            BYTE* ptr = wavBytes.data() + dataOffset + i * 2;
            int16_t sample = static_cast<int16_t>(readLe16(ptr));
            int scaled = static_cast<int>(static_cast<float>(sample) * gain);
            scaled = (std::max)(-32768, (std::min)(32767, scaled));
            uint16_t outVal = static_cast<uint16_t>(static_cast<int16_t>(scaled));
            ptr[0] = static_cast<BYTE>(outVal & 0xFFu);
            ptr[1] = static_cast<BYTE>((outVal >> 8) & 0xFFu);
        }
        return true;
    }
    if (bitsPerSample == 8) {
        for (size_t i = 0; i < dataSize; ++i) {
            BYTE& sample = wavBytes[dataOffset + i];
            int centered = static_cast<int>(sample) - 128;
            int scaled = static_cast<int>(static_cast<float>(centered) * gain) + 128;
            sample = static_cast<BYTE>((std::max)(0, (std::min)(255, scaled)));
        }
        return true;
    }
    return false;
}

const wchar_t* resolveBeepPrefix(bool isVietnamese) {
    return isVietnamese ? kBeepVietPrefix : kBeepEngPrefix;
}

}

MediaStore& MediaStore::getInstance() {
    static MediaStore instance;
    return instance;
}

MediaStore::~MediaStore() {
    shutdown();
}

void MediaStore::setMediaDir(const std::wstring& dir) {
    mediaDir = dir;
}

bool MediaStore::saveBeepSound(const std::wstring& srcPath, bool isVietnamese, std::string& outFileName, std::string& outError) {
    closeMciSync();
    std::vector<std::wstring> allowed = { L".wav", L".mp3" };
    return copyValidatedMedia(srcPath, mediaDir, resolveBeepPrefix(isVietnamese), allowed, kMaxAudioFileBytes, outFileName, outError);
}

void MediaStore::clearBeepSound(bool isVietnamese) {
    closeMciSync();
    deleteMediaByPrefix(mediaDir, resolveBeepPrefix(isVietnamese));
}

void MediaStore::playSoundFile(const std::string& fileName, int volumePercent) {
    int clampedVolume = (std::max)(0, (std::min)(100, volumePercent));
    if (clampedVolume == 0) {
        return;
    }
    if (!isSafeMediaFileName(fileName) || mediaDir.empty()) {
        MessageBeep(MB_OK);
        return;
    }

    std::wstring soundPath = mediaDir + L"\\" + utf8ToWideString(fileName);
    if (!fileExists(soundPath)) {
        MessageBeep(MB_OK);
        return;
    }

    std::wstring ext = getLowerExtension(soundPath);
    if (ext == L".wav") {
        if (clampedVolume < 100) {
            std::vector<BYTE> wavBytes;
            if (readBinaryFile(soundPath, kMaxAudioFileBytes, wavBytes) && scalePcmWavInPlace(wavBytes, clampedVolume)) {
                std::lock_guard<std::mutex> lock(wavMutex);
                PlaySoundW(nullptr, nullptr, 0);
                activeWavBuffer = std::move(wavBytes);
                if (!PlaySoundW(reinterpret_cast<LPCWSTR>(activeWavBuffer.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) {
                    activeWavBuffer.clear();
                    MessageBeep(MB_OK);
                }
                return;
            }
        }
        if (!PlaySoundW(soundPath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT)) {
            MessageBeep(MB_OK);
        }
        return;
    }

    if (ext == L".mp3") {
        std::lock_guard<std::mutex> lock(audioMutex);
        if (isStopping) {
            return;
        }
        ensureAudioWorkerLocked();
        pendingMp3Path = soundPath;
        pendingMp3Volume = clampedVolume;
        hasPendingMp3 = true;
        audioCv.notify_one();
        return;
    }

    MessageBeep(MB_OK);
}

bool MediaStore::saveBackgroundImage(const std::wstring& srcPath, std::string& outFileName, std::string& outError) {
    std::vector<std::wstring> allowed = { L".png", L".jpg", L".jpeg", L".webp", L".bmp" };
    return copyValidatedMedia(srcPath, mediaDir, kBackgroundPrefix, allowed, kMaxImageFileBytes, outFileName, outError);
}

void MediaStore::clearBackgroundImage() {
    deleteMediaByPrefix(mediaDir, kBackgroundPrefix);
}

void MediaStore::clearAllMedia() {
    closeMciSync();
    deleteMediaByPrefix(mediaDir, kBeepPrefix);
    deleteMediaByPrefix(mediaDir, kBackgroundPrefix);
}

void MediaStore::ensureAudioWorkerLocked() {
    if (!audioWorker.joinable()) {
        isStopping = false;
        audioWorker = std::thread(&MediaStore::runAudioWorker, this);
    }
}

void MediaStore::closeMciSync() {
    {
        std::lock_guard<std::mutex> lock(wavMutex);
        PlaySoundW(nullptr, nullptr, 0);
        activeWavBuffer.clear();
    }
    std::unique_lock<std::mutex> lock(audioMutex);
    if (!audioWorker.joinable() || audioWorker.get_id() == std::this_thread::get_id()) {
        return;
    }
    shouldCloseMci = true;
    hasPendingMp3 = false;
    pendingMp3Path.clear();
    audioCv.notify_one();
    closeCv.wait(lock, [this]() {
        return !shouldCloseMci || isStopping;
    });
}

void MediaStore::runAudioWorker() {
    while (true) {
        std::wstring nextPath;
        int nextVolume = 80;
        {
            std::unique_lock<std::mutex> lock(audioMutex);
            audioCv.wait(lock, [this]() {
                return isStopping || shouldCloseMci || hasPendingMp3;
            });
            if (shouldCloseMci) {
                lock.unlock();
                closeMciAlias();
                lock.lock();
                shouldCloseMci = false;
                closeCv.notify_all();
                continue;
            }
            if (isStopping) {
                break;
            }
            nextPath = std::move(pendingMp3Path);
            nextVolume = pendingMp3Volume;
            pendingMp3Path.clear();
            hasPendingMp3 = false;
        }

        closeMciAlias();
        std::wstring openCmd = L"open \"" + nextPath + L"\" type mpegvideo alias " + kMciAlias;
        if (mciSendStringW(openCmd.c_str(), nullptr, 0, nullptr) != 0) {
            MessageBeep(MB_OK);
            continue;
        }
        int mciVolume = (std::max)(0, (std::min)(1000, nextVolume * 10));
        std::wstring volumeCmd = std::wstring(L"setaudio ") + kMciAlias + L" volume to " + std::to_wstring(mciVolume);
        mciSendStringW(volumeCmd.c_str(), nullptr, 0, nullptr);
        std::wstring playCmd = std::wstring(L"play ") + kMciAlias + L" from 0";
        if (mciSendStringW(playCmd.c_str(), nullptr, 0, nullptr) != 0) {
            MessageBeep(MB_OK);
        }
    }
    closeMciAlias();
}

void MediaStore::shutdown() {
    {
        std::lock_guard<std::mutex> lock(wavMutex);
        PlaySoundW(nullptr, nullptr, 0);
        activeWavBuffer.clear();
    }
    std::thread workerToJoin;
    {
        std::lock_guard<std::mutex> lock(audioMutex);
        if (!audioWorker.joinable() || audioWorker.get_id() == std::this_thread::get_id()) {
            return;
        }
        isStopping = true;
        hasPendingMp3 = false;
        pendingMp3Path.clear();
        audioCv.notify_all();
        workerToJoin = std::move(audioWorker);
    }
    if (workerToJoin.joinable()) {
        workerToJoin.join();
    }
}
