import {
  AlertTriangle,
  AppWindow,
  ArrowLeftRight,
  ChevronLeft,
  HardDrive,
  Keyboard,
  Moon,
  Shield,
  SlidersHorizontal,
  Sun,
  Zap
} from "lucide-react";
import { useCallback, useEffect, useId, useRef, useState, type ComponentType } from "react";
import type { CoreState, TabId } from "../types/athkey";

interface SidebarProps {
  activeTab: TabId;
  onSelectTab: (tab: TabId) => void;
  state: CoreState | null;
  isConnected: boolean;
  isCollapsed: boolean;
  isNarrowViewport: boolean;
  isOverlayOpen: boolean;
  isDarkUi: boolean;
  onToggleCollapse: () => void;
  onCloseOverlay: () => void;
  onToggleTheme: () => void;
  onQuickToggleLanguage: () => void;
}

type TooltipKey = "toggle" | "lang" | "status" | "admin" | "portable" | "theme" | `nav:${TabId}`;
type TooltipPlacement = "right" | "bottom";

interface NavItem {
  id: TabId;
  label: string;
  Icon: ComponentType<{ size?: number; "aria-hidden"?: boolean | "true" | "false" }>;
}

const NAV_ITEMS: NavItem[] = [
  { id: "general", label: "Bộ gõ", Icon: Keyboard },
  { id: "smart-switch", label: "Ứng dụng", Icon: AppWindow },
  { id: "macros", label: "Gõ tắt", Icon: Zap },
  { id: "convert", label: "Chuyển mã", Icon: ArrowLeftRight },
  { id: "system", label: "Hệ thống", Icon: SlidersHorizontal }
];

const TOOLTIP_SHOW_DELAY_MS = 280;
const TOOLTIP_WARM_WINDOW_MS = 200;
const TOOLTIP_HIDE_DELAY_MS = 120;

