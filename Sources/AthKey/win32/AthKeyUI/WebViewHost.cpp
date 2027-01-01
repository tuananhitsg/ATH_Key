#include "WebViewHost.h"

#include <atomic>
#include <vector>

namespace {

constexpr wchar_t kBrowserArgs[] =
    L"--no-proxy-server "
    L"--disable-extensions "
    L"--disable-default-apps "
    L"--disable-sync "
    L"--disable-background-networking "
    L"--disable-component-update "
    L"--no-first-run "
    L"--mute-audio "
    L"--disable-domain-reliability "
    L"--renderer-process-limit=1 "
    L"--disable-features=Translate,MediaRouter,OptimizationHints,msSmartScreenProtection,SpareRendererForSitePerProcess,BackForwardCache,AudioServiceOutOfProcess,InterestFeedContentSuggestions";

LPWSTR dupCoTaskMemString(const wchar_t* source) {
    if (!source) {
        return nullptr;
    }
    size_t len = wcslen(source);
    auto* copy = static_cast<LPWSTR>(CoTaskMemAlloc((len + 1) * sizeof(wchar_t)));
    if (copy) {
        memcpy(copy, source, (len + 1) * sizeof(wchar_t));
    }
    return copy;
}

class LightweightEnvironmentOptions final : public ICoreWebView2EnvironmentOptions {
public:
    explicit LightweightEnvironmentOptions(const wchar_t* args) : browserArgs(args ? args : L"") {}

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refCount;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG next = --refCount;
        if (next == 0) {
            delete this;
        }
        return next;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) {
            return E_POINTER;
        }
        if (riid == IID_IUnknown || riid == __uuidof(ICoreWebView2EnvironmentOptions)) {
            *ppv = static_cast<ICoreWebView2EnvironmentOptions*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR* value) override {
        if (!value) return E_POINTER;
        *value = dupCoTaskMemString(browserArgs.c_str());
        return *value ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR value) override {
        browserArgs = value ? value : L"";
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Language(LPWSTR* value) override {
        if (!value) return E_POINTER;
        *value = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR) override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR* value) override {
        if (!value) return E_POINTER;
        *value = dupCoTaskMemString(L"100.0.0.0");
        return *value ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR) override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL* value) override {
        if (!value) return E_POINTER;
        *value = FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL) override {
        return S_OK;
    }

private:
    std::atomic<ULONG> refCount{ 1 };
    std::wstring browserArgs;
};

std::string wideToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return "";
    }
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0) {
        return "";
    }
    std::string out(static_cast<size_t>(sizeNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), sizeNeeded, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return L"";
    }
    int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (sizeNeeded <= 0) {
        return L"";
    }
    std::wstring out(static_cast<size_t>(sizeNeeded), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), sizeNeeded);
    return out;
}

template <typename TInterface, typename... TArgs>
class ComCallback final : public TInterface {
public:
    using HandlerFn = std::function<HRESULT(TArgs...)>;

    explicit ComCallback(HandlerFn fn) : handler(std::move(fn)) {}

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refCount;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG next = --refCount;
        if (next == 0) {
            delete this;
        }
        return next;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) {
            return E_POINTER;
        }
        if (riid == IID_IUnknown || riid == __uuidof(TInterface)) {
            *ppv = static_cast<TInterface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE Invoke(TArgs... args) override {
        return handler(args...);
    }

private:
    std::atomic<ULONG> refCount{ 1 };
    HandlerFn handler;
};

}

WebViewHost::~WebViewHost() {
    close();
}

std::wstring WebViewHost::buildStartUrl() const {
    std::wstring url = options.isDevMode ? options.devUrl : L"https://athkey.example/index.html";
    if (!options.initialTab.empty()) {
        url += (url.find(L'?') == std::wstring::npos) ? L"?tab=" : L"&tab=";
        url += options.initialTab;
    }
    return url;
}

void WebViewHost::notifyInitFailed(HRESULT hr) {
    if (hasNotifiedInitFailure) {
        return;
    }
    hasNotifiedInitFailure = true;
    if (initFailedHandler) {
        initFailedHandler(hr);
    }
}

