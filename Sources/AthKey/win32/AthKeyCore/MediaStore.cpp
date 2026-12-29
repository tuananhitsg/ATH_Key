#include "MediaStore.h"

#include "../AthKey/AthKey/stdafx.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <mutex>
#include <shlobj.h>
#include <thread>
#include <vector>

#pragma warning(push, 0)
#define STB_VORBIS_HEADER_ONLY
#include "../third_party/miniaudio/stb_vorbis.c"

#define MA_NO_ENCODING
#define MA_NO_FLAC
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_WASAPI
#define MA_ENABLE_DSOUND
#define MA_ENABLE_WINMM
#define MINIAUDIO_IMPLEMENTATION
#include "../third_party/miniaudio/miniaudio.h"

#undef STB_VORBIS_HEADER_ONLY
#include "../third_party/miniaudio/stb_vorbis.c"
#pragma warning(pop)

namespace {

constexpr LONGLONG kMaxAudioFileBytes = 5LL * 1024 * 1024;
constexpr LONGLONG kMaxImageFileBytes = 15LL * 1024 * 1024;
constexpr uint32_t kOutputSampleRate = 48000;
constexpr uint32_t kOutputChannels = 2;
constexpr uint64_t kMaxCachedFrames = static_cast<uint64_t>(kOutputSampleRate) * 15;
constexpr uint64_t kDecodeChunkFrames = 4096;
constexpr uint64_t kTruncateFadeFrames = 960;
constexpr ULONGLONG kDeviceIdleStopMs = 3000;
constexpr int kIdlePollIntervalMs = 500;
constexpr float kInt16ToFloatScale = 1.0f / 32768.0f;

constexpr wchar_t kBeepPrefix[] = L"switch-sound-";
constexpr wchar_t kBeepVietPrefix[] = L"switch-sound-viet-";
constexpr wchar_t kBeepEngPrefix[] = L"switch-sound-eng-";
constexpr wchar_t kBackgroundPrefix[] = L"background-";

struct DecodedClip {
    std::wstring filePath;
    std::vector<int16_t> samples;
};

struct PendingDecodePlay {
    std::wstring filePath;
    int volumePercent = 80;
    size_t slotIndex = 0;
};

size_t slotIndexForLanguage(bool isVietnamese) {
    return isVietnamese ? 0 : 1;
}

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

bool isSupportedAudioExt(const std::wstring& ext) {
    return ext == L".mp3" || ext == L".wav" || ext == L".ogg";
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

bool readFileBytes(const std::wstring& path, LONGLONG maxBytes, std::vector<uint8_t>& outBytes) {
    outBytes.clear();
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
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > maxBytes) {
        CloseHandle(file);
        return false;
    }

    outBytes.resize(static_cast<size_t>(size.QuadPart));
    size_t totalRead = 0;
    while (totalRead < outBytes.size()) {
        DWORD chunk = 0;
        DWORD toRead = static_cast<DWORD>(outBytes.size() - totalRead);
        if (!ReadFile(file, outBytes.data() + totalRead, toRead, &chunk, nullptr)) {
            CloseHandle(file);
            outBytes.clear();
            return false;
        }
        if (chunk == 0) {
            break;
        }
        totalRead += chunk;
    }
    CloseHandle(file);
    outBytes.resize(totalRead);
    return !outBytes.empty();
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
    if (ext == L".wav") {
        return bytesRead >= 12 &&
            std::memcmp(header.data(), "RIFF", 4) == 0 &&
            std::memcmp(header.data() + 8, "WAVE", 4) == 0;
    }
    if (ext == L".ogg") {
        return bytesRead >= 4 && std::memcmp(header.data(), "OggS", 4) == 0;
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

std::shared_ptr<DecodedClip> decodeAudioFileToClip(const std::wstring& path) {
    std::vector<uint8_t> rawBytes;
    if (!readFileBytes(path, kMaxAudioFileBytes, rawBytes)) {
        return nullptr;
    }

    ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, kOutputChannels, kOutputSampleRate);
    ma_decoder decoder{};
    if (ma_decoder_init_memory(rawBytes.data(), rawBytes.size(), &cfg, &decoder) != MA_SUCCESS) {
        return nullptr;
    }

    auto clip = std::make_shared<DecodedClip>();
    clip->filePath = path;

    ma_uint64 lengthHint = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &lengthHint) == MA_SUCCESS && lengthHint > 0) {
        ma_uint64 cappedHint = (std::min)(lengthHint, static_cast<ma_uint64>(kMaxCachedFrames));
        clip->samples.reserve(static_cast<size_t>(cappedHint) * kOutputChannels);
    }

