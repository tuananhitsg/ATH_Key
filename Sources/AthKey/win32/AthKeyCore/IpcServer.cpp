#include "IpcServer.h"
#include "FloatingBadge.h"
#include "ProcessLauncher.h"

#include "../AthKey/AthKey/stdafx.h"
#include "../AthKey/AthKey/AppDelegate.h"
#include "../shared/IpcProtocol.h"

#include <algorithm>
#include <cctype>
#include <objbase.h>
#include <sddl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <unordered_set>

namespace {

constexpr DWORD kPipeBufferSize = 65536;
constexpr DWORD kReadChunkSize = 4096;
constexpr DWORD kCommandTimeoutMs = 5000;
constexpr DWORD kWriteTimeoutMs = 3000;
constexpr size_t kMaxWriteQueueSize = 128;

struct PendingRequest {
    nlohmann::json request;
    nlohmann::json response;
    HANDLE doneEvent = nullptr;

    PendingRequest() : doneEvent(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {}
    ~PendingRequest() {
        if (doneEvent != nullptr) {
            CloseHandle(doneEvent);
        }
    }
};

std::string toLowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

bool endsWithInsensitive(const std::string& value, const std::string& suffix) {
    if (value.size() < suffix.size()) {
        return false;
    }
    return toLowerAscii(value.substr(value.size() - suffix.size())) == toLowerAscii(suffix);
}

constexpr UINT_PTR kDeferredTimerId = 0x51C0;
constexpr UINT kDeferredDelayMs = 80;
IpcDeferredAction pendingDeferredAction = IpcDeferredAction::None;

struct ElevationResult {
    bool isStarted = false;
    bool isCancelled = false;
    DWORD errorCode = ERROR_SUCCESS;
};

ElevationResult launchElevatedInstance() {
    ElevationResult res;
    wchar_t exePath[MAX_PATH] = { 0 };
    DWORD pathLen = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (pathLen == 0 || pathLen >= MAX_PATH) {
        res.errorCode = GetLastError();
        return res;
    }

    HRESULT comRes = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool shouldUninit = SUCCEEDED(comRes);

    std::wstring params = L"--silent --enable-admin --wait-pid=" + std::to_wstring(GetCurrentProcessId());
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.hwnd = FindWindowW(openkey::ipc::kUiWindowClass, nullptr);
    sei.lpVerb = L"runas";
    sei.lpFile = exePath;
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;

    if (ShellExecuteExW(&sei)) {
        res.isStarted = true;
        if (sei.hProcess != nullptr) {
            CloseHandle(sei.hProcess);
        }
    } else {
        res.errorCode = GetLastError();
        res.isCancelled = (res.errorCode == ERROR_CANCELLED);
    }

    if (shouldUninit) {
        CoUninitialize();
    }
    return res;
}

VOID CALLBACK deferredActionTimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime) {
    UNREFERENCED_PARAMETER(hwnd);
    UNREFERENCED_PARAMETER(uMsg);
    UNREFERENCED_PARAMETER(dwTime);
    KillTimer(nullptr, idEvent);
    IpcDeferredAction action = pendingDeferredAction;
    pendingDeferredAction = IpcDeferredAction::None;
    if (action == IpcDeferredAction::ExitCore) {
        AppDelegate::getInstance()->onOpenKeyExit(true);
    } else if (action == IpcDeferredAction::RestartCore) {
        AppDelegate::getInstance()->onOpenKeyExit(false);
    }
}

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

bool writeFileUtf8(const std::wstring& path, const std::string& content) {
    HANDLE file = CreateFileW(
        path.c_str(),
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
    bool isOk = true;
    while (totalWritten < content.size()) {
        DWORD chunkWritten = 0;
        if (!WriteFile(file, content.data() + totalWritten, static_cast<DWORD>(content.size() - totalWritten), &chunkWritten, nullptr)) {
            isOk = false;
            break;
        }
        totalWritten += chunkWritten;
    }
    if (isOk) {
        isOk = FlushFileBuffers(file) != FALSE;
    }
    CloseHandle(file);
    return isOk;
}

struct EnumWindowsContext {
    nlohmann::json apps = nlohmann::json::array();
    std::unordered_set<std::string> seenExeNames;
};

BOOL CALLBACK enumRunningAppsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<EnumWindowsContext*>(lParam);
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    if (GetWindow(hwnd, GW_OWNER) != nullptr) {
        return TRUE;
    }

    int titleLen = GetWindowTextLengthW(hwnd);
    if (titleLen <= 0) {
        return TRUE;
    }

    std::wstring title(static_cast<size_t>(titleLen) + 1, L'\0');
    GetWindowTextW(hwnd, title.data(), titleLen + 1);
    title.resize(static_cast<size_t>(titleLen));
    if (title.empty()) {
        return TRUE;
    }

    DWORD processId = 0;
    GetWindowThreadProcessId(hwnd, &processId);
    if (processId == 0 || processId == GetCurrentProcessId()) {
        return TRUE;
    }

    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!proc) {
        return TRUE;
    }

