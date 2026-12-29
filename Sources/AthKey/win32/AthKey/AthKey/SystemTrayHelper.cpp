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
#include "SystemTrayHelper.h"
#include "AppDelegate.h"
#include "ConfigStore.h"
#include "IpcServer.h"
#include "MediaStore.h"
#include "ProcessLauncher.h"
#include "../../shared/BadgeIconRenderer.h"
#include <algorithm>

#pragma comment(lib, "gdiplus.lib")

#define WM_TRAYMESSAGE (WM_USER + 1)
#define TRAY_ICONUID 100

#define POPUP_VIET_ON_OFF 900
#define POPUP_SPELLING 901
#define POPUP_SMART_SWITCH 902
#define POPUP_USE_MACRO 903

#define POPUP_TELEX 910
#define POPUP_VNI 911
#define POPUP_SIMPLE_TELEX 912
#define POPUP_SIMPLE_TELEX_2 913

#define POPUP_UNICODE 930
#define POPUP_TCVN3 931
#define POPUP_VNI_WINDOWS 932
#define POPUP_UNICODE_COMPOUND 933
#define POPUP_VN_LOCALE_1258 934

#define POPUP_CONVERT_TOOL 980
#define POPUP_QUICK_CONVERT 981

#define POPUP_MACRO_TABLE 990

#define POPUP_CONTROL_PANEL 1000
#define POPUP_ABOUT_OPENKEY 1010
#define POPUP_OPENKEY_EXIT 2000

#define MODIFY_MENU(MENU, COMMAND, DATA) ModifyMenu(MENU, COMMAND, \
											MF_BYCOMMAND | (DATA ? MF_CHECKED : MF_UNCHECKED), \
											COMMAND, \
											menuData[COMMAND]);

static HMENU popupMenu;
//static HMENU menuInputType;
static HMENU otherCode;

static NOTIFYICONDATA nid;
static HWND trayWindow = nullptr;
constexpr UINT_PTR kTraySingleClickTimerId = 0x5101;
constexpr UINT kMaxSingleClickDelayMs = 220;
static bool shouldIgnoreNextLeftUp = false;
static bool hasPendingSingleClick = false;

map<UINT, LPCTSTR> menuData = {
	{POPUP_VIET_ON_OFF, _T("Bật Tiếng Việt")},
	{POPUP_SPELLING, _T("Bật kiểm tra chính tả")},
	{POPUP_SMART_SWITCH, _T("Bật loại trừ ứng dụng thông minh")},
	{POPUP_USE_MACRO, _T("Bật gõ tắt")},
	{POPUP_TELEX, _T("Kiểu gõ Telex")},
	{POPUP_VNI, _T("Kiểu gõ VNI")},
	{POPUP_SIMPLE_TELEX, _T("Kiểu gõ Simple Telex 1")},
	{POPUP_SIMPLE_TELEX_2, _T("Kiểu gõ Simple Telex 2")},
	{POPUP_UNICODE, _T("Unicode dựng sẵn")},
	{POPUP_TCVN3, _T("TCVN3 (ABC)")},
	{POPUP_VNI_WINDOWS, _T("VNI Windows")},
	{POPUP_UNICODE_COMPOUND, _T("Unicode tổ hợp")},
	{POPUP_VN_LOCALE_1258, _T("Vietnamese locale CP 1258")},
	{POPUP_CONVERT_TOOL, _T("Công cụ chuyển mã...")},
	{POPUP_QUICK_CONVERT, _T("Chuyển mã nhanh")},
	{POPUP_MACRO_TABLE, _T("Cấu hình gõ tắt...")},
	{POPUP_CONTROL_PANEL, _T("Bảng điều khiển...")},
	{POPUP_ABOUT_OPENKEY, _T("Giới thiệu AthKey")},
	{POPUP_OPENKEY_EXIT, _T("Thoát")},
};