    std::vector<int16_t> chunk(static_cast<size_t>(kDecodeChunkFrames) * kOutputChannels);
    uint64_t totalFrames = 0;
    bool wasTruncated = false;

    while (totalFrames < kMaxCachedFrames) {
        uint64_t remaining = kMaxCachedFrames - totalFrames;
        ma_uint64 toRead = static_cast<ma_uint64>((std::min)(remaining, kDecodeChunkFrames));
        ma_uint64 framesRead = 0;
        ma_result res = ma_decoder_read_pcm_frames(&decoder, chunk.data(), toRead, &framesRead);
        if (framesRead > 0) {
            clip->samples.insert(
                clip->samples.end(),
                chunk.begin(),
                chunk.begin() + static_cast<ptrdiff_t>(framesRead * kOutputChannels)
            );
            totalFrames += framesRead;
        }
        if (res != MA_SUCCESS || framesRead < toRead) {
            break;
        }
        if (totalFrames >= kMaxCachedFrames) {
            ma_uint64 probeRead = 0;
            if (ma_decoder_read_pcm_frames(&decoder, chunk.data(), 1, &probeRead) == MA_SUCCESS && probeRead > 0) {
                wasTruncated = true;
            }
            break;
        }
    }

    ma_decoder_uninit(&decoder);

    if (totalFrames == 0 || clip->samples.empty()) {
        return nullptr;
    }

    if (wasTruncated) {
        uint64_t fadeFrames = (std::min)(totalFrames, kTruncateFadeFrames);
        uint64_t startFrame = totalFrames - fadeFrames;
        for (uint64_t f = 0; f < fadeFrames; ++f) {
            float factor = static_cast<float>(fadeFrames - 1 - f) / static_cast<float>(fadeFrames);
            size_t base = static_cast<size_t>(startFrame + f) * kOutputChannels;
            for (uint32_t c = 0; c < kOutputChannels; ++c) {
                clip->samples[base + c] = static_cast<int16_t>(clip->samples[base + c] * factor);
            }
        }
    }

    return clip;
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
    std::string& outError,
    std::wstring* outDstPath = nullptr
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
    if (outDstPath != nullptr) {
        *outDstPath = std::move(dstPath);
    }
    return true;
}

const wchar_t* resolveBeepPrefix(bool isVietnamese) {
    return isVietnamese ? kBeepVietPrefix : kBeepEngPrefix;
}

}

struct MediaStore::AudioEngine {
    std::mutex cacheMutex;
    std::array<std::shared_ptr<const DecodedClip>, 2> cachedClips;

    std::mutex playbackMutex;
    std::shared_ptr<const DecodedClip> activeClip;
    size_t activeSamplePos = 0;
    float activeGain = 0.8f;
    bool isPlayingClip = false;
    ULONGLONG playbackFinishedTick = 0;

    std::mutex workerMutex;
    std::condition_variable workerCv;
    std::thread workerThread;
    std::array<std::wstring, 2> pendingPreloads;
    std::array<bool, 2> hasPendingPreload = { false, false };
    PendingDecodePlay pendingDecodePlay;
    bool hasPendingDecodePlay = false;
    bool hasPendingStart = false;
    bool hasPendingFallbackBeep = false;
    bool isDeviceStarted = false;
    bool isStopping = false;

    ma_device device{};
    bool isDeviceInitialized = false;

