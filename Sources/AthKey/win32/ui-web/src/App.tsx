import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { Sidebar } from "./components/Sidebar";
import { ToastBanner, type ToastBannerHandle } from "./components/ToastBanner";
import { buildBackgroundCssVars, resolveBackgroundSettings } from "./lib/background";
import {
  consumeInitialState,
  getMediaUrl,
  getState,
  isWebViewHost,
  notifyUiReady,
  onEvent,
  patchConfig,
  resetDefaults,
  toggleLanguage
} from "./lib/ipc";
import { applyAccentColor, applyThemeMode, getSystemIsDark } from "./lib/theme";
import { ConvertToolPage } from "./pages/ConvertToolPage";
import { GeneralPage } from "./pages/GeneralPage";
import { MacrosPage } from "./pages/MacrosPage";
import { SmartSwitchPage } from "./pages/SmartSwitchPage";
import { SystemPage } from "./pages/SystemPage";
import type {
  AppConfig,
  CoreState,
  DeepPartial,
  MacrosFile,
  SmartSwitchConfig,
  TabId,
  ThemeMode,
  UiConfig
} from "./types/athkey";

const VALID_TABS: TabId[] = ["general", "smart-switch", "macros", "convert", "system"];
const SIDEBAR_COLLAPSED_KEY = "sidebar-collapsed";
const SIDEBAR_AUTO_COLLAPSE_QUERY = "(max-width: 760px)";

const TAB_TITLES: Record<TabId, string> = {
  general: "Bộ gõ",
  "smart-switch": "Ứng dụng",
  macros: "Gõ tắt",
  convert: "Chuyển mã",
  system: "Hệ thống"
};

function readInitialTab(): TabId {
  const raw = new URLSearchParams(window.location.search).get("tab") ?? "general";
  return VALID_TABS.includes(raw as TabId) ? (raw as TabId) : "general";
}

function readStoredSidebarCollapsed(): boolean {
  try {
    return window.localStorage.getItem(SIDEBAR_COLLAPSED_KEY) === "true";
  } catch {
    return false;
  }
}

function saveStoredSidebarCollapsed(isCollapsed: boolean): void {
  try {
    window.localStorage.setItem(SIDEBAR_COLLAPSED_KEY, isCollapsed ? "true" : "false");
  } catch {
  }
}

function readIsNarrowViewport(): boolean {
  return window.matchMedia(SIDEBAR_AUTO_COLLAPSE_QUERY).matches;
}

function mergeUiPatch(
  base: DeepPartial<UiConfig> | null,
  incoming: DeepPartial<UiConfig>
): DeepPartial<UiConfig> {
  const merged: DeepPartial<UiConfig> = {
    ...(base ?? {}),
    ...incoming
  };
  if (base?.floatingBadge || incoming.floatingBadge) {
    merged.floatingBadge = {
      ...(base?.floatingBadge ?? {}),
      ...(incoming.floatingBadge ?? {})
    };
  }
  return merged;
}

function applyUiPatchToState(current: UiConfig, patch: DeepPartial<UiConfig>): UiConfig {
  const { floatingBadge: badgePatch, ...rest } = patch;
  const next: UiConfig = {
    ...current,
    ...(rest as Partial<UiConfig>)
  };
  if (badgePatch) {
    next.floatingBadge = {
      ...current.floatingBadge,
      ...badgePatch
    };
  }
  return next;
}