static void invalidateTraySystemTheme();

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
	static UINT taskbarCreated;

	switch (message) {
	case WM_CREATE:
		taskbarCreated = RegisterWindowMessage(_T("TaskbarCreated"));
		break;
	case WM_USER+2019:
		AppDelegate::getInstance()->onControlPanel();
		break;
	case kMsgTrayQuickConvert:
		AppDelegate::getInstance()->onQuickConvert();
		return 0;
	case kMsgIpcCommand:
		IpcServer::getInstance().handleCommandOnMainThread(lParam);
		return 0;
	case kMsgIpcDeferred:
		IpcServer::getInstance().handleDeferredOnMainThread(wParam);
		return 0;
	case WM_TIMER:
		if (wParam == kTraySingleClickTimerId) {
			KillTimer(hWnd, kTraySingleClickTimerId);
			if (hasPendingSingleClick) {
				hasPendingSingleClick = false;
				AppDelegate::getInstance()->onToggleVietnamese();
			}
			return 0;
		}
		return DefWindowProc(hWnd, message, wParam, lParam);
	case WM_TRAYMESSAGE: {
		if (lParam == WM_LBUTTONDOWN) {
			shouldIgnoreNextLeftUp = false;
		} else if (lParam == WM_LBUTTONDBLCLK) {
			KillTimer(hWnd, kTraySingleClickTimerId);
			hasPendingSingleClick = false;
			shouldIgnoreNextLeftUp = true;
			AppDelegate::getInstance()->onControlPanel();
		} else if (lParam == WM_LBUTTONUP) {
			if (shouldIgnoreNextLeftUp) {
				shouldIgnoreNextLeftUp = false;
			} else {
				UINT delayMs = (std::min)(static_cast<UINT>(GetDoubleClickTime()), kMaxSingleClickDelayMs);
				if (delayMs == 0) {
					delayMs = 1;
				}
				hasPendingSingleClick = true;
				SetTimer(hWnd, kTraySingleClickTimerId, delayMs, nullptr);
			}
		} else if (lParam == WM_RBUTTONDOWN) {
			if (hasPendingSingleClick) {
				KillTimer(hWnd, kTraySingleClickTimerId);
				hasPendingSingleClick = false;
			}
			POINT curPoint;
			GetCursorPos(&curPoint);
			SetForegroundWindow(hWnd);
			UINT commandId = TrackPopupMenu(
				popupMenu,
				TPM_RETURNCMD | TPM_NONOTIFY,
				curPoint.x,
				curPoint.y,
				0,
				hWnd,
				NULL
			);
			switch (commandId) {
			case POPUP_VIET_ON_OFF:
				AppDelegate::getInstance()->onToggleVietnamese();
				break;
			case POPUP_SPELLING:
				AppDelegate::getInstance()->onToggleCheckSpelling();
				break;
			case POPUP_SMART_SWITCH:
				AppDelegate::getInstance()->onToggleUseSmartSwitchKey();
				break;
			case POPUP_USE_MACRO:
				AppDelegate::getInstance()->onToggleUseMacro();
				break;
			case POPUP_MACRO_TABLE:
				AppDelegate::getInstance()->onMacroTable();
				break;
			case POPUP_CONVERT_TOOL:
				AppDelegate::getInstance()->onConvertTool();
				break;
			case POPUP_QUICK_CONVERT:
				AppDelegate::getInstance()->onQuickConvert();
				break;
			case POPUP_TELEX:
				AppDelegate::getInstance()->onInputType(0);
				break;
			case POPUP_VNI:
				AppDelegate::getInstance()->onInputType(1);
				break;
			case POPUP_SIMPLE_TELEX:
				AppDelegate::getInstance()->onInputType(2);
				break;
			case POPUP_SIMPLE_TELEX_2:
				AppDelegate::getInstance()->onInputType(3);
				break;
			case POPUP_UNICODE:
				AppDelegate::getInstance()->onTableCode(0);
				break;
			case POPUP_TCVN3:
				AppDelegate::getInstance()->onTableCode(1);
				break;
			case POPUP_VNI_WINDOWS:
				AppDelegate::getInstance()->onTableCode(2);
				break;
			case POPUP_UNICODE_COMPOUND:
				AppDelegate::getInstance()->onTableCode(3);
				break;
			case POPUP_VN_LOCALE_1258:
				AppDelegate::getInstance()->onTableCode(4);
				break;
			case POPUP_CONTROL_PANEL:
				AppDelegate::getInstance()->onControlPanel();
				break;
			case POPUP_ABOUT_OPENKEY:
				AppDelegate::getInstance()->onOpenKeyAbout();
				break;
			case POPUP_OPENKEY_EXIT:
				AppDelegate::getInstance()->onOpenKeyExit();
				break;
			}
			SystemTrayHelper::updateData();
		}
	}
	break;
	case WM_SETTINGCHANGE:
		if (lParam == 0 || _wcsicmp(reinterpret_cast<LPCWSTR>(lParam), L"ImmersiveColorSet") == 0) {
			invalidateTraySystemTheme();
		}
		SystemTrayHelper::updateData();
		return 0;
	case WM_QUERYENDSESSION:
		ConfigStore::getInstance().flush();
		return TRUE;
	case WM_ENDSESSION:
		if (wParam != FALSE) {
			ConfigStore::getInstance().flush();
			ProcessLauncher::shutdown();
			MediaStore::getInstance().shutdown();
			ConfigStore::getInstance().shutdown();
		}
		return 0;
	case WM_DESTROY:
		KillTimer(hWnd, kTraySingleClickTimerId);
		hasPendingSingleClick = false;
		shouldIgnoreNextLeftUp = false;
		return 0;
	default:
		// if the taskbar is restarted, add the system tray icon again
		if (message == taskbarCreated) {
			Shell_NotifyIcon(NIM_ADD, &nid);
		}
		return DefWindowProc(hWnd, message, wParam, lParam);
	}
	return 0;
}

