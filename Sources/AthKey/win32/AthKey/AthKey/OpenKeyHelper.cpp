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
#include "OpenKeyHelper.h"
#include <stdarg.h>

#pragma comment(lib, "version.lib")

static BYTE* _regData = 0;

static LPCTSTR sk = TEXT("SOFTWARE\\TuyenMai\\OpenKey");
static HKEY hKey;
static LPCTSTR _runOnStartupKeyPath = _T("Software\\Microsoft\\Windows\\CurrentVersion\\Run");
static TCHAR _executePath[MAX_PATH];
static bool _hasGetPath = false;

static DWORD _cacheProcessId = 0, _tempProcessId = 0;
static HWND _tempWnd;
static TCHAR _exePath[1024] = { 0 };
static LPCTSTR _exeName = _exePath;
static HANDLE _proc;
static string _exeNameUtf8 = "TheOpenKeyProject";
static string _unknownProgram = "UnknownProgram";

int CF_RTF = RegisterClipboardFormat(_T("Rich Text Format"));
int CF_HTML = RegisterClipboardFormat(_T("HTML Format"));
int CF_OPENKEY = RegisterClipboardFormat(_T("OpenKey Format"));

void OpenKeyHelper::openKey() {
	LONG nError = RegOpenKeyEx(HKEY_CURRENT_USER, sk, NULL, KEY_ALL_ACCESS, &hKey);
	if (nError == ERROR_FILE_NOT_FOUND) 	{
		nError = RegCreateKeyEx(HKEY_CURRENT_USER, sk, NULL, NULL, REG_OPTION_NON_VOLATILE, KEY_CREATE_SUB_KEY, NULL, &hKey, NULL);
	}
	if (nError) {
		LOG(L"result %d\n", nError);
	}
}

void OpenKeyHelper::setRegInt(LPCTSTR key, const int & val) {
	openKey();
	RegSetValueEx(hKey, key, 0, REG_DWORD, (LPBYTE)&val, sizeof(val));
	RegCloseKey(hKey);
}

int OpenKeyHelper::getRegInt(LPCTSTR key, const int & defaultValue) {
	openKey();
	int val = defaultValue;
	DWORD size = sizeof(val);
	if (ERROR_SUCCESS != RegQueryValueEx(hKey, key, 0, 0, (LPBYTE)&val, &size)) {
		val = defaultValue;
	}
	RegCloseKey(hKey);
	return val;
}

void OpenKeyHelper::setRegBinary(LPCTSTR key, const BYTE * pData, const int & size) {
	openKey();
	RegSetValueEx(hKey, key, 0, REG_BINARY, pData, size);
	RegCloseKey(hKey);
}

BYTE * OpenKeyHelper::getRegBinary(LPCTSTR key, DWORD& outSize) {
	openKey();
	if (_regData) {
		delete[] _regData;
		_regData = NULL;
	}
	DWORD size = 0;
	RegQueryValueEx(hKey, key, 0, 0, 0, &size);
	_regData = new BYTE[size];
	if (ERROR_SUCCESS != RegQueryValueEx(hKey, key, 0, 0, _regData, &size)) {
		delete[] _regData;
		_regData = NULL;
	}
	outSize = size;
	RegCloseKey(hKey);
	return _regData;
}

static bool hasCleanedLegacyStartupTask = false;
static bool hasRegisteredAdminTask = false;

static void runHiddenProcess(std::wstring cmdLine) {
	STARTUPINFOW si{};
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_HIDE;
	PROCESS_INFORMATION pi{};
	if (CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	}
}

static void deleteRunValueIfPresent(HKEY runKey, LPCWSTR valueName) {
	DWORD type = 0;
	if (RegQueryValueExW(runKey, valueName, nullptr, &type, nullptr, nullptr) == ERROR_SUCCESS) {
		RegDeleteValueW(runKey, valueName);
	}
}

