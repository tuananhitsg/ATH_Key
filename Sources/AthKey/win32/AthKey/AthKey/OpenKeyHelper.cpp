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
#include <ole2.h>
#include <taskschd.h>
#include <wrl/client.h>

#pragma comment(lib, "version.lib")
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "oleaut32.lib")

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

namespace {

class ScopedBstr {
public:
	explicit ScopedBstr(const wchar_t* text = nullptr)
		: raw(text != nullptr ? SysAllocString(text) : nullptr) {}

	~ScopedBstr() {
		if (raw != nullptr) {
			SysFreeString(raw);
		}
	}

	ScopedBstr(const ScopedBstr&) = delete;
	ScopedBstr& operator=(const ScopedBstr&) = delete;

	BSTR get() const {
		return raw;
	}

	BSTR* address() {
		if (raw != nullptr) {
			SysFreeString(raw);
			raw = nullptr;
		}
		return &raw;
	}

private:
	BSTR raw = nullptr;
};

class ScopedComInit {
public:
	ScopedComInit() {
		HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		shouldUninitialize = SUCCEEDED(hr);
		isReady = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
	}

	~ScopedComInit() {
		if (shouldUninitialize) {
			CoUninitialize();
		}
	}

	ScopedComInit(const ScopedComInit&) = delete;
	ScopedComInit& operator=(const ScopedComInit&) = delete;

	bool ready() const {
		return isReady;
	}

private:
	bool shouldUninitialize = false;
	bool isReady = false;
};

std::wstring stripOuterQuotes(std::wstring text) {
	if (text.size() >= 2 && text.front() == L'"' && text.back() == L'"') {
		return text.substr(1, text.size() - 2);
	}
	return text;
}

std::wstring queryCurrentAccountName() {
	HANDLE token = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
		return L"";
	}
	DWORD tokenLen = 0;
	GetTokenInformation(token, TokenUser, nullptr, 0, &tokenLen);
	if (tokenLen == 0) {
		CloseHandle(token);
		return L"";
	}
	std::vector<BYTE> tokenBuf(tokenLen);
	if (!GetTokenInformation(token, TokenUser, tokenBuf.data(), tokenLen, &tokenLen)) {
		CloseHandle(token);
		return L"";
	}
	CloseHandle(token);

	auto* tokenUser = reinterpret_cast<TOKEN_USER*>(tokenBuf.data());
	DWORD nameLen = 0;
	DWORD domainLen = 0;
	SID_NAME_USE sidUse = SidTypeUnknown;
	LookupAccountSidW(nullptr, tokenUser->User.Sid, nullptr, &nameLen, nullptr, &domainLen, &sidUse);
	if (nameLen == 0) {
		return L"";
	}
	std::wstring name(nameLen, L'\0');
	std::wstring domain(domainLen, L'\0');
	if (!LookupAccountSidW(
			nullptr,
			tokenUser->User.Sid,
			&name[0],
			&nameLen,
			domainLen > 0 ? &domain[0] : nullptr,
			&domainLen,
			&sidUse)) {
		return L"";
	}
	name.resize(nameLen);
	domain.resize(domainLen);
	if (!domain.empty()) {
		return domain + L"\\" + name;
	}
	return name;
}

HRESULT openRootTaskFolder(
	Microsoft::WRL::ComPtr<ITaskService>& outService,
	Microsoft::WRL::ComPtr<ITaskFolder>& outRootFolder
) {
	HRESULT hr = CoCreateInstance(
		CLSID_TaskScheduler,
		nullptr,
		CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(&outService)
	);
	if (FAILED(hr) || !outService) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	VARIANT emptyVar;
	VariantInit(&emptyVar);
	hr = outService->Connect(emptyVar, emptyVar, emptyVar, emptyVar);
	if (FAILED(hr)) {
		return hr;
	}
	ScopedBstr rootPath(L"\\");
	hr = outService->GetFolder(rootPath.get(), &outRootFolder);
	if (FAILED(hr) || !outRootFolder) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	return S_OK;
}

bool hasScheduledTask(ITaskFolder* folder, const wchar_t* taskName) {
	if (folder == nullptr || taskName == nullptr) {
		return false;
	}
	ScopedBstr name(taskName);
	Microsoft::WRL::ComPtr<IRegisteredTask> task;
	return SUCCEEDED(folder->GetTask(name.get(), &task)) && task != nullptr;
}

