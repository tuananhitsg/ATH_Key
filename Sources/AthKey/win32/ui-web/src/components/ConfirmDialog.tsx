import { useEffect, useId, useRef } from "react";

interface ConfirmDialogProps {
  isOpen: boolean;
  title: string;
  description: string;
  confirmLabel?: string;
  secondaryLabel?: string;
  cancelLabel?: string;
  isDanger?: boolean;
  isSecondaryDanger?: boolean;
  onConfirm: () => void;
  onSecondary?: () => void;
  onCancel: () => void;
}

export function ConfirmDialog({
  isOpen,
  title,
  description,
  confirmLabel = "Xác nhận",
  secondaryLabel,
  cancelLabel = "Hủy",
  isDanger = false,
  isSecondaryDanger = false,
  onConfirm,
  onSecondary,
  onCancel
}: ConfirmDialogProps) {
  const dialogRef = useRef<HTMLDialogElement>(null);
  const onConfirmRef = useRef(onConfirm);
  const onSecondaryRef = useRef(onSecondary);
  const onCancelRef = useRef(onCancel);
  onConfirmRef.current = onConfirm;
  onSecondaryRef.current = onSecondary;
  onCancelRef.current = onCancel;
  const titleId = useId();
  const descId = useId();

  useEffect(() => {
    const dialog = dialogRef.current;
    if (!dialog) {
      return;
    }
    if (isOpen) {
      if (!dialog.open) {
        dialog.showModal();
      }
    } else if (dialog.open) {
      dialog.close();
    }
  }, [isOpen]);

  useEffect(() => {
    if (!isOpen) {
      return;
    }
    const dialog = dialogRef.current;
    if (!dialog) {
      return;
    }
    const handleClose = () => {
      const value = dialog.returnValue;
      dialog.returnValue = "";
      if (value === "confirm") {
        onConfirmRef.current();
      } else if (value === "secondary" && onSecondaryRef.current) {
        onSecondaryRef.current();
      } else {
        onCancelRef.current();
      }
    };
    dialog.addEventListener("close", handleClose);
    return () => dialog.removeEventListener("close", handleClose);
  }, [isOpen]);

  return (
    <dialog
      ref={dialogRef}
      className="modal-dialog"
      aria-labelledby={titleId}
      aria-describedby={descId}
    >
      <div className="modal-header">
        <h1 id={titleId}>{title}</h1>
      </div>
      <div className="modal-body">
        <p id={descId} className="modal-desc">
          {description}
        </p>
      </div>
      <form method="dialog" className="modal-footer">
        <button type="submit" value="cancel" className="btn" autoFocus>
          {cancelLabel}
        </button>
        {secondaryLabel && onSecondary && (
          <button
            type="submit"
            value="secondary"
            className={`btn ${isSecondaryDanger ? "btn-danger" : ""}`}
          >
            {secondaryLabel}
          </button>
        )}
        <button type="submit" value="confirm" className={`btn ${isDanger ? "btn-danger" : "btn-primary"}`}>
          {confirmLabel}
        </button>
      </form>
    </dialog>
  );
}
