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
#include "IpcServer.h"
#include "MediaStore.h"
#include <imm.h>

#pragma comment(lib, "imm32")
#define IMC_GETOPENSTATUS 0x0005

#define MASK_SHIFT				0x01
#define MASK_CONTROL			0x02
#define MASK_ALT				0x04
#define MASK_CAPITAL			0x08
#define MASK_NUMLOCK			0x10
#define MASK_WIN				0x20
#define MASK_SCROLL				0x40

#define OTHER_CONTROL_KEY (_flag & MASK_ALT) || (_flag & MASK_CONTROL)
#define DYNA_DATA(macro, pos) (macro ? pData->macroData[pos] : pData->charData[pos])
#define EMPTY_HOTKEY 0xFE0000FE

struct SavedClipboardFormat {
	UINT format = 0;
	vector<BYTE> bytes;
};

constexpr size_t kMaxClipboardBackupBytes = 8 * 1024 * 1024;

static UINT_PTR _restoreClipboardTimerId = 0;
static bool _hasSavedClipboard = false;
static DWORD _injectedClipboardSeq = 0;
static vector<SavedClipboardFormat> _savedClipboardFormats;

static bool hasNonTextClipboardFormat() {
	return IsClipboardFormatAvailable(CF_BITMAP) ||
		IsClipboardFormatAvailable(CF_DIB) ||
		IsClipboardFormatAvailable(CF_DIBV5) ||
		IsClipboardFormatAvailable(CF_HDROP) ||
		IsClipboardFormatAvailable(CF_ENHMETAFILE) ||
		IsClipboardFormatAvailable(CF_METAFILEPICT);
}

static bool backupClipboardFormats(vector<SavedClipboardFormat>& outFormats) {
	outFormats.clear();
	if (hasNonTextClipboardFormat()) {
		return false;
	}
	if (!OpenClipboard(nullptr)) {
		return false;
	}
	int totalFormats = CountClipboardFormats();
	if (totalFormats == 0) {
		CloseClipboard();
		return true;
	}

	const UINT targetFormats[] = {
		CF_UNICODETEXT,
		static_cast<UINT>(CF_HTML),
		static_cast<UINT>(CF_RTF)
	};
	size_t totalBytes = 0;
	for (UINT fmt : targetFormats) {
		if (!IsClipboardFormatAvailable(fmt)) {
			continue;
		}
		HANDLE hData = GetClipboardData(fmt);
		if (hData == nullptr) {
			continue;
		}
		SIZE_T dataSize = GlobalSize(hData);
		if (dataSize == 0) {
			continue;
		}
		if (dataSize > kMaxClipboardBackupBytes || totalBytes + dataSize > kMaxClipboardBackupBytes) {
			CloseClipboard();
			outFormats.clear();
			return false;
		}
		const BYTE* locked = static_cast<const BYTE*>(GlobalLock(hData));
		if (locked == nullptr) {
			continue;
		}
		SavedClipboardFormat entry;
		entry.format = fmt;
		entry.bytes.assign(locked, locked + dataSize);
		GlobalUnlock(hData);
		totalBytes += dataSize;
		outFormats.push_back(std::move(entry));
	}
	CloseClipboard();
	if (outFormats.empty()) {
		return false;
	}
	return true;
}

static void restoreSavedClipboardFormats(const vector<SavedClipboardFormat>& formats) {
	if (!OpenClipboard(nullptr)) {
		return;
	}
	EmptyClipboard();
	for (const SavedClipboardFormat& entry : formats) {
		if (entry.bytes.empty()) {
			continue;
		}
		HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, entry.bytes.size());
		if (hMem == nullptr) {
			continue;
		}
		void* dst = GlobalLock(hMem);
		if (dst == nullptr) {
			GlobalFree(hMem);
			continue;
		}
		memcpy(dst, entry.bytes.data(), entry.bytes.size());
		GlobalUnlock(hMem);
		if (!SetClipboardData(entry.format, hMem)) {
			GlobalFree(hMem);
		}
	}
	CloseClipboard();
}

static bool isChromiumBrowser(const string& exeName) {
	for (const string& app : vChromiumApps) {
		if (_stricmp(app.c_str(), exeName.c_str()) == 0) {
			return true;
		}
	}
	return false;
}

extern int vSendKeyStepByStep;
extern int vUseGrayIcon;
extern int vShowOnStartUp;
extern int vRunWithWindows;

static HHOOK hKeyboardHook;
static HWINEVENTHOOK hSystemEvent;
static HWND rawInputWnd = nullptr;
static bool isMouseSinkRegistered = false;
static KBDLLHOOKSTRUCT* keyboardData;
static vKeyHookState* pData;
static vector<Uint16> _syncKey;
static Uint32 _flag = 0, _lastFlag = 0, _privateFlag;
static bool _flagChanged = false, _isFlagKey;
static Uint16 _keycode;
static Uint16 _newChar, _newCharHi;

static vector<Uint16> _newCharString;
static Uint16 _newCharSize;
static bool _willSendControlKey = false;

static Uint16 _uniChar[2];
static int _i, _j, _k;
static Uint32 _tempChar;

static string macroText, macroContent;
static int _languageTemp = 0;
static vector<Byte> savedSmartSwitchKeyData;
static string lastSmartSwitchTargetApp;
static bool hasFallbackLanguage = false;
static int fallbackLanguage = 1;
static bool hasFallbackCodeTable = false;
static int fallbackCodeTable = 0;

static bool _hasJustUsedHotKey = false;

static INPUT backspaceEvent[2];
static INPUT keyEvent[2];
static vector<INPUT> batchedInputs;

constexpr wchar_t kRawInputWindowClass[] = L"AthKeyRawInputSinkClass";
constexpr USHORT kHidUsagePageGeneric = 0x01;
constexpr USHORT kHidUsageGenericMouse = 0x02;
constexpr USHORT kMouseButtonResetMask =
	RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_LEFT_BUTTON_UP |
	RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_UP |
	RI_MOUSE_MIDDLE_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_UP |
	RI_MOUSE_BUTTON_4_DOWN | RI_MOUSE_BUTTON_4_UP |
	RI_MOUSE_BUTTON_5_DOWN | RI_MOUSE_BUTTON_5_UP;

