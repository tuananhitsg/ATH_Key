import {
  Check,
  ClipboardCopy,
  FolderOpen,
  Globe,
  Layers,
  Maximize2,
  Monitor,
  Palette,
  Power,
  RotateCcw,
  Shield,
  Sparkles,
  Timer,
  X
} from "lucide-react";
import { useEffect, useId, useRef, useState, type FormEvent, type KeyboardEvent } from "react";
import { BackgroundSettingsPanel } from "../components/BackgroundSettingsPanel";
import { ConfirmDialog } from "../components/ConfirmDialog";
import { SettingCard, ToggleCard } from "../components/ToggleCard";
import {
  exitCore,
  openDataFolder,
  previewBadge,
  restartAsAdmin,
  restartWithoutAdmin
} from "../lib/ipc";
import { ACCENT_PALETTES, getSystemIsDark, resolveAccentColor } from "../lib/theme";
import type {
  AppConfig,
  BadgePosition,
  CoreState,
  DeepPartial,
  ThemeMode,
  UiConfig
} from "../types/athkey";

interface SystemPageProps {
  state: CoreState;
  onPatch: (patch: DeepPartial<AppConfig>, message?: string) => Promise<void>;
  onUiLivePatch: (uiPatch: DeepPartial<UiConfig>) => void;
  onConfigChange: (config: AppConfig) => void;
  onResetDefaults: () => Promise<void>;
  onNotify: (message: string) => void;
  scrollTargetId?: string | null;
  onScrollTargetHandled?: () => void;
}

export const BADGE_POSITIONS: Array<{ value: BadgePosition; label: string }> = [
  { value: "near-caret", label: "Gần con trỏ gõ" },
  { value: "near-cursor", label: "Gần chuột" },
  { value: "bottom-right", label: "Dưới phải" },
  { value: "bottom-center", label: "Dưới giữa" },
  { value: "top-right", label: "Trên phải" }
];

const DURATION_PREVIEW_KEYS = new Set([
  "ArrowLeft",
  "ArrowRight",
  "ArrowUp",
  "ArrowDown",
  "Home",
  "End",
  "PageUp",
  "PageDown"
]);

const DEFAULT_CHROMIUM_APPS = [
  "chrome.exe",
  "msedge.exe",
  "brave.exe",
  "coccoc.exe",
  "opera.exe",
  "vivaldi.exe",
  "arc.exe"
];