HWND SystemTrayHelper::createFakeWindow(const HINSTANCE & hIns) {
	//create fake window
	WNDCLASSEXW wcex;
	wcex.cbSize = sizeof(WNDCLASSEX);
	wcex.style = 0;
	wcex.lpfnWndProc = WndProc;
	wcex.cbClsExtra = 0;
	wcex.cbWndExtra = 0;
	wcex.hInstance = hIns;
	wcex.hIcon = LoadIcon(hIns, MAKEINTRESOURCE(IDI_APP_ICON));
	wcex.hCursor = NULL;
	wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
	wcex.lpszMenuName = NULL;
	wcex.lpszClassName = APP_CLASS;
	wcex.hIconSm = NULL;
	ATOM atom = RegisterClassExW(&wcex);
	HWND hWnd = CreateWindowW(APP_CLASS, _T(""), WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr, nullptr, hIns, nullptr);
	if (!hWnd) {
		return NULL;
	}
	trayWindow = hWnd;
	ShowWindow(hWnd, 0);
	UpdateWindow(hWnd);
	return hWnd;
}

void SystemTrayHelper::createPopupMenu() {
	popupMenu = CreatePopupMenu();
	AppendMenu(popupMenu, MF_CHECKED, POPUP_VIET_ON_OFF, menuData[POPUP_VIET_ON_OFF]);
	AppendMenu(popupMenu, MF_SEPARATOR, 0, 0);
	AppendMenu(popupMenu, MF_CHECKED, POPUP_SPELLING, menuData[POPUP_SPELLING]);
	AppendMenu(popupMenu, MF_CHECKED, POPUP_SMART_SWITCH, menuData[POPUP_SMART_SWITCH]);
	AppendMenu(popupMenu, MF_CHECKED, POPUP_USE_MACRO, menuData[POPUP_USE_MACRO]);
	AppendMenu(popupMenu, MF_SEPARATOR, 0, 0);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_MACRO_TABLE, menuData[POPUP_MACRO_TABLE]);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_CONVERT_TOOL, menuData[POPUP_CONVERT_TOOL]);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_QUICK_CONVERT, menuData[POPUP_QUICK_CONVERT]);
	AppendMenu(popupMenu, MF_SEPARATOR, 0, 0);

	//menuInputType = CreatePopupMenu();
	AppendMenu(popupMenu, MF_CHECKED, POPUP_TELEX, menuData[POPUP_TELEX]);
	AppendMenu(popupMenu, MF_CHECKED, POPUP_VNI, menuData[POPUP_VNI]);
	AppendMenu(popupMenu, MF_CHECKED, POPUP_SIMPLE_TELEX, menuData[POPUP_SIMPLE_TELEX]);
	AppendMenu(popupMenu, MF_CHECKED, POPUP_SIMPLE_TELEX_2, menuData[POPUP_SIMPLE_TELEX_2]);

	//AppendMenu(popupMenu, MF_POPUP, (UINT_PTR)menuInputType, _T("Kiểu gõ"));
	AppendMenu(popupMenu, MF_SEPARATOR, 0, 0);

	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_UNICODE, menuData[POPUP_UNICODE]);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_TCVN3, menuData[POPUP_TCVN3]);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_VNI_WINDOWS, menuData[POPUP_VNI_WINDOWS]);

	otherCode = CreatePopupMenu();
	AppendMenu(otherCode, MF_CHECKED, POPUP_UNICODE_COMPOUND, menuData[POPUP_UNICODE_COMPOUND]);
	AppendMenu(otherCode, MF_CHECKED, POPUP_VN_LOCALE_1258, menuData[POPUP_VN_LOCALE_1258]);
	AppendMenu(popupMenu, MF_POPUP, (UINT_PTR)otherCode, _T("Bảng mã khác"));

	AppendMenu(popupMenu, MF_SEPARATOR, 0, 0);

	AppendMenu(popupMenu, MF_STRING, POPUP_CONTROL_PANEL, menuData[POPUP_CONTROL_PANEL]);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_ABOUT_OPENKEY, menuData[POPUP_ABOUT_OPENKEY]);
	AppendMenu(popupMenu, MF_SEPARATOR, 0, 0);
	AppendMenu(popupMenu, MF_UNCHECKED, POPUP_OPENKEY_EXIT, menuData[POPUP_OPENKEY_EXIT]);

	SetMenuDefaultItem(popupMenu, POPUP_CONTROL_PANEL, false);
}