    wchar_t fullPath[1024] = { 0 };
    DWORD pathLen = 1024;
    bool hasPath = QueryFullProcessImageNameW(proc, 0, fullPath, &pathLen) != FALSE;
    CloseHandle(proc);
    if (!hasPath || pathLen == 0) {
        return TRUE;
    }

    std::wstring pathStr(fullPath, pathLen);
    size_t slashPos = pathStr.find_last_of(L"\\/");
    std::wstring exeNameW = (slashPos == std::wstring::npos) ? pathStr : pathStr.substr(slashPos + 1);
    std::string exeName = wideStringToUtf8(exeNameW);
    std::string lowerExe = toLowerAscii(exeName);

    if (lowerExe == "openkey64.exe" || lowerExe == "openkey32.exe" ||
        lowerExe == "openkeycore.exe" || lowerExe == "openkeyui.exe" ||
        lowerExe == "athkey.exe" || lowerExe == "athkey32.exe" ||
        lowerExe == "athkeyui.exe" || lowerExe == "athkeyui32.exe" ||
        lowerExe == "applicationframehost.exe") {
        return TRUE;
    }

    if (ctx->seenExeNames.count(lowerExe) > 0) {
        return TRUE;
    }
    ctx->seenExeNames.insert(lowerExe);

    nlohmann::json app;
    app["exeName"] = exeName;
    app["windowTitle"] = wideStringToUtf8(title);
    ctx->apps.push_back(std::move(app));
    return TRUE;
}

PSECURITY_DESCRIPTOR createPipeSecurityDescriptor(const std::wstring& userSid) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    std::wstring sddlWithLabel = L"D:(A;;GA;;;" + userSid + L")S:(ML;;NW;;;ME)";
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(sddlWithLabel.c_str(), SDDL_REVISION_1, &sd, nullptr)) {
        return sd;
    }
    std::wstring sddlDaclOnly = L"D:(A;;GA;;;" + userSid + L")";
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(sddlDaclOnly.c_str(), SDDL_REVISION_1, &sd, nullptr)) {
        return sd;
    }
    return nullptr;
}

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

IpcServer& IpcServer::getInstance() {
    static IpcServer instance;
    return instance;
}

IpcServer::~IpcServer() {
    stop();
}

std::wstring IpcServer::getCurrentUserSid() {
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

    std::wstring result(sidStr);
    LocalFree(sidStr);
    return result;
}

