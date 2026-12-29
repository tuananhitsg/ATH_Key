import type { BadgePosition } from "../types/athkey";

export const BADGE_POSITIONS: ReadonlyArray<{ value: BadgePosition; label: string }> = [
  { value: "near-caret", label: "Gần con trỏ gõ" },
  { value: "near-cursor", label: "Gần chuột" },
  { value: "bottom-right", label: "Dưới phải" },
  { value: "bottom-center", label: "Dưới giữa" },
  { value: "top-right", label: "Trên phải" }
];