static HICON iconViet = nullptr;
static HICON iconVietGray = nullptr;
static HICON iconEng = nullptr;
static HICON iconEngGray = nullptr;
static HICON dynamicTrayIconVi = nullptr;
static HICON dynamicTrayIconEn = nullptr;
static ULONG_PTR trayGdiplusToken = 0;
static bool hasCachedTrayIcon = false;
static bool cachedTrayIsDark = true;
static int cachedTrayWidth = 0;
static int cachedTrayHeight = 0;
static std::string cachedTrayAccent;
static bool hasCachedTraySystemTheme = false;
static bool cachedTraySystemIsDark = true;

static void ensureTrayGdiplus() {
	if (trayGdiplusToken != 0) {
		return;
	}
	Gdiplus::GdiplusStartupInput startupInput;
	if (Gdiplus::GdiplusStartup(&trayGdiplusToken, &startupInput, nullptr) != Gdiplus::Ok) {
		trayGdiplusToken = 0;
	}
}

static void releaseDynamicTrayIcon() {
	if (dynamicTrayIconVi != nullptr) {
		DestroyIcon(dynamicTrayIconVi);
		dynamicTrayIconVi = nullptr;
	}
	if (dynamicTrayIconEn != nullptr) {
		DestroyIcon(dynamicTrayIconEn);
		dynamicTrayIconEn = nullptr;
	}
	hasCachedTrayIcon = false;
	cachedTrayAccent.clear();
}

static void invalidateTraySystemTheme() {
	hasCachedTraySystemTheme = false;
	releaseDynamicTrayIcon();
}

static bool resolveTrayIsDark(const std::string& themeMode) {
	if (themeMode == "dark") {
		return true;
	}
	if (themeMode == "light") {
		return false;
	}
	if (!hasCachedTraySystemTheme) {
		cachedTraySystemIsDark = openkey::badge::querySystemAppsDarkTheme();
		hasCachedTraySystemTheme = true;
	}
	return cachedTraySystemIsDark;
}

static HICON getCachedIcon(HICON& slot, int resourceId) {
	if (slot == nullptr) {
		slot = LoadIcon(GetModuleHandle(nullptr), MAKEINTRESOURCE(resourceId));
	}
	return slot;
}

static HICON getDynamicTrayIcon(bool isVietnamese) {
	ensureTrayGdiplus();
	if (trayGdiplusToken == 0) {
		return nullptr;
	}

	const auto& uiCfg = ConfigStore::getInstance().getConfig().ui;
	bool isDark = resolveTrayIsDark(uiCfg.theme);
	int iconW = GetSystemMetrics(SM_CXSMICON);
	int iconH = GetSystemMetrics(SM_CYSMICON);
	if (iconW <= 0) iconW = 16;
	if (iconH <= 0) iconH = 16;

	if (!hasCachedTrayIcon ||
		cachedTrayIsDark != isDark ||
		cachedTrayWidth != iconW ||
		cachedTrayHeight != iconH ||
		cachedTrayAccent != uiCfg.accentColor) {
		releaseDynamicTrayIcon();
		cachedTrayIsDark = isDark;
		cachedTrayWidth = iconW;
		cachedTrayHeight = iconH;
		cachedTrayAccent = uiCfg.accentColor;
		hasCachedTrayIcon = true;
	}

	HICON& targetSlot = isVietnamese ? dynamicTrayIconVi : dynamicTrayIconEn;
	if (targetSlot == nullptr) {
		targetSlot = openkey::badge::createSquircleBadgeIcon(
			iconW,
			iconH,
			isVietnamese,
			uiCfg.accentColor,
			isDark
		);
	}
	return targetSlot;
}

