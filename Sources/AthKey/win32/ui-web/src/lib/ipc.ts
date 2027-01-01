import { DEFAULT_BACKGROUND_SETTINGS } from "./background";
import { DEFAULT_CONVERT_HOTKEY, DEFAULT_SWITCH_HOTKEY } from "./keycodes";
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
  addEventListener: (type: "message", listener: (ev: MessageEvent<unknown>) => void) => void;
  removeEventListener: (type: "message", listener: (ev: MessageEvent<unknown>) => void) => void;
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

export const DEFAULT_CHROMIUM_APPS = [
  "chrome.exe",
  "msedge.exe",
  "brave.exe",
  "coccoc.exe",
  "opera.exe",
  "vivaldi.exe",
  "arc.exe"
];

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
      fixChromiumBrowser: false,
      chromiumApps: [...DEFAULT_CHROMIUM_APPS],
      supportMetroApp: false,
      sendKeyStepByStep: true,
      restoreClipboard: true
    },
    hotkeys: {
      switchLanguage: { ...DEFAULT_SWITCH_HOTKEY },
      quickConvert: { ...DEFAULT_CONVERT_HOTKEY },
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
      ...DEFAULT_BACKGROUND_SETTINGS
    },
    system: {
      runWithWindows: true,
      runAsAdmin: false
    },
    smartSwitch: {
      enabled: true,
      rememberCodeTable: true,
      shouldAutoLearn: false,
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
      const parsed = JSON.parse(raw) as CoreState;
      parsed.config.smartSwitch.shouldAutoLearn ??= false;
      return parsed;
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
    version: "1.0.2-mock",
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

const VALID_IPC_EVENTS: ReadonlySet<string> = new Set<keyof IpcEventMap>([
  "language_changed",
  "smart_switch_learned",
  "navigate_tab",
  "core_connected",
  "core_disconnected",
  "initial_state"
]);

interface HostEventMessage {
  event: keyof IpcEventMap;
  data: unknown;
}

interface HostResponseMessage {
  id: number;
  ok: boolean;
  data?: unknown;
  error?: string;
}

type HostMessage = HostEventMessage | HostResponseMessage;

function isPlainRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

function isIpcEventName(value: string): value is keyof IpcEventMap {
  return VALID_IPC_EVENTS.has(value);
}

function parseHostMessage(raw: unknown): HostMessage | null {
  let candidate: unknown = raw;
  if (typeof raw === "string") {
    try {
      candidate = JSON.parse(raw);
    } catch {
      return null;
    }
  }
  if (!isPlainRecord(candidate)) {
    return null;
  }
  if (typeof candidate.event === "string" && isIpcEventName(candidate.event)) {
    return {
      event: candidate.event,
      data: candidate.data ?? {}
    };
  }
  if (typeof candidate.id === "number" && typeof candidate.ok === "boolean") {
    return {
      id: candidate.id,
      ok: candidate.ok,
      data: candidate.data,
      error: typeof candidate.error === "string" ? candidate.error : undefined
    };
  }
  return null;
}

function dispatchHostEvent(eventName: keyof IpcEventMap, payload: unknown): void {
  const handlers = eventListeners.get(eventName);
  if (!handlers) {
    return;
  }
  for (const handler of handlers) {
    handler(payload);
  }
}

function emitEvent<K extends keyof IpcEventMap>(eventName: K, data: IpcEventMap[K]): void {
  dispatchHostEvent(eventName, data);
}

function handleHostMessage(ev: MessageEvent<unknown>): void {
  const msg = parseHostMessage(ev.data);
  if (!msg) {
    return;
  }

  if ("event" in msg) {
    dispatchHostEvent(msg.event, msg.data);
    return;
  }

  const entry = pendingCalls.get(msg.id);
  if (!entry) {
    return;
  }
  pendingCalls.delete(msg.id);
  window.clearTimeout(entry.timerId);
  if (msg.ok) {
    entry.resolve(msg.data);
  } else {
    entry.reject(new Error(msg.error || "ipc_error"));
  }
}

function ensureHostListener(): void {
  if (hasAttachedHostListener || !window.chrome?.webview) {
    return;
  }
  window.chrome.webview.addEventListener("message", handleHostMessage);
  hasAttachedHostListener = true;
}

function postHostRequest<T>(
  buildMessage: (id: number) => Record<string, unknown>,
  timeoutError: string,
  timeoutMs: number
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
      reject(new Error(timeoutError));
    }, timeoutMs);
    pendingCalls.set(id, {
      resolve: (value) => resolve(value as T),
      reject,
      timerId
    });
    bridge.postMessage(buildMessage(id));
  });
}

function sendHostCommand<T>(
  cmd: string,
  payload: Record<string, unknown> = {},
  timeoutMs: number = REQUEST_TIMEOUT_MS
): Promise<T> {
  return postHostRequest<T>((id) => ({ id, cmd, payload }), `ipc_timeout:${cmd}`, timeoutMs);
}

function sendHostMeta<T>(type: string, extra: Record<string, unknown> = {}): Promise<T> {
  return postHostRequest<T>((id) => ({ id, type, ...extra }), `host_timeout:${type}`, 60000);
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
  const existingKey = Object.keys(state.config.smartSwitch.apps).find(
    (k) => k.toLowerCase() === exeName.toLowerCase()
  );
  state.config.smartSwitch.apps[existingKey ?? exeName] = { language: language ? 1 : 0, codeTable };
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
  const existingKey = Object.keys(state.config.smartSwitch.apps).find(
    (k) => k.toLowerCase() === exeName.toLowerCase()
  );
  const removed = Boolean(existingKey);
  if (existingKey) {
    delete state.config.smartSwitch.apps[existingKey];
  }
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
  return `https://athkey-media.example/${encodeURIComponent(fileName)}`;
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
