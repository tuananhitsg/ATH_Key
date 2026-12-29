import {
  Bell,
  CaseSensitive,
  Keyboard,
  Languages,
  Layers,
  PauseCircle,
  Play,
  RotateCcw,
  ShieldCheck,
  Sparkles,
  Type,
  Undo2,
  Upload,
  Volume2,
  Zap
} from "lucide-react";
import { useEffect, useRef, useState } from "react";
import { HotkeyRecorder } from "../components/HotkeyRecorder";
import { SettingCard, ToggleCard } from "../components/ToggleCard";
import { clearBeepSound, pickOpenFile, previewSound, setBeepSound } from "../lib/ipc";
import { CODE_TABLES, DEFAULT_SWITCH_HOTKEY, INPUT_TYPES } from "../lib/keycodes";
import { BADGE_POSITIONS } from "../lib/badge";
import type { AppConfig, BeepTarget, DeepPartial, TabId } from "../types/athkey";

interface GeneralPageProps {
  config: AppConfig;
  onPatch: (patch: DeepPartial<AppConfig>, message?: string) => Promise<void>;
  onConfigChange: (config: AppConfig) => void;
  onNotify: (message: string) => void;
  onNavigate: (tab: TabId, sectionId?: string) => void;
}

const SOUND_ERROR_TEXT: Record<string, string> = {
  file_too_large: "File âm thanh quá lớn (tối đa 5 MB)",
  unsupported_file_type: "Chỉ hỗ trợ định dạng .mp3, .wav, .ogg",
  invalid_file_content: "Nội dung file âm thanh không hợp lệ",
  file_not_found: "Không tìm thấy file âm thanh",
  copy_failed: "Không thể lưu file âm thanh"
};

