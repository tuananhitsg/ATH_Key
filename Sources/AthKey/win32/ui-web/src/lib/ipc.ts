import type {
  AppConfig,
  BeepTarget,
  CoreState,
  DeepPartial,
  IpcEventMap,
  MacrosFile,
  RunningApp,
  SmartSwitchConfig,
  ThemeMode
} from "../types/athkey";

interface WebViewBridge {
  postMessage: (message: unknown) => void;
  addEventListener: (type: "message", listener: (ev: MessageEvent) => void) => void;
  removeEventListener: (type: "message", listener: (ev: MessageEvent) => void) => void;
}

declare global {
  interface Window {
    __INITIAL_STATE__?: CoreState;
    chrome?: {
      webview?: WebViewBridge;
    };
  }
}

interface PendingCall {
  resolve: (value: unknown) => void;
  reject: (reason?: unknown) => void;
  timerId: number;
}

const MOCK_STORAGE_KEY = "athkey_mock_state_v1";
const REQUEST_TIMEOUT_MS = 6000;
const UAC_REQUEST_TIMEOUT_MS = 125000;

export interface RestartAsAdminResult {
  restarting: boolean;
  cancelled?: boolean;
  isAdmin?: boolean;
  config?: AppConfig;
}

let nextRequestId = 1;
const pendingCalls = new Map<number, PendingCall>();
const eventListeners = new Map<keyof IpcEventMap, Set<(data: unknown) => void>>();
let hasAttachedHostListener = false;

export function isWebViewHost(): boolean {
  return Boolean(window.chrome?.webview);
}

function createDefaultConfig(): AppConfig {
  return {
    schemaVersion: 1,
    typing: {
      language: 1,
      inputType: 0,
      codeTable: 0,
      modernOrthography: true,
      freeMark: false,
      checkSpelling: true,
      restoreIfWrongSpelling: true,
      allowConsonantZFWJ: false,
      tempOffSpelling: false,
      tempOffOpenKey: false,
      upperCaseFirstChar: false,
      quickTelex: false,
      quickStartConsonant: false,
      quickEndConsonant: false
    },
    macro: {
      enabled: true,
      useInEnglishMode: false,
      autoCaps: true
    },
    compatibility: {
      fixRecommendBrowser: true,
      fixChromiumBrowser: true,
      chromiumApps: ["chrome.exe", "msedge.exe", "brave.exe", "coccoc.exe", "opera.exe", "vivaldi.exe", "arc.exe"],
      supportMetroApp: false,
      sendKeyStepByStep: true,
      restoreClipboard: true
    },
    hotkeys: {
      switchLanguage: { ctrl: true, shift: true, alt: false, win: false, keyCode: 0xfe, beep: false },
      quickConvert: { ctrl: true, shift: true, alt: false, win: false, keyCode: 0x78, beep: false },
      customBeepFile: "",
      customBeepVietFile: "",
      customBeepEngFile: "",
      beepVolume: 80
    },
    ui: {
      theme: "system",
      accentColor: "blue",
      grayTrayIcon: false,
      showOnStartup: false,
      floatingBadge: {
        enabled: true,
        position: "bottom-right",
        durationMs: 480,
        hideInFullscreen: true,
        shouldShowOnSmartSwitch: false
      },
      backgroundImage: "",
      backgroundOverlay: 55,
      backgroundBlur: 4,
      backgroundFit: "cover",
      backgroundPositionX: 50,
      backgroundPositionY: 50,
      backgroundCardOpacity: 82,
      backgroundBrightness: 100
    },
    system: {
      runWithWindows: true,
      runAsAdmin: false
    },
    smartSwitch: {
      enabled: true,
      rememberCodeTable: true,
      apps: {
        "Code.exe": { language: 0, codeTable: 0 },
        "chrome.exe": { language: 1, codeTable: 0 },
        "WINWORD.EXE": { language: 1, codeTable: 0 }
      }
    },
    convertTool: {
      fromCode: 0,
      toCode: 0,
      caseMode: "none",
      removeMark: false,
      dontAlert: false
    }
  };
}