LRESULT CALLBACK keyboardHookProcess(int nCode, WPARAM wParam, LPARAM lParam);
VOID CALLBACK winEventProcCallback(HWINEVENTHOOK hWinEventHook, DWORD dwEvent, HWND hwnd, LONG idObject, LONG idChild, DWORD dwEventThread, DWORD dwmsEventTime);

static void drainPendingRawInputMessages() {
	if (rawInputWnd == nullptr) {
		return;
	}
	MSG pendingMsg{};
	for (int i = 0; i < 512; ++i) {
		if (!PeekMessageW(&pendingMsg, rawInputWnd, WM_INPUT, WM_INPUT, PM_REMOVE)) {
			break;
		}
	}
}

static void setRawInputMouseSinkEnabled(bool shouldEnable) {
	if (rawInputWnd == nullptr) {
		isMouseSinkRegistered = false;
		return;
	}
	if (shouldEnable == isMouseSinkRegistered) {
		return;
	}

	RAWINPUTDEVICE rid{};
	rid.usUsagePage = kHidUsagePageGeneric;
	rid.usUsage = kHidUsageGenericMouse;
	if (shouldEnable) {
		rid.dwFlags = RIDEV_INPUTSINK;
		rid.hwndTarget = rawInputWnd;
		if (RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
			isMouseSinkRegistered = true;
		}
		return;
	}

	rid.dwFlags = RIDEV_REMOVE;
	rid.hwndTarget = nullptr;
	RegisterRawInputDevices(&rid, 1, sizeof(rid));
	isMouseSinkRegistered = false;
	drainPendingRawInputMessages();
}

static bool shouldEnableRawInputMouseSink() {
	return hasActiveTypingSession() || !_syncKey.empty();
}

static void syncRawInputMouseSink() {
	setRawInputMouseSinkEnabled(shouldEnableRawInputMouseSink());
}

struct RawInputSinkSyncGuard {
	~RawInputSinkSyncGuard() {
		syncRawInputMouseSink();
	}
};

static LRESULT CALLBACK rawInputWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	if (uMsg != WM_INPUT || !isMouseSinkRegistered) {
		return DefWindowProcW(hwnd, uMsg, wParam, lParam);
	}

	RAWINPUT raw{};
	UINT size = sizeof(raw);
	UINT copied = GetRawInputData(
		reinterpret_cast<HRAWINPUT>(lParam),
		RID_INPUT,
		&raw,
		&size,
		sizeof(RAWINPUTHEADER)
	);
	if (copied != static_cast<UINT>(-1) &&
		copied > 0 &&
		raw.header.dwType == RIM_TYPEMOUSE &&
		raw.data.mouse.usButtonFlags != 0 &&
		(raw.data.mouse.usButtonFlags & kMouseButtonResetMask) != 0) {
		vKeyHandleEvent(vKeyEvent::Mouse, vKeyEventState::MouseDown, 0);
		_syncKey.clear();
		setRawInputMouseSinkEnabled(false);
	}

	return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

static void initRawInputMouseSink(HINSTANCE hInstance) {
	if (rawInputWnd != nullptr) {
		return;
	}

	WNDCLASSEXW wcex{};
	wcex.cbSize = sizeof(wcex);
	wcex.lpfnWndProc = rawInputWndProc;
	wcex.hInstance = hInstance;
	wcex.lpszClassName = kRawInputWindowClass;
	if (!RegisterClassExW(&wcex) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
		return;
	}

	rawInputWnd = CreateWindowExW(
		0,
		kRawInputWindowClass,
		L"",
		0,
		0,
		0,
		0,
		0,
		HWND_MESSAGE,
		nullptr,
		hInstance,
		nullptr
	);
	isMouseSinkRegistered = false;
}

static void freeRawInputMouseSink() {
	if (rawInputWnd == nullptr) {
		isMouseSinkRegistered = false;
		return;
	}
	setRawInputMouseSinkEnabled(false);
	DestroyWindow(rawInputWnd);
	rawInputWnd = nullptr;
}

void OpenKeyFree() {
	freeRawInputMouseSink();
	if (hKeyboardHook != nullptr) {
		UnhookWindowsHookEx(hKeyboardHook);
		hKeyboardHook = nullptr;
	}
	if (hSystemEvent != nullptr) {
		UnhookWinEvent(hSystemEvent);
		hSystemEvent = nullptr;
	}
	if (_restoreClipboardTimerId != 0) {
		KillTimer(NULL, _restoreClipboardTimerId);
		_restoreClipboardTimerId = 0;
	}
	if (_hasSavedClipboard && GetClipboardSequenceNumber() == _injectedClipboardSeq) {
		restoreSavedClipboardFormats(_savedClipboardFormats);
	}
	_savedClipboardFormats.clear();
	_injectedClipboardSeq = 0;
	_hasSavedClipboard = false;
	ConfigStore::getInstance().flush();
	MediaStore::getInstance().shutdown();
	ConfigStore::getInstance().shutdown();
}

