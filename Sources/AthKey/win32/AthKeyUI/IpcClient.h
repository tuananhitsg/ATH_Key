#pragma once

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <windows.h>

inline constexpr UINT kMsgUiPipeMessage = WM_APP + 120;

class IpcClient {
public:
    IpcClient() = default;
    ~IpcClient();

    bool start(HWND targetWnd);
    void stop();
    bool sendJsonLine(const std::string& jsonLine);
    bool isConnected() const;
    void requestFastReconnect();

private:
    void runLoop();
    void serveConnection(HANDLE pipe);
    bool drainWriteQueue(HANDLE pipe, HANDLE writeEvent);
    void postToWindow(const std::string& jsonText);

    static std::wstring getCurrentUserSid();

    HWND targetWnd = nullptr;
    std::wstring pipeName;
    std::atomic<bool> isRunning{ false };
    std::atomic<bool> connected{ false };
    std::atomic<int> fastReconnectRemaining{ 0 };
    HANDLE stopEvent = nullptr;
    HANDLE writeNotifyEvent = nullptr;
    std::thread workerThread;
    std::mutex writeMutex;
    std::deque<std::string> writeQueue;
};
