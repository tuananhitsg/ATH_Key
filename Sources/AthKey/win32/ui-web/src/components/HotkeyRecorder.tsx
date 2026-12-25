import { RotateCcw, X } from "lucide-react";
import { Fragment, useEffect, useRef, useState } from "react";
import { EMPTY_KEY_CODE, formatHotkeyParts, keyboardEventToVk } from "../lib/keycodes";
import type { HotkeyConfig } from "../types/athkey";

interface HotkeyRecorderProps {
  value: HotkeyConfig;
  onChange: (next: HotkeyConfig) => void;
  defaultValue?: HotkeyConfig;
  allowEmpty?: boolean;
}

export function HotkeyRecorder({
  value,
  onChange,
  defaultValue,
  allowEmpty = false
}: HotkeyRecorderProps) {
  const [isRecording, setIsRecording] = useState(false);
  const heldModifiersRef = useRef({ ctrl: false, alt: false, win: false, shift: false });
  const peakModifiersRef = useRef({ ctrl: false, alt: false, win: false, shift: false });
  const valueRef = useRef(value);
  valueRef.current = value;

  useEffect(() => {
    if (!isRecording) {
      return;
    }
    heldModifiersRef.current = { ctrl: false, alt: false, win: false, shift: false };
    peakModifiersRef.current = { ctrl: false, alt: false, win: false, shift: false };

    const updatePeak = () => {
      const held = heldModifiersRef.current;
      const peak = peakModifiersRef.current;
      peak.ctrl = peak.ctrl || held.ctrl;
      peak.alt = peak.alt || held.alt;
      peak.win = peak.win || held.win;
      peak.shift = peak.shift || held.shift;
    };

    const handleKeyDown = (e: KeyboardEvent) => {
      e.preventDefault();
      e.stopPropagation();

      if (e.code === "Escape") {
        setIsRecording(false);
        return;
      }

      if (e.code === "ControlLeft" || e.code === "ControlRight") {
        heldModifiersRef.current.ctrl = true;
        updatePeak();
        return;
      }
      if (e.code === "AltLeft" || e.code === "AltRight") {
        heldModifiersRef.current.alt = true;
        updatePeak();
        return;
      }
      if (e.code === "ShiftLeft" || e.code === "ShiftRight") {
        heldModifiersRef.current.shift = true;
        updatePeak();
        return;
      }
      if (e.code === "MetaLeft" || e.code === "MetaRight") {
        heldModifiersRef.current.win = true;
        updatePeak();
        return;
      }

      const vk = keyboardEventToVk(e);
      if (vk === null) {
        return;
      }
      onChange({
        ...valueRef.current,
        ctrl: e.ctrlKey,
        alt: e.altKey,
        shift: e.shiftKey,
        win: e.metaKey,
        keyCode: vk
      });
      setIsRecording(false);
    };

    const handleKeyUp = (e: KeyboardEvent) => {
      e.preventDefault();
      e.stopPropagation();

      const isModifier =
        e.code === "ControlLeft" ||
        e.code === "ControlRight" ||
        e.code === "AltLeft" ||
        e.code === "AltRight" ||
        e.code === "ShiftLeft" ||
        e.code === "ShiftRight" ||
        e.code === "MetaLeft" ||
        e.code === "MetaRight";

      if (!isModifier) {
        return;
      }

      if (e.code === "ControlLeft" || e.code === "ControlRight") heldModifiersRef.current.ctrl = false;
      if (e.code === "AltLeft" || e.code === "AltRight") heldModifiersRef.current.alt = false;
      if (e.code === "ShiftLeft" || e.code === "ShiftRight") heldModifiersRef.current.shift = false;
      if (e.code === "MetaLeft" || e.code === "MetaRight") heldModifiersRef.current.win = false;

      const anyHeld =
        heldModifiersRef.current.ctrl ||
        heldModifiersRef.current.alt ||
        heldModifiersRef.current.shift ||
        heldModifiersRef.current.win;
      const peak = peakModifiersRef.current;
      const peakCount = Number(peak.ctrl) + Number(peak.alt) + Number(peak.shift) + Number(peak.win);

      if (!anyHeld && peakCount >= 1) {
        onChange({
          ...valueRef.current,
          ctrl: peak.ctrl,
          alt: peak.alt,
          shift: peak.shift,
          win: peak.win,
          keyCode: EMPTY_KEY_CODE
        });
        setIsRecording(false);
      }
    };

    window.addEventListener("keydown", handleKeyDown, true);
    window.addEventListener("keyup", handleKeyUp, true);
    return () => {
      window.removeEventListener("keydown", handleKeyDown, true);
      window.removeEventListener("keyup", handleKeyUp, true);
    };
  }, [isRecording, onChange]);

  const parts = formatHotkeyParts(value);

  return (
    <div className="hotkey-recorder">
      <div className={`hotkey-display ${isRecording ? "is-recording" : ""}`}>
        {isRecording ? (
          <span>Nhấn tổ hợp phím (Esc hủy)...</span>
        ) : parts.length > 0 ? (
          parts.map((part, i) => (
            <Fragment key={`${part}-${i}`}>
              {i > 0 && (
                <span className="hotkey-plus" aria-hidden="true">
                  +
                </span>
              )}
              <span className="kbd-pill">{part}</span>
            </Fragment>
          ))
        ) : (
          <span>Chưa đặt</span>
        )}
      </div>
      <button
        type="button"
        className={`btn btn-sm ${isRecording ? "btn-primary" : ""}`}
        onClick={() => setIsRecording((prev) => !prev)}
      >
        {isRecording ? "Hủy" : "Ghi phím tắt"}
      </button>
      {allowEmpty && parts.length > 0 && (
        <button
          type="button"
          className="btn btn-sm btn-subtle btn-icon"
          aria-label="Xóa phím tắt"
          title="Xóa phím tắt"
          onClick={() =>
            onChange({
              ...value,
              ctrl: false,
              alt: false,
              shift: false,
              win: false,
              keyCode: EMPTY_KEY_CODE
            })
          }
        >
          <X size={14} aria-hidden="true" />
        </button>
      )}
      {defaultValue && (
        <button
          type="button"
          className="btn btn-sm btn-subtle btn-icon"
          aria-label="Khôi phục phím tắt mặc định"
          title="Khôi phục phím tắt mặc định"
          onClick={() => onChange(defaultValue)}
        >
          <RotateCcw size={14} aria-hidden="true" />
        </button>
      )}
    </div>
  );
}