void OpenKeyInit() {
	pData = (vKeyHookState*)vKeyInit();
	batchedInputs.reserve(128);
	ConfigStore::getInstance().loadAndApply();

	//pre-create back key
	backspaceEvent[0].type = INPUT_KEYBOARD;
	backspaceEvent[0].ki.dwFlags = 0;
	backspaceEvent[0].ki.wVk = VK_BACK;
	backspaceEvent[0].ki.wScan = 0;
	backspaceEvent[0].ki.time = 0;
	backspaceEvent[0].ki.dwExtraInfo = 1;

	backspaceEvent[1].type = INPUT_KEYBOARD;
	backspaceEvent[1].ki.dwFlags = KEYEVENTF_KEYUP;
	backspaceEvent[1].ki.wVk = VK_BACK;
	backspaceEvent[1].ki.wScan = 0;
	backspaceEvent[1].ki.time = 0;
	backspaceEvent[1].ki.dwExtraInfo = 1;

	//get key state
	_flag = 0;
	if (GetKeyState(VK_LSHIFT) < 0 || GetKeyState(VK_RSHIFT) < 0) _flag |= MASK_SHIFT;
	if (GetKeyState(VK_LCONTROL) < 0 || GetKeyState(VK_RCONTROL) < 0) _flag |= MASK_CONTROL;
	if (GetKeyState(VK_LMENU) < 0 || GetKeyState(VK_RMENU) < 0) _flag |= MASK_ALT;
	if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) _flag |= MASK_WIN;
	if (GetKeyState(VK_NUMLOCK) < 0) _flag |= MASK_NUMLOCK;
	if (GetKeyState(VK_CAPITAL) == 1) _flag |= MASK_CAPITAL;
	if (GetKeyState(VK_SCROLL) < 0) _flag |= MASK_SCROLL;

	HINSTANCE hInstance = GetModuleHandle(NULL);
	hKeyboardHook = SetWindowsHookEx(WH_KEYBOARD_LL, keyboardHookProcess, hInstance, 0);
	initRawInputMouseSink(hInstance);
	hSystemEvent = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, winEventProcCallback, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

void saveSmartSwitchKeyData() {
	ConfigStore::getInstance().scheduleSaveSmartSwitch();
}

void invalidateSmartSwitchTargetCache() {
	lastSmartSwitchTargetApp.clear();
}

void syncSmartSwitchConfiguration() {
	lastSmartSwitchTargetApp.clear();
	if (!vUseSmartSwitchKey || shouldAutoLearnApp) {
		hasFallbackLanguage = false;
	}
	if (!vRememberCode || shouldAutoLearnApp) {
		hasFallbackCodeTable = false;
	}
}

void resetTypingSession() {
	resetAllTypingState();
	_syncKey.clear();
	syncRawInputMouseSink();
}

static void InsertKeyLength(const Uint8& len) {
	_syncKey.push_back(len);
}

static inline void prepareKeyEvent(INPUT& input, const Uint16& keycode, const bool& isPress, const DWORD& flag=0) {
	input.type = INPUT_KEYBOARD;
	input.ki.dwFlags = isPress ? flag : flag|KEYEVENTF_KEYUP;
	input.ki.wVk = keycode;
	input.ki.wScan = 0;
	input.ki.time = 0;
	input.ki.dwExtraInfo = 1;
}

static inline void prepareUnicodeEvent(INPUT& input, const Uint16& unicode, const bool& isPress) {
	input.type = INPUT_KEYBOARD;
	input.ki.wVk = 0;
	input.ki.wScan = unicode;
	input.ki.time = 0;
	input.ki.dwFlags = (isPress ? 0 : KEYEVENTF_KEYUP) | KEYEVENTF_UNICODE;
	input.ki.dwExtraInfo = 1;
}

static inline void appendKeyEvent(vector<INPUT>& out, const Uint16& keycode, const bool& isPress, const DWORD& flag = 0) {
	INPUT input{};
	prepareKeyEvent(input, keycode, isPress, flag);
	out.push_back(input);
}

static inline void appendUnicodeEvent(vector<INPUT>& out, const Uint16& unicode, const bool& isPress) {
	INPUT input{};
	prepareUnicodeEvent(input, unicode, isPress);
	out.push_back(input);
}

static bool isMetroTarget() {
	return vSupportMetroApp && OpenKeyHelper::getLastAppExecuteName().compare("ApplicationFrameHost.exe") == 0;
}

static void appendKeyCodeEvents(vector<INPUT>& out, Uint32 code) {
	_newChar = static_cast<Uint16>(code);
	if (!(code & CHAR_CODE_MASK)) {
		if (IS_DOUBLE_CODE(vCodeTable)) {
			InsertKeyLength(1);
		}
		_newChar = keyCodeToCharacter(code);
		if (_newChar == 0) {
			_newChar = static_cast<Uint16>(code);
			appendKeyEvent(out, _newChar, true);
			appendKeyEvent(out, _newChar, false);
		} else {
			appendUnicodeEvent(out, _newChar, true);
			appendUnicodeEvent(out, _newChar, false);
		}
		return;
	}

	if (vCodeTable == 0) {
		appendUnicodeEvent(out, _newChar, true);
		appendUnicodeEvent(out, _newChar, false);
	} else if (vCodeTable == 1 || vCodeTable == 2 || vCodeTable == 4) {
		_newCharHi = HIBYTE(_newChar);
		_newChar = LOBYTE(_newChar);
		appendUnicodeEvent(out, _newChar, true);
		appendUnicodeEvent(out, _newChar, false);
		if (_newCharHi > 32) {
			if (vCodeTable == 2) {
				InsertKeyLength(2);
			}
			appendUnicodeEvent(out, _newCharHi, true);
			appendUnicodeEvent(out, _newCharHi, false);
		} else if (vCodeTable == 2) {
			InsertKeyLength(1);
		}
	} else if (vCodeTable == 3) {
		_newCharHi = (_newChar >> 13);
		_newChar &= 0x1FFF;
		_uniChar[0] = _newChar;
		_uniChar[1] = _newCharHi > 0 ? _unicodeCompoundMark[_newCharHi - 1] : 0;
		InsertKeyLength(_newCharHi > 0 ? 2 : 1);
		appendUnicodeEvent(out, _uniChar[0], true);
		appendUnicodeEvent(out, _uniChar[0], false);
		if (_newCharHi > 0) {
			appendUnicodeEvent(out, _uniChar[1], true);
			appendUnicodeEvent(out, _uniChar[1], false);
		}
	}
}

static void appendBackspaceEvents(vector<INPUT>& out) {
	appendKeyEvent(out, VK_BACK, true);
	appendKeyEvent(out, VK_BACK, false);
	if (IS_DOUBLE_CODE(vCodeTable) && !_syncKey.empty()) {
		if (_syncKey.back() > 1) {
			appendKeyEvent(out, VK_BACK, true);
			appendKeyEvent(out, VK_BACK, false);
		}
		_syncKey.pop_back();
	}
}

