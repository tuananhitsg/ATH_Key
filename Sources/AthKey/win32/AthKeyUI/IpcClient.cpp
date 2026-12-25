#include "IpcClient.h"

#include "../shared/IpcProtocol.h"

#include <sddl.h>
#include <vector>

namespace {

constexpr DWORD kReadChunkSize = 4096;
constexpr DWORD kWriteTimeoutMs = 3000;
constexpr DWORD kFastReconnectDelayMs = 120;
constexpr DWORD kReconnectDelayMs = 1000;
constexpr int kFastReconnectAttempts = 40;
constexpr size_t kMaxWriteQueueSize = 128;

bool writeAllOverlapped(HANDLE pipe, HANDLE writeEvent, HANDLE stopEvent, const std::string& data) {
    size_t offset = 0;
    while (offset < data.size()) {
        ResetEvent(writeEvent);
        OVERLAPPED ov{};
        ov.hEvent = writeEvent;
        DWORD written = 0;
        DWORD toWrite = static_cast<DWORD>(data.size() - offset);
        BOOL ok = WriteFile(pipe, data.data() + offset, toWrite, &written, &ov);
        if (!ok) {
            DWORD err = GetLastError();
            if (err != ERROR_IO_PENDING) {
                return false;
            }
            HANDLE handles[2] = { writeEvent, stopEvent };
            DWORD waitRes = WaitForMultipleObjects(2, handles, FALSE, kWriteTimeoutMs);
            if (waitRes != WAIT_OBJECT_0) {
                CancelIoEx(pipe, &ov);
                DWORD dummy = 0;
                GetOverlappedResult(pipe, &ov, &dummy, TRUE);
                return false;
            }
            if (!GetOverlappedResult(pipe, &ov, &written, FALSE)) {
                return false;
            }
        }
        if (written == 0) {
            return false;
        }
        offset += written;
    }
    return true;
}

}

IpcClient::~IpcClient() {
    stop();
}

std::wstring IpcClient::getCurrentUserSid() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return L"";
    }
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    if (size == 0) {
        CloseHandle(token);
        return L"";
    }
    std::vector<BYTE> buffer(size);
    if (!GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
        CloseHandle(token);
        return L"";
    }
    CloseHandle(token);

    auto* tokenUser = reinterpret_cast<TOKEN_USER*>(buffer.data());
    LPWSTR sidStr = nullptr;
    if (!ConvertSidToStringSidW(tokenUser->User.Sid, &sidStr) || sidStr == nullptr) {
        return L"";
    }
    std::wstring sid(sidStr);
    LocalFree(sidStr);
    return sid;
}

bool IpcClient::start(HWND mainWnd) {
    if (isRunning.load()) {
        return true;
    }
    if (!mainWnd) {
        return false;
    }

    std::wstring sid = getCurrentUserSid();
    if (sid.empty()) {
        return false;
    }

    targetWnd = mainWnd;
    pipeName = openkey::ipc::makePipeName(sid);
    stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    writeNotifyEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!stopEvent || !writeNotifyEvent) {
        if (stopEvent) {
            CloseHandle(stopEvent);
            stopEvent = nullptr;
        }
        if (writeNotifyEvent) {
            CloseHandle(writeNotifyEvent);
            writeNotifyEvent = nullptr;
        }
        return false;
    }

    isRunning.store(true);
    workerThread = std::thread(&IpcClient::runLoop, this);
    return true;
}

void IpcClient::stop() {
    if (!isRunning.exchange(false)) {
        return;
    }
    if (stopEvent) {
        SetEvent(stopEvent);
    }
    if (workerThread.joinable()) {
        workerThread.join();
    }
    connected.store(false);
    if (stopEvent) {
        CloseHandle(stopEvent);
        stopEvent = nullptr;
    }
    if (writeNotifyEvent) {
        CloseHandle(writeNotifyEvent);
        writeNotifyEvent = nullptr;
    }
    std::lock_guard<std::mutex> lock(writeMutex);
    writeQueue.clear();
}

bool IpcClient::isConnected() const {
    return connected.load();
}

void IpcClient::requestFastReconnect() {
    fastReconnectRemaining.store(kFastReconnectAttempts);
}

bool IpcClient::sendJsonLine(const std::string& jsonLine) {
    if (!connected.load() || !writeNotifyEvent) {
        return false;
    }
    std::string outgoing = jsonLine;
    if (outgoing.empty() || outgoing.back() != '\n') {
        outgoing.push_back('\n');
    }
    {
        std::lock_guard<std::mutex> lock(writeMutex);
        if (writeQueue.size() >= kMaxWriteQueueSize) {
            writeQueue.pop_front();
        }
        writeQueue.push_back(std::move(outgoing));
    }
    SetEvent(writeNotifyEvent);
    return true;
}

