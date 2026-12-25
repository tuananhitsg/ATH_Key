import { ArrowLeftRight, BellOff, Eraser, Keyboard } from "lucide-react";
import { useState } from "react";
import { HotkeyRecorder } from "../components/HotkeyRecorder";
import { SettingCard, ToggleCard } from "../components/ToggleCard";
import { runQuickConvert } from "../lib/ipc";
import { CODE_TABLES } from "../lib/keycodes";
import type { AppConfig, ConvertCaseMode, DeepPartial } from "../types/athkey";

interface ConvertToolPageProps {
  config: AppConfig;
  onPatch: (patch: DeepPartial<AppConfig>, message?: string) => Promise<void>;
  onNotify: (message: string) => void;
}

const CASE_MODES: Array<{ value: ConvertCaseMode; label: string }> = [
  { value: "none", label: "Giữ nguyên" },
  { value: "all-caps", label: "IN HOA" },
  { value: "all-lower", label: "chữ thường" },
  { value: "first-letter", label: "Hoa đầu câu" },
  { value: "each-word", label: "Hoa Mỗi Từ" }
];

const DEFAULT_CONVERT_HOTKEY = {
  ctrl: true,
  shift: true,
  alt: false,
  win: false,
  keyCode: 0x78,
  beep: false
};

export function ConvertToolPage({ config, onPatch, onNotify }: ConvertToolPageProps) {
  const { convertTool, hotkeys } = config;
  const [isConverting, setIsConverting] = useState(false);

  const handleSwap = () => {
    void onPatch({
      convertTool: {
        fromCode: convertTool.toCode,
        toCode: convertTool.fromCode
      }
    });
  };

  const handleConvertNow = async () => {
    if (isConverting) {
      return;
    }
    setIsConverting(true);
    try {
      const res = await runQuickConvert();
      onNotify(
        res.converted
          ? "Đã chuyển mã nội dung trong Clipboard"
          : "Clipboard trống hoặc không có văn bản để chuyển"
      );
    } catch (err) {
      onNotify(`Lỗi chuyển mã: ${err instanceof Error ? err.message : String(err)}`);
    } finally {
      setIsConverting(false);
    }
  };

  return (
    <div className="page-container">
      <header className="page-header">
        <h1>Chuyển mã</h1>
      </header>

      <section className="section-block">
        <h2 className="section-title">Chuyển đổi</h2>
        <div className="convert-card">
          <div className="convert-row">
            <div className="form-field">
              <label htmlFor="convert-src">Nguồn</label>
              <select
                id="convert-src"
                className="fluent-select"
                value={convertTool.fromCode}
                onChange={(e) => void onPatch({ convertTool: { fromCode: Number(e.target.value) } })}
              >
                {CODE_TABLES.map((opt) => (
                  <option key={opt.value} value={opt.value}>
                    {opt.label}
                  </option>
                ))}
              </select>
            </div>

            <button
              type="button"
              className="btn swap-btn"
              onClick={handleSwap}
              aria-label="Đảo chiều bảng mã"
              title="Đảo chiều"
            >
              <ArrowLeftRight size={16} aria-hidden="true" />
            </button>

            <div className="form-field">
              <label htmlFor="convert-dst">Đích</label>
              <select
                id="convert-dst"
                className="fluent-select"
                value={convertTool.toCode}
                onChange={(e) => void onPatch({ convertTool: { toCode: Number(e.target.value) } })}
              >
                {CODE_TABLES.map((opt) => (
                  <option key={opt.value} value={opt.value}>
                    {opt.label}
                  </option>
                ))}
              </select>
            </div>
          </div>

          <div className="convert-actions">
            <button
              type="button"
              className="btn btn-primary"
              disabled={isConverting}
              onClick={() => void handleConvertNow()}
            >
              {isConverting ? "Đang chuyển..." : "Chuyển mã ngay"}
            </button>
          </div>
        </div>
      </section>

      <section className="section-block">
        <fieldset className="radio-fieldset">
          <legend className="section-title">Kiểu chữ</legend>
          <div className="radio-grid">
            {CASE_MODES.map((opt) => (
              <label
                key={opt.value}
                className={`radio-pill ${convertTool.caseMode === opt.value ? "is-selected" : ""}`}
              >
                <input
                  type="radio"
                  name="convert-case-mode"
                  value={opt.value}
                  checked={convertTool.caseMode === opt.value}
                  onChange={() => void onPatch({ convertTool: { caseMode: opt.value } })}
                />
                <span>{opt.label}</span>
              </label>
            ))}
          </div>
        </fieldset>
      </section>

      <section className="section-block">
        <h2 className="section-title">Tùy chọn</h2>
        <div className="card-group">
          <ToggleCard
            icon={<Eraser size={18} />}
            title="Bỏ dấu tiếng Việt"
            checked={convertTool.removeMark}
            onChange={(checked) => void onPatch({ convertTool: { removeMark: checked } })}
          />
          <ToggleCard
            icon={<BellOff size={18} />}
            title="Không thông báo khi xong"
            checked={convertTool.dontAlert}
            onChange={(checked) => void onPatch({ convertTool: { dontAlert: checked } })}
          />
          <SettingCard
            icon={<Keyboard size={18} />}
            title="Phím tắt"
            description="Chuyển mã nhanh Clipboard."
          >
            <HotkeyRecorder
              value={hotkeys.quickConvert}
              defaultValue={DEFAULT_CONVERT_HOTKEY}
              allowEmpty
              onChange={(hk) => void onPatch({ hotkeys: { quickConvert: hk } }, "Đã lưu phím tắt chuyển mã")}
            />
          </SettingCard>
        </div>
      </section>
    </div>
  );
}
