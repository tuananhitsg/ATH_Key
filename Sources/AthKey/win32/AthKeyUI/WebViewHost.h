#pragma once

#include <functional>
#include <string>
#include <windows.h>

#include "WebView2.h"

struct WebViewOptions {
    std::wstring userDataDir;
    std::wstring uiDistDir;
    std::wstring mediaDir;
    std::wstring devUrl;
    std::wstring initialTab;
    bool isDevMode = false;
    bool isDarkTheme = true;
};

class WebViewHost {
public:
    WebViewHost() = default;
    ~WebViewHost();

    bool init(
        HWND hostWnd,
        const WebViewOptions& options,
        std::function<void(const std::string&)> onMessage,
        std::function<void()> onReadyFallback,
        std::function<void(HRESULT)> onInitFailed = nullptr
    );
    void resize(const RECT& bounds);
    void setVisible(bool isVisible);
    void setDarkMode(bool isDark);
    void setInitialStateJson(const std::string& jsonData);
    void postJson(const std::string& jsonText);
    void navigateTab(const std::string& tabName);
    void close();

private:
    std::wstring buildStartUrl() const;
    void applyBackgroundColor();
    void configureWebView();
    void notifyInitFailed(HRESULT hr);

    HWND hostWnd = nullptr;
    WebViewOptions options;
    std::function<void(const std::string&)> messageHandler;
    std::function<void()> readyHandler;
    std::function<void(HRESULT)> initFailedHandler;
    std::string initialStateJson;
    bool hasInjectedInitialState = false;
    bool hasStartedNavigation = false;
    bool hasNotifiedInitFailure = false;

    ICoreWebView2Environment* environment = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;
    EventRegistrationToken webMessageToken{};
    EventRegistrationToken navCompletedToken{};
    bool hasWebMessageToken = false;
    bool hasNavCompletedToken = false;
};
