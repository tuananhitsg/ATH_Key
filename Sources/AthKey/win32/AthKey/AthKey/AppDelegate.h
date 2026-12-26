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
#pragma once
#include "stdafx.h"

class AppDelegate {
private:
	HINSTANCE hInstance = nullptr;
public:
	AppDelegate();
	static AppDelegate* getInstance();
	int run(
		HINSTANCE hInstance,
		bool isSilentLaunch = false,
		bool shouldEnableAdmin = false,
		bool shouldWaitPrevious = false
	);
	void createMainDialog();
public:
	void onInputMethodChangedFromHotKey();
	void onInputMethodChangedFromSmartSwitch();
	void onDefaultConfig();

	void onToggleVietnamese(bool shouldBroadcastIpc = true);
	void onToggleCheckSpelling();
	void onToggleUseSmartSwitchKey();
	void onToggleUseMacro();

	void onMacroTable();
	void onConvertTool();
	void onQuickConvert();

	void onInputType(const int& type);
	void onTableCode(const int& code, bool isDeferred = false);

	void onControlPanel();
	void onOpenKeyAbout();
	void onOpenKeyExit(bool shouldCloseUi = true);
};
