import type { CSSProperties } from "react";
import type { BackgroundFit, UiConfig } from "../types/athkey";

export const BACKGROUND_LIMITS = {
  overlay: { min: 0, max: 90, step: 5 },
  blur: { min: 0, max: 24, step: 1 },
  position: { min: 0, max: 100, step: 1 },
  cardOpacity: { min: 35, max: 100, step: 1 },
  brightness: { min: 30, max: 160, step: 5 }
} as const;

export const DEFAULT_BACKGROUND_SETTINGS = {
  backgroundOverlay: 55,
  backgroundBlur: 4,
  backgroundFit: "cover" as BackgroundFit,
  backgroundPositionX: 50,
  backgroundPositionY: 50,
  backgroundCardOpacity: 82,
  backgroundBrightness: 100
};

export interface ResolvedBackgroundSettings {
  overlay: number;
  blur: number;
  fit: BackgroundFit;
  positionX: number;
  positionY: number;
  cardOpacity: number;
  sidebarOpacity: number;
  brightness: number;
  scale: number;
  cssSize: string;
  cssRepeat: string;
}

const VALID_FITS: readonly BackgroundFit[] = ["cover", "contain", "fill", "tile"];

const FIT_STYLE_MAP: Record<BackgroundFit, { size: string; repeat: string }> = {
  cover: { size: "cover", repeat: "no-repeat" },
  contain: { size: "contain", repeat: "no-repeat" },
  fill: { size: "100% 100%", repeat: "no-repeat" },
  tile: { size: "auto", repeat: "repeat" }
};

function clampNumber(value: number | undefined, fallback: number, min: number, max: number): number {
  const numeric = typeof value === "number" && Number.isFinite(value) ? value : fallback;
  return Math.max(min, Math.min(max, numeric));
}

export function resolveBackgroundSettings(ui: Partial<UiConfig> | undefined): ResolvedBackgroundSettings {
  const overlay = clampNumber(
    ui?.backgroundOverlay,
    DEFAULT_BACKGROUND_SETTINGS.backgroundOverlay,
    BACKGROUND_LIMITS.overlay.min,
    BACKGROUND_LIMITS.overlay.max
  );
  const blur = clampNumber(
    ui?.backgroundBlur,
    DEFAULT_BACKGROUND_SETTINGS.backgroundBlur,
    BACKGROUND_LIMITS.blur.min,
    BACKGROUND_LIMITS.blur.max
  );
  const rawFit = ui?.backgroundFit;
  const fit: BackgroundFit =
    rawFit && VALID_FITS.includes(rawFit) ? rawFit : DEFAULT_BACKGROUND_SETTINGS.backgroundFit;
  const positionX = clampNumber(
    ui?.backgroundPositionX,
    DEFAULT_BACKGROUND_SETTINGS.backgroundPositionX,
    BACKGROUND_LIMITS.position.min,
    BACKGROUND_LIMITS.position.max
  );
  const positionY = clampNumber(
    ui?.backgroundPositionY,
    DEFAULT_BACKGROUND_SETTINGS.backgroundPositionY,
    BACKGROUND_LIMITS.position.min,
    BACKGROUND_LIMITS.position.max
  );
  const cardOpacity = clampNumber(
    ui?.backgroundCardOpacity,
    DEFAULT_BACKGROUND_SETTINGS.backgroundCardOpacity,
    BACKGROUND_LIMITS.cardOpacity.min,
    BACKGROUND_LIMITS.cardOpacity.max
  );
  const sidebarOpacity = cardOpacity >= 100 ? 100 : Math.max(25, cardOpacity - 6);
  const brightness = clampNumber(
    ui?.backgroundBrightness,
    DEFAULT_BACKGROUND_SETTINGS.backgroundBrightness,
    BACKGROUND_LIMITS.brightness.min,
    BACKGROUND_LIMITS.brightness.max
  );
  const scale = blur <= 0 ? 1 : Number((1 + Math.min(0.14, blur * 0.006)).toFixed(3));
  const mappedFit = FIT_STYLE_MAP[fit];

  return {
    overlay,
    blur,
    fit,
    positionX,
    positionY,
    cardOpacity,
    sidebarOpacity,
    brightness,
    scale,
    cssSize: mappedFit.size,
    cssRepeat: mappedFit.repeat
  };
}

export function buildBackgroundCssVars(resolved: ResolvedBackgroundSettings): CSSProperties {
  const filterParts: string[] = [];
  if (resolved.blur > 0) {
    filterParts.push(`blur(${resolved.blur}px)`);
  }
  if (resolved.brightness !== 100) {
    filterParts.push(`brightness(${resolved.brightness}%)`);
  }
  const bgFilter = filterParts.length > 0 ? filterParts.join(" ") : "none";

  return {
    "--app-bg-overlay-opacity": String(resolved.overlay / 100),
    "--app-bg-filter": bgFilter,
    "--app-bg-scale": String(resolved.scale),
    "--app-bg-size": resolved.cssSize,
    "--app-bg-repeat": resolved.cssRepeat,
    "--app-bg-pos-x": `${resolved.positionX}%`,
    "--app-bg-pos-y": `${resolved.positionY}%`,
    "--app-card-opacity": `${resolved.cardOpacity}%`,
    "--app-sidebar-opacity": `${resolved.sidebarOpacity}%`
  } as CSSProperties;
}

export function isDefaultBackgroundSettings(resolved: ResolvedBackgroundSettings): boolean {
  return (
    resolved.overlay === DEFAULT_BACKGROUND_SETTINGS.backgroundOverlay &&
    resolved.blur === DEFAULT_BACKGROUND_SETTINGS.backgroundBlur &&
    resolved.fit === DEFAULT_BACKGROUND_SETTINGS.backgroundFit &&
    resolved.positionX === DEFAULT_BACKGROUND_SETTINGS.backgroundPositionX &&
    resolved.positionY === DEFAULT_BACKGROUND_SETTINGS.backgroundPositionY &&
    resolved.cardOpacity === DEFAULT_BACKGROUND_SETTINGS.backgroundCardOpacity &&
    resolved.brightness === DEFAULT_BACKGROUND_SETTINGS.backgroundBrightness
  );
}