function createMockState(): CoreState {
  try {
    const raw = window.localStorage.getItem(MOCK_STORAGE_KEY);
    if (raw) {
      return JSON.parse(raw) as CoreState;
    }
  } catch {
  }
  return {
    config: createDefaultConfig(),
    macros: {
      schemaVersion: 1,
      items: [
        { key: "vn", value: "Việt Nam" },
        { key: "btw", value: "by the way" },
        { key: "sig", value: "Trân trọng,\nĐội ngũ kỹ thuật" }
      ]
    },
    version: "1.0.1-mock",
    isAdmin: false,
    isPortable: false,
    dataDir: "C:\\Users\\Demo\\AppData\\Roaming\\AthKey"
  };
}

function saveMockState(state: CoreState): void {
  try {
    window.localStorage.setItem(MOCK_STORAGE_KEY, JSON.stringify(state));
  } catch {
  }
}

function deepMerge(target: Record<string, unknown>, patch: Record<string, unknown>): Record<string, unknown> {
  const result: Record<string, unknown> = { ...target };
  for (const key of Object.keys(patch)) {
    const nextVal = patch[key];
    const prevVal = result[key];
    if (
      nextVal &&
      typeof nextVal === "object" &&
      !Array.isArray(nextVal) &&
      prevVal &&
      typeof prevVal === "object" &&
      !Array.isArray(prevVal)
    ) {
      result[key] = deepMerge(prevVal as Record<string, unknown>, nextVal as Record<string, unknown>);
    } else {
      result[key] = nextVal;
    }
  }
  return result;
}

function emitEvent<K extends keyof IpcEventMap>(eventName: K, data: IpcEventMap[K]): void {
  const handlers = eventListeners.get(eventName);
  if (!handlers) {
    return;
  }
  for (const handler of handlers) {
    handler(data);
  }
}

function handleHostMessage(ev: MessageEvent): void {
  const parsed = typeof ev.data === "string" ? JSON.parse(ev.data) : ev.data;
  if (!parsed || typeof parsed !== "object") {
    return;
  }

  if (typeof parsed.event === "string") {
    emitEvent(parsed.event as keyof IpcEventMap, parsed.data ?? {});
    return;
  }

  if (typeof parsed.id === "number") {
    const entry = pendingCalls.get(parsed.id);
    if (!entry) {
      return;
    }
    pendingCalls.delete(parsed.id);
    window.clearTimeout(entry.timerId);
    if (parsed.ok) {
      entry.resolve(parsed.data);
    } else {
      entry.reject(new Error(parsed.error || "ipc_error"));
    }
  }
}

function ensureHostListener(): void {
  if (hasAttachedHostListener || !window.chrome?.webview) {
    return;
  }
  window.chrome.webview.addEventListener("message", handleHostMessage);
  hasAttachedHostListener = true;
}

function sendHostCommand<T>(
  cmd: string,
  payload: Record<string, unknown> = {},
  timeoutMs: number = REQUEST_TIMEOUT_MS
): Promise<T> {
  ensureHostListener();
  const bridge = window.chrome?.webview;
  if (!bridge) {
    return Promise.reject(new Error("no_webview_host"));
  }
  const id = nextRequestId++;
  return new Promise<T>((resolve, reject) => {
    const timerId = window.setTimeout(() => {
      pendingCalls.delete(id);
      reject(new Error(`ipc_timeout:${cmd}`));
    }, timeoutMs);
    pendingCalls.set(id, {
      resolve: (value) => resolve(value as T),
      reject,
      timerId
    });
    bridge.postMessage({ id, cmd, payload });
  });
}

function sendHostMeta<T>(type: string, extra: Record<string, unknown> = {}): Promise<T> {
  ensureHostListener();
  const bridge = window.chrome?.webview;
  if (!bridge) {
    return Promise.reject(new Error("no_webview_host"));
  }
  const id = nextRequestId++;
  return new Promise<T>((resolve, reject) => {
    const timerId = window.setTimeout(() => {
      pendingCalls.delete(id);
      reject(new Error(`host_timeout:${type}`));
    }, 60000);
    pendingCalls.set(id, {
      resolve: (value) => resolve(value as T),
      reject,
      timerId
    });
    bridge.postMessage({ id, type, ...extra });
  });
}