bool WebViewHost::init(
    HWND targetWnd,
    const WebViewOptions& nextOptions,
    std::function<void(const std::string&)> onMessage,
    std::function<void()> onReadyFallback,
    std::function<void(HRESULT)> onInitFailed
) {
    close();
    hostWnd = targetWnd;
    options = nextOptions;
    messageHandler = std::move(onMessage);
    readyHandler = std::move(onReadyFallback);
    initFailedHandler = std::move(onInitFailed);
    hasNotifiedInitFailure = false;

    auto* envHandler = new ComCallback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*>(
        [this](HRESULT result, ICoreWebView2Environment* createdEnv) -> HRESULT {
            if (!hostWnd) {
                return E_FAIL;
            }
            if (FAILED(result) || !createdEnv) {
                notifyInitFailed(FAILED(result) ? result : E_FAIL);
                return E_FAIL;
            }
            environment = createdEnv;
            environment->AddRef();

            auto* ctrlHandler = new ComCallback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*>(
                [this](HRESULT ctrlResult, ICoreWebView2Controller* createdCtrl) -> HRESULT {
                    if (!hostWnd) {
                        return E_FAIL;
                    }
                    if (FAILED(ctrlResult) || !createdCtrl) {
                        notifyInitFailed(FAILED(ctrlResult) ? ctrlResult : E_FAIL);
                        return E_FAIL;
                    }
                    controller = createdCtrl;
                    controller->AddRef();

                    HRESULT wvHr = controller->get_CoreWebView2(&webview);
                    if (FAILED(wvHr) || !webview) {
                        notifyInitFailed(FAILED(wvHr) ? wvHr : E_FAIL);
                        return E_FAIL;
                    }

                    configureWebView();
                    applyBackgroundColor();

                    RECT clientRect{};
                    GetClientRect(hostWnd, &clientRect);
                    resize(clientRect);
                    setVisible(false);

                    if (!initialStateJson.empty() && !hasInjectedInitialState) {
                        std::wstring script = L"window.__INITIAL_STATE__ = " + utf8ToWide(initialStateJson) + L";";
                        webview->AddScriptToExecuteOnDocumentCreated(script.c_str(), nullptr);
                        hasInjectedInitialState = true;
                    }

                    hasStartedNavigation = true;
                    std::wstring url = buildStartUrl();
                    webview->Navigate(url.c_str());
                    return S_OK;
                }
            );

            HRESULT hr = environment->CreateCoreWebView2Controller(hostWnd, ctrlHandler);
            ctrlHandler->Release();
            if (FAILED(hr)) {
                notifyInitFailed(hr);
            }
            return hr;
        }
    );

    auto* envOptions = new LightweightEnvironmentOptions(kBrowserArgs);
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        options.userDataDir.c_str(),
        envOptions,
        envHandler
    );
    envOptions->Release();
    envHandler->Release();
    if (FAILED(hr)) {
        notifyInitFailed(hr);
        return false;
    }
    return true;
}