    static void onAudioFrames(ma_device* dev, void* output, const void*, ma_uint32 frameCount) {
        auto* self = static_cast<AudioEngine*>(dev->pUserData);
        auto* outSamples = static_cast<float*>(output);
        size_t totalSamples = static_cast<size_t>(frameCount) * kOutputChannels;
        if (self == nullptr) {
            std::memset(outSamples, 0, totalSamples * sizeof(float));
            return;
        }

        std::lock_guard<std::mutex> lock(self->playbackMutex);
        if (!self->isPlayingClip || !self->activeClip || self->activeSamplePos >= self->activeClip->samples.size()) {
            std::memset(outSamples, 0, totalSamples * sizeof(float));
            return;
        }

        const auto& src = self->activeClip->samples;
        size_t available = src.size() - self->activeSamplePos;
        size_t toCopy = (std::min)(totalSamples, available);
        float scale = self->activeGain * kInt16ToFloatScale;
        const int16_t* cursor = src.data() + self->activeSamplePos;

        for (size_t i = 0; i < toCopy; ++i) {
            outSamples[i] = static_cast<float>(cursor[i]) * scale;
        }
        if (toCopy < totalSamples) {
            std::memset(outSamples + toCopy, 0, (totalSamples - toCopy) * sizeof(float));
        }

        self->activeSamplePos += toCopy;
        if (self->activeSamplePos >= src.size()) {
            self->isPlayingClip = false;
            self->playbackFinishedTick = GetTickCount64();
        }
    }

    bool initDevice() {
        if (isDeviceInitialized) {
            return true;
        }
        ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
        cfg.playback.format = ma_format_f32;
        cfg.playback.channels = kOutputChannels;
        cfg.sampleRate = kOutputSampleRate;
        cfg.performanceProfile = ma_performance_profile_low_latency;
        cfg.dataCallback = &AudioEngine::onAudioFrames;
        cfg.pUserData = this;

        if (ma_device_init(nullptr, &cfg, &device) != MA_SUCCESS) {
            return false;
        }
        isDeviceInitialized = true;
        return true;
    }

    void uninitDevice() {
        if (!isDeviceInitialized) {
            return;
        }
        ma_device_uninit(&device);
        isDeviceInitialized = false;
    }

    bool startDeviceWithRecovery() {
        if (!initDevice()) {
            return false;
        }
        if (ma_device_start(&device) == MA_SUCCESS) {
            return true;
        }
        uninitDevice();
        if (!initDevice()) {
            return false;
        }
        return ma_device_start(&device) == MA_SUCCESS;
    }

    void ensureWorkerLocked() {
        if (!workerThread.joinable()) {
            isStopping = false;
            workerThread = std::thread(&AudioEngine::runWorkerLoop, this);
        }
    }

    void setCachedClip(size_t slotIndex, std::shared_ptr<const DecodedClip> clip) {
        std::shared_ptr<const DecodedClip> retired;
        {
            std::lock_guard<std::mutex> lock(cacheMutex);
            retired = std::move(cachedClips[slotIndex]);
            cachedClips[slotIndex] = std::move(clip);
        }
    }

    std::shared_ptr<const DecodedClip> findCachedClip(size_t slotIndex, const std::wstring& path) {
        std::lock_guard<std::mutex> lock(cacheMutex);
        const auto& clip = cachedClips[slotIndex];
        if (clip && clip->filePath == path) {
            return clip;
        }
        return nullptr;
    }

    void clearCachedSlot(size_t slotIndex) {
        std::shared_ptr<const DecodedClip> removedCache;
        std::shared_ptr<const DecodedClip> retiredActive;
        {
            std::lock_guard<std::mutex> lock(cacheMutex);
            removedCache = std::move(cachedClips[slotIndex]);
        }
        if (removedCache) {
            std::lock_guard<std::mutex> lock(playbackMutex);
            if (activeClip == removedCache) {
                isPlayingClip = false;
                playbackFinishedTick = GetTickCount64();
                retiredActive = std::move(activeClip);
            }
        }
    }

    void clearAllCachedSlots() {
        clearCachedSlot(0);
        clearCachedSlot(1);
    }

    void schedulePreload(size_t slotIndex, const std::wstring& path) {
        if (path.empty()) {
            clearCachedSlot(slotIndex);
            return;
        }
        std::lock_guard<std::mutex> lock(workerMutex);
        if (isStopping) {
            return;
        }
        ensureWorkerLocked();
        pendingPreloads[slotIndex] = path;
        hasPendingPreload[slotIndex] = true;
        workerCv.notify_one();
    }