export function consumeInitialState(): CoreState | null {
  if (!window.__INITIAL_STATE__) {
    return null;
  }
  const initial = window.__INITIAL_STATE__;
  delete window.__INITIAL_STATE__;
  return initial;
}

export function notifyUiReady(): void {
  ensureHostListener();
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage({ type: "ui_ready" });
  } else {
    emitEvent("core_connected", {});
  }
}

export function notifyThemeChanged(theme: ThemeMode): void {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage({ type: "theme_changed", theme });
  }
}

export function onEvent<K extends keyof IpcEventMap>(
  eventName: K,
  handler: (data: IpcEventMap[K]) => void
): () => void {
  ensureHostListener();
  let set = eventListeners.get(eventName);
  if (!set) {
    set = new Set();
    eventListeners.set(eventName, set);
  }
  const wrapped = (data: unknown) => handler(data as IpcEventMap[K]);
  set.add(wrapped);
  return () => {
    set?.delete(wrapped);
  };
}

export async function getState(): Promise<CoreState> {
  if (isWebViewHost()) {
    return sendHostCommand<CoreState>("get_state");
  }
  return createMockState();
}

export async function patchConfig(patch: DeepPartial<AppConfig>): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("patch_config", patch as Record<string, unknown>);
  }
  const state = createMockState();
  state.config = deepMerge(
    state.config as unknown as Record<string, unknown>,
    patch as unknown as Record<string, unknown>
  ) as unknown as AppConfig;
  saveMockState(state);
  return { config: state.config };
}

export async function toggleLanguage(): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("toggle_language");
  }
  const state = createMockState();
  state.config.typing.language = state.config.typing.language ? 0 : 1;
  saveMockState(state);
  return { config: state.config };
}

export async function listRunningApps(): Promise<{ apps: RunningApp[] }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ apps: RunningApp[] }>("list_running_apps");
  }
  return {
    apps: [
      { exeName: "Code.exe", windowTitle: "OpenKey — Visual Studio Code" },
      { exeName: "msedge.exe", windowTitle: "Microsoft Edge" },
      { exeName: "Discord.exe", windowTitle: "Discord" },
      { exeName: "notepad.exe", windowTitle: "Untitled - Notepad" }
    ]
  };
}

export async function setSmartSwitch(
  exeName: string,
  language: number,
  codeTable: number
): Promise<{ smartSwitch: SmartSwitchConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ smartSwitch: SmartSwitchConfig }>("smart_switch_set", {
      exeName,
      language,
      codeTable
    });
  }
  const state = createMockState();
  state.config.smartSwitch.apps[exeName] = { language: language ? 1 : 0, codeTable };
  saveMockState(state);
  return { smartSwitch: state.config.smartSwitch };
}

export async function deleteSmartSwitch(
  exeName: string
): Promise<{ removed: boolean; smartSwitch: SmartSwitchConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ removed: boolean; smartSwitch: SmartSwitchConfig }>("smart_switch_delete", {
      exeName
    });
  }
  const state = createMockState();
  const removed = exeName in state.config.smartSwitch.apps;
  delete state.config.smartSwitch.apps[exeName];
  saveMockState(state);
  return { removed, smartSwitch: state.config.smartSwitch };
}

export async function upsertMacro(
  key: string,
  value: string,
  oldKey?: string
): Promise<{ macros: MacrosFile }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ macros: MacrosFile }>("macro_upsert", { key, value, oldKey: oldKey ?? "" });
  }
  const state = createMockState();
  state.macros.items = state.macros.items.filter((item) => item.key !== key && item.key !== oldKey);
  state.macros.items.push({ key, value });
  saveMockState(state);
  return { macros: state.macros };
}

export async function deleteMacro(key: string): Promise<{ deleted: boolean; macros: MacrosFile }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ deleted: boolean; macros: MacrosFile }>("macro_delete", { key });
  }
  const state = createMockState();
  const before = state.macros.items.length;
  state.macros.items = state.macros.items.filter((item) => item.key !== key);
  saveMockState(state);
  return { deleted: state.macros.items.length < before, macros: state.macros };
}

export async function importMacros(
  path: string,
  append = true,
  format = ""
): Promise<{ count: number; macros: MacrosFile }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ count: number; macros: MacrosFile }>("macro_import", { path, append, format });
  }
  const state = createMockState();
  return { count: state.macros.items.length, macros: state.macros };
}