void OpenKeyHelper::registerRunOnStartup(const int& val) {
	HKEY runKey = nullptr;
	bool hasRunKey = RegOpenKeyExW(HKEY_CURRENT_USER, _runOnStartupKeyPath, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, &runKey) == ERROR_SUCCESS;

	if (val) {
		if (vRunAsAdmin) {
			if (hasRunKey) {
				deleteRunValueIfPresent(runKey, L"AthKey");
				deleteRunValueIfPresent(runKey, L"OpenKey");
				RegCloseKey(runKey);
			}
			std::wstring cmd = L"schtasks /create /sc onlogon /tn AthKey /rl highest /tr \"\\\"" + getFullPath() + L"\\\" --silent\" /f";
			runHiddenProcess(std::move(cmd));
			hasRegisteredAdminTask = true;
			if (!hasCleanedLegacyStartupTask) {
				runHiddenProcess(L"schtasks /delete /tn OpenKey /f");
				hasCleanedLegacyStartupTask = true;
			}
		} else {
			if (hasRunKey) {
				std::wstring cmd = L"\"" + getFullPath() + L"\" --silent";
				DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
				RegSetValueExW(runKey, L"AthKey", 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
				deleteRunValueIfPresent(runKey, L"OpenKey");
				RegCloseKey(runKey);
			}
			if (hasRegisteredAdminTask) {
				runHiddenProcess(L"schtasks /delete /tn AthKey /f");
				hasRegisteredAdminTask = false;
			}
		}
	} else {
		if (hasRunKey) {
			deleteRunValueIfPresent(runKey, L"AthKey");
			deleteRunValueIfPresent(runKey, L"OpenKey");
			RegCloseKey(runKey);
		}
		runHiddenProcess(L"schtasks /delete /tn AthKey /f");
		runHiddenProcess(L"schtasks /delete /tn OpenKey /f");
		hasRegisteredAdminTask = false;
		hasCleanedLegacyStartupTask = true;
	}
}

LPTSTR OpenKeyHelper::getExecutePath() {
	if (!_hasGetPath) {
		HMODULE hModule = GetModuleHandleW(NULL);
		GetModuleFileNameW(hModule, _executePath, MAX_PATH);
		_hasGetPath = true;
	}
	return _executePath;
}

string& OpenKeyHelper::getFrontMostAppExecuteName() {
	_tempWnd = GetForegroundWindow();
	if (_tempWnd == nullptr) {
		return _unknownProgram;
	}
	_tempProcessId = 0;
	GetWindowThreadProcessId(_tempWnd, &_tempProcessId);
	if (_tempProcessId == 0) {
		return _unknownProgram;
	}
	if (_tempProcessId == _cacheProcessId) {
		return _exeNameUtf8;
	}
	_exePath[0] = _T('\0');
	_proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, _tempProcessId);
	if (_proc == nullptr) {
		return _unknownProgram;
	}
	DWORD pathLen = static_cast<DWORD>(_countof(_exePath));
	BOOL hasPath = QueryFullProcessImageNameW(_proc, 0, _exePath, &pathLen);
	CloseHandle(_proc);
	_proc = nullptr;

	if (!hasPath || pathLen == 0 || _exePath[0] == _T('\0')) {
		return _unknownProgram;
	}
	LPCTSTR lastSlash = _tcsrchr(_exePath, _T('\\'));
	_exeName = lastSlash ? (lastSlash + 1) : _exePath;
	if (_wcsicmp(_exeName, L"OpenKey64.exe") == 0 ||
		_wcsicmp(_exeName, L"OpenKey32.exe") == 0 ||
		_wcsicmp(_exeName, L"OpenKeyCore.exe") == 0 ||
		_wcsicmp(_exeName, L"OpenKeyUI.exe") == 0 ||
		_wcsicmp(_exeName, L"AthKey.exe") == 0 ||
		_wcsicmp(_exeName, L"AthKey32.exe") == 0 ||
		_wcsicmp(_exeName, L"AthKeyUI.exe") == 0 ||
		_wcsicmp(_exeName, L"AthKeyUI32.exe") == 0 ||
		_wcsicmp(_exeName, L"explorer.exe") == 0) {
		_cacheProcessId = _tempProcessId;
		return _exeNameUtf8;
	}
	int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, _exeName, static_cast<int>(lstrlen(_exeName)), nullptr, 0, nullptr, nullptr);
	if (sizeNeeded <= 0) {
		return _unknownProgram;
	}
	std::string converted(sizeNeeded, 0);
	WideCharToMultiByte(CP_UTF8, 0, _exeName, static_cast<int>(lstrlen(_exeName)), &converted[0], sizeNeeded, nullptr, nullptr);
	_exeNameUtf8 = std::move(converted);
	_cacheProcessId = _tempProcessId;
	return _exeNameUtf8;
}

