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
#include "AppDelegate.h"
#include "FloatingBadge.h"
#include "IpcServer.h"
#include "MediaStore.h"
#include "ProcessLauncher.h"
#include "../shared/IpcProtocol.h"
#include <Shlobj.h>

static AppDelegate* _instance;

int vLanguage = 1;
int vInputType = 0;
int vFreeMark = 0;
int vCodeTable = 0;
int vCheckSpelling = 1;
int vUseModernOrthography = 1;
int vQuickTelex = 0;
#define DEFAULT_SWITCH_STATUS 0x5A00025A
int vSwitchKeyStatus = DEFAULT_SWITCH_STATUS;
int vRestoreIfWrongSpelling = 1;
int vFixRecommendBrowser = 0;
int vUseMacro = 1;
int vUseMacroInEnglishMode = 0;
int vAutoCapsMacro = 0;
int vSendKeyStepByStep = 1;
int vUseSmartSwitchKey = 1;
bool shouldAutoLearnApp = false;
int vUpperCaseFirstChar = 0;
int vTempOffSpelling = 0;
int vAllowConsonantZFWJ = 0;
int vQuickStartConsonant = 0;
int vQuickEndConsonant = 0;
int vRememberCode = 1;
int vTempOffOpenKey = 0;

int vUseGrayIcon = 0;
int vShowOnStartUp = 0;
int vRunWithWindows = 1;

int vSupportMetroApp = 0;
int vRunAsAdmin = 0;
int vFixChromiumBrowser = 0;
int vRestoreClipboard = 1;
vector<string> vChromiumApps = {
	"chrome.exe",
	"msedge.exe",
	"brave.exe",
	"coccoc.exe",
	"opera.exe",
	"vivaldi.exe",
	"arc.exe"
};

AppDelegate::AppDelegate() {
	_instance = this;
}

AppDelegate* AppDelegate::getInstance() {
	return _instance;
}