export async function exportMacros(path: string, format = ""): Promise<{ exported: boolean }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ exported: boolean }>("macro_export", { path, format });
  }
  return { exported: true };
}

export async function pickOpenFile(kind: "macro" | "audio" | "image" = "macro"): Promise<string> {
  if (isWebViewHost()) {
    const res = await sendHostMeta<{ path: string }>("pick_open_file", { kind });
    return res.path;
  }
  return "";
}

export function getMediaUrl(fileName: string): string {
  if (!fileName || !isWebViewHost()) {
    return "";
  }
  return `https://athkey-media.local/${encodeURIComponent(fileName)}`;
}

export async function setBeepSound(
  path: string,
  target: BeepTarget
): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("set_beep_sound", { path, target });
  }
  const state = createMockState();
  const fileName = path.split(/[\\/]/).pop() ?? "";
  if (target === "eng") {
    state.config.hotkeys.customBeepEngFile = fileName;
  } else {
    state.config.hotkeys.customBeepVietFile = fileName;
  }
  saveMockState(state);
  return { config: state.config };
}

export async function clearBeepSound(target: BeepTarget): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("clear_beep_sound", { target });
  }
  const state = createMockState();
  if (target === "eng") {
    state.config.hotkeys.customBeepEngFile = "";
  } else {
    state.config.hotkeys.customBeepVietFile = "";
  }
  saveMockState(state);
  return { config: state.config };
}

export async function previewSound(target?: BeepTarget): Promise<{ played: boolean }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ played: boolean }>(
      "preview_sound",
      target ? { target } : {}
    );
  }
  return { played: true };
}

export async function setBackgroundImage(path: string): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("set_background_image", { path });
  }
  const state = createMockState();
  state.config.ui.backgroundImage = path.split(/[\\/]/).pop() ?? "";
  saveMockState(state);
  return { config: state.config };
}

export async function clearBackgroundImage(): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("clear_background_image");
  }
  const state = createMockState();
  state.config.ui.backgroundImage = "";
  saveMockState(state);
  return { config: state.config };
}

export async function pickSaveFile(defaultName = "AthKeyMacros.json"): Promise<string> {
  if (isWebViewHost()) {
    const res = await sendHostMeta<{ path: string }>("pick_save_file", { defaultName });
    return res.path;
  }
  return "";
}

export async function runQuickConvert(): Promise<{ converted: boolean }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ converted: boolean }>("run_quick_convert");
  }
  return { converted: true };
}

export async function previewBadge(language?: number): Promise<{ shown: boolean; language: number }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ shown: boolean; language: number }>(
      "preview_badge",
      language === undefined ? {} : { language }
    );
  }
  return { shown: true, language: language ?? 1 };
}

export async function resetDefaults(): Promise<{ config: AppConfig }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ config: AppConfig }>("reset_defaults");
  }
  const state = createMockState();
  state.config = createDefaultConfig();
  saveMockState(state);
  return { config: state.config };
}

export async function openDataFolder(): Promise<{ path: string }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ path: string }>("open_data_folder");
  }
  return { path: createMockState().dataDir };
}

export async function restartAsAdmin(): Promise<RestartAsAdminResult> {
  if (isWebViewHost()) {
    return sendHostCommand<RestartAsAdminResult>("restart_as_admin", {}, UAC_REQUEST_TIMEOUT_MS);
  }
  const state = createMockState();
  state.config.system.runAsAdmin = true;
  state.isAdmin = true;
  saveMockState(state);
  return { restarting: false, cancelled: false, isAdmin: true, config: state.config };
}

export async function restartWithoutAdmin(): Promise<RestartAsAdminResult> {
  if (isWebViewHost()) {
    return sendHostCommand<RestartAsAdminResult>("restart_without_admin");
  }
  const state = createMockState();
  state.config.system.runAsAdmin = false;
  state.isAdmin = false;
  saveMockState(state);
  return { restarting: false, cancelled: false, isAdmin: false, config: state.config };
}

export async function exitCore(): Promise<{ exiting: boolean }> {
  if (isWebViewHost()) {
    return sendHostCommand<{ exiting: boolean }>("exit_core");
  }
  return { exiting: true };
}