HRESULT deleteScheduledTaskIfPresent(ITaskFolder* folder, const wchar_t* taskName) {
	if (!hasScheduledTask(folder, taskName)) {
		return S_OK;
	}
	ScopedBstr name(taskName);
	return folder->DeleteTask(name.get(), 0);
}

bool isAdminStartupTaskUpToDate(
	ITaskFolder* folder,
	const wchar_t* taskName,
	const std::wstring& exePath,
	const wchar_t* expectedArgs
) {
	if (folder == nullptr || taskName == nullptr) {
		return false;
	}
	ScopedBstr name(taskName);
	Microsoft::WRL::ComPtr<IRegisteredTask> registeredTask;
	if (FAILED(folder->GetTask(name.get(), &registeredTask)) || !registeredTask) {
		return false;
	}

	VARIANT_BOOL isEnabled = VARIANT_FALSE;
	if (FAILED(registeredTask->get_Enabled(&isEnabled)) || isEnabled == VARIANT_FALSE) {
		return false;
	}

	Microsoft::WRL::ComPtr<ITaskDefinition> taskDef;
	if (FAILED(registeredTask->get_Definition(&taskDef)) || !taskDef) {
		return false;
	}

	Microsoft::WRL::ComPtr<IPrincipal> principal;
	if (FAILED(taskDef->get_Principal(&principal)) || !principal) {
		return false;
	}
	TASK_RUNLEVEL_TYPE runLevel = TASK_RUNLEVEL_LUA;
	if (FAILED(principal->get_RunLevel(&runLevel)) || runLevel != TASK_RUNLEVEL_HIGHEST) {
		return false;
	}

	Microsoft::WRL::ComPtr<ITaskSettings> settings;
	if (FAILED(taskDef->get_Settings(&settings)) || !settings) {
		return false;
	}
	VARIANT_BOOL disallowOnBatteries = VARIANT_TRUE;
	VARIANT_BOOL stopOnBatteries = VARIANT_TRUE;
	ScopedBstr timeLimit;
	if (FAILED(settings->get_DisallowStartIfOnBatteries(&disallowOnBatteries)) ||
		disallowOnBatteries != VARIANT_FALSE ||
		FAILED(settings->get_StopIfGoingOnBatteries(&stopOnBatteries)) ||
		stopOnBatteries != VARIANT_FALSE ||
		FAILED(settings->get_ExecutionTimeLimit(timeLimit.address())) ||
		timeLimit.get() == nullptr ||
		_wcsicmp(timeLimit.get(), L"PT0S") != 0) {
		return false;
	}

	Microsoft::WRL::ComPtr<IActionCollection> actions;
	if (FAILED(taskDef->get_Actions(&actions)) || !actions) {
		return false;
	}
	LONG actionCount = 0;
	if (FAILED(actions->get_Count(&actionCount)) || actionCount != 1) {
		return false;
	}
	Microsoft::WRL::ComPtr<IAction> action;
	if (FAILED(actions->get_Item(1, &action)) || !action) {
		return false;
	}
	Microsoft::WRL::ComPtr<IExecAction> execAction;
	if (FAILED(action.As(&execAction)) || !execAction) {
		return false;
	}

	ScopedBstr currentPath;
	ScopedBstr currentArgs;
	if (FAILED(execAction->get_Path(currentPath.address())) || currentPath.get() == nullptr) {
		return false;
	}
	std::wstring normalizedPath = stripOuterQuotes(currentPath.get());
	if (_wcsicmp(normalizedPath.c_str(), exePath.c_str()) != 0) {
		return false;
	}
	execAction->get_Arguments(currentArgs.address());
	const wchar_t* actualArgs = currentArgs.get() != nullptr ? currentArgs.get() : L"";
	return wcscmp(actualArgs, expectedArgs != nullptr ? expectedArgs : L"") == 0;
}

