import {
  CaseSensitive,
  Download,
  Pencil,
  Search,
  Trash2,
  Upload,
  Zap
} from "lucide-react";
import {
  memo,
  useCallback,
  useImperativeHandle,
  useMemo,
  useRef,
  useState,
  type FormEvent,
  type Ref
} from "react";
import { ConfirmDialog } from "../components/ConfirmDialog";
import { ToggleCard } from "../components/ToggleCard";
import {
  deleteMacro,
  exportMacros,
  importMacros,
  pickOpenFile,
  pickSaveFile,
  upsertMacro
} from "../lib/ipc";
import type { AppConfig, DeepPartial, MacroEntry, MacrosFile } from "../types/athkey";

interface MacrosPageProps {
  config: AppConfig;
  macros: MacrosFile;
  onPatch: (patch: DeepPartial<AppConfig>, message?: string) => Promise<void>;
  onMacrosChange: (next: MacrosFile) => void;
  onNotify: (message: string) => void;
}

interface MacroFormHandle {
  startEdit: (entry: MacroEntry) => void;
  clearIfEditing: (key: string) => void;
}

interface MacroFormProps {
  ref?: Ref<MacroFormHandle>;
  isVi: boolean;
  onMacrosChange: (next: MacrosFile) => void;
  onNotify: (message: string) => void;
}

const MacroForm = memo(function MacroForm({
  ref,
  isVi,
  onMacrosChange,
  onNotify
}: MacroFormProps) {
  const [macroKey, setMacroKey] = useState("");
  const [macroValue, setMacroValue] = useState("");
  const [editingKey, setEditingKey] = useState<string | null>(null);
  const editingKeyRef = useRef<string | null>(null);
  editingKeyRef.current = editingKey;
  const formRef = useRef<HTMLFormElement>(null);
  const keyInputRef = useRef<HTMLInputElement>(null);

  const resetForm = useCallback(() => {
    setMacroKey("");
    setMacroValue("");
    setEditingKey(null);
  }, []);

  useImperativeHandle(
    ref,
    () => ({
      startEdit(entry: MacroEntry) {
        setEditingKey(entry.key);
        setMacroKey(entry.key);
        setMacroValue(entry.value);
        const shouldReduceMotion = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
        formRef.current?.scrollIntoView({
          behavior: shouldReduceMotion ? "auto" : "smooth",
          block: "nearest"
        });
        window.requestAnimationFrame(() => {
          keyInputRef.current?.focus();
        });
      },
      clearIfEditing(key: string) {
        if (editingKeyRef.current === key) {
          resetForm();
        }
      }
    }),
    [resetForm]
  );

  const handleSubmit = async (e: FormEvent) => {
    e.preventDefault();
    const key = macroKey.trim();
    if (!key || !macroValue) {
      onNotify("Vui lòng nhập đầy đủ từ viết tắt và nội dung thay thế");
      return;
    }
    const res = await upsertMacro(key, macroValue, editingKey ?? undefined);
    onMacrosChange(res.macros);
    onNotify(editingKey ? `Đã cập nhật "${key}"` : `Đã thêm "${key}"`);
    resetForm();
  };

  return (
    <section className="section-block">
      <h2 className="section-title">{editingKey ? `Sửa "${editingKey}"` : "Thêm mới"}</h2>
      <form ref={formRef} className="macro-form" onSubmit={(e) => void handleSubmit(e)}>
        <div className="macro-form-grid">
          <div className="form-field">
            <label htmlFor="macro-key-input">Từ tắt</label>
            <input
              ref={keyInputRef}
              id="macro-key-input"
              type="text"
              className="fluent-input"
              placeholder={isVi ? "vd: ko, dc" : "vd: btw, sig"}
              value={macroKey}
              autoCorrect="off"
              autoCapitalize="none"
              spellCheck={false}
              onChange={(e) => setMacroKey(e.target.value)}
              required
            />
          </div>
          <div className="form-field">
            <label htmlFor="macro-val-input">Nội dung</label>
            <textarea
              id="macro-val-input"
              rows={1}
              className="fluent-textarea"
              aria-describedby="macro-val-hint"
              placeholder="Nội dung thay thế..."
              value={macroValue}
              onChange={(e) => setMacroValue(e.target.value)}
              onKeyDown={(e) => {
                if (e.key === "Enter" && e.ctrlKey && !e.nativeEvent.isComposing) {
                  e.preventDefault();
                  void handleSubmit(e);
                }
              }}
              required
            />
          </div>
        </div>
        <div className="macro-form-footer">
          <span id="macro-val-hint" className="form-hint">
            Ctrl + Enter để lưu nhanh.
          </span>
          <div className="macro-form-actions">
            {editingKey && (
              <button type="button" className="btn btn-sm" onClick={resetForm}>
                Hủy
              </button>
            )}
            <button type="submit" className="btn btn-primary btn-sm">
              {editingKey ? "Lưu" : "Thêm"}
            </button>
          </div>
        </div>
      </form>
    </section>
  );
});

