import type { HotkeyConfig } from "../types/athkey";

export const EMPTY_KEY_CODE = 0xfe;

export const DEFAULT_SWITCH_HOTKEY: HotkeyConfig = {
  ctrl: true,
  shift: true,
  alt: false,
  win: false,
  keyCode: EMPTY_KEY_CODE,
  beep: false
};

export const DEFAULT_CONVERT_HOTKEY: HotkeyConfig = {
  ctrl: true,
  shift: true,
  alt: false,
  win: false,
  keyCode: 0x78,
  beep: false
};

export const INPUT_TYPES = [
  { value: 0, label: "Telex" },
  { value: 1, label: "VNI" },
  { value: 2, label: "Simple Telex 1" },
  { value: 3, label: "Simple Telex 2" }
] as const;

export const CODE_TABLES = [
  { value: 0, label: "Unicode dựng sẵn" },
  { value: 1, label: "TCVN3 (ABC)" },
  { value: 2, label: "VNI Windows" },
  { value: 3, label: "Unicode tổ hợp" },
  { value: 4, label: "Vietnamese locale CP 1258" }
] as const;

const SPECIAL_VK_LABELS: Record<number, string> = {
  0x20: "Space",
  0x09: "Tab",
  0x0d: "Enter",
  0xc0: "`",
  0xbd: "-",
  0xbb: "=",
  0xdb: "[",
  0xdd: "]",
  0xdc: "\\",
  0xba: ";",
  0xde: "'",
  0xbc: ",",
  0xbe: ".",
  0xbf: "/"
};

const CODE_TO_VK: Record<string, number> = {
  Space: 0x20,
  Tab: 0x09,
  Enter: 0x0d,
  Backquote: 0xc0,
  Minus: 0xbd,
  Equal: 0xbb,
  BracketLeft: 0xdb,
  BracketRight: 0xdd,
  Backslash: 0xdc,
  Semicolon: 0xba,
  Quote: 0xde,
  Comma: 0xbc,
  Period: 0xbe,
  Slash: 0xbf
};

function vkToLabel(keyCode: number): string {
  if (keyCode === EMPTY_KEY_CODE || keyCode === 0) {
    return "";
  }
  if (keyCode >= 0x41 && keyCode <= 0x5a) {
    return String.fromCharCode(keyCode);
  }
  if (keyCode >= 0x30 && keyCode <= 0x39) {
    return String.fromCharCode(keyCode);
  }
  if (keyCode >= 0x70 && keyCode <= 0x7b) {
    return `F${keyCode - 0x6f}`;
  }
  return SPECIAL_VK_LABELS[keyCode] ?? `VK ${keyCode}`;
}

export function formatHotkeyParts(hk: HotkeyConfig): string[] {
  const parts: string[] = [];
  if (hk.ctrl) parts.push("Ctrl");
  if (hk.alt) parts.push("Alt");
  if (hk.win) parts.push("Win");
  if (hk.shift) parts.push("Shift");
  const keyLabel = vkToLabel(hk.keyCode);
  if (keyLabel) parts.push(keyLabel);
  return parts;
}

export function keyboardEventToVk(e: KeyboardEvent): number | null {
  const { code } = e;
  if (code.startsWith("Key") && code.length === 4) {
    return code.charCodeAt(3);
  }
  if (code.startsWith("Digit") && code.length === 6) {
    return code.charCodeAt(5);
  }
  if (code.startsWith("F")) {
    const fnNum = Number.parseInt(code.slice(1), 10);
    if (!Number.isNaN(fnNum) && fnNum >= 1 && fnNum <= 12) {
      return 0x6f + fnNum;
    }
  }
  return CODE_TO_VK[code] ?? null;
}
