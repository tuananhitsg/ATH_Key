import { useEffect, useImperativeHandle, useRef, useState, type Ref } from "react";

export interface ToastBannerHandle {
  show: (msg: string) => void;
}

interface ToastBannerProps {
  ref?: Ref<ToastBannerHandle>;
}

export function ToastBanner({ ref }: ToastBannerProps) {
  const [text, setText] = useState("");
  const timerRef = useRef<number | null>(null);

  useImperativeHandle(
    ref,
    () => ({
      show(msg: string) {
        setText(msg);
        if (timerRef.current !== null) {
          window.clearTimeout(timerRef.current);
        }
        timerRef.current = window.setTimeout(() => {
          setText("");
          timerRef.current = null;
        }, 2400);
      }
    }),
    []
  );

  useEffect(() => {
    return () => {
      if (timerRef.current !== null) {
        window.clearTimeout(timerRef.current);
        timerRef.current = null;
      }
    };
  }, []);

  if (!text) {
    return null;
  }

  return (
    <div className="toast-banner" role="status" aria-live="polite">
      {text}
    </div>
  );
}