HRESULT upsertAdminStartupTask(
	ITaskService* service,
	ITaskFolder* folder,
	const wchar_t* taskName,
	const std::wstring& exePath,
	const wchar_t* args
) {
	if (service == nullptr || folder == nullptr || taskName == nullptr || exePath.empty()) {
		return E_INVALIDARG;
	}
	if (isAdminStartupTaskUpToDate(folder, taskName, exePath, args)) {
		return S_OK;
	}

	Microsoft::WRL::ComPtr<ITaskDefinition> taskDef;
	HRESULT hr = service->NewTask(0, &taskDef);
	if (FAILED(hr) || !taskDef) {
		return FAILED(hr) ? hr : E_FAIL;
	}

	Microsoft::WRL::ComPtr<IRegistrationInfo> regInfo;
	if (SUCCEEDED(taskDef->get_RegistrationInfo(&regInfo)) && regInfo) {
		ScopedBstr author(L"AthKey");
		regInfo->put_Author(author.get());
	}

	Microsoft::WRL::ComPtr<IPrincipal> principal;
	hr = taskDef->get_Principal(&principal);
	if (FAILED(hr) || !principal) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN);
	hr = principal->put_RunLevel(TASK_RUNLEVEL_HIGHEST);
	if (FAILED(hr)) {
		return hr;
	}

	Microsoft::WRL::ComPtr<ITaskSettings> settings;
	hr = taskDef->get_Settings(&settings);
	if (FAILED(hr) || !settings) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	ScopedBstr unlimitedDuration(L"PT0S");
	settings->put_Enabled(VARIANT_TRUE);
	settings->put_StartWhenAvailable(VARIANT_TRUE);
	settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE);
	settings->put_StopIfGoingOnBatteries(VARIANT_FALSE);
	settings->put_ExecutionTimeLimit(unlimitedDuration.get());
	settings->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW);
	settings->put_AllowDemandStart(VARIANT_TRUE);

	Microsoft::WRL::ComPtr<ITriggerCollection> triggers;
	hr = taskDef->get_Triggers(&triggers);
	if (FAILED(hr) || !triggers) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	Microsoft::WRL::ComPtr<ITrigger> trigger;
	hr = triggers->Create(TASK_TRIGGER_LOGON, &trigger);
	if (FAILED(hr) || !trigger) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	Microsoft::WRL::ComPtr<ILogonTrigger> logonTrigger;
	hr = trigger.As(&logonTrigger);
	if (FAILED(hr) || !logonTrigger) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	logonTrigger->put_Enabled(VARIANT_TRUE);
	std::wstring accountName = queryCurrentAccountName();
	if (!accountName.empty()) {
		ScopedBstr userBstr(accountName.c_str());
		logonTrigger->put_UserId(userBstr.get());
	}

	Microsoft::WRL::ComPtr<IActionCollection> actions;
	hr = taskDef->get_Actions(&actions);
	if (FAILED(hr) || !actions) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	Microsoft::WRL::ComPtr<IAction> action;
	hr = actions->Create(TASK_ACTION_EXEC, &action);
	if (FAILED(hr) || !action) {
		return FAILED(hr) ? hr : E_FAIL;
	}
	Microsoft::WRL::ComPtr<IExecAction> execAction;
	hr = action.As(&execAction);
	if (FAILED(hr) || !execAction) {
		return FAILED(hr) ? hr : E_FAIL;
	}

	std::wstring quotedPath = L"\"" + exePath + L"\"";
	ScopedBstr pathBstr(quotedPath.c_str());
	hr = execAction->put_Path(pathBstr.get());
	if (FAILED(hr)) {
		return hr;
	}
	if (args != nullptr && args[0] != L'\0') {
		ScopedBstr argsBstr(args);
		hr = execAction->put_Arguments(argsBstr.get());
		if (FAILED(hr)) {
			return hr;
		}
	}
	size_t slashPos = exePath.find_last_of(L"\\/");
	if (slashPos != std::wstring::npos) {
		std::wstring exeDir = exePath.substr(0, slashPos);
		ScopedBstr workDirBstr(exeDir.c_str());
		execAction->put_WorkingDirectory(workDirBstr.get());
	}

	VARIANT emptyVar;
	VariantInit(&emptyVar);
	ScopedBstr nameBstr(taskName);
	Microsoft::WRL::ComPtr<IRegisteredTask> registeredTask;
	hr = folder->RegisterTaskDefinition(
		nameBstr.get(),
		taskDef.Get(),
		TASK_CREATE_OR_UPDATE,
		emptyVar,
		emptyVar,
		TASK_LOGON_INTERACTIVE_TOKEN,
		emptyVar,
		&registeredTask
	);
	if (FAILED(hr) && !accountName.empty()) {
		logonTrigger->put_UserId(nullptr);
		registeredTask.Reset();
		hr = folder->RegisterTaskDefinition(
			nameBstr.get(),
			taskDef.Get(),
			TASK_CREATE_OR_UPDATE,
			emptyVar,
			emptyVar,
			TASK_LOGON_INTERACTIVE_TOKEN,
			emptyVar,
			&registeredTask
		);
	}
	return hr;
}

