import { AppWindow, Languages, Plus, Search, Sparkles, Trash2 } from "lucide-react";
import { memo, useCallback, useMemo, useState, type FormEvent } from "react";
import { ProcessPickerModal } from "../components/ProcessPickerModal";
import { ToggleCard } from "../components/ToggleCard";
import { deleteSmartSwitch, setSmartSwitch } from "../lib/ipc";
import { CODE_TABLES } from "../lib/keycodes";
import type { AppConfig, DeepPartial, SmartSwitchConfig } from "../types/athkey";

interface SmartSwitchPageProps {
  config: AppConfig;
  onPatch: (patch: DeepPartial<AppConfig>, message?: string) => Promise<void>;
  onSmartSwitchChange: (next: SmartSwitchConfig) => void;
  onNotify: (message: string) => void;
}

interface ManualAddAppFormProps {
  onAdd: (exeName: string) => void;
}

const ManualAddAppForm = memo(function ManualAddAppForm({ onAdd }: ManualAddAppFormProps) {
  const [manualExe, setManualExe] = useState("");

  const handleSubmit = (e: FormEvent) => {
    e.preventDefault();
    const cleaned = manualExe.trim();
    if (!cleaned) {
      return;
    }
    const normalized = cleaned.toLowerCase().endsWith(".exe") ? cleaned : `${cleaned}.exe`;
    setManualExe("");
    onAdd(normalized);
  };

  return (
    <form className="inline-add-form" onSubmit={handleSubmit}>
      <input
        type="text"
        className="fluent-input"
        placeholder="Tên file (vd: notepad.exe)"
        aria-label="Tên file ứng dụng muốn thêm"
        value={manualExe}
        autoCorrect="off"
        autoCapitalize="none"
        spellCheck={false}
        onChange={(e) => setManualExe(e.target.value)}
      />
      <button type="submit" className="btn btn-sm" disabled={!manualExe.trim()}>
        Thêm
      </button>
    </form>
  );
});