    void playClipImmediateOrStart(std::shared_ptr<const DecodedClip> clip, int volumePercent) {
        std::shared_ptr<const DecodedClip> retired;
        {
            std::lock_guard<std::mutex> workerLock(workerMutex);
            if (isStopping) {
                return;
            }
            {
                std::lock_guard<std::mutex> playLock(playbackMutex);
                retired = std::move(activeClip);
                activeClip = std::move(clip);
                activeSamplePos = 0;
                activeGain = static_cast<float>(volumePercent) / 100.0f;
                isPlayingClip = true;
                playbackFinishedTick = 0;
            }
            hasPendingDecodePlay = false;
            hasPendingFallbackBeep = false;
            if (!isDeviceStarted) {
                ensureWorkerLocked();
                hasPendingStart = true;
                workerCv.notify_one();
            }
        }
    }

    void enqueueFallbackBeep() {
        std::lock_guard<std::mutex> lock(workerMutex);
        if (isStopping) {
            return;
        }
        ensureWorkerLocked();
        hasPendingStart = false;
        hasPendingDecodePlay = false;
        hasPendingFallbackBeep = true;
        workerCv.notify_one();
    }

    void enqueueDecodeAndPlay(std::wstring path, int volumePercent, size_t slotIndex) {
        std::lock_guard<std::mutex> lock(workerMutex);
        if (isStopping) {
            return;
        }
        ensureWorkerLocked();
        hasPendingStart = false;
        hasPendingFallbackBeep = false;
        pendingDecodePlay.filePath = std::move(path);
        pendingDecodePlay.volumePercent = volumePercent;
        pendingDecodePlay.slotIndex = slotIndex;
        hasPendingDecodePlay = true;
        workerCv.notify_one();
    }

