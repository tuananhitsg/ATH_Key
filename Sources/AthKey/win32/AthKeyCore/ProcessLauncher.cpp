#include "ProcessLauncher.h"

#include "../shared/IpcProtocol.h"

#include <atomic>
#include <mutex>
#include <shlobj.h>
#include <thread>
#include <vector>

namespace {

int tabNameToIndex(const std::wstring& tab) {
    if (tab == L"general") return 0;
    if (tab == L"smart-switch") return 1;
    if (tab == L"macros") return 2;
    if (tab == L"convert") return 3;
    if (tab == L"system") return 4;
    return -1;
}

bool enablePrivilege(const wchar_t* privilegeName) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        return false;
    }

    LUID luid{};
    if (!LookupPrivilegeValueW(nullptr, privilegeName, &luid)) {
        CloseHandle(token);
        return false;
    }

    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    BOOL ok = AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    DWORD err = GetLastError();
    CloseHandle(token);
    return ok && err != ERROR_NOT_ALL_ASSIGNED;
}

bool spawnMediumIntegrity(
    const std::wstring& exePath,
    const std::wstring& cmdLine,
    const std::wstring& workDir,
    DWORD* outPid = nullptr
) {
    enablePrivilege(SE_INCREASE_QUOTA_NAME);

    HWND shellWnd = GetShellWindow();
    if (!shellWnd) {
        return false;
    }

    DWORD shellPid = 0;
    GetWindowThreadProcessId(shellWnd, &shellPid);
    if (shellPid == 0) {
        return false;
    }

    HANDLE shellProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, shellPid);
    if (!shellProc) {
        return false;
    }

    HANDLE shellToken = nullptr;
    if (!OpenProcessToken(shellProc, TOKEN_DUPLICATE, &shellToken)) {
        CloseHandle(shellProc);
        return false;
    }
    CloseHandle(shellProc);

    HANDLE primaryToken = nullptr;
    DWORD desiredAccess = TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID;
    BOOL dupOk = DuplicateTokenEx(shellToken, desiredAccess, nullptr, SecurityImpersonation, TokenPrimary, &primaryToken);
    CloseHandle(shellToken);
    if (!dupOk || !primaryToken) {
        return false;
    }

    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL created = CreateProcessWithTokenW(
        primaryToken,
        0,
        exePath.c_str(),
        mutableCmd.data(),
        NORMAL_PRIORITY_CLASS,
        nullptr,
        workDir.c_str(),
        &si,
        &pi
    );
    CloseHandle(primaryToken);

    if (!created) {
        return false;
    }
    if (outPid != nullptr) {
        *outPid = pi.dwProcessId;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool spawnSameIntegrity(
    const std::wstring& exePath,
    const std::wstring& cmdLine,
    const std::wstring& workDir,
    DWORD* outPid = nullptr
) {
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL created = CreateProcessW(
        exePath.c_str(),
        mutableCmd.data(),
        nullptr,
        nullptr,
        FALSE,
        NORMAL_PRIORITY_CLASS,
        nullptr,
        workDir.c_str(),
        &si,
        &pi
    );
    if (!created) {
        return false;
    }
    if (outPid != nullptr) {
        *outPid = pi.dwProcessId;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

struct LaunchResetGuard {
    std::atomic<bool>& flag;
    ~LaunchResetGuard() {
        flag.store(false);
    }
};

struct UiLaunchController {
    std::mutex workerMutex;
    std::thread worker;
    std::atomic<bool> isLaunchingUi{ false };
    std::atomic<bool> isStopping{ false };

    ~UiLaunchController() {
        shutdown();
    }

    void shutdown() {
        isStopping.store(true);
        std::thread workerToJoin;
        {
            std::lock_guard<std::mutex> lock(workerMutex);
            if (worker.joinable()) {
                workerToJoin = std::move(worker);
            }
        }
        if (workerToJoin.joinable()) {
            workerToJoin.join();
        }
    }
};

UiLaunchController& getLaunchController() {
    static UiLaunchController controller;
    return controller;
}

}

std::wstring ProcessLauncher::getExecutableDir() {
    wchar_t exePath[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dir(exePath);
    size_t slashPos = dir.find_last_of(L"\\/");
    if (slashPos != std::wstring::npos) {
        dir.resize(slashPos);
    }
    return dir;
}

bool ProcessLauncher::openUI(const std::wstring& initialTab) {
    HWND uiWnd = FindWindowW(openkey::ipc::kUiWindowClass, nullptr);
    if (uiWnd != nullptr) {
        if (IsIconic(uiWnd)) {
            ShowWindow(uiWnd, SW_RESTORE);
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(uiWnd, &pid);
        if (pid != 0) {
            AllowSetForegroundWindow(pid);
        }
        SetForegroundWindow(uiWnd);
        int tabIdx = tabNameToIndex(initialTab);
        if (tabIdx >= 0) {
            PostMessageW(uiWnd, openkey::ipc::kMsgUiNavigateTab, static_cast<WPARAM>(tabIdx), 0);
        }
        return true;
    }

    auto& controller = getLaunchController();
    if (controller.isStopping.load()) {
        return false;
    }
    if (controller.isLaunchingUi.exchange(true)) {
        return true;
    }

    AllowSetForegroundWindow(ASFW_ANY);
    bool shouldTryMedium = IsUserAnAdmin() != FALSE;

    {
        std::lock_guard<std::mutex> lock(controller.workerMutex);
        if (controller.isStopping.load()) {
            controller.isLaunchingUi.store(false);
            return false;
        }
        if (controller.worker.joinable()) {
            controller.worker.join();
        }
        controller.worker = std::thread([&controller, initialTab, shouldTryMedium]() {
            LaunchResetGuard resetGuard{ controller.isLaunchingUi };

            std::wstring workDir = ProcessLauncher::getExecutableDir();
            std::wstring uiPath = workDir + L"\\app\\AthKeyUI.exe";
            DWORD attrs = GetFileAttributesW(uiPath.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                uiPath = workDir + L"\\AthKeyUI.exe";
                attrs = GetFileAttributesW(uiPath.c_str());
                if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                    return;
                }
            }

            std::wstring cmdLine = L"\"" + uiPath + L"\"";
            if (!initialTab.empty()) {
                cmdLine += L" --tab=" + initialTab;
            }

            DWORD spawnedPid = 0;
            bool isSpawned = false;
            if (shouldTryMedium) {
                isSpawned = spawnMediumIntegrity(uiPath, cmdLine, workDir, &spawnedPid);
            }
            if (!isSpawned) {
                isSpawned = spawnSameIntegrity(uiPath, cmdLine, workDir, &spawnedPid);
            }
            if (isSpawned && spawnedPid != 0) {
                AllowSetForegroundWindow(spawnedPid);
            }
        });
    }
    return true;
}

void ProcessLauncher::shutdown() {
    getLaunchController().shutdown();
}

bool ProcessLauncher::launchCurrentProcessMediumIntegrity(const std::wstring& params) {
    wchar_t exePath[MAX_PATH] = { 0 };
    DWORD pathLen = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (pathLen == 0 || pathLen >= MAX_PATH) {
        return false;
    }
    std::wstring exeStr(exePath, pathLen);
    std::wstring workDir = getExecutableDir();
    std::wstring cmdLine = L"\"" + exeStr + L"\"";
    if (!params.empty()) {
        cmdLine += L" " + params;
    }
    return spawnMediumIntegrity(exeStr, cmdLine, workDir);
}
