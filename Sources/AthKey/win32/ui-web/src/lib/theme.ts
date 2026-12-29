import { notifyThemeChanged } from "./ipc";
import type { AccentColor, ThemeMode } from "../types/athkey";

const STORAGE_KEY = "color-scheme";
const ACCENT_STORAGE_KEY = "accent-color";

export interface AccentPaletteOption {
  value: AccentColor;
  label: string;
  lightSwatch: string;
  darkSwatch: string;
  lightCheck: string;
  darkCheck: string;
}

export const ACCENT_PALETTES: readonly AccentPaletteOption[] = [
  { value: "blue", label: "Xanh dương", lightSwatch: "#0067c0", darkSwatch: "#60cdff", lightCheck: "#ffffff", darkCheck: "#001d35" },
  { value: "teal", label: "Xanh ngọc", lightSwatch: "#007a7a", darkSwatch: "#4fd1c5", lightCheck: "#ffffff", darkCheck: "#002626" },
  { value: "green", label: "Xanh lá", lightSwatch: "#0f7b0f", darkSwatch: "#6ccb5f", lightCheck: "#ffffff", darkCheck: "#042604" },
  { value: "purple", label: "Tím", lightSwatch: "#6b47dc", darkSwatch: "#b4a0ff", lightCheck: "#ffffff", darkCheck: "#1c0e45" },
  { value: "pink", label: "Hồng", lightSwatch: "#c2185b", darkSwatch: "#ff80b5", lightCheck: "#ffffff", darkCheck: "#3a041b" },
  { value: "red", label: "Đỏ", lightSwatch: "#c42b1c", darkSwatch: "#ff8a80", lightCheck: "#ffffff", darkCheck: "#3b0804" },
  { value: "orange", label: "Cam", lightSwatch: "#b84a00", darkSwatch: "#ffb36b", lightCheck: "#ffffff", darkCheck: "#361400" },
  { value: "slate", label: "Trung tính", lightSwatch: "#e5e4e2", darkSwatch: "#e5e4e2", lightCheck: "#18181b", darkCheck: "#18181b" }
];

const VALID_ACCENTS = new Set<string>(ACCENT_PALETTES.map((p) => p.value));
let lastAppliedTheme: ThemeMode | null = null;
let lastAppliedAccent: AccentColor | null = null;

export function resolveAccentColor(accent: string | undefined): AccentColor {
  if (accent && VALID_ACCENTS.has(accent)) {
    return accent as AccentColor;
  }
  return "blue";
}

export function applyAccentColor(accent: string | undefined): void {
  const resolved = resolveAccentColor(accent);
  if (lastAppliedAccent === resolved) {
    return;
  }
  lastAppliedAccent = resolved;
  document.documentElement.dataset.accent = resolved;
  try {
    window.localStorage.setItem(ACCENT_STORAGE_KEY, resolved);
  } catch {
  }
}

export function applyThemeMode(mode: ThemeMode, shouldNotifyHost = true): void {
  if (lastAppliedTheme === mode) {
    return;
  }
  lastAppliedTheme = mode;
  const meta = document.querySelector<HTMLMetaElement>('meta[name="color-scheme"]');
  if (meta) {
    meta.content = mode === "system" ? "light dark" : mode;
  }
  try {
    if (mode === "system") {
      window.localStorage.removeItem(STORAGE_KEY);
    } else {
      window.localStorage.setItem(STORAGE_KEY, mode);
    }
  } catch {
  }
  if (shouldNotifyHost) {
    notifyThemeChanged(mode);
  }
}

export function getSystemIsDark(): boolean {
  return window.matchMedia("(prefers-color-scheme: dark)").matches;
}
