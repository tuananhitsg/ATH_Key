import { ChevronRight, Image as ImageIcon, RotateCcw, Upload, X } from "lucide-react";
import { useCallback, useEffect, useId, useRef, useState, type PointerEvent } from "react";
import {
  BACKGROUND_LIMITS,
  DEFAULT_BACKGROUND_SETTINGS,
  buildBackgroundCssVars,
  isDefaultBackgroundSettings,
  resolveBackgroundSettings
} from "../lib/background";
import { clearBackgroundImage, getMediaUrl, pickOpenFile, setBackgroundImage } from "../lib/ipc";
import type { AppConfig, BackgroundFit, DeepPartial, UiConfig } from "../types/athkey";

interface BackgroundSettingsPanelProps {
  ui: UiConfig;
  onPatch: (patch: DeepPartial<AppConfig>, message?: string) => Promise<void>;
  onUiLivePatch: (uiPatch: DeepPartial<UiConfig>) => void;
  onConfigChange: (config: AppConfig) => void;
  onNotify: (message: string) => void;
}

const IMAGE_ERROR_TEXT: Record<string, string> = {
  file_too_large: "Ảnh quá lớn (tối đa 15 MB)",
  unsupported_file_type: "Chỉ hỗ trợ .png, .jpg, .jpeg, .webp, .bmp",
  invalid_file_content: "Nội dung file ảnh không hợp lệ",
  file_not_found: "Không tìm thấy file ảnh",
  copy_failed: "Không thể lưu ảnh nền"
};

const FIT_LABELS: Record<BackgroundFit, string> = {
  cover: "Lấp đầy",
  contain: "Vừa khung",
  fill: "Kéo giãn",
  tile: "Lặp ô"
};

const FIT_VALUES: readonly BackgroundFit[] = ["cover", "contain", "fill", "tile"];

function clampPercent(ratio: number): number {
  return Math.round(Math.max(0, Math.min(100, ratio * 100)));
}

interface BackgroundSliderFieldProps {
  label: string;
  displayValue: string;
  ariaValueText: string;
  min: number;
  max: number;
  step: number;
  value: number;
  onChange: (nextValue: number) => void;
}

function BackgroundSliderField({
  label,
  displayValue,
  ariaValueText,
  min,
  max,
  step,
  value,
  onChange
}: BackgroundSliderFieldProps) {
  const sliderId = useId();
  return (
    <div className="bg-slider-field">
      <div className="bg-slider-header">
        <label htmlFor={sliderId}>{label}</label>
        <span className="range-value">{displayValue}</span>
      </div>
      <input
        id={sliderId}
        type="range"
        className="fluent-range is-full"
        min={min}
        max={max}
        step={step}
        value={value}
        aria-valuetext={ariaValueText}
        onChange={(e) => onChange(Number(e.target.value))}
      />
    </div>
  );
}