bool IpcServer::start(HWND mainWnd) {
    if (isRunning.load()) {
        return true;
    }
    if (mainWnd == nullptr) {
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
    if (stopEvent == nullptr || writeNotifyEvent == nullptr) {
        if (stopEvent != nullptr) {
            CloseHandle(stopEvent);
            stopEvent = nullptr;
        }
        if (writeNotifyEvent != nullptr) {
            CloseHandle(writeNotifyEvent);
            writeNotifyEvent = nullptr;
        }
        return false;
    }

    isRunning.store(true);
    workerThread = std::thread(&IpcServer::runServerLoop, this);
    return true;
}

void IpcServer::stop() {
    if (!isRunning.exchange(false)) {
        return;
    }
    if (stopEvent != nullptr) {
        SetEvent(stopEvent);
    }
    if (workerThread.joinable()) {
        workerThread.join();
    }
    if (stopEvent != nullptr) {
        CloseHandle(stopEvent);
        stopEvent = nullptr;
    }
    if (writeNotifyEvent != nullptr) {
        CloseHandle(writeNotifyEvent);
        writeNotifyEvent = nullptr;
    }
    isClientConnected.store(false);
    std::lock_guard<std::mutex> lock(writeMutex);
    writeQueue.clear();
}

void IpcServer::runServerLoop() {
    std::wstring sid = getCurrentUserSid();
    PSECURITY_DESCRIPTOR sd = createPipeSecurityDescriptor(sid);
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = FALSE;
    sa.lpSecurityDescriptor = sd;

    HANDLE connectEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (connectEvent == nullptr) {
        if (sd != nullptr) {
            LocalFree(sd);
        }
        return;
    }

    while (isRunning.load()) {
        HANDLE pipe = CreateNamedPipeW(
            pipeName.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            4,
            kPipeBufferSize,
            kPipeBufferSize,
            0,
            sd != nullptr ? &sa : nullptr
        );
        if (pipe == INVALID_HANDLE_VALUE) {
            if (WaitForSingleObject(stopEvent, 500) == WAIT_OBJECT_0) {
                break;
            }
            continue;
        }

        ResetEvent(connectEvent);
        OVERLAPPED connectOv{};
        connectOv.hEvent = connectEvent;
        BOOL connected = ConnectNamedPipe(pipe, &connectOv);
        if (!connected) {
            DWORD err = GetLastError();
            if (err == ERROR_IO_PENDING) {
                HANDLE handles[2] = { connectEvent, stopEvent };
                DWORD waitRes = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                if (waitRes != WAIT_OBJECT_0) {
                    CancelIoEx(pipe, &connectOv);
                    DWORD dummy = 0;
                    GetOverlappedResult(pipe, &connectOv, &dummy, TRUE);
                    CloseHandle(pipe);
                    break;
                }
                DWORD dummy = 0;
                connected = GetOverlappedResult(pipe, &connectOv, &dummy, FALSE);
            } else if (err == ERROR_PIPE_CONNECTED) {
                connected = TRUE;
            }
        }

        if (connected && isRunning.load()) {
            serveClient(pipe);
        }

        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }

    CloseHandle(connectEvent);
    if (sd != nullptr) {
        LocalFree(sd);
    }
}

bool IpcServer::drainWriteQueue(HANDLE pipe, HANDLE writeEvent) {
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

void IpcServer::serveClient(HANDLE pipe) {
    HANDLE readEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (readEvent == nullptr || writeEvent == nullptr) {
        if (readEvent != nullptr) CloseHandle(readEvent);
        if (writeEvent != nullptr) CloseHandle(writeEvent);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(writeMutex);
        writeQueue.clear();
        isClientConnected.store(true);
    }

    std::string buffer;
    std::vector<char> chunk(kReadChunkSize);
    OVERLAPPED readOv{};
    bool isReadPending = false;
    bool keepServing = true;

    while (isRunning.load() && keepServing) {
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
            if (line.empty()) {
                continue;
            }
            nlohmann::json response;
            if (dispatchLine(line, response)) {
                std::string outgoing = response.dump() + "\n";
                if (!writeAllOverlapped(pipe, writeEvent, stopEvent, outgoing)) {
                    keepServing = false;
                    break;
                }
            }
        }
    }

    if (isReadPending) {
        CancelIoEx(pipe, &readOv);
        DWORD dummy = 0;
        GetOverlappedResult(pipe, &readOv, &dummy, TRUE);
    }

    isClientConnected.store(false);
    {
        std::lock_guard<std::mutex> lock(writeMutex);
        writeQueue.clear();
    }

    CloseHandle(readEvent);
    CloseHandle(writeEvent);
}

bool IpcServer::dispatchLine(const std::string& line, nlohmann::json& outResponse) {
    nlohmann::json req;
    try {
        req = nlohmann::json::parse(line);
    } catch (const nlohmann::json::exception&) {
        outResponse = {
            { "ok", false },
            { "error", "invalid_json" }
        };
        return true;
    }

    if (!req.is_object()) {
        outResponse = {
            { "ok", false },
            { "error", "request_must_be_object" }
        };
        return true;
    }

    if (req.value("cmd", "") == openkey::ipc::kCmdRestartAsAdmin && !IsUserAnAdmin()) {
        ElevationResult elevation = launchElevatedInstance();
        if (elevation.isStarted) {
            if (targetWnd != nullptr) {
                PostMessageW(targetWnd, kMsgIpcDeferred, static_cast<WPARAM>(IpcDeferredAction::RestartCore), 0);
            }
            outResponse = {
                { "ok", true },
                { "data", {
                    { "restarting", true },
                    { "cancelled", false }
                } }
            };
        } else if (elevation.isCancelled) {
            outResponse = {
                { "ok", true },
                { "data", {
                    { "restarting", false },
                    { "cancelled", true }
                } }
            };
        } else {
            outResponse = {
                { "ok", false },
                { "error", "elevation_failed:" + std::to_string(elevation.errorCode) }
            };
        }
        if (req.contains("id")) {
            outResponse["id"] = req["id"];
        }
        return true;
    }

    auto pending = std::make_shared<PendingRequest>();
    pending->request = std::move(req);
    if (pending->doneEvent == nullptr || targetWnd == nullptr) {
        outResponse = {
            { "ok", false },
            { "error", "server_unavailable" }
        };
        return true;
    }

    auto* holder = new std::shared_ptr<PendingRequest>(pending);
    if (!PostMessageW(targetWnd, kMsgIpcCommand, 0, reinterpret_cast<LPARAM>(holder))) {
        delete holder;
        outResponse = {
            { "ok", false },
            { "error", "post_message_failed" }
        };
        return true;
    }

    HANDLE handles[2] = { pending->doneEvent, stopEvent };
    DWORD waitRes = WaitForMultipleObjects(2, handles, FALSE, kCommandTimeoutMs);
    if (waitRes != WAIT_OBJECT_0) {
        outResponse = {
            { "ok", false },
            { "error", waitRes == WAIT_TIMEOUT ? "command_timeout" : "server_stopping" }
        };
        if (pending->request.contains("id")) {
            outResponse["id"] = pending->request["id"];
        }
        return true;
    }

    outResponse = std::move(pending->response);
    return true;
}

void IpcServer::handleCommandOnMainThread(LPARAM lParam) {
    std::unique_ptr<std::shared_ptr<PendingRequest>> holder(
        reinterpret_cast<std::shared_ptr<PendingRequest>*>(lParam)
    );
    if (!holder || !(*holder)) {
        return;
    }

    std::shared_ptr<PendingRequest> pending = *holder;
    const nlohmann::json& req = pending->request;
    std::string cmd = req.value("cmd", "");
    nlohmann::json payload = req.contains("payload") && req["payload"].is_object()
        ? req["payload"]
        : nlohmann::json::object();

    bool isOk = false;
    std::string errorMsg;
    nlohmann::json data = executeCommand(cmd, payload, isOk, errorMsg);

    nlohmann::json resp;
    if (req.contains("id")) {
        resp["id"] = req["id"];
    }
    resp["ok"] = isOk;
    if (isOk) {
        resp["data"] = std::move(data);
    } else {
        resp["error"] = errorMsg;
    }

    pending->response = std::move(resp);
    SetEvent(pending->doneEvent);
}

nlohmann::json IpcServer::executeCommand(const std::string& cmd, const nlohmann::json& payload, bool& outOk, std::string& outError) {
    outOk = true;
    outError.clear();

    if (cmd == openkey::ipc::kCmdGetState) {
        return {
            { "config", ConfigStore::getInstance().getConfig() },
            { "macros", ConfigStore::getInstance().getMacros() },
            { "version", wideStringToUtf8(OpenKeyHelper::getVersionString()) },
            { "isAdmin", IsUserAnAdmin() != FALSE },
            { "isPortable", ConfigStore::getInstance().isPortableMode() },
            { "dataDir", wideStringToUtf8(ConfigStore::getInstance().getDataDir()) }
        };
    }

    if (cmd == openkey::ipc::kCmdPatchConfig) {
        if (!ConfigStore::getInstance().patchConfig(payload)) {
            outOk = false;
            outError = "invalid_config_patch";
            return nlohmann::json::object();
        }
        if (payload.contains("typing") && payload["typing"].is_object()) {
            const auto& typingPatch = payload["typing"];
            if (typingPatch.contains("language") || typingPatch.contains("codeTable")) {
                resetTypingSession();
            }
        }
        SystemTrayHelper::updateData();
        if (payload.contains("ui") && payload["ui"].is_object()) {
            const auto& uiPatch = payload["ui"];
            if (uiPatch.contains("theme") || uiPatch.contains("accentColor")) {
                FloatingBadge::getInstance().invalidateCache();
            }
        }
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdToggleLanguage) {
        AppDelegate::getInstance()->onToggleVietnamese(false);
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdListRunningApps) {
        EnumWindowsContext ctx;
        EnumWindows(enumRunningAppsProc, reinterpret_cast<LPARAM>(&ctx));
        return {
            { "apps", std::move(ctx.apps) }
        };
    }

    if (cmd == openkey::ipc::kCmdSmartSwitchSet) {
        std::string exeName = payload.value("exeName", "");
        if (exeName.empty()) {
            outOk = false;
            outError = "missing_exe_name";
            return nlohmann::json::object();
        }
        int language = payload.value("language", 1) ? 1 : 0;
        int codeTable = payload.value("codeTable", 0);
        setAppInputMethodStatus(exeName, language | ((codeTable & 0x7F) << 1));
        invalidateSmartSwitchTargetCache();
        ConfigStore::getInstance().syncFromGlobalsAndSave();
        return {
            { "smartSwitch", ConfigStore::getInstance().getConfig().smartSwitch }
        };
    }

    if (cmd == openkey::ipc::kCmdSmartSwitchDelete) {
        std::string exeName = payload.value("exeName", "");
        if (exeName.empty()) {
            outOk = false;
            outError = "missing_exe_name";
            return nlohmann::json::object();
        }
        bool isRemoved = removeAppInputMethodStatus(exeName);
        invalidateSmartSwitchTargetCache();
        ConfigStore::getInstance().syncFromGlobalsAndSave();
        return {
            { "removed", isRemoved },
            { "smartSwitch", ConfigStore::getInstance().getConfig().smartSwitch }
        };
    }

    if (cmd == openkey::ipc::kCmdMacroUpsert) {
        std::string key = payload.value("key", "");
        std::string value = payload.value("value", "");
        std::string oldKey = payload.value("oldKey", "");
        if (key.empty()) {
            outOk = false;
            outError = "missing_macro_key";
            return nlohmann::json::object();
        }
        if (!oldKey.empty() && oldKey != key) {
            deleteMacro(oldKey);
        }
        addMacro(key, value);
        ConfigStore::getInstance().syncMacrosFromEngineAndSave();
        return {
            { "macros", ConfigStore::getInstance().getMacros() }
        };
    }

    if (cmd == openkey::ipc::kCmdMacroDelete) {
        std::string key = payload.value("key", "");
        if (key.empty()) {
            outOk = false;
            outError = "missing_macro_key";
            return nlohmann::json::object();
        }
        bool isDeleted = deleteMacro(key);
        ConfigStore::getInstance().syncMacrosFromEngineAndSave();
        return {
            { "deleted", isDeleted },
            { "macros", ConfigStore::getInstance().getMacros() }
        };
    }

    if (cmd == openkey::ipc::kCmdMacroImport) {
        std::string path = payload.value("path", "");
        bool shouldAppend = payload.value("append", true);
        std::string format = toLowerAscii(payload.value("format", ""));
        if (path.empty()) {
            outOk = false;
            outError = "missing_path";
            return nlohmann::json::object();
        }

        bool isJson = (format == "json") || (format.empty() && endsWithInsensitive(path, ".json"));
        if (isJson) {
            std::string fileContent;
            if (!readFileUtf8(utf8ToWideString(path), fileContent)) {
                outOk = false;
                outError = "cannot_read_file";
                return nlohmann::json::object();
            }
            try {
                nlohmann::json parsed = nlohmann::json::parse(fileContent);
                if (!shouldAppend) {
                    clearAllMacro();
                }
                if (parsed.is_object() && parsed.contains("items") && parsed["items"].is_array()) {
                    for (const auto& item : parsed["items"]) {
                        std::string k = item.value("key", "");
                        std::string v = item.value("value", "");
                        if (!k.empty()) {
                            addMacro(k, v);
                        }
                    }
                } else if (parsed.is_array()) {
                    for (const auto& item : parsed) {
                        std::string k = item.value("key", "");
                        std::string v = item.value("value", "");
                        if (!k.empty()) {
                            addMacro(k, v);
                        }
                    }
                } else {
                    outOk = false;
                    outError = "invalid_macro_json";
                    return nlohmann::json::object();
                }
            } catch (const nlohmann::json::exception&) {
                outOk = false;
                outError = "invalid_macro_json";
                return nlohmann::json::object();
            }
        } else {
            readFromFile(path, shouldAppend);
        }

        ConfigStore::getInstance().syncMacrosFromEngineAndSave();
        const auto& saved = ConfigStore::getInstance().getMacros();
        return {
            { "count", saved.items.size() },
            { "macros", saved }
        };
    }

    if (cmd == openkey::ipc::kCmdMacroExport) {
        std::string path = payload.value("path", "");
        std::string format = toLowerAscii(payload.value("format", ""));
        if (path.empty()) {
            outOk = false;
            outError = "missing_path";
            return nlohmann::json::object();
        }
        bool isJson = (format == "json") || (format.empty() && endsWithInsensitive(path, ".json"));
        if (isJson) {
            nlohmann::json serialized = ConfigStore::getInstance().getMacros();
            if (!writeFileUtf8(utf8ToWideString(path), serialized.dump(2) + "\n")) {
                outOk = false;
                outError = "cannot_write_file";
                return nlohmann::json::object();
            }
        } else {
            saveToFile(path);
        }
        return {
            { "exported", true }
        };
    }

    if (cmd == openkey::ipc::kCmdRunQuickConvert) {
        bool isConverted = OpenKeyHelper::quickConvert();
        return {
            { "converted", isConverted }
        };
    }

    if (cmd == openkey::ipc::kCmdPreviewBadge) {
        int lang = payload.value("language", vLanguage ? 1 : 0);
        FloatingBadge::getInstance().preview(lang != 0);
        return {
            { "shown", true },
            { "language", lang ? 1 : 0 }
        };
    }

    if (cmd == openkey::ipc::kCmdSetBeepSound) {
        std::string path = payload.value("path", "");
        if (path.empty()) {
            outOk = false;
            outError = "missing_path";
            return nlohmann::json::object();
        }
        bool isVietnamese = payload.value("target", "viet") != "eng";
        if (!ConfigStore::getInstance().setBeepSoundFromFile(utf8ToWideString(path), isVietnamese, outError)) {
            outOk = false;
            return nlohmann::json::object();
        }
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdClearBeepSound) {
        bool isVietnamese = payload.value("target", "viet") != "eng";
        ConfigStore::getInstance().clearBeepSound(isVietnamese);
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdPreviewSound) {
        bool isVietnamese = payload.contains("target")
            ? (payload.value("target", "viet") != "eng")
            : (vLanguage != 0);
        ConfigStore::getInstance().playSwitchSound(isVietnamese);
        return {
            { "played", true }
        };
    }

    if (cmd == openkey::ipc::kCmdSetBackgroundImage) {
        std::string path = payload.value("path", "");
        if (path.empty()) {
            outOk = false;
            outError = "missing_path";
            return nlohmann::json::object();
        }
        if (!ConfigStore::getInstance().setBackgroundImageFromFile(utf8ToWideString(path), outError)) {
            outOk = false;
            return nlohmann::json::object();
        }
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdClearBackgroundImage) {
        ConfigStore::getInstance().clearBackgroundImage();
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdResetDefaults) {
        AppDelegate::getInstance()->onDefaultConfig();
        return {
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdOpenDataFolder) {
        const std::wstring& dir = ConfigStore::getInstance().getDataDir();
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return {
            { "path", wideStringToUtf8(dir) }
        };
    }

    if (cmd == openkey::ipc::kCmdRestartAsAdmin) {
        ConfigStore::getInstance().patchConfig({ { "system", { { "runAsAdmin", true } } } });
        return {
            { "restarting", false },
            { "cancelled", false },
            { "isAdmin", true }
        };
    }

    if (cmd == openkey::ipc::kCmdRestartWithoutAdmin) {
        ConfigStore::getInstance().patchConfig({ { "system", { { "runAsAdmin", false } } } });
        ConfigStore::getInstance().flushPendingSaves();
        if (IsUserAnAdmin()) {
            std::wstring params = L"--silent --wait-pid=" + std::to_wstring(GetCurrentProcessId());
            if (ProcessLauncher::launchCurrentProcessMediumIntegrity(params)) {
                if (targetWnd != nullptr) {
                    PostMessageW(targetWnd, kMsgIpcDeferred, static_cast<WPARAM>(IpcDeferredAction::RestartCore), 0);
                }
                return {
                    { "restarting", true },
                    { "cancelled", false },
                    { "isAdmin", false },
                    { "config", ConfigStore::getInstance().getConfig() }
                };
            }
            return {
                { "restarting", false },
                { "cancelled", false },
                { "isAdmin", true },
                { "config", ConfigStore::getInstance().getConfig() }
            };
        }
        return {
            { "restarting", false },
            { "cancelled", false },
            { "isAdmin", false },
            { "config", ConfigStore::getInstance().getConfig() }
        };
    }

    if (cmd == openkey::ipc::kCmdExitCore) {
        PostMessageW(targetWnd, kMsgIpcDeferred, static_cast<WPARAM>(IpcDeferredAction::ExitCore), 0);
        return {
            { "exiting", true }
        };
    }

    outOk = false;
    outError = "unknown_command";
    return nlohmann::json::object();
}

void IpcServer::handleDeferredOnMainThread(WPARAM wParam) {
    auto action = static_cast<IpcDeferredAction>(wParam);
    if (action == IpcDeferredAction::None) {
        return;
    }
    pendingDeferredAction = action;
    SetTimer(nullptr, kDeferredTimerId, kDeferredDelayMs, deferredActionTimerProc);
}

void IpcServer::pushEvent(const char* eventName, const nlohmann::json& data) {
    if (!isClientConnected.load() || writeNotifyEvent == nullptr) {
        return;
    }
    nlohmann::json msg = {
        { "event", eventName },
        { "data", data }
    };
    std::string line = msg.dump() + "\n";
    {
        std::lock_guard<std::mutex> lock(writeMutex);
        if (writeQueue.size() >= kMaxWriteQueueSize) {
            writeQueue.pop_front();
        }
        writeQueue.push_back(std::move(line));
    }
    SetEvent(writeNotifyEvent);
}

void IpcServer::pushLanguageChanged(int language, int codeTable) {
    pushEvent(openkey::ipc::kEventLanguageChanged, {
        { "language", language ? 1 : 0 },
        { "codeTable", codeTable }
    });
}

void IpcServer::pushSmartSwitchLearned(const std::string& exeName, int language, int codeTable) {
    pushEvent(openkey::ipc::kEventSmartSwitchLearned, {
        { "exeName", exeName },
        { "language", language ? 1 : 0 },
        { "codeTable", codeTable }
    });
}