void WebViewHost::configureWebView() {
    if (!webview) {
        return;
    }

    ICoreWebView2Settings* settings = nullptr;
    if (SUCCEEDED(webview->get_Settings(&settings)) && settings) {
        settings->put_AreDevToolsEnabled(options.isDevMode ? TRUE : FALSE);
        settings->put_AreDefaultContextMenusEnabled(options.isDevMode ? TRUE : FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);

        ICoreWebView2Settings4* settings4 = nullptr;
        if (SUCCEEDED(settings->QueryInterface(__uuidof(ICoreWebView2Settings4), reinterpret_cast<void**>(&settings4))) && settings4) {
            settings4->put_IsGeneralAutofillEnabled(FALSE);
            settings4->put_IsPasswordAutosaveEnabled(FALSE);
            settings4->Release();
        }
        settings->Release();
    }

    auto* msgHandler = new ComCallback<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*>(
        [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            if (!args || !messageHandler) {
                return S_OK;
            }
            LPWSTR jsonRaw = nullptr;
            if (SUCCEEDED(args->get_WebMessageAsJson(&jsonRaw)) && jsonRaw) {
                std::string jsonUtf8 = wideToUtf8(jsonRaw);
                CoTaskMemFree(jsonRaw);
                messageHandler(jsonUtf8);
            }
            return S_OK;
        }
    );
    if (SUCCEEDED(webview->add_WebMessageReceived(msgHandler, &webMessageToken))) {
        hasWebMessageToken = true;
    }
    msgHandler->Release();

    auto* navHandler = new ComCallback<ICoreWebView2NavigationCompletedEventHandler, ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*>(
        [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
            if (readyHandler) {
                readyHandler();
            }
            return S_OK;
        }
    );
    if (SUCCEEDED(webview->add_NavigationCompleted(navHandler, &navCompletedToken))) {
        hasNavCompletedToken = true;
    }
    navHandler->Release();

    ICoreWebView2_3* webview3 = nullptr;
    if (SUCCEEDED(webview->QueryInterface(__uuidof(ICoreWebView2_3), reinterpret_cast<void**>(&webview3))) && webview3) {
        if (!options.isDevMode) {
            webview3->SetVirtualHostNameToFolderMapping(
                L"athkey.example",
                options.uiDistDir.c_str(),
                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW
            );
        }
        if (!options.mediaDir.empty()) {
            webview3->SetVirtualHostNameToFolderMapping(
                L"athkey-media.example",
                options.mediaDir.c_str(),
                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW
            );
        }
        webview3->Release();
    }
}

void WebViewHost::applyBackgroundColor() {
    if (!controller) {
        return;
    }
    ICoreWebView2Controller2* controller2 = nullptr;
    if (SUCCEEDED(controller->QueryInterface(__uuidof(ICoreWebView2Controller2), reinterpret_cast<void**>(&controller2))) && controller2) {
        COREWEBVIEW2_COLOR bgColor = options.isDarkTheme
            ? COREWEBVIEW2_COLOR{ 255, 32, 32, 32 }
            : COREWEBVIEW2_COLOR{ 255, 243, 243, 243 };
        controller2->put_DefaultBackgroundColor(bgColor);
        controller2->Release();
    }
}

void WebViewHost::resize(const RECT& bounds) {
    if (controller) {
        controller->put_Bounds(bounds);
    }
}

void WebViewHost::setVisible(bool isVisible) {
    if (controller) {
        controller->put_IsVisible(isVisible ? TRUE : FALSE);
    }
}

void WebViewHost::setDarkMode(bool isDark) {
    options.isDarkTheme = isDark;
    applyBackgroundColor();
}

void WebViewHost::setInitialStateJson(const std::string& jsonData) {
    initialStateJson = jsonData;
    if (webview && !hasStartedNavigation && !hasInjectedInitialState && !initialStateJson.empty()) {
        std::wstring script = L"window.__INITIAL_STATE__ = " + utf8ToWide(initialStateJson) + L";";
        webview->AddScriptToExecuteOnDocumentCreated(script.c_str(), nullptr);
        hasInjectedInitialState = true;
    }
}

void WebViewHost::postJson(const std::string& jsonText) {
    if (!webview) {
        return;
    }
    std::wstring wide = utf8ToWide(jsonText);
    webview->PostWebMessageAsJson(wide.c_str());
}

void WebViewHost::navigateTab(const std::string& tabName) {
    std::string payload = std::string("{\"event\":\"navigate_tab\",\"data\":{\"tab\":\"") + tabName + "\"}}";
    postJson(payload);
}

void WebViewHost::close() {
    if (webview) {
        if (hasWebMessageToken) {
            webview->remove_WebMessageReceived(webMessageToken);
            hasWebMessageToken = false;
        }
        if (hasNavCompletedToken) {
            webview->remove_NavigationCompleted(navCompletedToken);
            hasNavCompletedToken = false;
        }
        webview->Release();
        webview = nullptr;
    }
    if (controller) {
        controller->Close();
        controller->Release();
        controller = nullptr;
    }
    if (environment) {
        environment->Release();
        environment = nullptr;
    }
    hostWnd = nullptr;
    initialStateJson.clear();
    hasInjectedInitialState = false;
    hasStartedNavigation = false;
    hasNotifiedInitFailure = false;
}