export function Sidebar({
  activeTab,
  onSelectTab,
  state,
  isConnected,
  isCollapsed,
  isNarrowViewport,
  isOverlayOpen,
  isDarkUi,
  onToggleCollapse,
  onCloseOverlay,
  onToggleTheme,
  onQuickToggleLanguage
}: SidebarProps) {
  const isVi = (state?.config.typing.language ?? 1) === 1;
  const sidebarId = useId();
  const tooltipId = useId();
  const toggleBtnRef = useRef<HTMLButtonElement | null>(null);
  const tooltipRef = useRef<HTMLDivElement | null>(null);
  const activeAnchorRef = useRef<HTMLElement | null>(null);
  const showTimerRef = useRef<number | null>(null);
  const hideTimerRef = useRef<number | null>(null);
  const lastClosedAtRef = useRef(0);
  const isTooltipVisibleRef = useRef(false);
  const [activeTooltipKey, setActiveTooltipKey] = useState<TooltipKey | null>(null);
  const [tooltipPlacement, setTooltipPlacement] = useState<TooltipPlacement>("right");
  const [isTooltipVisible, setIsTooltipVisible] = useState(false);

  const toggleTooltip = isCollapsed ? "Mở rộng thanh bên" : "Thu gọn thanh bên";
  const langLabel = isVi ? "Tiếng Việt (bấm để đổi)" : "Tiếng Anh (bấm để đổi)";
  const statusLabel = isConnected ? "Đang hoạt động" : "Ngừng hoạt động";
  const themeTooltip = isDarkUi
    ? "Chế độ tối (bấm để chuyển sang sáng)"
    : "Chế độ sáng (bấm để chuyển sang tối)";
  const tooltipLabels: Record<TooltipKey, string> = {
    toggle: toggleTooltip,
    lang: langLabel,
    status: statusLabel,
    admin: "Chạy với quyền Admin",
    portable: "Chế độ Portable",
    theme: themeTooltip,
    "nav:general": "Bộ gõ",
    "nav:smart-switch": "Ứng dụng",
    "nav:macros": "Gõ tắt",
    "nav:convert": "Chuyển mã",
    "nav:system": "Hệ thống"
  };
  const tooltipText = activeTooltipKey ? tooltipLabels[activeTooltipKey] : "";

  const supportsAnchorPosition =
    typeof CSS !== "undefined" &&
    typeof CSS.supports === "function" &&
    CSS.supports("position-anchor: --a") &&
    CSS.supports("top: anchor(center)");

  const clearTimers = useCallback(() => {
    if (showTimerRef.current !== null) {
      window.clearTimeout(showTimerRef.current);
      showTimerRef.current = null;
    }
    if (hideTimerRef.current !== null) {
      window.clearTimeout(hideTimerRef.current);
      hideTimerRef.current = null;
    }
  }, []);

  const hideTooltipNow = useCallback(() => {
    clearTimers();
    const el = tooltipRef.current;
    if (el && "hidePopover" in el && typeof el.hidePopover === "function") {
      try {
        el.hidePopover();
      } catch {
      }
    }
    if (activeAnchorRef.current) {
      activeAnchorRef.current.classList.remove("is-tooltip-anchor");
      activeAnchorRef.current = null;
    }
    if (isTooltipVisibleRef.current) {
      lastClosedAtRef.current = performance.now();
      isTooltipVisibleRef.current = false;
      setIsTooltipVisible(false);
      setActiveTooltipKey(null);
    }
  }, [clearTimers]);

  const positionAndShowTooltip = useCallback(
    (anchor: HTMLElement, key: TooltipKey, placement: TooltipPlacement) => {
      const el = tooltipRef.current;
      if (!el) {
        return;
      }
      if (activeAnchorRef.current && activeAnchorRef.current !== anchor) {
        activeAnchorRef.current.classList.remove("is-tooltip-anchor");
      }
      activeAnchorRef.current = anchor;
      if (supportsAnchorPosition) {
        anchor.classList.add("is-tooltip-anchor");
      } else {
        const rect = anchor.getBoundingClientRect();
        if (placement === "bottom") {
          el.style.setProperty("--tip-top", `${rect.bottom + 8}px`);
          el.style.setProperty("--tip-left", `${rect.left}px`);
        } else {
          el.style.setProperty("--tip-top", `${rect.top + rect.height / 2}px`);
          el.style.setProperty("--tip-left", `${rect.right + 10}px`);
        }
      }
      setActiveTooltipKey(key);
      setTooltipPlacement(placement);
      isTooltipVisibleRef.current = true;
      setIsTooltipVisible(true);
      if ("showPopover" in el && typeof el.showPopover === "function") {
        try {
          el.showPopover();
        } catch {
        }
      }
    },
    [supportsAnchorPosition]
  );

  const requestShowTooltip = useCallback(
    (anchor: HTMLElement, key: TooltipKey, placement: TooltipPlacement, isImmediate: boolean) => {
      if (hideTimerRef.current !== null) {
        window.clearTimeout(hideTimerRef.current);
        hideTimerRef.current = null;
      }
      if (showTimerRef.current !== null) {
        window.clearTimeout(showTimerRef.current);
        showTimerRef.current = null;
      }
      const isWarm =
        isTooltipVisibleRef.current ||
        performance.now() - lastClosedAtRef.current < TOOLTIP_WARM_WINDOW_MS;
      if (isImmediate || isWarm) {
        positionAndShowTooltip(anchor, key, placement);
        return;
      }
      showTimerRef.current = window.setTimeout(() => {
        showTimerRef.current = null;
        positionAndShowTooltip(anchor, key, placement);
      }, TOOLTIP_SHOW_DELAY_MS);
    },
    [positionAndShowTooltip]
  );

  const cancelHideTooltip = useCallback(() => {
    if (hideTimerRef.current !== null) {
      window.clearTimeout(hideTimerRef.current);
      hideTimerRef.current = null;
    }
  }, []);

  const scheduleHideTooltip = useCallback(() => {
    if (showTimerRef.current !== null) {
      window.clearTimeout(showTimerRef.current);
      showTimerRef.current = null;
    }
    if (hideTimerRef.current !== null) {
      window.clearTimeout(hideTimerRef.current);
    }
    hideTimerRef.current = window.setTimeout(() => {
      hideTimerRef.current = null;
      hideTooltipNow();
    }, TOOLTIP_HIDE_DELAY_MS);
  }, [hideTooltipNow]);

  useEffect(() => {
    hideTooltipNow();
  }, [isCollapsed, hideTooltipNow]);

  useEffect(() => {
    return () => {
      hideTooltipNow();
    };
  }, [hideTooltipNow]);

  useEffect(() => {
    const handleKeyDown = (e: KeyboardEvent) => {
      if (e.key !== "Escape") {
        return;
      }
      if (isTooltipVisibleRef.current) {
        hideTooltipNow();
        return;
      }
      if (isOverlayOpen && !document.querySelector("dialog[open]")) {
        onCloseOverlay();
        toggleBtnRef.current?.focus();
      }
    };
    window.addEventListener("keydown", handleKeyDown);
    return () => window.removeEventListener("keydown", handleKeyDown);
  }, [isOverlayOpen, onCloseOverlay, hideTooltipNow]);

  const buildTooltipHandlers = (
    key: TooltipKey,
    isEnabled: boolean,
    placement: TooltipPlacement = "right"
  ) => {
    if (!isEnabled) {
      return {};
    }
    return {
      onPointerEnter: (e: React.PointerEvent<HTMLElement>) => {
        if (e.pointerType !== "touch") {
          requestShowTooltip(e.currentTarget, key, placement, false);
        }
      },
      onPointerLeave: () => scheduleHideTooltip(),
      onFocus: (e: React.FocusEvent<HTMLElement>) => {
        if (e.target instanceof Element && e.target.matches(":focus-visible")) {
          requestShowTooltip(e.currentTarget, key, placement, true);
        }
      },
      onBlur: () => hideTooltipNow()
    };
  };

  return (
    <aside
      id={sidebarId}
      className={`sidebar ${isCollapsed ? "is-collapsed" : ""} ${isNarrowViewport ? "is-narrow-rail" : ""} ${isOverlayOpen ? "is-overlay-open" : ""}`}
      role={isOverlayOpen ? "dialog" : undefined}
      aria-modal={isOverlayOpen ? true : undefined}
      aria-label={isOverlayOpen ? "Thanh điều hướng" : undefined}
    >
      <button
        ref={toggleBtnRef}
        type="button"
        className="sidebar-toggle-btn"
        aria-expanded={!isCollapsed}
        aria-controls={sidebarId}
        aria-label="Thanh bên điều hướng"
        onClick={() => {
          hideTooltipNow();
          onToggleCollapse();
        }}
        {...buildTooltipHandlers("toggle", true, "right")}
      >
        <ChevronLeft size={14} className="sidebar-toggle-icon" aria-hidden="true" />
      </button>

      <div className="sidebar-brand">
        <button
          type="button"
          className={`lang-badge-btn ${isVi ? "is-vi" : "is-en"}`}
          onClick={onQuickToggleLanguage}
          disabled={!state}
          aria-label={langLabel}
          {...buildTooltipHandlers("lang", true, isCollapsed ? "right" : "bottom")}
        >
          <span className="lang-badge-glyph">{isVi ? "V" : "E"}</span>
        </button>
        <div className="sidebar-brand-text" aria-hidden={isCollapsed}>
          <div className="sidebar-title">AthKey</div>
          <div className="sidebar-subtitle">
            {state ? `v${state.version}` : "Đang tải..."}
          </div>
        </div>
      </div>

      <nav className="sidebar-nav" aria-label="Điều hướng chính" onScroll={hideTooltipNow}>
        {NAV_ITEMS.map(({ id, label, Icon }) => {
          const isActive = activeTab === id;
          return (
            <button
              key={id}
              type="button"
              className={`nav-item ${isActive ? "is-active" : ""}`}
              aria-current={isActive ? "page" : undefined}
              onClick={() => {
                hideTooltipNow();
                onSelectTab(id);
              }}
              {...buildTooltipHandlers(`nav:${id}`, isCollapsed, "right")}
            >
              <span className="nav-item-icon">
                <Icon size={17} aria-hidden="true" />
              </span>
              <span className="nav-item-label">{label}</span>
            </button>
          );
        })}
      </nav>

      <div className="sidebar-footer">
        <div className="sidebar-status-line">
          <div
            className={`status-row ${isConnected ? "" : "is-offline"}`}
            {...buildTooltipHandlers("status", isCollapsed, "right")}
          >
            <span className="status-icon-slot">
              {isConnected ? (
                <span className="status-dot is-online" aria-hidden="true" />
              ) : (
                <AlertTriangle size={14} className="status-icon-offline" aria-hidden="true" />
              )}
            </span>
            <span className="status-label">{statusLabel}</span>
          </div>
          {(state?.isAdmin || state?.isPortable) && (
            <div className="chip-row">
              {state?.isAdmin && (
                <span
                  className="chip is-neutral sidebar-chip"
                  {...buildTooltipHandlers("admin", isCollapsed, "right")}
                >
                  <Shield size={12} aria-hidden="true" />
                  <span className="chip-label">Admin</span>
                </span>
              )}
              {state?.isPortable && (
                <span
                  className="chip sidebar-chip"
                  {...buildTooltipHandlers("portable", isCollapsed, "right")}
                >
                  <HardDrive size={12} aria-hidden="true" />
                  <span className="chip-label">Portable</span>
                </span>
              )}
            </div>
          )}
        </div>

        <label
          className={`sidebar-theme-switch ${!state ? "is-disabled" : ""}`}
          {...buildTooltipHandlers("theme", isCollapsed, "right")}
        >
          <span className="sidebar-theme-icon-slot" aria-hidden="true">
            {isDarkUi ? <Moon size={16} /> : <Sun size={16} />}
          </span>
          <span className="sidebar-theme-label">Chế độ tối</span>
          <input
            type="checkbox"
            role="switch"
            className="fluent-switch sidebar-theme-checkbox"
            checked={isDarkUi}
            disabled={!state}
            onChange={onToggleTheme}
            {...({ switch: "" } as Record<string, string>)}
          />
        </label>
      </div>

      <div
        ref={tooltipRef}
        id={tooltipId}
        className={`sidebar-tooltip ${isTooltipVisible ? "is-open" : ""} ${tooltipPlacement === "bottom" ? "is-bottom" : ""}`}
        {...({ popover: "manual" } as Record<string, string>)}
        role="tooltip"
        aria-hidden={!isTooltipVisible}
        onPointerEnter={cancelHideTooltip}
        onPointerLeave={scheduleHideTooltip}
      >
        {tooltipText}
      </div>
    </aside>
  );
}