static wstring formatVirtualKey(unsigned short vk) {
	if (vk == 0 || vk == 0xFE) {
		return L"";
	}
	switch (vk) {
	case VK_SPACE:
		return L"Space";
	case VK_TAB:
		return L"Tab";
	case VK_RETURN:
		return L"Enter";
	case 0xC0:
		return L"`";
	case 0xBD:
		return L"-";
	case 0xBB:
		return L"=";
	case 0xDB:
		return L"[";
	case 0xDD:
		return L"]";
	case 0xDC:
		return L"\\";
	case 0xBA:
		return L";";
	case 0xDE:
		return L"'";
	case 0xBC:
		return L",";
	case 0xBE:
		return L".";
	case 0xBF:
		return L"/";
	default:
		break;
	}
	if (vk >= VK_F1 && vk <= VK_F12) {
		return L"F" + to_wstring(vk - VK_F1 + 1);
	}
	if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
		return wstring(1, static_cast<wchar_t>(vk));
	}
	UINT scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
	if (scanCode != 0) {
		wchar_t nameBuf[64] = { 0 };
		if (GetKeyNameTextW(static_cast<LONG>(scanCode << 16), nameBuf, 64) > 0) {
			return wstring(nameBuf);
		}
	}
	return L"VK " + to_wstring(vk);
}

static void loadTrayIcon() {
	if (vLanguage) {
		if (vUseGrayIcon) {
			nid.hIcon = getCachedIcon(iconVietGray, IDI_ICON_STATUS_VIET_10);
		} else {
			HICON rendered = getDynamicTrayIcon(true);
			nid.hIcon = rendered ? rendered : getCachedIcon(iconViet, IDI_ICON_STATUS_VIET);
		}
		LoadString(GetModuleHandle(0), IDS_TRAY_TITLE_2, nid.szTip, 128);
	} else {
		if (vUseGrayIcon) {
			nid.hIcon = getCachedIcon(iconEngGray, IDI_ICON_STATUS_ENG_10);
		} else {
			HICON rendered = getDynamicTrayIcon(false);
			nid.hIcon = rendered ? rendered : getCachedIcon(iconEng, IDI_ICON_STATUS_ENG);
		}
		LoadString(GetModuleHandle(0), IDS_TRAY_TITLE, nid.szTip, 128);
	}
}

void SystemTrayHelper::updateData() {
	loadTrayIcon();
	Shell_NotifyIcon(NIM_MODIFY, &nid);

	MODIFY_MENU(popupMenu, POPUP_VIET_ON_OFF, vLanguage);
	MODIFY_MENU(popupMenu, POPUP_SPELLING, vCheckSpelling);
	MODIFY_MENU(popupMenu, POPUP_SMART_SWITCH, vUseSmartSwitchKey);
	MODIFY_MENU(popupMenu, POPUP_USE_MACRO, vUseMacro);
	MODIFY_MENU(popupMenu, POPUP_TELEX, vInputType == 0);
	MODIFY_MENU(popupMenu, POPUP_VNI, vInputType == 1);
	MODIFY_MENU(popupMenu, POPUP_SIMPLE_TELEX, vInputType == 2);
	MODIFY_MENU(popupMenu, POPUP_SIMPLE_TELEX_2, vInputType == 3);
	MODIFY_MENU(popupMenu, POPUP_UNICODE, vCodeTable == 0);
	MODIFY_MENU(popupMenu, POPUP_TCVN3, vCodeTable == 1);
	MODIFY_MENU(popupMenu, POPUP_VNI_WINDOWS, vCodeTable == 2);
	MODIFY_MENU(otherCode, POPUP_UNICODE_COMPOUND, vCodeTable == 3);
	MODIFY_MENU(otherCode, POPUP_VN_LOCALE_1258, vCodeTable == 4);

	wstring hotkey = L"";
	bool hasAdd = false;
	if (convertToolHotKey & 0x100) {
		hotkey += L"Ctrl";
		hasAdd = true;
	}
	if (convertToolHotKey & 0x200) {
		if (hasAdd)
			hotkey += L" + ";
		hotkey += L"Alt";
		hasAdd = true;
	}
	if (convertToolHotKey & 0x400) {
		if (hasAdd)
			hotkey += L" + ";
		hotkey += L"Win";
		hasAdd = true;
	}
	if (convertToolHotKey & 0x800) {
		if (hasAdd)
			hotkey += L" + ";
		hotkey += L"Shift";
		hasAdd = true;
	}

	bool hasHotkey = hasAdd;
	unsigned short k = static_cast<unsigned short>((convertToolHotKey >> 24) & 0xFF);
	wstring keyLabel = formatVirtualKey(k);
	if (!keyLabel.empty()) {
		if (hasAdd) {
			hotkey += L" + ";
		}
		hotkey += keyLabel;
		hasHotkey = true;
	}

	wstring hotKeyString = menuData[POPUP_QUICK_CONVERT];
	if (hasHotkey) {
		hotKeyString += L" - [";
		hotKeyString += hotkey;
		hotKeyString += L"]";
	}
	ModifyMenu(popupMenu, POPUP_QUICK_CONVERT, MF_BYCOMMAND | MF_UNCHECKED, POPUP_QUICK_CONVERT, hotKeyString.c_str());
}

