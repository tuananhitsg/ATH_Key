import { Plus, RefreshCw, Search, X } from "lucide-react";
import { useEffect, useId, useMemo, useRef, useState } from "react";
import { listRunningApps } from "../lib/ipc";
import type { RunningApp } from "../types/athkey";

interface ProcessPickerModalProps {
  isOpen: boolean;
  existingApps: string[];
  onSelect: (exeName: string) => void;
  onClose: () => void;
}

export function ProcessPickerModal({
  isOpen,
  existingApps,
  onSelect,
  onClose
}: ProcessPickerModalProps) {
  const dialogRef = useRef<HTMLDialogElement>(null);
  const titleId = useId();
  const [apps, setApps] = useState<RunningApp[]>([]);
  const [query, setQuery] = useState("");
  const [isLoading, setIsLoading] = useState(false);

  const loadApps = async () => {
    setIsLoading(true);
    try {
      const res = await listRunningApps();
      setApps(res.apps);
    } finally {
      setIsLoading(false);
    }
  };

  useEffect(() => {
    const dialog = dialogRef.current;
    if (!dialog) {
      return;
    }
    if (isOpen) {
      if (!dialog.open) {
        dialog.showModal();
      }
      setQuery("");
      void loadApps();
    } else if (dialog.open) {
      dialog.close();
    }
  }, [isOpen]);

  useEffect(() => {
    const dialog = dialogRef.current;
    if (!dialog) {
      return;
    }
    const handleClose = () => {
      dialog.returnValue = "";
      onClose();
    };
    dialog.addEventListener("close", handleClose);

    if ("closedBy" in HTMLDialogElement.prototype) {
      return () => dialog.removeEventListener("close", handleClose);
    }

    const isOutside = (e: PointerEvent) => {
      const r = dialog.getBoundingClientRect();
      return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
    };
    let pressedOutside = false;
    const handleDown = (e: PointerEvent) => {
      pressedOutside = isOutside(e);
    };
    const handleUp = (e: PointerEvent) => {
      if (pressedOutside && isOutside(e)) {
        dialog.close();
      }
    };
    dialog.addEventListener("pointerdown", handleDown);
    dialog.addEventListener("pointerup", handleUp);
    return () => {
      dialog.removeEventListener("close", handleClose);
      dialog.removeEventListener("pointerdown", handleDown);
      dialog.removeEventListener("pointerup", handleUp);
    };
  }, [onClose]);

  const existingSet = useMemo(
    () => new Set(existingApps.map((name) => name.toLowerCase())),
    [existingApps]
  );

  const filteredApps = useMemo(() => {
    const term = query.trim().toLowerCase();
    if (!term) {
      return apps;
    }
    return apps.filter(
      (app) =>
        app.exeName.toLowerCase().includes(term) ||
        app.windowTitle.toLowerCase().includes(term)
    );
  }, [apps, query]);

  return (
    <dialog
      ref={dialogRef}
      className="modal-dialog is-wide"
      aria-labelledby={titleId}
      {...({ closedby: "any" } as Record<string, string>)}
    >
      <div className="modal-header">
        <h1 id={titleId}>Chọn ứng dụng đang mở</h1>
        <button
          type="button"
          className="btn btn-sm btn-subtle btn-icon"
          aria-label="Đóng hộp thoại"
          onClick={() => dialogRef.current?.close()}
        >
          <X size={16} aria-hidden="true" />
        </button>
      </div>
      <div className="modal-body">
        <div className="process-toolbar">
          <search className="search-field">
            <Search size={15} className="search-field-icon" aria-hidden="true" />
            <input
              type="search"
              className="fluent-input"
              aria-label="Tìm ứng dụng"
              placeholder="Tìm ứng dụng..."
              value={query}
              onChange={(e) => setQuery(e.target.value)}
              autoFocus
            />
          </search>
          <button type="button" className="btn btn-sm" onClick={() => void loadApps()} disabled={isLoading}>
            <RefreshCw size={14} aria-hidden="true" />
            <span>Làm mới</span>
          </button>
        </div>

        <div className="process-list">
          {isLoading ? (
            <p className="modal-desc">Đang tải...</p>
          ) : filteredApps.length === 0 ? (
            <p className="modal-desc">Không tìm thấy ứng dụng phù hợp.</p>
          ) : (
            filteredApps.map((app) => {
              const isAdded = existingSet.has(app.exeName.toLowerCase());
              return (
                <div key={app.exeName} className="process-row">
                  <div className="process-meta">
                    <div className="process-exe">{app.exeName}</div>
                    <div className="process-title">{app.windowTitle}</div>
                  </div>
                  <button
                    type="button"
                    className={`btn btn-sm ${isAdded ? "" : "btn-primary"}`}
                    disabled={isAdded}
                    onClick={() => {
                      onSelect(app.exeName);
                      dialogRef.current?.close();
                    }}
                  >
                    <Plus size={14} aria-hidden="true" />
                    <span>{isAdded ? "Đã thêm" : "Thêm"}</span>
                  </button>
                </div>
              );
            })
          )}
        </div>
      </div>
      <div className="modal-footer">
        <button type="button" className="btn" onClick={() => dialogRef.current?.close()}>
          Đóng
        </button>
      </div>
    </dialog>
  );
}