static void appendEmptyCharEvents(vector<INPUT>& out) {
	if (IS_DOUBLE_CODE(vCodeTable)) {
		InsertKeyLength(1);
	}
	_newChar = 0x202F;
	appendUnicodeEvent(out, _newChar, true);
	appendUnicodeEvent(out, _newChar, false);
}

static void appendPureCharEvents(vector<INPUT>& out, Uint16 ch) {
	if (ch == L'\n') {
		appendKeyCodeEvents(out, VK_RETURN);
	} else if (ch < 128) {
		appendKeyCodeEvents(out, ch);
	} else {
		appendUnicodeEvent(out, ch, true);
		appendUnicodeEvent(out, ch, false);
		if (IS_DOUBLE_CODE(vCodeTable)) {
			InsertKeyLength(1);
		}
	}
}

static void SendCombineKey(const Uint16& key1, const Uint16& key2, const DWORD& flagKey1=0, const DWORD& flagKey2 = 0) {
	prepareKeyEvent(keyEvent[0], key1, true, flagKey1);
	SendInput(1, keyEvent, sizeof(INPUT));

	prepareKeyEvent(keyEvent[0], key2, true, flagKey2);
	prepareKeyEvent(keyEvent[1], key2, false, flagKey2);
	SendInput(2, keyEvent, sizeof(INPUT));

	prepareKeyEvent(keyEvent[0], key1, false, flagKey1);
	SendInput(1, keyEvent, sizeof(INPUT));
}

static void SendKeyCode(Uint32 data) {
	_newChar = (Uint16)data;
	if (!(data & CHAR_CODE_MASK)) {
		if (IS_DOUBLE_CODE(vCodeTable)) //VNI
			InsertKeyLength(1);

		_newChar = keyCodeToCharacter(data);
		if (_newChar == 0) {
			_newChar = (Uint16)data;
			prepareKeyEvent(keyEvent[0], _newChar, true);
			prepareKeyEvent(keyEvent[1], _newChar, false);
			SendInput(2, keyEvent, sizeof(INPUT));
		} else {
			prepareUnicodeEvent(keyEvent[0], _newChar, true);
			prepareUnicodeEvent(keyEvent[1], _newChar, false);
			SendInput(2, keyEvent, sizeof(INPUT));
		}
	} else {
		if (vCodeTable == 0) { //unicode 2 bytes code
			prepareUnicodeEvent(keyEvent[0], _newChar, true);
			prepareUnicodeEvent(keyEvent[1], _newChar, false);
			SendInput(2, keyEvent, sizeof(INPUT));
		} else if (vCodeTable == 1 || vCodeTable == 2 || vCodeTable == 4) { //others such as VNI Windows, TCVN3: 1 byte code
			_newCharHi = HIBYTE(_newChar);
			_newChar = LOBYTE(_newChar);

			prepareUnicodeEvent(keyEvent[0], _newChar, true);
			prepareUnicodeEvent(keyEvent[1], _newChar, false);
			SendInput(2, keyEvent, sizeof(INPUT));

			if (_newCharHi > 32) {
				if (vCodeTable == 2) //VNI
					InsertKeyLength(2);
				prepareUnicodeEvent(keyEvent[0], _newCharHi, true);
				prepareUnicodeEvent(keyEvent[1], _newCharHi, false);
				SendInput(2, keyEvent, sizeof(INPUT));
			} else {
				if (vCodeTable == 2) //VNI
					InsertKeyLength(1);
			}
		} else if (vCodeTable == 3) { //Unicode Compound
			_newCharHi = (_newChar >> 13);
			_newChar &= 0x1FFF;
			_uniChar[0] = _newChar;
			_uniChar[1] = _newCharHi > 0 ? (_unicodeCompoundMark[_newCharHi - 1]) : 0;
			InsertKeyLength(_newCharHi > 0 ? 2 : 1);
			prepareUnicodeEvent(keyEvent[0], _uniChar[0], true);
			prepareUnicodeEvent(keyEvent[1], _uniChar[0], false);
			SendInput(2, keyEvent, sizeof(INPUT));
			if (_newCharHi > 0) {
				prepareUnicodeEvent(keyEvent[0], _uniChar[1], true);
				prepareUnicodeEvent(keyEvent[1], _uniChar[1], false);
				SendInput(2, keyEvent, sizeof(INPUT));
			}
		}
	}
}

static void sendMetroBackspace() {
	HWND fgWnd = GetForegroundWindow();
	if (fgWnd != nullptr) {
		PostMessageW(fgWnd, WM_CHAR, VK_BACK, 0L);
		PostMessageW(fgWnd, WM_CHAR, VK_BACK, 0L);
	}
}

static void SendBackspace() {
	SendInput(2, backspaceEvent, sizeof(INPUT));
	bool isMetroApp = vSupportMetroApp && OpenKeyHelper::getLastAppExecuteName().compare("ApplicationFrameHost.exe") == 0;
	if (isMetroApp) {
		sendMetroBackspace();
	}
	if (IS_DOUBLE_CODE(vCodeTable)) {
		if (!_syncKey.empty()) {
			if (_syncKey.back() > 1) {
				SendInput(2, backspaceEvent, sizeof(INPUT));
				if (isMetroApp) {
					sendMetroBackspace();
				}
			}
			_syncKey.pop_back();
		}
	}
}

static void SendEmptyCharacter() {
	if (IS_DOUBLE_CODE(vCodeTable)) //VNI or Unicode Compound
		InsertKeyLength(1);

	_newChar = 0x202F; //empty char

	prepareUnicodeEvent(keyEvent[0], _newChar, true);
	prepareUnicodeEvent(keyEvent[1], _newChar, false);
	SendInput(2, keyEvent, sizeof(INPUT));
}