int AppDelegate::run(
	HINSTANCE hInstance,
	bool isSilentLaunch,
	bool shouldEnableAdmin,
	bool shouldWaitPrevious
) {
	this->hInstance = hInstance;

	HWND previousInstance = FindWindow(APP_CLASS, NULL);
	if (previousInstance && shouldWaitPrevious) {
		for (int i = 0; i < 80 && previousInstance != nullptr; ++i) {
			Sleep(50);
			previousInstance = FindWindow(APP_CLASS, NULL);
		}
	}
	if (previousInstance) {
		if (!isSilentLaunch) {
			SendMessage(previousInstance, WM_USER + 2019, 0, 0);
		}
		return 0;
	}

	SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
	OpenKeyManager::initEngine();
	if (shouldEnableAdmin && IsUserAnAdmin()) {
		ConfigStore::getInstance().patchConfig({ { "system", { { "runAsAdmin", true } } } });
	}

	SystemTrayHelper::createSystemTrayIcon(hInstance);
	SystemTrayHelper::updateData();
	FloatingBadge::getInstance().init(hInstance);
	IpcServer::getInstance().start(SystemTrayHelper::getMainWindow());

	bool hasExistingUi = FindWindowW(openkey::ipc::kUiWindowClass, nullptr) != nullptr;
	if (!isSilentLaunch || (vShowOnStartUp && !hasExistingUi && !shouldEnableAdmin)) {
		createMainDialog();
	} else if (!hasExistingUi) {
		FloatingBadge::getInstance().show(vLanguage != 0);
	}

	MSG msg;
	while (GetMessage(&msg, nullptr, 0, 0)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
	ConfigStore::getInstance().flush();
	ProcessLauncher::shutdown();
	MediaStore::getInstance().shutdown();
	ConfigStore::getInstance().shutdown();
	return 0;
}

void AppDelegate::createMainDialog() {
	ProcessLauncher::openUI(L"general");
}

void AppDelegate::onInputMethodChangedFromHotKey() {
	ConfigStore::getInstance().scheduleDeferredSave();
	SystemTrayHelper::updateData();
	FloatingBadge::getInstance().show(vLanguage != 0);
	IpcServer::getInstance().pushLanguageChanged(vLanguage, vCodeTable);
}

void AppDelegate::onInputMethodChangedFromSmartSwitch() {
	ConfigStore::getInstance().syncRuntimeInputState();
	SystemTrayHelper::updateData();
	if (ConfigStore::getInstance().getConfig().ui.floatingBadge.shouldShowOnSmartSwitch) {
		FloatingBadge::getInstance().show(vLanguage != 0);
	}
	IpcServer::getInstance().pushLanguageChanged(vLanguage, vCodeTable);
}

void AppDelegate::onDefaultConfig() {
	ConfigStore::getInstance().resetDefaultsAndSave();
	SystemTrayHelper::updateData();
	FloatingBadge::getInstance().invalidateCache();
}

void AppDelegate::onToggleVietnamese(bool shouldBroadcastIpc) {
	vLanguage = vLanguage ? 0 : 1;
	resetTypingSession();
	string updatedExe;
	if (vUseSmartSwitchKey && shouldAutoLearnApp) {
		string& exe = OpenKeyHelper::getLastAppExecuteName();
		if (OpenKeyHelper::isValidSmartSwitchTarget(exe)) {
			setAppInputMethodStatus(exe, vLanguage | (vCodeTable << 1));
			updatedExe = exe;
		}
	}
	ConfigStore::getInstance().scheduleDeferredSave();
	SystemTrayHelper::updateData();
	if (HAS_BEEP(vSwitchKeyStatus)) {
		ConfigStore::getInstance().playSwitchSound(vLanguage != 0);
	}
	FloatingBadge::getInstance().show(vLanguage != 0);
	if (shouldBroadcastIpc) {
		IpcServer::getInstance().pushLanguageChanged(vLanguage, vCodeTable);
		if (!updatedExe.empty()) {
			IpcServer::getInstance().pushSmartSwitchLearned(updatedExe, vLanguage, vCodeTable);
		}
	}
}

void AppDelegate::onToggleCheckSpelling() {
	APP_SET_DATA(vCheckSpelling, vCheckSpelling ? 0 : 1);
	vSetCheckSpelling();
}

void AppDelegate::onToggleUseSmartSwitchKey() {
	APP_SET_DATA(vUseSmartSwitchKey, vUseSmartSwitchKey ? 0 : 1);
	syncSmartSwitchConfiguration();
}

void AppDelegate::onToggleUseMacro() {
	APP_SET_DATA(vUseMacro, vUseMacro ? 0 : 1);
}

void AppDelegate::onMacroTable() {
	ProcessLauncher::openUI(L"macros");
}

void AppDelegate::onConvertTool() {
	ProcessLauncher::openUI(L"convert");
}

void AppDelegate::onQuickConvert() {
	if (OpenKeyHelper::quickConvert()) {
		if (!convertToolDontAlertWhenCompleted) {
			WCHAR msg[256] = { 0 };
			if (LoadStringW(hInstance, IDS_STRING_CONVERT_COMPLETED, msg, 256) > 0) {
				SystemTrayHelper::showBalloon(msg, L"AthKey");
			}
		}
	}
}

void AppDelegate::onInputType(const int& type) {
	APP_SET_DATA(vInputType, type);
}

void AppDelegate::onTableCode(const int& code, bool isDeferred) {
	vCodeTable = code;
	onTableCodeChange();
	string updatedExe;
	if (vRememberCode && shouldAutoLearnApp && !isDeferred) {
		string& exe = OpenKeyHelper::getFrontMostAppExecuteName();
		if (OpenKeyHelper::isValidSmartSwitchTarget(exe)) {
			setAppInputMethodStatus(exe, vLanguage | (vCodeTable << 1));
			updatedExe = exe;
		}
	}
	if (isDeferred) {
		ConfigStore::getInstance().syncRuntimeInputState();
	} else {
		ConfigStore::getInstance().syncFromGlobalsAndSave();
	}
	IpcServer::getInstance().pushLanguageChanged(vLanguage, vCodeTable);
	if (!updatedExe.empty()) {
		IpcServer::getInstance().pushSmartSwitchLearned(updatedExe, vLanguage, vCodeTable);
	}
}

void AppDelegate::onControlPanel() {
	createMainDialog();
}

void AppDelegate::onOpenKeyAbout() {
	ProcessLauncher::openUI(L"system");
}

void AppDelegate::onOpenKeyExit(bool shouldCloseUi) {
	if (shouldCloseUi) {
		HWND uiWnd = FindWindowW(openkey::ipc::kUiWindowClass, nullptr);
		if (uiWnd != nullptr) {
			PostMessageW(uiWnd, WM_CLOSE, 0, 0);
		}
	}
	IpcServer::getInstance().stop();
	ProcessLauncher::shutdown();
	FloatingBadge::getInstance().destroy();
	OpenKeyManager::freeEngine();
	ConfigStore::getInstance().shutdown();
	SystemTrayHelper::removeSystemTray();
	PostQuitMessage(0);
}
