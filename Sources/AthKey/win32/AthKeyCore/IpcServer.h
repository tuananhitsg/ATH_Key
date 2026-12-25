#pragma once

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <windows.h>

#include "../shared/json.hpp"

inline constexpr UINT kMsgIpcCommand = WM_APP + 100;
inline constexpr UINT kMsgIpcDeferred = WM_APP + 101;

enum class IpcDeferredAction {
    None = 0,
    ExitCore = 1,
    RestartCore = 2
};

class IpcServer {
public:
    static IpcServer& getInstance();

    bool start(HWND mainWnd);
    void stop();

    void handleCommandOnMainThread(LPARAM lParam);
    void handleDeferredOnMainThread(WPARAM wParam);

    void pushEvent(const char* eventName, const nlohmann::json& data);
    void pushLanguageChanged(int language, int codeTable);
    void pushSmartSwitchLearned(const std::string& exeName, int language, int codeTable);

    static std::wstring getCurrentUserSid();

private:
    IpcServer() = default;
    ~IpcServer();

    void runServerLoop();
    void serveClient(HANDLE pipe);
    bool drainWriteQueue(HANDLE pipe, HANDLE writeEvent);
    bool dispatchLine(const std::string& line, nlohmann::json& outResponse);
    nlohmann::json executeCommand(const std::string& cmd, const nlohmann::json& payload, bool& outOk, std::string& outError);

    HWND targetWnd = nullptr;
    std::atomic<bool> isRunning{ false };
    std::atomic<bool> isClientConnected{ false };
    HANDLE stopEvent = nullptr;
    HANDLE writeNotifyEvent = nullptr;
    std::thread workerThread;
    std::mutex writeMutex;
    std::deque<std::string> writeQueue;
    std::wstring pipeName;
};