static void sendUnicodeBuffer(const Uint16* chars, int count) {
	if (chars == nullptr || count <= 0) {
		return;
	}
	vector<INPUT> inputs(static_cast<size_t>(count) * 2);
	for (int i = 0; i < count; ++i) {
		prepareUnicodeEvent(inputs[static_cast<size_t>(i) * 2], chars[i], true);
		prepareUnicodeEvent(inputs[static_cast<size_t>(i) * 2 + 1], chars[i], false);
	}
	SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

static VOID CALLBACK restoreClipboardTimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime) {
	KillTimer(NULL, idEvent);
	if (idEvent == _restoreClipboardTimerId) {
		_restoreClipboardTimerId = 0;
	}
	if (_hasSavedClipboard) {
		if (GetClipboardSequenceNumber() == _injectedClipboardSeq) {
			restoreSavedClipboardFormats(_savedClipboardFormats);
		}
		_savedClipboardFormats.clear();
		_injectedClipboardSeq = 0;
		_hasSavedClipboard = false;
	}
}

static void SendNewCharString(const bool& dataFromMacro = false) {
	_j = 0;
	_newCharSize = dataFromMacro ? (Uint16)pData->macroData.size() : pData->newCharCount;
	size_t requiredCap = (size_t)_newCharSize * 2 + 4;
	if (_newCharString.size() < requiredCap) {
		_newCharString.resize(requiredCap);
	}
	_willSendControlKey = false;
	
	if (_newCharSize > 0) {
		for (_k = dataFromMacro ? 0 : pData->newCharCount - 1;
			dataFromMacro ? _k < pData->macroData.size() : _k >= 0;
			dataFromMacro ? _k++ : _k--) {

			_tempChar = DYNA_DATA(dataFromMacro, _k);
			if (_tempChar & PURE_CHARACTER_MASK) {
				_newCharString[_j++] = _tempChar;
				if (IS_DOUBLE_CODE(vCodeTable)) {
					InsertKeyLength(1);
				}
			} else if (!(_tempChar & CHAR_CODE_MASK)) {
				if (IS_DOUBLE_CODE(vCodeTable)) //VNI
					InsertKeyLength(1);
				_newCharString[_j++] = keyCodeToCharacter(_tempChar);
			} else {
				_newChar = _tempChar;
				if (vCodeTable == 0) {  //unicode 2 bytes code
					_newCharString[_j++] = _newChar;
				} else if (vCodeTable == 1 || vCodeTable == 2 || vCodeTable == 4) { //others such as VNI Windows, TCVN3: 1 byte code
					_newCharHi = HIBYTE(_newChar);
					_newChar = LOBYTE(_newChar);
					_newCharString[_j++] = _newChar;

					if (_newCharHi > 32) {
						if (vCodeTable == 2) //VNI
							InsertKeyLength(2);
						_newCharString[_j++] = _newCharHi;
						_newCharSize++;
					}
					else {
						if (vCodeTable == 2) //VNI
							InsertKeyLength(1);
					}
				} else if (vCodeTable == 3) { //Unicode Compound
					_newCharHi = (_newChar >> 13);
					_newChar &= 0x1FFF;

					InsertKeyLength(_newCharHi > 0 ? 2 : 1);
					_newCharString[_j++] = _newChar;
					if (_newCharHi > 0) {
						_newCharSize++;
						_newCharString[_j++] = _unicodeCompoundMark[_newCharHi - 1];
					}

				}
			}
		}//end for
	}

	if (pData->code == vRestore || pData->code == vRestoreAndStartNewSession) { //if is restore
		if (keyCodeToCharacter(_keycode) != 0) {
			_newCharSize++;
			_newCharString[_j++] = keyCodeToCharacter(_keycode | ((_flag & MASK_SHIFT) || (_flag & MASK_CAPITAL) ? CAPS_MASK : 0));
		} else {
			_willSendControlKey = true;
		}
	}
	if (pData->code == vRestoreAndStartNewSession) {
		startNewSession();
	}

	_newCharString[_j] = 0;

	if (vRestoreClipboard && !_hasSavedClipboard) {
		if (!backupClipboardFormats(_savedClipboardFormats)) {
			sendUnicodeBuffer(_newCharString.data(), _j);
			if (_willSendControlKey) {
				SendKeyCode(_keycode);
			}
			return;
		}
		_hasSavedClipboard = true;
	}

	OpenKeyHelper::setClipboardText((LPCTSTR)_newCharString.data(), _j + 1, CF_UNICODETEXT);
	if (vRestoreClipboard) {
		_injectedClipboardSeq = GetClipboardSequenceNumber();
	}

	SendCombineKey(KEY_LEFT_SHIFT, VK_INSERT, 0, KEYEVENTF_EXTENDEDKEY);

	if (vRestoreClipboard && _hasSavedClipboard) {
		if (_restoreClipboardTimerId != 0) {
			KillTimer(NULL, _restoreClipboardTimerId);
		}
		_restoreClipboardTimerId = SetTimer(NULL, 0, 60, restoreClipboardTimerProc);
	}
	
	//the case when hCode is vRestore or vRestoreAndStartNewSession,
	//the word is invalid and last key is control key such as TAB, LEFT ARROW, RIGHT ARROW,...
	if (_willSendControlKey) {
		SendKeyCode(_keycode);
	}
}

bool checkHotKey(int hotKeyData, bool checkKeyCode = true) {
	if ((hotKeyData & (~0x8000)) == EMPTY_HOTKEY)
		return false;
	if (HAS_CONTROL(hotKeyData) ^ GET_BOOL(_lastFlag & MASK_CONTROL))
		return false;
	if (HAS_OPTION(hotKeyData) ^ GET_BOOL(_lastFlag & MASK_ALT))
		return false;
	if (HAS_COMMAND(hotKeyData) ^ GET_BOOL(_lastFlag & MASK_WIN))
		return false;
	if (HAS_SHIFT(hotKeyData) ^ GET_BOOL(_lastFlag & MASK_SHIFT))
		return false;
	if (checkKeyCode) {
		if (GET_SWITCH_KEY(hotKeyData) != _keycode)
			return false;
	}
	return true;
}