    void runWorkerLoop() {
        while (true) {
            bool shouldRunStart = false;
            bool shouldRunFallback = false;
            bool shouldRunDecodePlay = false;
            PendingDecodePlay decodePlayTask;
            std::array<std::wstring, 2> preloadPaths;
            std::array<bool, 2> shouldRunPreload = { false, false };
            bool shouldStopForIdle = false;
            std::shared_ptr<const DecodedClip> retiredIdleClip;

            {
                std::unique_lock<std::mutex> lock(workerMutex);
                auto hasWork = [this]() {
                    return isStopping ||
                        hasPendingStart ||
                        hasPendingFallbackBeep ||
                        hasPendingDecodePlay ||
                        hasPendingPreload[0] ||
                        hasPendingPreload[1];
                };

                if (isDeviceStarted) {
                    workerCv.wait_for(lock, std::chrono::milliseconds(kIdlePollIntervalMs), hasWork);
                } else {
                    workerCv.wait(lock, hasWork);
                }

                if (isStopping) {
                    break;
                }

                shouldRunStart = hasPendingStart;
                hasPendingStart = false;

                shouldRunFallback = hasPendingFallbackBeep;
                hasPendingFallbackBeep = false;

                if (hasPendingDecodePlay) {
                    shouldRunDecodePlay = true;
                    decodePlayTask = std::move(pendingDecodePlay);
                    pendingDecodePlay = PendingDecodePlay{};
                    hasPendingDecodePlay = false;
                }

                for (size_t i = 0; i < 2; ++i) {
                    if (hasPendingPreload[i]) {
                        shouldRunPreload[i] = true;
                        preloadPaths[i] = std::move(pendingPreloads[i]);
                        pendingPreloads[i].clear();
                        hasPendingPreload[i] = false;
                    }
                }

                if (!shouldRunStart && !shouldRunDecodePlay && isDeviceStarted) {
                    std::lock_guard<std::mutex> playLock(playbackMutex);
                    if (!isPlayingClip &&
                        playbackFinishedTick != 0 &&
                        (GetTickCount64() - playbackFinishedTick) >= kDeviceIdleStopMs) {
                        shouldStopForIdle = true;
                        isDeviceStarted = false;
                        retiredIdleClip = std::move(activeClip);
                    }
                }
            }

            if (shouldStopForIdle) {
                if (isDeviceInitialized) {
                    ma_device_stop(&device);
                }
                retiredIdleClip.reset();
            }

            if (shouldRunStart && !shouldRunDecodePlay) {
                bool isStarted = startDeviceWithRecovery();
                if (isStarted) {
                    std::lock_guard<std::mutex> lock(workerMutex);
                    isDeviceStarted = true;
                } else {
                    std::shared_ptr<const DecodedClip> retired;
                    {
                        std::lock_guard<std::mutex> playLock(playbackMutex);
                        isPlayingClip = false;
                        retired = std::move(activeClip);
                    }
                    MessageBeep(MB_OK);
                }
            }

            if (shouldRunDecodePlay) {
                auto clip = findCachedClip(decodePlayTask.slotIndex, decodePlayTask.filePath);
                if (!clip && fileExists(decodePlayTask.filePath)) {
                    clip = decodeAudioFileToClip(decodePlayTask.filePath);
                    if (clip) {
                        setCachedClip(decodePlayTask.slotIndex, clip);
                    }
                }
                if (clip) {
                    std::shared_ptr<const DecodedClip> retired;
                    {
                        std::lock_guard<std::mutex> playLock(playbackMutex);
                        retired = std::move(activeClip);
                        activeClip = std::move(clip);
                        activeSamplePos = 0;
                        activeGain = static_cast<float>(decodePlayTask.volumePercent) / 100.0f;
                        isPlayingClip = true;
                        playbackFinishedTick = 0;
                    }
                    bool isRunning = false;
                    {
                        std::lock_guard<std::mutex> lock(workerMutex);
                        isRunning = isDeviceStarted;
                    }
                    if (!isRunning) {
                        if (startDeviceWithRecovery()) {
                            std::lock_guard<std::mutex> lock(workerMutex);
                            isDeviceStarted = true;
                        } else {
                            MessageBeep(MB_OK);
                        }
                    }
                } else {
                    MessageBeep(MB_OK);
                }
            }

            if (shouldRunFallback) {
                MessageBeep(MB_OK);
            }

            for (size_t i = 0; i < 2; ++i) {
                if (!shouldRunPreload[i]) {
                    continue;
                }
                if (findCachedClip(i, preloadPaths[i])) {
                    continue;
                }
                if (fileExists(preloadPaths[i])) {
                    auto clip = decodeAudioFileToClip(preloadPaths[i]);
                    if (clip) {
                        setCachedClip(i, clip);
                        initDevice();
                    }
                }
            }
        }

        uninitDevice();
        std::shared_ptr<const DecodedClip> retired;
        {
            std::lock_guard<std::mutex> playLock(playbackMutex);
            isPlayingClip = false;
            retired = std::move(activeClip);
        }
    }

    void shutdown() {
        std::thread workerToJoin;
        {
            std::lock_guard<std::mutex> lock(workerMutex);
            if (!workerThread.joinable() || workerThread.get_id() == std::this_thread::get_id()) {
                isDeviceStarted = false;
                return;
            }
            isStopping = true;
            hasPendingStart = false;
            hasPendingFallbackBeep = false;
            hasPendingDecodePlay = false;
            hasPendingPreload = { false, false };
            isDeviceStarted = false;
            workerCv.notify_all();
            workerToJoin = std::move(workerThread);
        }
        if (workerToJoin.joinable()) {
            workerToJoin.join();
        }
        clearAllCachedSlots();
    }
};

MediaStore::MediaStore() : engine(std::make_unique<AudioEngine>()) {}

MediaStore::~MediaStore() {
    shutdown();
}

MediaStore& MediaStore::getInstance() {
    static MediaStore instance;
    return instance;
}

void MediaStore::setMediaDir(const std::wstring& dir) {
    if (mediaDir != dir) {
        mediaDir = dir;
        engine->clearAllCachedSlots();
    }
}