export function MacrosPage({
  config,
  macros,
  onPatch,
  onMacrosChange,
  onNotify
}: MacrosPageProps) {
  const [query, setQuery] = useState("");
  const [pendingImportPath, setPendingImportPath] = useState<string | null>(null);
  const macroFormRef = useRef<MacroFormHandle>(null);
  const isVi = config.typing.language === 1;

  const filteredItems = useMemo(() => {
    const term = query.trim().toLowerCase();
    const sorted = [...macros.items].reverse();
    if (!term) {
      return sorted;
    }
    return sorted.filter(
      (item) =>
        item.key.toLowerCase().includes(term) ||
        item.value.toLowerCase().includes(term)
    );
  }, [macros.items, query]);

  const handleEdit = (entry: MacroEntry) => {
    macroFormRef.current?.startEdit(entry);
  };

  const handleDelete = async (key: string) => {
    const res = await deleteMacro(key);
    onMacrosChange(res.macros);
    macroFormRef.current?.clearIfEditing(key);
    onNotify(`Đã xóa "${key}"`);
  };

  const handleImportClick = async () => {
    const path = await pickOpenFile();
    if (!path) {
      return;
    }
    setPendingImportPath(path);
  };

  const runImport = async (append: boolean) => {
    const path = pendingImportPath;
    setPendingImportPath(null);
    if (!path) {
      return;
    }
    try {
      const res = await importMacros(path, append);
      onMacrosChange(res.macros);
      onNotify(`Đã nhập bảng gõ tắt (${res.count} mục)`);
    } catch (err) {
      onNotify(`Lỗi nhập file: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  const handleExportClick = async () => {
    const path = await pickSaveFile("AthKeyMacros.json");
    if (!path) {
      return;
    }
    try {
      await exportMacros(path);
      onNotify("Đã xuất bảng gõ tắt");
    } catch (err) {
      onNotify(`Lỗi xuất file: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  return (
    <div className="page-container">
      <header className="page-header">
        <h1>Gõ tắt</h1>
      </header>

      <section className="section-block">
        <div className="card-group">
          <ToggleCard
            icon={<Zap size={18} />}
            title="Bật gõ tắt"
            description="Thay thế khi gõ Space hoặc dấu câu."
            checked={config.macro.enabled}
            onChange={(checked) => void onPatch({ macro: { enabled: checked } })}
          />
          <ToggleCard
            icon={<Zap size={18} />}
            title="Gõ tắt cả khi tắt tiếng Việt"
            checked={config.macro.useInEnglishMode}
            disabled={!config.macro.enabled}
            onChange={(checked) => void onPatch({ macro: { useInEnglishMode: checked } })}
          />
          <ToggleCard
            icon={<CaseSensitive size={18} />}
            title="Tự viết hoa"
            description="btw → by the way, BTW → BY THE WAY."
            checked={config.macro.autoCaps}
            disabled={!config.macro.enabled}
            onChange={(checked) => void onPatch({ macro: { autoCaps: checked } })}
          />
        </div>
      </section>

      <MacroForm
        ref={macroFormRef}
        isVi={isVi}
        onMacrosChange={onMacrosChange}
        onNotify={onNotify}
      />

      <section className="section-block">
        <div className="section-header-row">
          <h2 className="section-title">Danh sách ({macros.items.length})</h2>
          <div className="button-row">
            <button type="button" className="btn btn-sm" onClick={() => void handleImportClick()}>
              <Upload size={14} aria-hidden="true" />
              <span>Nhập</span>
            </button>
            <button
              type="button"
              className="btn btn-sm"
              onClick={() => void handleExportClick()}
              disabled={macros.items.length === 0}
            >
              <Download size={14} aria-hidden="true" />
              <span>Xuất</span>
            </button>
          </div>
        </div>

        <search className="search-field">
          <Search size={15} className="search-field-icon" aria-hidden="true" />
          <input
            type="search"
            className="fluent-input"
            aria-label="Tìm mục gõ tắt"
            placeholder="Tìm từ tắt hoặc nội dung..."
            value={query}
            autoCorrect="off"
            autoCapitalize="none"
            spellCheck={false}
            onChange={(e) => setQuery(e.target.value)}
          />
        </search>

        <div className="data-table-list">
          {filteredItems.length === 0 ? (
            <div className="empty-state">
              {macros.items.length === 0
                ? "Chưa có từ gõ tắt nào."
                : "Không tìm thấy mục khớp từ khóa."}
            </div>
          ) : (
            filteredItems.map((entry) => (
              <div key={entry.key} className="data-row is-macro">
                <div className="macro-key-cell">
                  <span className="kbd-pill">{entry.key}</span>
                </div>
                <div className="macro-value-cell">{entry.value}</div>
                <div className="data-row-actions">
                  <button
                    type="button"
                    className="btn btn-sm btn-subtle btn-icon"
                    aria-label={`Sửa ${entry.key}`}
                    title={`Sửa ${entry.key}`}
                    onClick={() => handleEdit(entry)}
                  >
                    <Pencil size={14} aria-hidden="true" />
                  </button>
                  <button
                    type="button"
                    className="btn btn-sm btn-subtle btn-icon btn-icon-danger"
                    aria-label={`Xóa ${entry.key}`}
                    title={`Xóa ${entry.key}`}
                    onClick={() => void handleDelete(entry.key)}
                  >
                    <Trash2 size={15} aria-hidden="true" />
                  </button>
                </div>
              </div>
            ))
          )}
        </div>
      </section>

      <ConfirmDialog
        isOpen={pendingImportPath !== null}
        title="Nhập bảng gõ tắt"
        description="Bạn muốn gộp thêm hay thay thế bảng gõ tắt hiện tại?"
        confirmLabel="Gộp thêm"
        secondaryLabel="Thay thế toàn bộ"
        isSecondaryDanger
        cancelLabel="Hủy"
        onConfirm={() => void runImport(true)}
        onSecondary={() => void runImport(false)}
        onCancel={() => setPendingImportPath(null)}
      />
    </div>
  );
}