void switchLanguage() {
	if (vLanguage == 0)
		vLanguage = 1;
	else
		vLanguage = 0;
	if (HAS_BEEP(vSwitchKeyStatus))
		ConfigStore::getInstance().playSwitchSound(vLanguage != 0);
	if (vUseSmartSwitchKey && shouldAutoLearnApp) {
		string& exe = OpenKeyHelper::getFrontMostAppExecuteName();
		if (OpenKeyHelper::isValidSmartSwitchTarget(exe)) {
			setAppInputMethodStatus(exe, vLanguage | (vCodeTable << 1));
			IpcServer::getInstance().pushSmartSwitchLearned(exe, vLanguage, vCodeTable);
		}
	}
	AppDelegate::getInstance()->onInputMethodChangedFromHotKey();
	resetTypingSession();
}

static void SendPureCharacter(const Uint16& ch) {
	if (ch == L'\n') {
		SendKeyCode(VK_RETURN);
	} else if (ch < 128) {
		SendKeyCode(ch);
	} else {
		prepareUnicodeEvent(keyEvent[0], ch, true);
		prepareUnicodeEvent(keyEvent[1], ch, false);
		SendInput(2, keyEvent, sizeof(INPUT));
		if (IS_DOUBLE_CODE(vCodeTable)) {
			InsertKeyLength(1);
		}
	}
}

static void handleMacro() {
	if (vSendKeyStepByStep && !isMetroTarget()) {
		batchedInputs.clear();
		if (vFixRecommendBrowser) {
			appendEmptyCharEvents(batchedInputs);
			pData->backspaceCount++;
		}
		if (pData->backspaceCount > 0) {
			for (int i = 0; i < pData->backspaceCount; i++) {
				appendBackspaceEvents(batchedInputs);
			}
		}
		for (size_t i = 0; i < pData->macroData.size(); i++) {
			Uint32 code = pData->macroData[i];
			if (code & PURE_CHARACTER_MASK) {
				Uint16 ch = static_cast<Uint16>(code);
				if (ch == L'\r' &&
					i + 1 < pData->macroData.size() &&
					(pData->macroData[i + 1] & PURE_CHARACTER_MASK) &&
					static_cast<Uint16>(pData->macroData[i + 1]) == L'\n') {
					continue;
				}
				appendPureCharEvents(batchedInputs, ch);
			} else {
				appendKeyCodeEvents(batchedInputs, code);
			}
		}
		appendKeyCodeEvents(batchedInputs, _keycode | (_flag & MASK_SHIFT ? CAPS_MASK : 0));
		if (!batchedInputs.empty()) {
			SendInput(static_cast<UINT>(batchedInputs.size()), batchedInputs.data(), sizeof(INPUT));
		}
		return;
	}

	if (vFixRecommendBrowser) {
		SendEmptyCharacter();
		pData->backspaceCount++;
	}

	if (pData->backspaceCount > 0) {
		for (int i = 0; i < pData->backspaceCount; i++) {
			SendBackspace();
		}
	}

	if (!vSendKeyStepByStep) {
		SendNewCharString(true);
	} else {
		for (size_t i = 0; i < pData->macroData.size(); i++) {
			Uint32 code = pData->macroData[i];
			if (code & PURE_CHARACTER_MASK) {
				Uint16 ch = static_cast<Uint16>(code);
				if (ch == L'\r' &&
					i + 1 < pData->macroData.size() &&
					(pData->macroData[i + 1] & PURE_CHARACTER_MASK) &&
					static_cast<Uint16>(pData->macroData[i + 1]) == L'\n') {
					continue;
				}
				SendPureCharacter(ch);
			} else {
				SendKeyCode(code);
			}
		}
	}
	SendKeyCode(_keycode | (_flag & MASK_SHIFT ? CAPS_MASK : 0));
}

static bool SetModifierMask(const Uint16& vkCode) {
	// For caps lock case, toggling the flag isn't enough. We need to check the actual state, which should be done before each key press.
	// Example: the caps lock state can be changed without the key being pressed, or the key toggle is made with admin privilege, making the app not able to detect the change.
	if (GetKeyState(VK_CAPITAL) == 1) _flag |= MASK_CAPITAL;
	else _flag &= ~MASK_CAPITAL;

	if (vkCode == VK_LSHIFT || vkCode == VK_RSHIFT) _flag |= MASK_SHIFT;
	else if (vkCode == VK_LCONTROL || vkCode == VK_RCONTROL) _flag |= MASK_CONTROL;
	else if (vkCode == VK_LMENU || vkCode == VK_RMENU) _flag |= MASK_ALT;
	else if (vkCode == VK_LWIN || vkCode == VK_RWIN) _flag |= MASK_WIN;
	else if (vkCode == VK_NUMLOCK) _flag |= MASK_NUMLOCK;
	else if (vkCode == VK_SCROLL) _flag |= MASK_SCROLL;
	else { 
		_isFlagKey = false;
		return false; 
	}
	_isFlagKey = true;
	return true;
}

static bool UnsetModifierMask(const Uint16& vkCode) {
	if (vkCode == VK_LSHIFT || vkCode == VK_RSHIFT) _flag &= ~MASK_SHIFT;
	else if (vkCode == VK_LCONTROL || vkCode == VK_RCONTROL) _flag &= ~MASK_CONTROL;
	else if (vkCode == VK_LMENU || vkCode == VK_RMENU) _flag &= ~MASK_ALT;
	else if (vkCode == VK_LWIN || vkCode == VK_RWIN) _flag &= ~MASK_WIN;
	else if (vkCode == VK_NUMLOCK) _flag &= ~MASK_NUMLOCK;
	else if (vkCode == VK_SCROLL) _flag &= ~MASK_SCROLL;
	else { 
		_isFlagKey = false;
		return false; 
	}
	_isFlagKey = true;
	return true;
}