void IpcClient::postToWindow(const std::string& jsonText) {
    if (!targetWnd || !isRunning.load()) {
        return;
    }
    auto* payload = new std::string(jsonText);
    if (!PostMessageW(targetWnd, kMsgUiPipeMessage, 0, reinterpret_cast<LPARAM>(payload))) {
        delete payload;
    }
}

bool IpcClient::drainWriteQueue(HANDLE pipe, HANDLE writeEvent) {
    while (isRunning.load()) {
        std::string nextMsg;
        {
            std::lock_guard<std::mutex> lock(writeMutex);
            if (writeQueue.empty()) {
                return true;
            }
            nextMsg = std::move(writeQueue.front());
            writeQueue.pop_front();
        }
        if (!writeAllOverlapped(pipe, writeEvent, stopEvent, nextMsg)) {
            return false;
        }
    }
    return false;
}

void IpcClient::runLoop() {
    auto nextReconnectDelayMs = [this]() -> DWORD {
        int remaining = fastReconnectRemaining.load();
        while (remaining > 0) {
            if (fastReconnectRemaining.compare_exchange_weak(remaining, remaining - 1)) {
                return kFastReconnectDelayMs;
            }
        }
        return kReconnectDelayMs;
    };

    while (isRunning.load()) {
        HANDLE pipe = CreateFileW(
            pipeName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            nullptr
        );
        if (pipe == INVALID_HANDLE_VALUE) {
            if (WaitForSingleObject(stopEvent, nextReconnectDelayMs()) == WAIT_OBJECT_0) {
                break;
            }
            continue;
        }

        serveConnection(pipe);
        CloseHandle(pipe);

        if (!isRunning.load()) {
            break;
        }
        if (WaitForSingleObject(stopEvent, nextReconnectDelayMs()) == WAIT_OBJECT_0) {
            break;
        }
    }
}

void IpcClient::serveConnection(HANDLE pipe) {
    HANDLE readEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!readEvent || !writeEvent) {
        if (readEvent) CloseHandle(readEvent);
        if (writeEvent) CloseHandle(writeEvent);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(writeMutex);
        writeQueue.clear();
        connected.store(true);
    }
    fastReconnectRemaining.store(0);
    postToWindow("{\"event\":\"core_connected\",\"data\":{}}");

    std::string buffer;
    std::vector<char> chunk(kReadChunkSize);
    OVERLAPPED readOv{};
    bool isReadPending = false;

    while (isRunning.load()) {
        if (!drainWriteQueue(pipe, writeEvent)) {
            break;
        }

        if (!isReadPending) {
            ResetEvent(readEvent);
            readOv = OVERLAPPED{};
            readOv.hEvent = readEvent;
            DWORD bytesRead = 0;
            BOOL ok = ReadFile(pipe, chunk.data(), kReadChunkSize, &bytesRead, &readOv);
            if (ok) {
                if (bytesRead == 0) {
                    break;
                }
                buffer.append(chunk.data(), bytesRead);
            } else {
                DWORD err = GetLastError();
                if (err != ERROR_IO_PENDING) {
                    break;
                }
                isReadPending = true;
            }
        }

        if (isReadPending) {
            HANDLE handles[3] = { readEvent, writeNotifyEvent, stopEvent };
            DWORD waitRes = WaitForMultipleObjects(3, handles, FALSE, INFINITE);
            if (waitRes == WAIT_OBJECT_0) {
                DWORD bytesRead = 0;
                isReadPending = false;
                if (!GetOverlappedResult(pipe, &readOv, &bytesRead, FALSE) || bytesRead == 0) {
                    break;
                }
                buffer.append(chunk.data(), bytesRead);
            } else if (waitRes == WAIT_OBJECT_0 + 1) {
                continue;
            } else {
                break;
            }
        }

        size_t newlinePos = std::string::npos;
        while ((newlinePos = buffer.find('\n')) != std::string::npos) {
            std::string line = buffer.substr(0, newlinePos);
            buffer.erase(0, newlinePos + 1);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (!line.empty()) {
                postToWindow(line);
            }
        }
    }

    if (isReadPending) {
        CancelIoEx(pipe, &readOv);
        DWORD dummy = 0;
        GetOverlappedResult(pipe, &readOv, &dummy, TRUE);
    }

    connected.store(false);
    {
        std::lock_guard<std::mutex> lock(writeMutex);
        writeQueue.clear();
    }
    postToWindow("{\"event\":\"core_disconnected\",\"data\":{}}");

    CloseHandle(readEvent);
    CloseHandle(writeEvent);
}