void deleteRunValueIfPresent(HKEY runKey, LPCWSTR valueName) {
	DWORD type = 0;
	if (RegQueryValueExW(runKey, valueName, nullptr, &type, nullptr, nullptr) == ERROR_SUCCESS) {
		RegDeleteValueW(runKey, valueName);
	}
}

bool ensureRunValue(HKEY runKey, LPCWSTR valueName, const std::wstring& expectedCmd) {
	DWORD type = 0;
	DWORD byteLen = 0;
	if (RegQueryValueExW(runKey, valueName, nullptr, &type, nullptr, &byteLen) == ERROR_SUCCESS &&
		type == REG_SZ &&
		byteLen >= sizeof(wchar_t)) {
		std::vector<wchar_t> currentBuf(byteLen / sizeof(wchar_t) + 1, L'\0');
		DWORD readBytes = byteLen;
		if (RegQueryValueExW(runKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(currentBuf.data()), &readBytes) == ERROR_SUCCESS) {
			if (wcscmp(currentBuf.data(), expectedCmd.c_str()) == 0) {
				return true;
			}
		}
	}
	DWORD writeBytes = static_cast<DWORD>((expectedCmd.size() + 1) * sizeof(wchar_t));
	return RegSetValueExW(
		runKey,
		valueName,
		0,
		REG_SZ,
		reinterpret_cast<const BYTE*>(expectedCmd.c_str()),
		writeBytes
	) == ERROR_SUCCESS;
}

}

bool OpenKeyHelper::syncRunOnStartup(bool shouldRunWithWindows, bool shouldRunAsAdmin) {
	std::wstring exePath = getFullPath();
	std::wstring runCmd = L"\"" + exePath + L"\" --silent";

	HKEY runKey = nullptr;
	bool hasRunKey = RegOpenKeyExW(
		HKEY_CURRENT_USER,
		_runOnStartupKeyPath,
		0,
		KEY_SET_VALUE | KEY_QUERY_VALUE,
		&runKey
	) == ERROR_SUCCESS;

	ScopedComInit comInit;
	Microsoft::WRL::ComPtr<ITaskService> taskService;
	Microsoft::WRL::ComPtr<ITaskFolder> rootFolder;
	bool hasTaskFolder = comInit.ready() && SUCCEEDED(openRootTaskFolder(taskService, rootFolder));

	if (hasTaskFolder) {
		deleteScheduledTaskIfPresent(rootFolder.Get(), L"OpenKey");
	}
	if (hasRunKey) {
		deleteRunValueIfPresent(runKey, L"OpenKey");
	}

	bool isSynced = true;
	if (!shouldRunWithWindows) {
		if (hasRunKey) {
			deleteRunValueIfPresent(runKey, L"AthKey");
		}
		if (hasTaskFolder) {
			if (FAILED(deleteScheduledTaskIfPresent(rootFolder.Get(), L"AthKey"))) {
				isSynced = false;
			}
		} else {
			isSynced = false;
		}
	} else if (shouldRunAsAdmin) {
		bool hasAdminTask = false;
		if (hasTaskFolder) {
			HRESULT hr = upsertAdminStartupTask(
				taskService.Get(),
				rootFolder.Get(),
				L"AthKey",
				exePath,
				L"--silent"
			);
			if (SUCCEEDED(hr)) {
				hasAdminTask = true;
			} else {
				hasAdminTask = hasScheduledTask(rootFolder.Get(), L"AthKey");
				isSynced = false;
			}
		} else {
			isSynced = false;
		}

		if (hasRunKey) {
			if (hasAdminTask) {
				deleteRunValueIfPresent(runKey, L"AthKey");
			} else {
				ensureRunValue(runKey, L"AthKey", runCmd);
			}
		}
	} else {
		if (hasRunKey) {
			if (!ensureRunValue(runKey, L"AthKey", runCmd)) {
				isSynced = false;
			}
		} else {
			isSynced = false;
		}
		if (hasTaskFolder) {
			if (FAILED(deleteScheduledTaskIfPresent(rootFolder.Get(), L"AthKey"))) {
				isSynced = false;
			}
		}
	}

	if (hasRunKey) {
		RegCloseKey(runKey);
	}
	return isSynced;
}

void OpenKeyHelper::registerRunOnStartup(const int& val) {
	syncRunOnStartup(val != 0, vRunAsAdmin != 0);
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