static bool hasActiveForeignIme(HWND fgWnd) {
	if (fgWnd == nullptr) {
		return false;
	}
	DWORD threadId = GetWindowThreadProcessId(fgWnd, nullptr);
	HKL layout = GetKeyboardLayout(threadId);
	WORD langId = PRIMARYLANGID(LOWORD(HandleToUlong(layout)));
	bool isCjkLayout =
		langId == LANG_JAPANESE ||
		langId == LANG_CHINESE ||
		langId == LANG_KOREAN;
	if (!isCjkLayout && !ImmIsIME(layout)) {
		return false;
	}
	HWND imeWnd = ImmGetDefaultIMEWnd(fgWnd);
	if (imeWnd == nullptr) {
		return false;
	}
	DWORD_PTR isImeOpen = 0;
	return SendMessageTimeoutW(
		imeWnd,
		WM_IME_CONTROL,
		IMC_GETOPENSTATUS,
		0,
		SMTO_ABORTIFHUNG,
		20,
		&isImeOpen
	) != 0 && isImeOpen != 0;
}

static void requestQuickConvertAsync() {
	HWND mainWnd = SystemTrayHelper::getMainWindow();
	if (mainWnd != nullptr) {
		PostMessageW(mainWnd, kMsgTrayQuickConvert, 0, 0);
	}
}

