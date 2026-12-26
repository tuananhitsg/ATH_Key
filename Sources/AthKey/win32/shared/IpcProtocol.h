#pragma once

#include <string>

namespace openkey::ipc {

inline constexpr wchar_t kPipePrefix[] = L"\\\\.\\pipe\\OpenKeyIPC_";
inline constexpr wchar_t kCoreWindowClass[] = L"OpenKeyVietnameseInputMethod";
inline constexpr wchar_t kUiWindowClass[] = L"OpenKeySettingsWindowClass";
inline constexpr unsigned int kMsgUiNavigateTab = 0x8000 + 110;

inline constexpr char kCmdGetState[] = "get_state";
inline constexpr char kCmdPatchConfig[] = "patch_config";
inline constexpr char kCmdToggleLanguage[] = "toggle_language";
inline constexpr char kCmdListRunningApps[] = "list_running_apps";
inline constexpr char kCmdSmartSwitchSet[] = "smart_switch_set";
inline constexpr char kCmdSmartSwitchDelete[] = "smart_switch_delete";
inline constexpr char kCmdMacroUpsert[] = "macro_upsert";
inline constexpr char kCmdMacroDelete[] = "macro_delete";
inline constexpr char kCmdMacroImport[] = "macro_import";
inline constexpr char kCmdMacroExport[] = "macro_export";
inline constexpr char kCmdRunQuickConvert[] = "run_quick_convert";
inline constexpr char kCmdPreviewBadge[] = "preview_badge";
inline constexpr char kCmdSetBeepSound[] = "set_beep_sound";
inline constexpr char kCmdClearBeepSound[] = "clear_beep_sound";
inline constexpr char kCmdPreviewSound[] = "preview_sound";
inline constexpr char kCmdSetBackgroundImage[] = "set_background_image";
inline constexpr char kCmdClearBackgroundImage[] = "clear_background_image";
inline constexpr char kCmdResetDefaults[] = "reset_defaults";
inline constexpr char kCmdOpenDataFolder[] = "open_data_folder";
inline constexpr char kCmdRestartAsAdmin[] = "restart_as_admin";
inline constexpr char kCmdRestartWithoutAdmin[] = "restart_without_admin";
inline constexpr char kCmdExitCore[] = "exit_core";

inline constexpr char kEventLanguageChanged[] = "language_changed";
inline constexpr char kEventSmartSwitchLearned[] = "smart_switch_learned";
inline constexpr char kEventCoreDisconnected[] = "core_disconnected";

inline std::wstring makePipeName(const std::wstring& userSid) {
    return std::wstring(kPipePrefix) + userSid;
}

}
