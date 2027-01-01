export type ThemeMode = "system" | "dark" | "light";
export type AccentColor = "blue" | "teal" | "green" | "purple" | "pink" | "red" | "orange" | "slate";
export type BeepTarget = "viet" | "eng";
export type BackgroundFit = "cover" | "contain" | "fill" | "tile";
export type BadgePosition = "near-caret" | "near-cursor" | "bottom-right" | "bottom-center" | "top-right";
export type ConvertCaseMode = "none" | "all-caps" | "all-lower" | "first-letter" | "each-word";
export type TabId = "general" | "smart-switch" | "macros" | "convert" | "system";

export interface TypingConfig {
  language: number;
  inputType: number;
  codeTable: number;
  modernOrthography: boolean;
  freeMark: boolean;
  checkSpelling: boolean;
  restoreIfWrongSpelling: boolean;
  allowConsonantZFWJ: boolean;
  tempOffSpelling: boolean;
  tempOffOpenKey: boolean;
  upperCaseFirstChar: boolean;
  quickTelex: boolean;
  quickStartConsonant: boolean;
  quickEndConsonant: boolean;
}

export interface MacroConfig {
  enabled: boolean;
  useInEnglishMode: boolean;
  autoCaps: boolean;
}

export interface CompatibilityConfig {
  fixRecommendBrowser: boolean;
  fixChromiumBrowser: boolean;
  chromiumApps: string[];
  supportMetroApp: boolean;
  sendKeyStepByStep: boolean;
  restoreClipboard: boolean;
}

export interface HotkeyConfig {
  ctrl: boolean;
  shift: boolean;
  alt: boolean;
  win: boolean;
  keyCode: number;
  beep: boolean;
}

export interface HotkeysConfig {
  switchLanguage: HotkeyConfig;
  quickConvert: HotkeyConfig;
  customBeepFile: string;
  customBeepVietFile: string;
  customBeepEngFile: string;
  beepVolume: number;
}

export interface FloatingBadgeConfig {
  enabled: boolean;
  position: BadgePosition;
  durationMs: number;
  hideInFullscreen: boolean;
  shouldShowOnSmartSwitch: boolean;
}

export interface UiConfig {
  theme: ThemeMode;
  accentColor: AccentColor;
  grayTrayIcon: boolean;
  showOnStartup: boolean;
  floatingBadge: FloatingBadgeConfig;
  backgroundImage: string;
  backgroundOverlay: number;
  backgroundBlur: number;
  backgroundFit: BackgroundFit;
  backgroundPositionX: number;
  backgroundPositionY: number;
  backgroundCardOpacity: number;
  backgroundBrightness: number;
}

export interface SystemConfig {
  runWithWindows: boolean;
  runAsAdmin: boolean;
}

export interface SmartSwitchEntry {
  language: number;
  codeTable: number;
}

export interface SmartSwitchConfig {
  enabled: boolean;
  rememberCodeTable: boolean;
  shouldAutoLearn: boolean;
  apps: Record<string, SmartSwitchEntry>;
}

export interface ConvertToolConfig {
  fromCode: number;
  toCode: number;
  caseMode: ConvertCaseMode;
  removeMark: boolean;
  dontAlert: boolean;
}

export interface AppConfig {
  schemaVersion: number;
  typing: TypingConfig;
  macro: MacroConfig;
  compatibility: CompatibilityConfig;
  hotkeys: HotkeysConfig;
  ui: UiConfig;
  system: SystemConfig;
  smartSwitch: SmartSwitchConfig;
  convertTool: ConvertToolConfig;
}

export interface MacroEntry {
  key: string;
  value: string;
}

export interface MacrosFile {
  schemaVersion: number;
  items: MacroEntry[];
}

export interface RunningApp {
  exeName: string;
  windowTitle: string;
}

export interface CoreState {
  config: AppConfig;
  macros: MacrosFile;
  version: string;
  isAdmin: boolean;
  isPortable: boolean;
  dataDir: string;
}

export type DeepPartial<T> = {
  [K in keyof T]?: T[K] extends Array<infer U>
    ? U[]
    : T[K] extends object
      ? DeepPartial<T[K]>
      : T[K];
};

export interface IpcEventMap {
  language_changed: { language: number; codeTable: number };
  smart_switch_learned: { exeName: string; language: number; codeTable: number };
  navigate_tab: { tab: TabId };
  core_connected: Record<string, never>;
  core_disconnected: Record<string, never>;
  initial_state: CoreState;
}