LRESULT CALLBACK keyboardHookProcess(int nCode, WPARAM wParam, LPARAM lParam) {
	if (nCode < 0) {
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}
	keyboardData = (KBDLLHOOKSTRUCT*)lParam;
	if (keyboardData->dwExtraInfo != 0) {
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	RawInputSinkSyncGuard rawInputSyncGuard;

	bool isKeyDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
	bool isKeyUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
	if (isKeyDown) {
		SetModifierMask(static_cast<Uint16>(keyboardData->vkCode));
	} else if (isKeyUp) {
		UnsetModifierMask(static_cast<Uint16>(keyboardData->vkCode));
	}
	if (!_isFlagKey && !isKeyUp) {
		_keycode = static_cast<Uint16>(keyboardData->vkCode);
	}

	if (isKeyDown && !_isFlagKey && _keycode != 0) {
		if (GET_SWITCH_KEY(vSwitchKeyStatus) != _keycode && GET_SWITCH_KEY(convertToolHotKey) != _keycode) {
			_lastFlag = 0;
		} else {
			if (GET_SWITCH_KEY(vSwitchKeyStatus) == _keycode && checkHotKey(vSwitchKeyStatus, GET_SWITCH_KEY(vSwitchKeyStatus) != 0xFE)) {
				switchLanguage();
				_hasJustUsedHotKey = true;
				_keycode = 0;
				return -1;
			}
			if (GET_SWITCH_KEY(convertToolHotKey) == _keycode && checkHotKey(convertToolHotKey, GET_SWITCH_KEY(convertToolHotKey) != 0xFE)) {
				requestQuickConvertAsync();
				_hasJustUsedHotKey = true;
				_keycode = 0;
				return -1;
			}
		}
		_hasJustUsedHotKey = _lastFlag != 0;
	} else if (_isFlagKey) {
		if (_lastFlag == 0 || _lastFlag < _flag) {
			_lastFlag = _flag;
		} else if (_lastFlag > _flag) {
			if (checkHotKey(vSwitchKeyStatus, GET_SWITCH_KEY(vSwitchKeyStatus) != 0xFE)) {
				switchLanguage();
				_hasJustUsedHotKey = true;
			}
			if (checkHotKey(convertToolHotKey, GET_SWITCH_KEY(convertToolHotKey) != 0xFE)) {
				requestQuickConvertAsync();
				_hasJustUsedHotKey = true;
			}
			if (vTempOffSpelling && !_hasJustUsedHotKey && (_lastFlag & MASK_CONTROL)) {
				vTempOffSpellChecking();
			}
			if (vTempOffOpenKey && !_hasJustUsedHotKey && (_lastFlag & MASK_ALT)) {
				vTempOffEngine();
			}
			_lastFlag = _flag;
			_hasJustUsedHotKey = false;
		}
		_keycode = 0;
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	if (!isKeyDown) {
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	bool shouldProcessTyping = (vLanguage != 0) || (vUseMacro && vUseMacroInEnglishMode && hasAnyMacro());
	if (!shouldProcessTyping) {
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	if (hasActiveForeignIme(GetForegroundWindow())) {
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	if (vLanguage == 0) {
		vEnglishMode(
			vKeyEventState::KeyDown,
			_keycode,
			(_flag & MASK_SHIFT) || (_flag & MASK_CAPITAL),
			OTHER_CONTROL_KEY
		);
		if (pData->code == vReplaceMaro) {
			handleMacro();
			return -1;
		}
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	vKeyHandleEvent(
		vKeyEvent::Keyboard,
		vKeyEventState::KeyDown,
		_keycode,
		(_flag & MASK_SHIFT && _flag & MASK_CAPITAL) ? 0 : (_flag & MASK_SHIFT ? 1 : (_flag & MASK_CAPITAL ? 2 : 0)),
		OTHER_CONTROL_KEY
	);
	if (pData->code == vDoNothing) {
		if (IS_DOUBLE_CODE(vCodeTable)) {
			if (pData->extCode == 1) {
				_syncKey.clear();
			} else if (pData->extCode == 2) {
				if (!_syncKey.empty()) {
					if (_syncKey.back() > 1 && (vCodeTable == 2 || vCodeTable == 3)) {
						SendInput(2, backspaceEvent, sizeof(INPUT));
					}
					_syncKey.pop_back();
				}
			} else if (pData->extCode == 3) {
				InsertKeyLength(1);
			}
		}
		return CallNextHookEx(hKeyboardHook, nCode, wParam, lParam);
	}

	if (pData->code == vWillProcess || pData->code == vRestore || pData->code == vRestoreAndStartNewSession) {
		if (vSendKeyStepByStep && !isMetroTarget()) {
			batchedInputs.clear();
			if (vFixRecommendBrowser && pData->extCode != 4) {
				if (vFixChromiumBrowser && isChromiumBrowser(OpenKeyHelper::getLastAppExecuteName())) {
					SendCombineKey(KEY_LEFT_SHIFT, KEY_LEFT, 0, KEYEVENTF_EXTENDEDKEY);
					if (pData->backspaceCount == 1) {
						pData->backspaceCount--;
					}
				} else {
					appendEmptyCharEvents(batchedInputs);
					pData->backspaceCount++;
				}
			}
			if (pData->backspaceCount > 0 && pData->backspaceCount < MAX_BUFF) {
				for (_i = 0; _i < pData->backspaceCount; _i++) {
					appendBackspaceEvents(batchedInputs);
				}
			}
			if (pData->newCharCount > 0 && pData->newCharCount <= MAX_BUFF) {
				for (int i = pData->newCharCount - 1; i >= 0; i--) {
					appendKeyCodeEvents(batchedInputs, pData->charData[i]);
				}
			}
			if (pData->code == vRestore || pData->code == vRestoreAndStartNewSession) {
				appendKeyCodeEvents(batchedInputs, _keycode | ((_flag & MASK_CAPITAL) || (_flag & MASK_SHIFT) ? CAPS_MASK : 0));
			}
			if (pData->code == vRestoreAndStartNewSession) {
				startNewSession();
			}
			if (!batchedInputs.empty()) {
				SendInput(static_cast<UINT>(batchedInputs.size()), batchedInputs.data(), sizeof(INPUT));
			}
		} else {
			if (vFixRecommendBrowser && pData->extCode != 4) {
				if (vFixChromiumBrowser && isChromiumBrowser(OpenKeyHelper::getLastAppExecuteName())) {
					SendCombineKey(KEY_LEFT_SHIFT, KEY_LEFT, 0, KEYEVENTF_EXTENDEDKEY);
					if (pData->backspaceCount == 1) {
						pData->backspaceCount--;
					}
				} else {
					SendEmptyCharacter();
					pData->backspaceCount++;
				}
			}
			if (pData->backspaceCount > 0 && pData->backspaceCount < MAX_BUFF) {
				for (_i = 0; _i < pData->backspaceCount; _i++) {
					SendBackspace();
				}
			}
			if (!vSendKeyStepByStep) {
				SendNewCharString();
			} else {
				if (pData->newCharCount > 0 && pData->newCharCount <= MAX_BUFF) {
					for (int i = pData->newCharCount - 1; i >= 0; i--) {
						SendKeyCode(pData->charData[i]);
					}
				}
				if (pData->code == vRestore || pData->code == vRestoreAndStartNewSession) {
					SendKeyCode(_keycode | ((_flag & MASK_CAPITAL) || (_flag & MASK_SHIFT) ? CAPS_MASK : 0));
				}
				if (pData->code == vRestoreAndStartNewSession) {
					startNewSession();
				}
			}
		}
	} else if (pData->code == vReplaceMaro) {
		handleMacro();
	}
	return -1;
}

VOID CALLBACK winEventProcCallback(HWINEVENTHOOK hWinEventHook, DWORD dwEvent, HWND hwnd, LONG idObject, LONG idChild, DWORD dwEventThread, DWORD dwmsEventTime) {
	string& exe = OpenKeyHelper::getFrontMostAppExecuteName();
	if (!OpenKeyHelper::isValidSmartSwitchTarget(exe)) {
		return;
	}
	if (vUseSmartSwitchKey || vRememberCode) {
		if (shouldAutoLearnApp) {
			syncSmartSwitchConfiguration();
			_languageTemp = getAppInputMethodStatus(exe, vLanguage | (vCodeTable << 1));
			vTempOffEngine(false);
			if (_languageTemp == -1) {
				saveSmartSwitchKeyData();
				IpcServer::getInstance().pushSmartSwitchLearned(exe, vLanguage, vCodeTable);
			} else {
				if (vUseSmartSwitchKey && (_languageTemp & 0x01) != vLanguage) {
					vLanguage = _languageTemp & 0x01;
					AppDelegate::getInstance()->onInputMethodChangedFromSmartSwitch();
				}
				if (vRememberCode && (_languageTemp >> 1) != vCodeTable) {
					AppDelegate::getInstance()->onTableCode(_languageTemp >> 1, true);
				}
			}
		} else {
			bool isSameTarget = !lastSmartSwitchTargetApp.empty() &&
				_stricmp(lastSmartSwitchTargetApp.c_str(), exe.c_str()) == 0;
			vTempOffEngine(false);
			if (!isSameTarget) {
				lastSmartSwitchTargetApp = exe;
				_languageTemp = findAppInputMethodStatus(exe);
				if (_languageTemp != -1) {
					if (vUseSmartSwitchKey) {
						if (!hasFallbackLanguage) {
							fallbackLanguage = vLanguage;
							hasFallbackLanguage = true;
						}
						if ((_languageTemp & 0x01) != vLanguage) {
							vLanguage = _languageTemp & 0x01;
							AppDelegate::getInstance()->onInputMethodChangedFromSmartSwitch();
						}
					}
					if (vRememberCode) {
						if (!hasFallbackCodeTable) {
							fallbackCodeTable = vCodeTable;
							hasFallbackCodeTable = true;
						}
						if ((_languageTemp >> 1) != vCodeTable) {
							AppDelegate::getInstance()->onTableCode(_languageTemp >> 1, true);
						}
					}
				} else {
					if (hasFallbackLanguage) {
						hasFallbackLanguage = false;
						if (vUseSmartSwitchKey && vLanguage != fallbackLanguage) {
							vLanguage = fallbackLanguage;
							AppDelegate::getInstance()->onInputMethodChangedFromSmartSwitch();
						}
					}
					if (hasFallbackCodeTable) {
						hasFallbackCodeTable = false;
						if (vRememberCode && vCodeTable != fallbackCodeTable) {
							AppDelegate::getInstance()->onTableCode(fallbackCodeTable, true);
						}
					}
				}
			}
		}
	}
	resetTypingSession();
}
