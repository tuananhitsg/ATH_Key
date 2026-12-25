/*----------------------------------------------------------
OpenKey - The Cross platform Open source Vietnamese Keyboard application.

Copyright (C) 2019 Mai Vu Tuyen
Contact: maivutuyen.91@gmail.com
Github: https://github.com/tuyenvm/OpenKey
Fanpage: https://www.facebook.com/OpenKeyVN

This file is belong to the OpenKey project, Win32 version
which is released under GPL license.
You can fork, modify, improve this program. If you
redistribute your new version, it MUST be open source.
-----------------------------------------------------------*/
#include "stdafx.h"
#include "AppDelegate.h"
#include <Shlobj.h>
#include <shellapi.h>
#include <cwchar>

struct LaunchOptions {
	bool isSilent = false;
	bool shouldEnableAdmin = false;
	DWORD waitPid = 0;
};

static LaunchOptions parseLaunchOptions() {
	LaunchOptions opts;
	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argv) {
		return opts;
	}
	for (int i = 1; i < argc; ++i) {
		if (_wcsicmp(argv[i], L"--silent") == 0) {
			opts.isSilent = true;
		} else if (_wcsicmp(argv[i], L"--enable-admin") == 0) {
			opts.shouldEnableAdmin = true;
		} else if (_wcsnicmp(argv[i], L"--wait-pid=", 11) == 0) {
			unsigned long parsed = wcstoul(argv[i] + 11, nullptr, 10);
			opts.waitPid = static_cast<DWORD>(parsed);
		}
	}
	LocalFree(argv);
	return opts;
}

static void waitForProcessExit(DWORD pid, DWORD timeoutMs) {
	if (pid == 0 || pid == GetCurrentProcessId()) {
		return;
	}
	HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
	if (!proc) {
		return;
	}
	WaitForSingleObject(proc, timeoutMs);
	CloseHandle(proc);
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
						_In_opt_ HINSTANCE hPrevInstance,
						_In_ LPWSTR    lpCmdLine,
						_In_ int       nCmdShow)
{
	UNREFERENCED_PARAMETER(hPrevInstance);
	UNREFERENCED_PARAMETER(nCmdShow);

	LaunchOptions opts = parseLaunchOptions();
	waitForProcessExit(opts.waitPid, 5000);
	
#if NDEBUG
	vRunAsAdmin = ConfigStore::getInstance().peekRunAsAdmin() ? 1 : 0;
	if (vRunAsAdmin && !IsUserAnAdmin()) {
		HINSTANCE res = ShellExecuteW(
			nullptr,
			L"runas",
			OpenKeyHelper::getFullPath().c_str(),
			lpCmdLine,
			nullptr,
			SW_SHOWNORMAL
		);
		if (reinterpret_cast<INT_PTR>(res) > 32) {
			return 0;
		}
	}
#endif
	AppDelegate app;
	return app.run(hInstance, opts.isSilent, opts.shouldEnableAdmin, opts.waitPid != 0);
}