export function SmartSwitchPage({
  config,
  onPatch,
  onSmartSwitchChange,
  onNotify
}: SmartSwitchPageProps) {
  const [query, setQuery] = useState("");
  const [isPickerOpen, setIsPickerOpen] = useState(false);

  const appNames = useMemo(
    () => Object.keys(config.smartSwitch.apps).sort((a, b) => a.localeCompare(b)),
    [config.smartSwitch.apps]
  );

  const filteredApps = useMemo(() => {
    const term = query.trim().toLowerCase();
    if (!term) {
      return appNames;
    }
    return appNames.filter((name) => name.toLowerCase().includes(term));
  }, [appNames, query]);

  const handleSetApp = useCallback(
    async (exeName: string, language: number, codeTable: number, notice?: string) => {
      const res = await setSmartSwitch(exeName, language, codeTable);
      onSmartSwitchChange(res.smartSwitch);
      if (notice) {
        onNotify(notice);
      }
    },
    [onSmartSwitchChange, onNotify]
  );

  const handleDeleteApp = async (exeName: string) => {
    const res = await deleteSmartSwitch(exeName);
    onSmartSwitchChange(res.smartSwitch);
    onNotify(`Đã xóa ${exeName}`);
  };

  const handleManualAdd = useCallback(
    (exeName: string) => {
      void handleSetApp(exeName, 1, config.typing.codeTable, `Đã thêm ${exeName}`);
    },
    [handleSetApp, config.typing.codeTable]
  );

  return (
    <div className="page-container">
      <header className="page-header">
        <h1>Ứng dụng</h1>
      </header>

      <section className="section-block">
        <div className="card-group">
          <ToggleCard
            icon={<AppWindow size={18} />}
            title="Tự động chuyển V / E theo ứng dụng"
            description="Ví dụ: Tiếng Anh trong VS Code, Tiếng Việt trong Word."
            checked={config.smartSwitch.enabled}
            onChange={(checked) => void onPatch({ smartSwitch: { enabled: checked } })}
          />
          <ToggleCard
            icon={<Languages size={18} />}
            title="Tự động nhớ bảng mã theo ứng dụng"
            checked={config.smartSwitch.rememberCodeTable}
            onChange={(checked) => void onPatch({ smartSwitch: { rememberCodeTable: checked } })}
          />
          <ToggleCard
            icon={<Sparkles size={18} />}
            title="Tự động ghi nhớ ứng dụng mới"
            description="Tắt để chỉ áp dụng cố định cho danh sách bên dưới và tự trả về V / E cũ khi rời ứng dụng."
            checked={Boolean(config.smartSwitch.shouldAutoLearn)}
            disabled={!config.smartSwitch.enabled && !config.smartSwitch.rememberCodeTable}
            onChange={(checked) => void onPatch({ smartSwitch: { shouldAutoLearn: checked } })}
          />
        </div>
      </section>

      <section className="section-block">
        <div className="section-header-row">
          <h2 className="section-title">Danh sách ({appNames.length})</h2>
          <button
            type="button"
            className="btn btn-primary btn-sm"
            onClick={() => setIsPickerOpen(true)}
          >
            <Plus size={14} aria-hidden="true" />
            <span>Chọn ứng dụng</span>
          </button>
        </div>

        <div className="data-toolbar">
          <search className="search-field">
            <Search size={15} className="search-field-icon" aria-hidden="true" />
            <input
              type="search"
              className="fluent-input"
              aria-label="Tìm ứng dụng"
              placeholder="Tìm ứng dụng..."
              value={query}
              autoCorrect="off"
              autoCapitalize="none"
              spellCheck={false}
              onChange={(e) => setQuery(e.target.value)}
            />
          </search>

          <ManualAddAppForm onAdd={handleManualAdd} />
        </div>

        <div className="data-table-list">
          {filteredApps.length === 0 ? (
            <div className="empty-state">
              {appNames.length === 0
                ? "Chưa có ứng dụng nào."
                : "Không tìm thấy ứng dụng khớp từ khóa."}
            </div>
          ) : (
            filteredApps.map((exeName) => {
              const entry = config.smartSwitch.apps[exeName];
              const isVi = entry.language === 1;
              return (
                <div key={exeName} className="data-row">
                  <div className="data-row-title">{exeName}</div>
                  <div className="data-row-actions">
                    <button
                      type="button"
                      className={`lang-pill-toggle ${isVi ? "is-vi" : "is-en"}`}
                      aria-label={`${isVi ? "V" : "E"} — đổi ${exeName} sang ${isVi ? "E" : "V"}`}
                      onClick={() =>
                        void handleSetApp(exeName, isVi ? 0 : 1, entry.codeTable)
                      }
                      title={isVi ? "Đổi sang E" : "Đổi sang V"}
                    >
                      {isVi ? "V" : "E"}
                    </button>
                    <select
                      className="fluent-select select-compact"
                      value={entry.codeTable}
                      aria-label={`Bảng mã cho ${exeName}`}
                      onChange={(e) =>
                        void handleSetApp(exeName, entry.language, Number(e.target.value))
                      }
                    >
                      {CODE_TABLES.map((opt) => (
                        <option key={opt.value} value={opt.value}>
                          {opt.label}
                        </option>
                      ))}
                    </select>
                    <button
                      type="button"
                      className="btn btn-sm btn-subtle btn-icon btn-icon-danger"
                      aria-label={`Xóa ${exeName}`}
                      title={`Xóa ${exeName}`}
                      onClick={() => void handleDeleteApp(exeName)}
                    >
                      <Trash2 size={15} aria-hidden="true" />
                    </button>
                  </div>
                </div>
              );
            })
          )}
        </div>
      </section>

      <ProcessPickerModal
        isOpen={isPickerOpen}
        existingApps={appNames}
        onSelect={(exeName) =>
          void handleSetApp(exeName, 0, config.typing.codeTable, `Đã thêm ${exeName}`)
        }
        onClose={() => setIsPickerOpen(false)}
      />
    </div>
  );
}
