#pragma once

#include <string>
#include <windows.h>

class ProcessLauncher {
public:
    static bool openUI(const std::wstring& initialTab = L"");
    static bool launchCurrentProcessMediumIntegrity(const std::wstring& params);
    static std::wstring getExecutableDir();
    static void shutdown();
};