static HINSTANCE ins;
static int recreateCount = 0;

void SystemTrayHelper::_createSystemTrayIcon(const HINSTANCE& hIns) {
	ins = hIns;
	HWND hWnd = createFakeWindow(ins);
	
	if (hWnd == NULL) { //Use timer to create
		if (recreateCount >= 5) {
			PostQuitMessage(0);
			return;
		}
		SetTimer(NULL, 0, 1000 * 3, (TIMERPROC)&WaitToCreateFakeWindow);
		++recreateCount;
		return;
	}
	createPopupMenu();

	//create system tray
	nid.cbSize = sizeof(NOTIFYICONDATA);
	nid.hWnd = hWnd;
	nid.uID = TRAY_ICONUID;
	nid.uVersion = NOTIFYICON_VERSION;
	nid.uCallbackMessage = WM_TRAYMESSAGE;
	loadTrayIcon();
	LoadString(ins, IDS_APP_TITLE, nid.szTip, 128);
	nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;

	// Shell_NotifyIcon may fail if the system tray icon is not fully initialized
	const int maxRetries = 5;
	for (int attempt = 0; attempt < maxRetries; ++attempt) {
		if (Shell_NotifyIcon(NIM_ADD, &nid)) {
			break;
		}
		Sleep(1000);
	}
}


void CALLBACK SystemTrayHelper::WaitToCreateFakeWindow(HWND hwnd, UINT uMsg, UINT timerId, DWORD dwTime) {
	_createSystemTrayIcon(ins);
	KillTimer(0, timerId);
}

void SystemTrayHelper::createSystemTrayIcon(const HINSTANCE& hIns) {
	_createSystemTrayIcon(hIns);
}

void SystemTrayHelper::showBalloon(LPCWSTR msg, LPCWSTR title) {
	if (trayWindow == nullptr || msg == nullptr || msg[0] == L'\0') {
		return;
	}
	NOTIFYICONDATAW balloonNid = nid;
	balloonNid.cbSize = sizeof(NOTIFYICONDATAW);
	balloonNid.uFlags = NIF_INFO;
	balloonNid.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
	wcsncpy_s(balloonNid.szInfoTitle, title != nullptr ? title : L"AthKey", _TRUNCATE);
	wcsncpy_s(balloonNid.szInfo, msg, _TRUNCATE);
	Shell_NotifyIconW(NIM_MODIFY, &balloonNid);
}

void SystemTrayHelper::removeSystemTray() {
	Shell_NotifyIcon(NIM_DELETE, &nid);
	releaseDynamicTrayIcon();
	hasCachedTraySystemTheme = false;
	if (trayGdiplusToken != 0) {
		Gdiplus::GdiplusShutdown(trayGdiplusToken);
		trayGdiplusToken = 0;
	}
	if (trayWindow != nullptr) {
		DestroyWindow(trayWindow);
		trayWindow = nullptr;
	}
}

HWND SystemTrayHelper::getMainWindow() {
	return trayWindow;
}