export function GeneralPage({
  config,
  onPatch,
  onConfigChange,
  onNotify,
  onNavigate
}: GeneralPageProps) {
  const { typing, hotkeys } = config;
  const [pendingVolume, setPendingVolume] = useState<number | null>(null);
  const pendingVolumeRef = useRef<number | null>(null);
  const volumeTimerRef = useRef<number | null>(null);
  const volumeSeqRef = useRef(0);
  const isMountedRef = useRef(true);
  const onPatchRef = useRef(onPatch);
  onPatchRef.current = onPatch;
  const displayedVolume = pendingVolume ?? hotkeys.beepVolume;
  const badgePositionLabel =
    BADGE_POSITIONS.find((opt) => opt.value === config.ui.floatingBadge.position)?.label ??
    "Dưới phải";
  const floatingBadgeSummary = config.ui.floatingBadge.enabled
    ? `Đang bật · ${badgePositionLabel} · ${config.ui.floatingBadge.durationMs} ms`
    : "Đang tắt";

  useEffect(() => {
    isMountedRef.current = true;
    return () => {
      isMountedRef.current = false;
      if (volumeTimerRef.current !== null) {
        window.clearTimeout(volumeTimerRef.current);
        volumeTimerRef.current = null;
      }
      const trailingVolume = pendingVolumeRef.current;
      pendingVolumeRef.current = null;
      if (trailingVolume !== null) {
        void onPatchRef.current({ hotkeys: { beepVolume: trailingVolume } });
      }
    };
  }, []);

  const handleVolumeChange = (nextVolume: number) => {
    volumeSeqRef.current += 1;
    const sentSeq = volumeSeqRef.current;
    pendingVolumeRef.current = nextVolume;
    setPendingVolume(nextVolume);
    if (volumeTimerRef.current !== null) {
      window.clearTimeout(volumeTimerRef.current);
    }
    volumeTimerRef.current = window.setTimeout(() => {
      volumeTimerRef.current = null;
      const queuedVolume = pendingVolumeRef.current;
      pendingVolumeRef.current = null;
      if (queuedVolume === null) {
        return;
      }
      void onPatchRef.current({ hotkeys: { beepVolume: queuedVolume } }).finally(() => {
        if (isMountedRef.current && volumeSeqRef.current === sentSeq) {
          setPendingVolume(null);
        }
      });
    }, 140);
  };

  const handleChooseBeepFile = async (target: BeepTarget) => {
    try {
      const selected = await pickOpenFile("audio");
      if (!selected) {
        return;
      }
      const res = await setBeepSound(selected, target);
      onConfigChange(res.config);
      onNotify(target === "viet" ? "Đã cập nhật âm báo bật Tiếng Việt (V)" : "Đã cập nhật âm báo tắt Tiếng Việt (E)");
      await previewSound(target);
    } catch (err) {
      const code = err instanceof Error ? err.message : String(err);
      onNotify(SOUND_ERROR_TEXT[code] ?? code);
    }
  };

  const handleResetBeepFile = async (target: BeepTarget) => {
    try {
      const res = await clearBeepSound(target);
      onConfigChange(res.config);
      onNotify(target === "viet" ? "Đã khôi phục âm báo V mặc định" : "Đã khôi phục âm báo E mặc định");
    } catch (err) {
      onNotify(err instanceof Error ? err.message : String(err));
    }
  };

  const handlePreviewBeep = async (target: BeepTarget) => {
    try {
      await previewSound(target);
    } catch (err) {
      onNotify(err instanceof Error ? err.message : String(err));
    }
  };

  return (
    <div className="page-container">
      <header className="page-header">
        <h1>Bộ gõ</h1>
      </header>

      <section className="section-block">
        <h2 className="section-title">Cơ bản</h2>
        <div className="card-group">
          <SettingCard
            icon={<Keyboard size={18} />}
            title="Kiểu gõ"
          >
            <select
              className="fluent-select"
              value={typing.inputType}
              aria-label="Kiểu gõ"
              onChange={(e) => void onPatch({ typing: { inputType: Number(e.target.value) } })}
            >
              {INPUT_TYPES.map((opt) => (
                <option key={opt.value} value={opt.value}>
                  {opt.label}
                </option>
              ))}
            </select>
          </SettingCard>

          <SettingCard
            icon={<Languages size={18} />}
            title="Bảng mã"
            description="Khuyến nghị Unicode dựng sẵn."
          >
            <select
              className="fluent-select"
              value={typing.codeTable}
              aria-label="Bảng mã"
              onChange={(e) => void onPatch({ typing: { codeTable: Number(e.target.value) } })}
            >
              {CODE_TABLES.map((opt) => (
                <option key={opt.value} value={opt.value}>
                  {opt.label}
                </option>
              ))}
            </select>
          </SettingCard>

          <SettingCard
            icon={<Keyboard size={18} />}
            title="Phím chuyển V / E"
          >
            <HotkeyRecorder
              value={hotkeys.switchLanguage}
              defaultValue={DEFAULT_SWITCH_HOTKEY}
              onChange={(hk) => void onPatch({ hotkeys: { switchLanguage: hk } }, "Đã lưu phím tắt")}
            />
          </SettingCard>

          <ToggleCard
            icon={<Bell size={18} />}
            title="Âm báo chuyển V / E"
            checked={hotkeys.switchLanguage.beep}
            onChange={(checked) => void onPatch({ hotkeys: { switchLanguage: { beep: checked } } })}
          />

          <SettingCard
            icon={<Volume2 size={18} />}
            title="Âm lượng âm báo"
            description="Áp dụng cho file âm thanh tùy chỉnh (.mp3, .wav, .ogg)."
            disabled={!hotkeys.switchLanguage.beep}
          >
            <div className="range-control">
              <input
                type="range"
                className="fluent-range"
                min={0}
                max={100}
                step={5}
                value={displayedVolume}
                aria-label="Âm lượng âm báo"
                aria-valuetext={`${displayedVolume}%`}
                disabled={!hotkeys.switchLanguage.beep}
                onChange={(e) => handleVolumeChange(Number(e.target.value))}
              />
              <span className="range-value">{displayedVolume}%</span>
            </div>
          </SettingCard>

          {(
            [
              {
                target: "viet" as BeepTarget,
                title: "Âm báo bật Tiếng Việt (V)",
                customFile: hotkeys.customBeepVietFile
              },
              {
                target: "eng" as BeepTarget,
                title: "Âm báo tắt Tiếng Việt (E)",
                customFile: hotkeys.customBeepEngFile
              }
            ] as const
          ).map(({ target, title, customFile }) => (
            <SettingCard
              key={target}
              icon={<Volume2 size={18} />}
              title={title}
              description={customFile || "Mặc định (.mp3, .wav, .ogg ≤ 5 MB)"}
              disabled={!hotkeys.switchLanguage.beep}
            >
              <div className="button-row">
                <button
                  type="button"
                  className="btn btn-sm"
                  disabled={!hotkeys.switchLanguage.beep}
                  onClick={() => void handlePreviewBeep(target)}
                >
                  <Play size={13} aria-hidden="true" />
                  <span>Nghe thử</span>
                </button>
                <button
                  type="button"
                  className="btn btn-sm"
                  disabled={!hotkeys.switchLanguage.beep}
                  onClick={() => void handleChooseBeepFile(target)}
                >
                  <Upload size={13} aria-hidden="true" />
                  <span>Chọn file</span>
                </button>
                {Boolean(customFile) && (
                  <button
                    type="button"
                    className="btn btn-sm btn-subtle"
                    disabled={!hotkeys.switchLanguage.beep}
                    onClick={() => void handleResetBeepFile(target)}
                  >
                    <RotateCcw size={13} aria-hidden="true" />
                    <span>Mặc định</span>
                  </button>
                )}
              </div>
            </SettingCard>
          ))}

          <SettingCard
            icon={<Layers size={18} />}
            title="Biểu tượng nổi V / E"
            description={floatingBadgeSummary}
          >
            <button
              type="button"
              className="btn btn-sm"
              onClick={() => onNavigate("system", "floating-badge-section")}
            >
              Tùy chỉnh
            </button>
          </SettingCard>
        </div>
      </section>

      <section className="section-block">
        <h2 className="section-title">Chính tả</h2>
        <div className="card-group">
          <ToggleCard
            icon={<Type size={18} />}
            title="Đặt dấu kiểu mới"
            description="Đặt dấu oà, uý (thay vì òa, úy)."
            checked={typing.modernOrthography}
            onChange={(checked) => void onPatch({ typing: { modernOrthography: checked } })}
          />
          <ToggleCard
            icon={<Sparkles size={18} />}
            title="Bỏ dấu tự do"
            description="Cho phép gõ tự do, đặt dấu ở bất kỳ vị trí nào trong từ."
            checked={typing.freeMark}
            onChange={(checked) => void onPatch({ typing: { freeMark: checked } })}
          />
          <ToggleCard
            icon={<ShieldCheck size={18} />}
            title="Kiểm tra chính tả"
            description="Tránh bỏ dấu nhầm từ tiếng Anh."
            checked={typing.checkSpelling}
            onChange={(checked) => void onPatch({ typing: { checkSpelling: checked } })}
          />
          <ToggleCard
            icon={<Undo2 size={18} />}
            title="Khôi phục từ sai"
            description="Tự động khôi phục phím với từ sai."
            checked={typing.restoreIfWrongSpelling}
            disabled={!typing.checkSpelling}
            onChange={(checked) => void onPatch({ typing: { restoreIfWrongSpelling: checked } })}
          />
          <ToggleCard
            icon={<Type size={18} />}
            title="Phụ âm đầu z, w, j, f"
            description="Hỗ trợ tên riêng và từ mượn."
            checked={typing.allowConsonantZFWJ}
            disabled={!typing.checkSpelling}
            onChange={(checked) => void onPatch({ typing: { allowConsonantZFWJ: checked } })}
          />
          <ToggleCard
            icon={<PauseCircle size={18} />}
            title="Tạm tắt chính tả (Ctrl)"
            description="Nhấn thả Ctrl cho từ đang gõ."
            checked={typing.tempOffSpelling}
            disabled={!typing.checkSpelling}
            onChange={(checked) => void onPatch({ typing: { tempOffSpelling: checked } })}
          />
        </div>
      </section>

      <section className="section-block">
        <h2 className="section-title">Gõ nhanh</h2>
        <div className="card-group">
          <ToggleCard
            icon={<Zap size={18} />}
            title="Gõ nhanh Telex"
            description="cc=ch, gg=gi, kk=kh, nn=ng, qq=qu, pp=ph, tt=th."
            checked={typing.quickTelex}
            onChange={(checked) => void onPatch({ typing: { quickTelex: checked } })}
          />
          <ToggleCard
            icon={<Zap size={18} />}
            title="Gõ tắt phụ âm đầu"
            description="f→ph, j→gi, w→qu."
            checked={typing.quickStartConsonant}
            onChange={(checked) => void onPatch({ typing: { quickStartConsonant: checked } })}
          />
          <ToggleCard
            icon={<Zap size={18} />}
            title="Gõ tắt phụ âm cuối"
            description="g→ng, h→nh, k→ch."
            checked={typing.quickEndConsonant}
            onChange={(checked) => void onPatch({ typing: { quickEndConsonant: checked } })}
          />
          <ToggleCard
            icon={<CaseSensitive size={18} />}
            title="Viết hoa đầu câu"
            checked={typing.upperCaseFirstChar}
            onChange={(checked) => void onPatch({ typing: { upperCaseFirstChar: checked } })}
          />
          <ToggleCard
            icon={<PauseCircle size={18} />}
            title="Tạm tắt bộ gõ (Alt)"
            description="Nhấn thả Alt cho từ tiếp theo."
            checked={typing.tempOffOpenKey}
            onChange={(checked) => void onPatch({ typing: { tempOffOpenKey: checked } })}
          />
        </div>
      </section>
    </div>
  );
}