string & OpenKeyHelper::getLastAppExecuteName() {
	if (!vUseSmartSwitchKey)
		return getFrontMostAppExecuteName();
	return _exeNameUtf8;
}

bool OpenKeyHelper::isValidSmartSwitchTarget(const string& exeName) {
	if (exeName.empty()) {
		return false;
	}
	if (_stricmp(exeName.c_str(), "TheOpenKeyProject") == 0 ||
		_stricmp(exeName.c_str(), "UnknownProgram") == 0 ||
		_stricmp(exeName.c_str(), "explorer.exe") == 0 ||
		_stricmp(exeName.c_str(), "OpenKey64.exe") == 0 ||
		_stricmp(exeName.c_str(), "OpenKey32.exe") == 0 ||
		_stricmp(exeName.c_str(), "OpenKeyCore.exe") == 0 ||
		_stricmp(exeName.c_str(), "OpenKeyUI.exe") == 0 ||
		_stricmp(exeName.c_str(), "AthKey.exe") == 0 ||
		_stricmp(exeName.c_str(), "AthKey32.exe") == 0 ||
		_stricmp(exeName.c_str(), "AthKeyUI.exe") == 0 ||
		_stricmp(exeName.c_str(), "AthKeyUI32.exe") == 0) {
		return false;
	}
	return true;
}

wstring OpenKeyHelper::getFullPath() {
	HMODULE hModule = GetModuleHandle(NULL);
	TCHAR path[MAX_PATH];
	GetModuleFileName(hModule, path, MAX_PATH);
	wstring rs(path);
	return rs;
}

namespace {
	struct ClipboardSession {
		bool isOpen = false;
		ClipboardSession() : isOpen(OpenClipboard(nullptr) != FALSE) {}
		~ClipboardSession() {
			if (isOpen) {
				CloseClipboard();
			}
		}
		ClipboardSession(const ClipboardSession&) = delete;
		ClipboardSession& operator=(const ClipboardSession&) = delete;
	};
}

wstring OpenKeyHelper::getClipboardText(const int& type) {
	ClipboardSession session;
	if (!session.isOpen) {
		return _T("");
	}

	HANDLE hData = GetClipboardData(type);
	if (hData == nullptr) {
		return _T("");
	}

	wchar_t* pszText = static_cast<wchar_t*>(GlobalLock(hData));
	if (pszText == nullptr) {
		return _T("");
	}

	wstring text(pszText);
	GlobalUnlock(hData);
	return text;
}

void OpenKeyHelper::setClipboardText(LPCTSTR data, const int & len, const int& type) {
	ClipboardSession session;
	if (!session.isOpen || data == nullptr || len <= 0) {
		return;
	}
	HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (size_t)len * sizeof(WCHAR));
	if (!hMem) {
		return;
	}
	void* pMem = GlobalLock(hMem);
	if (!pMem) {
		GlobalFree(hMem);
		return;
	}
	memcpy(pMem, data, (size_t)len * sizeof(WCHAR));
	GlobalUnlock(hMem);
	EmptyClipboard();
	if (!SetClipboardData(type, hMem)) {
		GlobalFree(hMem);
	}
}