void MediaStore::preloadBeepSounds(const std::string& vietFileName, const std::string& engFileName) {
    if (mediaDir.empty()) {
        return;
    }
    const std::array<std::pair<bool, const std::string&>, 2> targets = {
        std::pair<bool, const std::string&>{ true, vietFileName },
        std::pair<bool, const std::string&>{ false, engFileName }
    };
    for (const auto& entry : targets) {
        size_t slotIndex = slotIndexForLanguage(entry.first);
        if (!isSafeMediaFileName(entry.second)) {
            engine->clearCachedSlot(slotIndex);
            continue;
        }
        std::wstring fullPath = mediaDir + L"\\" + utf8ToWideString(entry.second);
        if (!isSupportedAudioExt(getLowerExtension(fullPath))) {
            engine->clearCachedSlot(slotIndex);
            continue;
        }
        engine->schedulePreload(slotIndex, fullPath);
    }
}

bool MediaStore::saveBeepSound(const std::wstring& srcPath, bool isVietnamese, std::string& outFileName, std::string& outError) {
    if (srcPath.empty() || !fileExists(srcPath)) {
        outError = "file_not_found";
        return false;
    }

    std::wstring ext = getLowerExtension(srcPath);
    if (!isSupportedAudioExt(ext)) {
        outError = "unsupported_file_type";
        return false;
    }

    LONGLONG fileBytes = 0;
    if (!getFileSizeBytes(srcPath, fileBytes) || fileBytes <= 0 || fileBytes > kMaxAudioFileBytes) {
        outError = "file_too_large";
        return false;
    }

    if (!hasValidMagicBytes(srcPath, ext)) {
        outError = "invalid_file_content";
        return false;
    }

    auto decoded = decodeAudioFileToClip(srcPath);
    if (!decoded) {
        outError = "invalid_file_content";
        return false;
    }

    std::vector<std::wstring> allowed = { L".mp3", L".wav", L".ogg" };
    std::wstring dstPath;
    if (!copyValidatedMedia(srcPath, mediaDir, resolveBeepPrefix(isVietnamese), allowed, kMaxAudioFileBytes, outFileName, outError, &dstPath)) {
        return false;
    }

    decoded->filePath = dstPath;
    size_t slotIndex = slotIndexForLanguage(isVietnamese);
    engine->setCachedClip(slotIndex, std::move(decoded));
    return true;
}

void MediaStore::clearBeepSound(bool isVietnamese) {
    engine->clearCachedSlot(slotIndexForLanguage(isVietnamese));
    deleteMediaByPrefix(mediaDir, resolveBeepPrefix(isVietnamese));
}

void MediaStore::playSoundFile(const std::string& fileName, int volumePercent, bool isVietnamese) {
    int clampedVolume = (std::max)(0, (std::min)(100, volumePercent));
    if (clampedVolume == 0) {
        return;
    }

    if (!isSafeMediaFileName(fileName) || mediaDir.empty()) {
        engine->enqueueFallbackBeep();
        return;
    }

    std::wstring fullPath = mediaDir + L"\\" + utf8ToWideString(fileName);
    if (!isSupportedAudioExt(getLowerExtension(fullPath))) {
        engine->enqueueFallbackBeep();
        return;
    }

    size_t slotIndex = slotIndexForLanguage(isVietnamese);
    auto cached = engine->findCachedClip(slotIndex, fullPath);
    if (cached) {
        engine->playClipImmediateOrStart(std::move(cached), clampedVolume);
        return;
    }

    engine->enqueueDecodeAndPlay(std::move(fullPath), clampedVolume, slotIndex);
}

bool MediaStore::saveBackgroundImage(const std::wstring& srcPath, std::string& outFileName, std::string& outError) {
    std::vector<std::wstring> allowed = { L".png", L".jpg", L".jpeg", L".webp", L".bmp" };
    return copyValidatedMedia(srcPath, mediaDir, kBackgroundPrefix, allowed, kMaxImageFileBytes, outFileName, outError);
}

void MediaStore::clearBackgroundImage() {
    deleteMediaByPrefix(mediaDir, kBackgroundPrefix);
}

void MediaStore::clearAllMedia() {
    engine->clearAllCachedSlots();
    deleteMediaByPrefix(mediaDir, kBeepPrefix);
    deleteMediaByPrefix(mediaDir, kBackgroundPrefix);
}

void MediaStore::shutdown() {
    if (engine) {
        engine->shutdown();
    }
}