export function BackgroundSettingsPanel({
  ui,
  onPatch,
  onUiLivePatch,
  onConfigChange,
  onNotify
}: BackgroundSettingsPanelProps) {
  const [isExpanded, setIsExpanded] = useState(false);
  const [isDraggingPosition, setIsDraggingPosition] = useState(false);
  const fitRadioName = useId();
  const dragRectRef = useRef<DOMRect | null>(null);
  const lastPositionRef = useRef<{ x: number; y: number } | null>(null);
  const pendingClientPosRef = useRef<{ x: number; y: number } | null>(null);
  const rafIdRef = useRef<number | null>(null);
  const onUiLivePatchRef = useRef(onUiLivePatch);
  onUiLivePatchRef.current = onUiLivePatch;

  const hasCustomBackground = Boolean(ui.backgroundImage);
  const backgroundUrl = hasCustomBackground ? getMediaUrl(ui.backgroundImage) : "";
  const resolved = resolveBackgroundSettings(ui);
  const isDefaultSettings = isDefaultBackgroundSettings(resolved);
  const previewVars = buildBackgroundCssVars(resolved);
  const canAdjustPosition = resolved.fit !== "fill";

  const cancelDragFrame = useCallback(() => {
    if (rafIdRef.current !== null) {
      window.cancelAnimationFrame(rafIdRef.current);
      rafIdRef.current = null;
    }
    pendingClientPosRef.current = null;
  }, []);

  useEffect(() => {
    return () => {
      cancelDragFrame();
      dragRectRef.current = null;
      lastPositionRef.current = null;
    };
  }, [cancelDragFrame]);

  const applyPointerPosition = useCallback((clientX: number, clientY: number) => {
    const rect = dragRectRef.current;
    if (!rect || rect.width <= 0 || rect.height <= 0) {
      return;
    }
    const nextX = clampPercent((clientX - rect.left) / rect.width);
    const nextY = clampPercent((clientY - rect.top) / rect.height);
    const prev = lastPositionRef.current;
    if (prev && prev.x === nextX && prev.y === nextY) {
      return;
    }
    lastPositionRef.current = { x: nextX, y: nextY };
    onUiLivePatchRef.current({ backgroundPositionX: nextX, backgroundPositionY: nextY });
  }, []);

  const handlePreviewPointerDown = (e: PointerEvent<HTMLDivElement>) => {
    if (!canAdjustPosition || e.button !== 0) {
      return;
    }
    const rect = e.currentTarget.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0) {
      return;
    }
    cancelDragFrame();
    dragRectRef.current = rect;
    lastPositionRef.current = { x: resolved.positionX, y: resolved.positionY };
    e.currentTarget.setPointerCapture(e.pointerId);
    setIsDraggingPosition(true);
    applyPointerPosition(e.clientX, e.clientY);
  };

  const handlePreviewPointerMove = (e: PointerEvent<HTMLDivElement>) => {
    if (!dragRectRef.current || !canAdjustPosition) {
      return;
    }
    pendingClientPosRef.current = { x: e.clientX, y: e.clientY };
    if (rafIdRef.current !== null) {
      return;
    }
    rafIdRef.current = window.requestAnimationFrame(() => {
      rafIdRef.current = null;
      const pending = pendingClientPosRef.current;
      pendingClientPosRef.current = null;
      if (pending) {
        applyPointerPosition(pending.x, pending.y);
      }
    });
  };

  const finishPreviewDrag = (e: PointerEvent<HTMLDivElement>, shouldFlush: boolean) => {
    if (!dragRectRef.current && !isDraggingPosition) {
      return;
    }
    cancelDragFrame();
    if (shouldFlush && canAdjustPosition) {
      applyPointerPosition(e.clientX, e.clientY);
    }
    dragRectRef.current = null;
    lastPositionRef.current = null;
    if (e.currentTarget.hasPointerCapture(e.pointerId)) {
      e.currentTarget.releasePointerCapture(e.pointerId);
    }
    setIsDraggingPosition(false);
  };

  const handlePreviewPointerUp = (e: PointerEvent<HTMLDivElement>) => {
    finishPreviewDrag(e, true);
  };

  const handlePreviewPointerCancel = (e: PointerEvent<HTMLDivElement>) => {
    finishPreviewDrag(e, false);
  };

  const handlePreviewDoubleClick = () => {
    if (!canAdjustPosition) {
      return;
    }
    onUiLivePatch({ backgroundPositionX: 50, backgroundPositionY: 50 });
  };

  const handleChooseBackground = async () => {
    try {
      const selected = await pickOpenFile("image");
      if (!selected) {
        return;
      }
      const res = await setBackgroundImage(selected);
      onConfigChange(res.config);
      setIsExpanded(true);
      onNotify("Đã cập nhật ảnh nền");
    } catch (err) {
      const code = err instanceof Error ? err.message : String(err);
      onNotify(IMAGE_ERROR_TEXT[code] ?? code);
    }
  };

  const handleClearBackground = async () => {
    try {
      const res = await clearBackgroundImage();
      onConfigChange(res.config);
      setIsExpanded(false);
      onNotify("Đã gỡ ảnh nền");
    } catch (err) {
      onNotify(err instanceof Error ? err.message : String(err));
    }
  };

  const handleResetSettings = () => {
    void onPatch(
      { ui: { ...DEFAULT_BACKGROUND_SETTINGS } },
      "Đã đặt lại tùy chỉnh ảnh nền"
    );
  };

  return (
    <div className="bg-panel-card">
      <div className="bg-panel-header">
        <div className="setting-card-info">
          {hasCustomBackground && backgroundUrl ? (
            <span
              className="bg-header-thumb"
              style={{ backgroundImage: `url("${backgroundUrl}")` }}
              aria-hidden="true"
            />
          ) : (
            <div className="setting-card-icon" aria-hidden="true">
              <ImageIcon size={18} />
            </div>
          )}
          <div className="setting-card-copy">
            <div className="setting-card-title">
              <span>Ảnh nền</span>
            </div>
            <div
              className="setting-card-desc"
              title={hasCustomBackground ? ui.backgroundImage : undefined}
            >
              {hasCustomBackground
                ? `${FIT_LABELS[resolved.fit]} · Phủ ${resolved.overlay}% · Mờ ${resolved.blur}px`
                : "Không có (.png, .jpg, .webp ≤ 15 MB)"}
            </div>
          </div>
        </div>
        <div className="setting-card-control">
          <div className="button-row">
            <button
              type="button"
              className="btn btn-sm"
              onClick={() => void handleChooseBackground()}
            >
              <Upload size={13} aria-hidden="true" />
              <span>Chọn ảnh</span>
            </button>
            {hasCustomBackground && (
              <button
                type="button"
                className="btn btn-sm btn-subtle"
                onClick={() => void handleClearBackground()}
              >
                <X size={13} aria-hidden="true" />
                <span>Gỡ ảnh</span>
              </button>
            )}
          </div>
        </div>
      </div>

      {hasCustomBackground && (
        <details
          className="bg-customizer"
          open={isExpanded}
          onToggle={(e) => setIsExpanded(e.currentTarget.open)}
        >
          <summary className="bg-customizer-summary">
            <span className="bg-customizer-summary-main">
              <ChevronRight size={15} className="bg-customizer-chevron" aria-hidden="true" />
              <span>Tùy chỉnh ảnh nền</span>
            </span>
            <span className="bg-customizer-summary-meta">
              Thẻ {resolved.cardOpacity}% · Sáng {resolved.brightness}%
            </span>
          </summary>

          <div className="bg-customizer-body">
            <div className="bg-customizer-top">
              <div
                className={`bg-preview-stage ${canAdjustPosition ? "is-draggable" : ""} ${isDraggingPosition ? "is-dragging" : ""}`}
                style={previewVars}
                aria-hidden="true"
                onPointerDown={handlePreviewPointerDown}
                onPointerMove={handlePreviewPointerMove}
                onPointerUp={handlePreviewPointerUp}
                onPointerCancel={handlePreviewPointerCancel}
                onDoubleClick={handlePreviewDoubleClick}
              >
                <div
                  className={`bg-preview-image ${backgroundUrl ? "" : "is-fallback"}`}
                  style={backgroundUrl ? { backgroundImage: `url("${backgroundUrl}")` } : undefined}
                />
                <div className="bg-preview-overlay" />
                <div className="bg-preview-mock">
                  <div className="bg-preview-sidebar">
                    <span className="bg-preview-dot" />
                    <span className="bg-preview-nav-line" />
                    <span className="bg-preview-nav-line is-short" />
                  </div>
                  <div className="bg-preview-content">
                    <div className="bg-preview-card">
                      <span className="bg-preview-text-line" />
                      <span className="bg-preview-text-line is-short" />
                    </div>
                    <div className="bg-preview-card">
                      <span className="bg-preview-text-line is-mid" />
                    </div>
                  </div>
                </div>
                {canAdjustPosition && <span className="bg-focal-marker" />}
              </div>

              <div className="bg-placement-controls">
                <fieldset className="bg-sub-fieldset">
                  <legend className="bg-sub-label">Kiểu hiển thị</legend>
                  <div className="bg-fit-grid">
                    {FIT_VALUES.map((fitValue) => {
                      const radioId = `${fitRadioName}-${fitValue}`;
                      return (
                        <label key={fitValue} htmlFor={radioId} className="bg-fit-pill">
                          <input
                            id={radioId}
                            type="radio"
                            name={fitRadioName}
                            value={fitValue}
                            checked={resolved.fit === fitValue}
                            onChange={() => void onPatch({ ui: { backgroundFit: fitValue } })}
                          />
                          <span>{FIT_LABELS[fitValue]}</span>
                        </label>
                      );
                    })}
                  </div>
                </fieldset>

                <fieldset className="bg-sub-fieldset" disabled={!canAdjustPosition}>
                  <legend className="bg-sub-label">Vị trí ảnh (kéo trên khung xem trước)</legend>
                  <div className="bg-position-sliders">
                    <BackgroundSliderField
                      label="Ngang (X)"
                      displayValue={`${resolved.positionX}%`}
                      ariaValueText={`${resolved.positionX}%`}
                      min={BACKGROUND_LIMITS.position.min}
                      max={BACKGROUND_LIMITS.position.max}
                      step={BACKGROUND_LIMITS.position.step}
                      value={resolved.positionX}
                      onChange={(nextValue) => onUiLivePatch({ backgroundPositionX: nextValue })}
                    />

                    <BackgroundSliderField
                      label="Dọc (Y)"
                      displayValue={`${resolved.positionY}%`}
                      ariaValueText={`${resolved.positionY}%`}
                      min={BACKGROUND_LIMITS.position.min}
                      max={BACKGROUND_LIMITS.position.max}
                      step={BACKGROUND_LIMITS.position.step}
                      value={resolved.positionY}
                      onChange={(nextValue) => onUiLivePatch({ backgroundPositionY: nextValue })}
                    />
                  </div>
                </fieldset>
              </div>
            </div>

            <div className="bg-sliders-grid">
              <BackgroundSliderField
                label="Độ phủ nền"
                displayValue={`${resolved.overlay}%`}
                ariaValueText={`${resolved.overlay}%`}
                min={BACKGROUND_LIMITS.overlay.min}
                max={BACKGROUND_LIMITS.overlay.max}
                step={BACKGROUND_LIMITS.overlay.step}
                value={resolved.overlay}
                onChange={(nextValue) => onUiLivePatch({ backgroundOverlay: nextValue })}
              />

              <BackgroundSliderField
                label="Làm mờ ảnh"
                displayValue={`${resolved.blur}px`}
                ariaValueText={`${resolved.blur} pixel`}
                min={BACKGROUND_LIMITS.blur.min}
                max={BACKGROUND_LIMITS.blur.max}
                step={BACKGROUND_LIMITS.blur.step}
                value={resolved.blur}
                onChange={(nextValue) => onUiLivePatch({ backgroundBlur: nextValue })}
              />

              <BackgroundSliderField
                label="Độ trong suốt thẻ"
                displayValue={`${resolved.cardOpacity}%`}
                ariaValueText={`${resolved.cardOpacity}%`}
                min={BACKGROUND_LIMITS.cardOpacity.min}
                max={BACKGROUND_LIMITS.cardOpacity.max}
                step={BACKGROUND_LIMITS.cardOpacity.step}
                value={resolved.cardOpacity}
                onChange={(nextValue) => onUiLivePatch({ backgroundCardOpacity: nextValue })}
              />

              <BackgroundSliderField
                label="Độ sáng ảnh"
                displayValue={`${resolved.brightness}%`}
                ariaValueText={`${resolved.brightness}%`}
                min={BACKGROUND_LIMITS.brightness.min}
                max={BACKGROUND_LIMITS.brightness.max}
                step={BACKGROUND_LIMITS.brightness.step}
                value={resolved.brightness}
                onChange={(nextValue) => onUiLivePatch({ backgroundBrightness: nextValue })}
              />
            </div>

            <div className="bg-customizer-footer">
              <span className="form-hint">Nhấp đúp khung xem trước để căn giữa</span>
              <button
                type="button"
                className="btn btn-sm btn-subtle"
                disabled={isDefaultSettings}
                onClick={handleResetSettings}
              >
                <RotateCcw size={13} aria-hidden="true" />
                <span>Đặt lại thông số</span>
              </button>
            </div>
          </div>
        </details>
      )}
    </div>
  );
}