bool OpenKeyHelper::quickConvert() {
	ClipboardSession session;
	if (!session.isOpen) {
		return false;
	}

	string dataHTML;
	wstring dataUnicode;
	bool hasHTML = false;
	bool hasUnicode = false;

	HANDLE hData = GetClipboardData(CF_HTML);
	if (hData) {
		char* pHTML = static_cast<char*>(GlobalLock(hData));
		if (pHTML) {
			dataHTML = convertUtil(string(pHTML));
			hasHTML = true;
			GlobalUnlock(hData);
		}
	}

	hData = GetClipboardData(CF_UNICODETEXT);
	if (hData) {
		wchar_t* pUnicode = static_cast<wchar_t*>(GlobalLock(hData));
		if (pUnicode) {
			dataUnicode = utf8ToWideString(convertUtil(wideStringToUtf8(wstring(pUnicode))));
			hasUnicode = true;
			GlobalUnlock(hData);
		}
	}

	if (!hasHTML && !hasUnicode) {
		return false;
	}

	EmptyClipboard();

	if (hasHTML) {
		size_t bytes = (dataHTML.size() + 1) * sizeof(char);
		HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
		if (hMem) {
			void* pMem = GlobalLock(hMem);
			if (pMem) {
				memcpy(pMem, dataHTML.c_str(), bytes);
				GlobalUnlock(hMem);
				if (!SetClipboardData(CF_HTML, hMem)) {
					GlobalFree(hMem);
				}
			} else {
				GlobalFree(hMem);
			}
		}
	}

	if (hasUnicode) {
		size_t bytes = (dataUnicode.size() + 1) * sizeof(wchar_t);
		HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
		if (hMem) {
			void* pMem = GlobalLock(hMem);
			if (pMem) {
				memcpy(pMem, dataUnicode.c_str(), bytes);
				GlobalUnlock(hMem);
				if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
					GlobalFree(hMem);
				}
			} else {
				GlobalFree(hMem);
			}
		}
	}

	return true;
}

DWORD OpenKeyHelper::getVersionNumber() {
	static const DWORD cachedVersion = []() -> DWORD {
		TCHAR szFilename[MAX_PATH + 1] = { 0 };
		if (GetModuleFileName(NULL, szFilename, MAX_PATH) == 0) {
			return 0;
		}

		DWORD dummy = 0;
		UINT dwSize = GetFileVersionInfoSize(szFilename, &dummy);
		if (dwSize == 0) {
			return 0;
		}
		std::vector<BYTE> versionBuf(dwSize);

		if (!GetFileVersionInfo(szFilename, NULL, dwSize, versionBuf.data())) {
			return 0;
		}

		LPBYTE lpBuffer = NULL;
		if (VerQueryValue(versionBuf.data(), _T("\\"), reinterpret_cast<VOID**>(&lpBuffer), &dwSize)) {
			if (dwSize) {
				VS_FIXEDFILEINFO* ver = reinterpret_cast<VS_FIXEDFILEINFO*>(lpBuffer);
				if (ver->dwSignature == 0xfeef04bd) {
					return ((ver->dwFileVersionMS >> 16) & 0xffff) |
						(((ver->dwFileVersionMS >> 0) & 0xffff) << 8) |
						(((ver->dwFileVersionLS >> 16) & 0xffff) << 16);
				}
			}
		}
		return 0;
	}();
	return cachedVersion;
}

wstring OpenKeyHelper::getVersionString() {
	static const wstring cachedVersionText = []() -> wstring {
		TCHAR versionBuffer[64] = { 0 };
		DWORD ver = getVersionNumber();
		wsprintfW(versionBuffer, _T("%d.%d.%d"), ver & 0xFF, (ver >> 8) & 0xFF, (ver >> 16) & 0xFF);
		return wstring(versionBuffer);
	}();
	return cachedVersionText;
}