export function SystemPage({
  state,
  onPatch,
  onUiLivePatch,
  onConfigChange,
  onResetDefaults,
  onNotify,
  scrollTargetId,
  onScrollTargetHandled
}: SystemPageProps) {
  const { config } = state;
  const { ui, compatibility, system } = config;
  const durationInputId = useId();
  const [systemIsDark, setSystemIsDark] = useState(getSystemIsDark);
  const [newBrowserExe, setNewBrowserExe] = useState("");
  const [isResetOpen, setIsResetOpen] = useState(false);
  const [isExitOpen, setIsExitOpen] = useState(false);
  const [isRestartingAdmin, setIsRestartingAdmin] = useState(false);
  const [pendingAdminTarget, setPendingAdminTarget] = useState<boolean | null>(null);
  const adminResetTimerRef = useRef<number | null>(null);

  useEffect(() => {
    if (pendingAdminTarget !== null && state.isAdmin === pendingAdminTarget) {
      setPendingAdminTarget(null);
      setIsRestartingAdmin(false);
      if (adminResetTimerRef.current !== null) {
        window.clearTimeout(adminResetTimerRef.current);
        adminResetTimerRef.current = null;
      }
      onNotify(
        state.isAdmin ? "Đã bật chạy với quyền Admin" : "Đã tắt chạy với quyền Admin"
      );
    }
  }, [state.isAdmin, pendingAdminTarget, onNotify]);

  useEffect(() => {
    return () => {
      if (adminResetTimerRef.current !== null) {
        window.clearTimeout(adminResetTimerRef.current);
      }
    };
  }, []);

  useEffect(() => {
    const mq = window.matchMedia("(prefers-color-scheme: dark)");
    const handleChange = () => setSystemIsDark(mq.matches);
    mq.addEventListener("change", handleChange);
    return () => mq.removeEventListener("change", handleChange);
  }, []);

  useEffect(() => {
    if (!scrollTargetId) {
      return;
    }
    const target = document.getElementById(scrollTargetId);
    if (target) {
      const prefersReducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
      target.scrollIntoView({
        behavior: prefersReducedMotion ? "auto" : "smooth",
        block: "start"
      });
    }
    onScrollTargetHandled?.();
  }, [scrollTargetId, onScrollTargetHandled]);

  const handleBadgePositionChange = async (position: BadgePosition) => {
    await onPatch({ ui: { floatingBadge: { position } } });
    await previewBadge(config.typing.language);
  };

  const handleDurationCommit = async (durationMs: number) => {
    if (!ui.floatingBadge.enabled) {
      return;
    }
    await onPatch({ ui: { floatingBadge: { durationMs } } });
    await previewBadge(config.typing.language);
  };

  const handleDurationKeyUp = (e: KeyboardEvent<HTMLInputElement>) => {
    if (DURATION_PREVIEW_KEYS.has(e.key)) {
      void handleDurationCommit(Number(e.currentTarget.value));
    }
  };

  const handleAddBrowser = (e: FormEvent) => {
    e.preventDefault();
    const cleaned = newBrowserExe.trim().toLowerCase();
    if (!cleaned) {
      return;
    }
    const normalized = cleaned.endsWith(".exe") ? cleaned : `${cleaned}.exe`;
    if (compatibility.chromiumApps.some((item) => item.toLowerCase() === normalized)) {
      setNewBrowserExe("");
      return;
    }
    setNewBrowserExe("");
    void onPatch(
      { compatibility: { chromiumApps: [...compatibility.chromiumApps, normalized] } },
      `Đã thêm ${normalized}`
    );
  };

  const handleRemoveBrowser = (target: string) => {
    void onPatch({
      compatibility: {
        chromiumApps: compatibility.chromiumApps.filter((item) => item !== target)
      }
    });
  };

  const isDefaultChromiumList =
    compatibility.chromiumApps.length === DEFAULT_CHROMIUM_APPS.length &&
    DEFAULT_CHROMIUM_APPS.every((exe) =>
      compatibility.chromiumApps.some((item) => item.toLowerCase() === exe)
    );

  const handleRestoreBrowsers = () => {
    void onPatch(
      { compatibility: { chromiumApps: [...DEFAULT_CHROMIUM_APPS] } },
      "Đã khôi phục danh sách trình duyệt mặc định"
    );
  };

  const handleOpenFolder = async () => {
    await openDataFolder();
    onNotify("Đã mở thư mục dữ liệu");
  };

  const handleRestartAdmin = async () => {
    if (isRestartingAdmin) {
      return;
    }
    setIsRestartingAdmin(true);
    setPendingAdminTarget(true);
    try {
      const res = await restartAsAdmin();
      if (res.restarting) {
        if (adminResetTimerRef.current !== null) {
          window.clearTimeout(adminResetTimerRef.current);
        }
        adminResetTimerRef.current = window.setTimeout(() => {
          setIsRestartingAdmin(false);
          setPendingAdminTarget(null);
          adminResetTimerRef.current = null;
        }, 5000);
        return;
      }
      setIsRestartingAdmin(false);
      setPendingAdminTarget(null);
      if (res.cancelled) {
        onNotify("Đã hủy cấp quyền Admin");
      } else if (res.isAdmin) {
        await onPatch({ system: { runAsAdmin: true } }, "Đã bật chạy với quyền Admin");
      }
    } catch {
      setIsRestartingAdmin(false);
      setPendingAdminTarget(null);
      onNotify("Không thể khởi động lại với quyền Admin");
    }
  };

  const handleRestartWithoutAdmin = async () => {
    if (isRestartingAdmin) {
      return;
    }
    setIsRestartingAdmin(true);
    setPendingAdminTarget(false);
    try {
      const res = await restartWithoutAdmin();
      if (res.config) {
        onConfigChange(res.config);
      }
      if (res.restarting) {
        if (adminResetTimerRef.current !== null) {
          window.clearTimeout(adminResetTimerRef.current);
        }
        adminResetTimerRef.current = window.setTimeout(() => {
          setIsRestartingAdmin(false);
          setPendingAdminTarget(null);
          adminResetTimerRef.current = null;
        }, 5000);
        return;
      }
      setIsRestartingAdmin(false);
      setPendingAdminTarget(null);
      onNotify(
        res.isAdmin
          ? "Đã tắt quyền Admin (áp dụng từ lần khởi động sau)"
          : "Đã tắt chạy với quyền Admin"
      );
    } catch {
      setIsRestartingAdmin(false);
      setPendingAdminTarget(null);
      onNotify("Không thể tắt quyền Admin");
    }
  };

  const handleToggleRunAsAdmin = async (checked: boolean) => {
    if (checked) {
      if (state.isAdmin) {
        await onPatch({ system: { runAsAdmin: true } }, "Đã bật chạy với quyền Admin");
      } else {
        await handleRestartAdmin();
      }
      return;
    }
    if (state.isAdmin) {
      await handleRestartWithoutAdmin();
      return;
    }
    await onPatch({ system: { runAsAdmin: false } }, "Đã tắt chạy với quyền Admin");
  };

  const runAsAdminDescription = isRestartingAdmin
    ? pendingAdminTarget === false
      ? "Đang khởi động lại không cần quyền Admin..."
      : "Đang chờ xác nhận quyền Admin..."
    : state.isAdmin && !system.runAsAdmin
      ? "Đang chạy quyền Admin trong phiên này — sẽ tắt từ lần khởi động sau."
      : !state.isAdmin && system.runAsAdmin
        ? "Đã bật nhưng phiên hiện tại chưa có quyền Admin — cần khởi động lại để áp dụng."
        : "Cần để gõ trong game và ứng dụng quyền Admin.";

  const handleExitCore = async () => {
    setIsExitOpen(false);
    await exitCore();
    onNotify("Đang thoát AthKey...");
  };

  const isDarkUi = ui.theme === "dark" || (ui.theme === "system" && systemIsDark);
  const currentAccent = resolveAccentColor(ui.accentColor);
  const currentAccentLabel =
    ACCENT_PALETTES.find((item) => item.value === currentAccent)?.label ?? "Xanh dương";

  return (
    <div className="page-container">
      <header className="page-header">
        <h1>Hệ thống</h1>
      </header>

      <section className="section-block">
        <fieldset className="radio-fieldset">
          <legend className="section-title">Giao diện</legend>
          <div className="radio-grid">
            {(
              [
                { value: "system", label: `Hệ thống (${systemIsDark ? "Tối" : "Sáng"})` },
                { value: "dark", label: "Tối" },
                { value: "light", label: "Sáng" }
              ] as Array<{ value: ThemeMode; label: string }>
            ).map((opt) => (
              <label
                key={opt.value}
                className={`radio-pill ${ui.theme === opt.value ? "is-selected" : ""}`}
              >
                <input
                  type="radio"
                  name="ui-theme-mode"
                  value={opt.value}
                  checked={ui.theme === opt.value}
                  onChange={() => void onPatch({ ui: { theme: opt.value } })}
                />
                <span>{opt.label}</span>
              </label>
            ))}
          </div>
        </fieldset>

        <div className="card-group">
          <SettingCard
            icon={<Palette size={18} />}
            title="Màu chủ đạo"
            description={currentAccentLabel}
          >
            <div className="accent-swatch-list" role="radiogroup" aria-label="Chọn màu chủ đạo">
              {ACCENT_PALETTES.map((opt) => {
                const isSelected = currentAccent === opt.value;
                const swatchColor = isDarkUi ? opt.darkSwatch : opt.lightSwatch;
                const checkColor = isDarkUi ? opt.darkCheck : opt.lightCheck;
                return (
                  <button
                    key={opt.value}
                    type="button"
                    role="radio"
                    aria-checked={isSelected}
                    aria-label={opt.label}
                    title={opt.label}
                    className={`accent-swatch-btn ${isSelected ? "is-selected" : ""}`}
                    onClick={() => void onPatch({ ui: { accentColor: opt.value } })}
                  >
                    <span
                      className="accent-swatch-dot"
                      style={{ backgroundColor: swatchColor, color: checkColor }}
                    >
                      {isSelected && <Check size={12} strokeWidth={2.8} aria-hidden="true" />}
                    </span>
                  </button>
                );
              })}
            </div>
          </SettingCard>

          <BackgroundSettingsPanel
            ui={ui}
            onPatch={onPatch}
            onUiLivePatch={onUiLivePatch}
            onConfigChange={onConfigChange}
            onNotify={onNotify}
          />

          <ToggleCard
            icon={<Monitor size={18} />}
            title="Biểu tượng khay màu xám"
            checked={ui.grayTrayIcon}
            onChange={(checked) => void onPatch({ ui: { grayTrayIcon: checked } })}
          />
          <ToggleCard
            icon={<Sparkles size={18} />}
            title="Mở cài đặt khi khởi động"
            checked={ui.showOnStartup}
            onChange={(checked) => void onPatch({ ui: { showOnStartup: checked } })}
          />
        </div>
      </section>

      <section id="floating-badge-section" className="section-block">
        <div className="section-header-row">
          <h2 className="section-title">Biểu tượng nổi</h2>
          <button
            type="button"
            className="btn btn-sm"
            onClick={() => void previewBadge(config.typing.language)}
          >
            Xem thử
          </button>
        </div>

        <div className="card-group">
          <ToggleCard
            icon={<Layers size={18} />}
            title="Hiện biểu tượng nổi"
            description="Hiện nhanh trạng thái V / E trên màn hình khi chuyển chế độ gõ."
            checked={ui.floatingBadge.enabled}
            onChange={(checked) => void onPatch({ ui: { floatingBadge: { enabled: checked } } })}
          />

          <ToggleCard
            icon={<Sparkles size={18} />}
            title="Hiện khi tự chuyển theo ứng dụng"
            description="Báo biểu tượng nổi cả khi chuyển cửa sổ giữa các ứng dụng khác ngôn ngữ."
            checked={ui.floatingBadge.shouldShowOnSmartSwitch}
            disabled={!ui.floatingBadge.enabled || !config.smartSwitch.enabled}
            onChange={(checked) =>
              void onPatch({ ui: { floatingBadge: { shouldShowOnSmartSwitch: checked } } })
            }
          />

          <SettingCard
            icon={<Timer size={18} />}
            title="Thời gian hiện"
            disabled={!ui.floatingBadge.enabled}
            labelFor={durationInputId}
          >
            <div className="range-control">
              <input
                id={durationInputId}
                type="range"
                className="fluent-range"
                min={160}
                max={1500}
                step={20}
                value={ui.floatingBadge.durationMs}
                aria-valuetext={`${ui.floatingBadge.durationMs} mili giây`}
                disabled={!ui.floatingBadge.enabled}
                onChange={(e) =>
                  onUiLivePatch({ floatingBadge: { durationMs: Number(e.target.value) } })
                }
                onPointerUp={(e) => void handleDurationCommit(Number(e.currentTarget.value))}
                onKeyUp={handleDurationKeyUp}
              />
              <span className="range-value">{ui.floatingBadge.durationMs} ms</span>
            </div>
          </SettingCard>

          <ToggleCard
            icon={<Maximize2 size={18} />}
            title="Ẩn khi toàn màn hình"
            description="Tự ẩn khi chơi game, xem video hoặc trình chiếu toàn màn hình."
            checked={ui.floatingBadge.hideInFullscreen}
            disabled={!ui.floatingBadge.enabled}
            onChange={(checked) =>
              void onPatch({ ui: { floatingBadge: { hideInFullscreen: checked } } })
            }
          />
        </div>

        <fieldset className="radio-fieldset" disabled={!ui.floatingBadge.enabled}>
          <legend className="section-title">Vị trí</legend>
          <div className="radio-grid">
            {BADGE_POSITIONS.map((opt) => (
              <label
                key={opt.value}
                className={`radio-pill ${ui.floatingBadge.position === opt.value ? "is-selected" : ""}`}
              >
                <input
                  type="radio"
                  name="badge-position"
                  value={opt.value}
                  checked={ui.floatingBadge.position === opt.value}
                  onChange={() => void handleBadgePositionChange(opt.value)}
                />
                <span>{opt.label}</span>
              </label>
            ))}
          </div>
        </fieldset>
      </section>

      <section className="section-block">
        <h2 className="section-title">Tương thích</h2>
        <div className="card-group">
          <ToggleCard
            icon={<Globe size={18} />}
            title="Sửa lỗi dấu gợi ý"
            description="Trên thanh địa chỉ trình duyệt và Excel."
            checked={compatibility.fixRecommendBrowser}
            onChange={(checked) =>
              void onPatch({ compatibility: { fixRecommendBrowser: checked } })
            }
          />
          <ToggleCard
            icon={<Globe size={18} />}
            title="Sửa lỗi trên trình duyệt"
            checked={compatibility.fixChromiumBrowser}
            disabled={!compatibility.fixRecommendBrowser}
            onChange={(checked) =>
              void onPatch({ compatibility: { fixChromiumBrowser: checked } })
            }
          />
        </div>

        <div className="tag-editor">
          <div className="section-header-row">
            <span className="section-title">
              Trình duyệt ({compatibility.chromiumApps.length})
            </span>
            <button
              type="button"
              className="btn btn-sm btn-subtle"
              disabled={isDefaultChromiumList}
              onClick={handleRestoreBrowsers}
            >
              <RotateCcw size={13} aria-hidden="true" />
              <span>Mặc định</span>
            </button>
          </div>
          <div className="tag-list">
            {compatibility.chromiumApps.map((exe) => (
              <span key={exe} className="tag-chip">
                <span>{exe}</span>
                <button
                  type="button"
                  className="tag-remove-btn"
                  aria-label={`Xóa ${exe}`}
                  onClick={() => handleRemoveBrowser(exe)}
                >
                  <X size={12} aria-hidden="true" />
                </button>
              </span>
            ))}
          </div>
          <form className="inline-add-form" onSubmit={handleAddBrowser}>
            <input
              type="text"
              className="fluent-input"
              placeholder="Tên file (vd: chrome.exe)"
              aria-label="Tên file trình duyệt"
              value={newBrowserExe}
              autoCorrect="off"
              autoCapitalize="none"
              spellCheck={false}
              onChange={(e) => setNewBrowserExe(e.target.value)}
            />
            <button type="submit" className="btn btn-sm" disabled={!newBrowserExe.trim()}>
              Thêm
            </button>
          </form>
        </div>

        <fieldset className="radio-fieldset">
          <legend className="section-title">Gửi phím</legend>
          <div className="radio-grid">
            <label className={`radio-pill ${compatibility.sendKeyStepByStep ? "is-selected" : ""}`}>
              <input
                type="radio"
                name="send-key-mode"
                checked={compatibility.sendKeyStepByStep}
                onChange={() => void onPatch({ compatibility: { sendKeyStepByStep: true } })}
              />
              <span>Từng phím (Khuyên dùng)</span>
            </label>
            <label className={`radio-pill ${!compatibility.sendKeyStepByStep ? "is-selected" : ""}`}>
              <input
                type="radio"
                name="send-key-mode"
                checked={!compatibility.sendKeyStepByStep}
                onChange={() => void onPatch({ compatibility: { sendKeyStepByStep: false } })}
              />
              <span>Dùng Clipboard để gửi phím</span>
            </label>
          </div>
        </fieldset>

        <div className="card-group">
          <ToggleCard
            icon={<ClipboardCopy size={18} />}
            title="Khôi phục Clipboard"
            description="Giữ nguyên nội dung đã copy."
            checked={compatibility.restoreClipboard}
            disabled={compatibility.sendKeyStepByStep}
            onChange={(checked) =>
              void onPatch({ compatibility: { restoreClipboard: checked } })
            }
          />
          <ToggleCard
            icon={<Monitor size={18} />}
            title="Hỗ trợ ứng dụng Store"
            checked={compatibility.supportMetroApp}
            onChange={(checked) =>
              void onPatch({ compatibility: { supportMetroApp: checked } })
            }
          />
        </div>
      </section>

      <section className="section-block">
        <h2 className="section-title">Dữ liệu</h2>
        <div className="card-group">
          <ToggleCard
            icon={<Power size={18} />}
            title="Khởi động cùng Windows"
            checked={system.runWithWindows}
            onChange={(checked) => void onPatch({ system: { runWithWindows: checked } })}
          />
          <ToggleCard
            icon={<Shield size={18} />}
            title="Chạy với quyền Admin"
            description={runAsAdminDescription}
            checked={pendingAdminTarget !== null ? pendingAdminTarget : system.runAsAdmin}
            disabled={isRestartingAdmin}
            onChange={(checked) => void handleToggleRunAsAdmin(checked)}
          />
          {!state.isAdmin && system.runAsAdmin && (
            <SettingCard
              icon={<Shield size={18} />}
              title="Kích hoạt quyền Admin"
            >
              <button
                type="button"
                className="btn btn-sm"
                disabled={isRestartingAdmin}
                onClick={() => void handleRestartAdmin()}
              >
                Khởi động lại
              </button>
            </SettingCard>
          )}
          <SettingCard
            icon={<FolderOpen size={18} />}
            title="Thư mục dữ liệu"
            description={state.dataDir}
            badge={state.isPortable ? "Portable" : undefined}
          >
            <button type="button" className="btn btn-sm" onClick={() => void handleOpenFolder()}>
              Mở
            </button>
          </SettingCard>
          <SettingCard
            icon={<RotateCcw size={18} />}
            title="Khôi phục mặc định"
            description="Xoá ảnh nền và âm báo tùy chỉnh; giữ nguyên bảng gõ tắt."
          >
            <button type="button" className="btn btn-sm" onClick={() => setIsResetOpen(true)}>
              Đặt lại
            </button>
          </SettingCard>
          <SettingCard
            icon={<Power size={18} />}
            title="Thoát bộ gõ"
            description="Kết thúc"
          >
            <button type="button" className="btn btn-danger btn-sm" onClick={() => setIsExitOpen(true)}>
              Thoát
            </button>
          </SettingCard>
        </div>
      </section>

      <footer className="about-footer">
        <div>AthKey v{state.version}</div>
        <div>Nền tảng OpenKey (Mai Vũ Tuyên) · GNU GPL</div>
      </footer>

      <ConfirmDialog
        isOpen={isResetOpen}
        title="Khôi phục cài đặt mặc định?"
        description="Toàn bộ tùy chọn gõ, giao diện, tương thích, phím tắt cùng ảnh nền và âm báo đã tải lên sẽ quay về mặc định. Bảng gõ tắt vẫn được giữ nguyên."
        confirmLabel="Khôi phục"
        isDanger
        onConfirm={() => {
          setIsResetOpen(false);
          void onResetDefaults();
        }}
        onCancel={() => setIsResetOpen(false)}
      />

      <ConfirmDialog
        isOpen={isExitOpen}
        title="Thoát AthKey?"
        description="Bộ gõ sẽ ngừng hoạt động cho tới khi bạn mở lại AthKey."
        confirmLabel="Thoát hẳn"
        isDanger
        onConfirm={() => void handleExitCore()}
        onCancel={() => setIsExitOpen(false)}
      />
    </div>
  );
}