export default function App() {
  const [activeTab, setActiveTab] = useState<TabId>(readInitialTab);
  const [pendingScrollSection, setPendingScrollSection] = useState<string | null>(null);
  const [isUserCollapsed, setIsUserCollapsed] = useState(readStoredSidebarCollapsed);
  const [isNarrowViewport, setIsNarrowViewport] = useState(readIsNarrowViewport);
  const [isNarrowOverlayOpen, setIsNarrowOverlayOpen] = useState(false);
  const [isSystemDark, setIsSystemDark] = useState(getSystemIsDark);
  const [state, setState] = useState<CoreState | null>(() => consumeInitialState());
  const [isConnected, setIsConnected] = useState(() => !isWebViewHost() || Boolean(state));
  const toastRef = useRef<ToastBannerHandle>(null);
  const uiPatchSeqRef = useRef(0);
  const toggleLangSeqRef = useRef(0);
  const pendingUiPatchRef = useRef<DeepPartial<UiConfig> | null>(null);
  const uiPatchTimerRef = useRef<number | null>(null);
  const stateRef = useRef<CoreState | null>(state);
  const shouldCheckInlineEchoRef = useRef(Boolean(state));
  const hasStateRef = useRef(Boolean(state));
  const languageRef = useRef(state?.config.typing.language ?? 1);
  const needsRefreshRef = useRef(false);

  useEffect(() => {
    const mq = window.matchMedia(SIDEBAR_AUTO_COLLAPSE_QUERY);
    const handleViewportChange = () => {
      setIsNarrowViewport(mq.matches);
      setIsNarrowOverlayOpen(false);
    };
    mq.addEventListener("change", handleViewportChange);
    return () => mq.removeEventListener("change", handleViewportChange);
  }, []);

  useEffect(() => {
    const mq = window.matchMedia("(prefers-color-scheme: dark)");
    const handleThemeChange = () => setIsSystemDark(mq.matches);
    mq.addEventListener("change", handleThemeChange);
    return () => mq.removeEventListener("change", handleThemeChange);
  }, []);

  useEffect(() => {
    stateRef.current = state;
    hasStateRef.current = Boolean(state);
    if (state) {
      languageRef.current = state.config.typing.language;
    }
  }, [state]);

  useEffect(() => {
    if (state) {
      applyThemeMode(state.config.ui.theme, false);
      applyAccentColor(state.config.ui.accentColor);
    }
  }, []);

  useEffect(() => {
    document.title = `${TAB_TITLES[activeTab]} — AthKey`;
  }, [activeTab]);

  const showToast = useCallback((message: string) => {
    toastRef.current?.show(message);
  }, []);

  const loadCoreState = useCallback(() => {
    getState()
      .then((next) => {
        setState(next);
        applyThemeMode(next.config.ui.theme);
        applyAccentColor(next.config.ui.accentColor);
      })
      .catch((err) => {
        showToast(err instanceof Error ? err.message : String(err));
      });
  }, [showToast]);

  useEffect(() => {
    const unsubInitial = onEvent("initial_state", (next) => {
      setIsConnected(true);
      needsRefreshRef.current = false;
      if (shouldCheckInlineEchoRef.current) {
        shouldCheckInlineEchoRef.current = false;
        if (stateRef.current && JSON.stringify(stateRef.current) === JSON.stringify(next)) {
          return;
        }
      }
      setState(next);
      stateRef.current = next;
      hasStateRef.current = true;
      applyThemeMode(next.config.ui.theme);
      applyAccentColor(next.config.ui.accentColor);
    });
    const unsubConn = onEvent("core_connected", () => {
      setIsConnected(true);
      if (!hasStateRef.current || needsRefreshRef.current) {
        needsRefreshRef.current = false;
        loadCoreState();
      }
    });
    const unsubDisc = onEvent("core_disconnected", () => {
      setIsConnected(false);
      needsRefreshRef.current = true;
      shouldCheckInlineEchoRef.current = false;
    });
    const unsubLang = onEvent("language_changed", (data) => {
      setState((prev) =>
        prev
          ? {
              ...prev,
              config: {
                ...prev.config,
                typing: { ...prev.config.typing, language: data.language, codeTable: data.codeTable }
              }
            }
          : prev
      );
    });
    const unsubLearned = onEvent("smart_switch_learned", (data) => {
      setState((prev) =>
        prev
          ? {
              ...prev,
              config: {
                ...prev.config,
                smartSwitch: {
                  ...prev.config.smartSwitch,
                  apps: {
                    ...prev.config.smartSwitch.apps,
                    [data.exeName]: { language: data.language, codeTable: data.codeTable }
                  }
                }
              }
            }
          : prev
      );
    });
    const unsubNav = onEvent("navigate_tab", (data) => {
      if (VALID_TABS.includes(data.tab)) {
        setActiveTab(data.tab);
        setPendingScrollSection(null);
        setIsNarrowOverlayOpen(false);
      }
    });

    if (!isWebViewHost() && !hasStateRef.current) {
      loadCoreState();
    }
    notifyUiReady();

    return () => {
      unsubInitial();
      unsubConn();
      unsubDisc();
      unsubLang();
      unsubLearned();
      unsubNav();
      if (uiPatchTimerRef.current !== null) {
        window.clearTimeout(uiPatchTimerRef.current);
        uiPatchTimerRef.current = null;
      }
      if (pendingUiPatchRef.current) {
        const trailingPatch = pendingUiPatchRef.current;
        pendingUiPatchRef.current = null;
        void patchConfig({ ui: trailingPatch });
      }
    };
  }, [loadCoreState]);

  const applyUiLivePatch = useCallback(
    (uiPatch: DeepPartial<UiConfig>) => {
      uiPatchSeqRef.current += 1;
      const sentSeq = uiPatchSeqRef.current;
      pendingUiPatchRef.current = mergeUiPatch(pendingUiPatchRef.current, uiPatch);
      setState((prev) =>
        prev
          ? {
              ...prev,
              config: {
                ...prev.config,
                ui: applyUiPatchToState(prev.config.ui, uiPatch)
              }
            }
          : prev
      );
      if (uiPatchTimerRef.current !== null) {
        window.clearTimeout(uiPatchTimerRef.current);
      }
      uiPatchTimerRef.current = window.setTimeout(() => {
        uiPatchTimerRef.current = null;
        const queued = pendingUiPatchRef.current;
        pendingUiPatchRef.current = null;
        if (!queued) {
          return;
        }
        patchConfig({ ui: queued })
          .then((res) => {
            if (uiPatchSeqRef.current === sentSeq) {
              setState((prev) => (prev ? { ...prev, config: res.config } : prev));
            }
          })
          .catch((err) => {
            showToast(err instanceof Error ? err.message : String(err));
          });
      }, 140);
    },
    [showToast]
  );

  const clearPendingUiPatch = useCallback((): DeepPartial<UiConfig> | null => {
    if (uiPatchTimerRef.current !== null) {
      window.clearTimeout(uiPatchTimerRef.current);
      uiPatchTimerRef.current = null;
    }
    const queued = pendingUiPatchRef.current;
    pendingUiPatchRef.current = null;
    uiPatchSeqRef.current += 1;
    return queued;
  }, []);

  const applyPatch = useCallback(
    async (patch: DeepPartial<AppConfig>, message?: string) => {
      try {
        let mergedPatch: DeepPartial<AppConfig> = patch;
        if (uiPatchTimerRef.current !== null || pendingUiPatchRef.current) {
          const queued = clearPendingUiPatch();
          if (queued) {
            mergedPatch = {
              ...patch,
              ui: mergeUiPatch(queued, patch.ui ?? {})
            };
          }
        }
        const sentSeq = uiPatchSeqRef.current;
        const res = await patchConfig(mergedPatch);
        if (uiPatchSeqRef.current === sentSeq) {
          setState((prev) => (prev ? { ...prev, config: res.config } : prev));
        }
        if (mergedPatch.ui?.theme) {
          applyThemeMode(mergedPatch.ui.theme);
        }
        if (mergedPatch.ui?.accentColor) {
          applyAccentColor(mergedPatch.ui.accentColor);
        }
        if (message) {
          showToast(message);
        }
      } catch (err) {
        showToast(err instanceof Error ? err.message : String(err));
      }
    },
    [showToast, clearPendingUiPatch]
  );

  const handleQuickToggleLanguage = useCallback(() => {
    if (!hasStateRef.current) {
      return;
    }
    toggleLangSeqRef.current += 1;
    const sentSeq = toggleLangSeqRef.current;
    const nextLang = languageRef.current ? 0 : 1;
    languageRef.current = nextLang;
    setState((prev) =>
      prev
        ? {
            ...prev,
            config: {
              ...prev.config,
              typing: { ...prev.config.typing, language: nextLang }
            }
          }
        : prev
    );
    showToast(nextLang ? "Đã bật Tiếng Việt" : "Đã chuyển sang Tiếng Anh");
    void (async () => {
      try {
        const res = await toggleLanguage();
        if (toggleLangSeqRef.current === sentSeq) {
          languageRef.current = res.config.typing.language;
          setState((prev) => {
            if (!prev) {
              return prev;
            }
            const nextConfig = pendingUiPatchRef.current
              ? { ...res.config, ui: applyUiPatchToState(res.config.ui, pendingUiPatchRef.current) }
              : res.config;
            return { ...prev, config: nextConfig };
          });
          showToast(res.config.typing.language ? "Đã bật Tiếng Việt" : "Đã chuyển sang Tiếng Anh");
        }
      } catch (err) {
        if (toggleLangSeqRef.current === sentSeq) {
          loadCoreState();
        }
        showToast(err instanceof Error ? err.message : String(err));
      }
    })();
  }, [showToast, loadCoreState]);

  const handleSmartSwitchChange = useCallback((next: SmartSwitchConfig) => {
    setState((prev) =>
      prev ? { ...prev, config: { ...prev.config, smartSwitch: next } } : prev
    );
  }, []);

  const handleMacrosChange = useCallback((next: MacrosFile) => {
    setState((prev) => (prev ? { ...prev, macros: next } : prev));
  }, []);

  const handleConfigChange = useCallback(
    (next: AppConfig) => {
      clearPendingUiPatch();
      setState((prev) => (prev ? { ...prev, config: next } : prev));
      applyAccentColor(next.ui.accentColor);
    },
    [clearPendingUiPatch]
  );

  const handleResetDefaults = useCallback(async () => {
    clearPendingUiPatch();
    const res = await resetDefaults();
    setState((prev) => (prev ? { ...prev, config: res.config } : prev));
    applyThemeMode(res.config.ui.theme);
    applyAccentColor(res.config.ui.accentColor);
    showToast("Đã khôi phục cài đặt mặc định");
  }, [showToast, clearPendingUiPatch]);

  const handleToggleSidebar = useCallback(() => {
    if (isNarrowViewport) {
      setIsNarrowOverlayOpen((prev) => !prev);
      return;
    }
    const next = !isUserCollapsed;
    setIsUserCollapsed(next);
    saveStoredSidebarCollapsed(next);
  }, [isNarrowViewport, isUserCollapsed]);

  const handleCloseSidebarOverlay = useCallback(() => {
    setIsNarrowOverlayOpen(false);
  }, []);

  const handleNavigateSection = useCallback((tab: TabId, sectionId?: string) => {
    setActiveTab(tab);
    setPendingScrollSection(sectionId ?? null);
    setIsNarrowOverlayOpen(false);
  }, []);

  const handleSelectTab = useCallback(
    (tab: TabId) => {
      handleNavigateSection(tab);
    },
    [handleNavigateSection]
  );

  const handleScrollTargetHandled = useCallback(() => {
    setPendingScrollSection(null);
  }, []);

  const themeMode = state?.config.ui.theme ?? "system";
  const isDarkUi = themeMode === "dark" || (themeMode === "system" && isSystemDark);
  const isDarkUiRef = useRef(isDarkUi);
  isDarkUiRef.current = isDarkUi;

  const handleToggleTheme = useCallback(() => {
    if (!hasStateRef.current) {
      return;
    }
    const nextTheme: ThemeMode = isDarkUiRef.current ? "light" : "dark";
    void applyPatch({ ui: { theme: nextTheme } });
  }, [applyPatch]);

  const isOverlayOpen = isNarrowViewport && isNarrowOverlayOpen;
  const isSidebarCollapsed = isNarrowViewport ? !isNarrowOverlayOpen : isUserCollapsed;
  const isGridRailCollapsed = isNarrowViewport || isUserCollapsed;

  const uiConfig = state?.config.ui;
  const backgroundUrl = uiConfig?.backgroundImage
    ? getMediaUrl(uiConfig.backgroundImage)
    : "";
  const backgroundState = useMemo(() => {
    if (!uiConfig?.backgroundImage) {
      return null;
    }
    const resolved = resolveBackgroundSettings(uiConfig);
    return {
      style: buildBackgroundCssVars(resolved),
      isCardOpaque: resolved.cardOpacity >= 100
    };
  }, [uiConfig]);
  const isCardOpaque = Boolean(backgroundUrl && backgroundState?.isCardOpaque);

  return (
    <div
      className={`app-shell ${backgroundUrl ? "has-custom-bg" : ""} ${isGridRailCollapsed ? "is-sidebar-collapsed" : ""}`}
      data-card-opaque={isCardOpaque ? "true" : undefined}
      style={backgroundState?.style}
    >
      {backgroundUrl && (
        <>
          <div
            className="app-bg-layer"
            style={{ backgroundImage: `url("${backgroundUrl}")` }}
            aria-hidden="true"
          />
          <div className="app-bg-overlay" aria-hidden="true" />
        </>
      )}
      {isNarrowViewport && (
        <div
          className={`sidebar-backdrop ${isOverlayOpen ? "is-open" : ""}`}
          onClick={handleCloseSidebarOverlay}
          aria-hidden="true"
        />
      )}
      <Sidebar
        activeTab={activeTab}
        onSelectTab={handleSelectTab}
        language={state?.config.typing.language ?? 1}
        version={state?.version ?? ""}
        isAdmin={Boolean(state?.isAdmin)}
        isPortable={Boolean(state?.isPortable)}
        hasState={Boolean(state)}
        isConnected={isConnected}
        isCollapsed={isSidebarCollapsed}
        isNarrowViewport={isNarrowViewport}
        isOverlayOpen={isOverlayOpen}
        isDarkUi={isDarkUi}
        onToggleCollapse={handleToggleSidebar}
        onCloseOverlay={handleCloseSidebarOverlay}
        onToggleTheme={handleToggleTheme}
        onQuickToggleLanguage={handleQuickToggleLanguage}
      />

      <main className="main-viewport" inert={isOverlayOpen}>
        {!state ? (
          <div className="startup-loading" role="status" aria-live="polite">
            <progress aria-label="Đang khởi động" className="loading-spinner"></progress>
            <span className="startup-loading-text">Đang khởi động...</span>
          </div>
        ) : (
          <>
            {activeTab === "general" && (
              <GeneralPage
                config={state.config}
                onPatch={applyPatch}
                onConfigChange={handleConfigChange}
                onNotify={showToast}
                onNavigate={handleNavigateSection}
              />
            )}
            {activeTab === "smart-switch" && (
              <SmartSwitchPage
                config={state.config}
                onPatch={applyPatch}
                onSmartSwitchChange={handleSmartSwitchChange}
                onNotify={showToast}
              />
            )}
            {activeTab === "macros" && (
              <MacrosPage
                config={state.config}
                macros={state.macros}
                onPatch={applyPatch}
                onMacrosChange={handleMacrosChange}
                onNotify={showToast}
              />
            )}
            {activeTab === "convert" && (
              <ConvertToolPage
                config={state.config}
                onPatch={applyPatch}
                onNotify={showToast}
              />
            )}
            {activeTab === "system" && (
              <SystemPage
                state={state}
                isSystemDark={isSystemDark}
                isDarkUi={isDarkUi}
                onPatch={applyPatch}
                onUiLivePatch={applyUiLivePatch}
                onConfigChange={handleConfigChange}
                onResetDefaults={handleResetDefaults}
                onNotify={showToast}
                scrollTargetId={pendingScrollSection}
                onScrollTargetHandled={handleScrollTargetHandled}
              />
            )}
          </>
        )}
      </main>

      <ToastBanner ref={toastRef} />
    </div>
  );
}
