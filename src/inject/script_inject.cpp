#include "script_inject.h"
#include "osmium_inject_payload.h"
#include <pl/legacy/LegacyHook.h>
#include <android/log.h>
#include <dlfcn.h>
#include <cstring>
#include <atomic>
#include <cstdio>

#define OSMIUM_INJECT_TAG "OsmiumInject"
#define OSMIUM_LOGI(...) __android_log_print(ANDROID_LOG_INFO, OSMIUM_INJECT_TAG, __VA_ARGS__)
#define OSMIUM_LOGW(...) __android_log_print(ANDROID_LOG_WARN, OSMIUM_INJECT_TAG, __VA_ARGS__)
#define OSMIUM_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, OSMIUM_INJECT_TAG, __VA_ARGS__)

namespace osmium::inject {
namespace {
using LoadURLImplFn = void (*)(void* self, const char* url, bool forceReload);
using AddInitialScriptFn = void (*)(void* self, const char* script);

constexpr const char* kLoadURLImpl = "_ZN6cohtml8ViewImpl11LoadURLImplEPKcb";
constexpr const char* kAddInitialScript = "_ZN6cohtml8ViewImpl16AddInitialScriptEPKc";

LoadURLImplFn g_origLoadURLImpl = nullptr;
AddInitialScriptFn g_addInitial = nullptr;
bool g_installed = false;
std::atomic<bool> g_loggedFirstInject{false};

void detourLoadURLImpl(void* self, const char* url, bool forceReload) {
    const auto original = g_origLoadURLImpl;
    if (!original) {
        OSMIUM_LOGE("detour aborted: original LoadURLImpl pointer is null");
        return;
    }

    if (!self || !url) {
        OSMIUM_LOGW("detour received null argument: self=%p url=%p; forwarding safely",
                    self, static_cast<const void*>(url));
        original(self, url, forceReload);
        return;
    }

    if (g_addInitial && std::strstr(url, "hbui") != nullptr) {
        OSMIUM_LOGI("hbui view matched: self=%p url=%s AddInitialScript=%p",
                    self, url, reinterpret_cast<void*>(g_addInitial));
        g_addInitial(self, kPayload);
        if (!g_loggedFirstInject.exchange(true)) {
            OSMIUM_LOGI("AddInitialScript invoked for hbui; payload_bytes=%zu",
                        sizeof(kPayload) - 1);
        }
    }

    original(self, url, forceReload);
}
}  // namespace

bool install(void* pl_hook_fn) {
    if (g_installed) {
        OSMIUM_LOGI("install skipped: hook already installed");
        return true;
    }

    OSMIUM_LOGI("install begin: pl_hook=%p", pl_hook_fn);
    auto hook = reinterpret_cast<decltype(&pl_hook)>(pl_hook_fn);
    if (!hook) {
        OSMIUM_LOGE("install refused: pl_hook pointer is null");
        return false;
    }

    void* lib = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
    if (!lib) {
        OSMIUM_LOGE("install refused: libminecraftpe.so unavailable: %s", dlerror());
        return false;
    }

    dlerror();
    void* addrLoad = dlsym(lib, kLoadURLImpl);
    const char* loadError = dlerror();
    dlerror();
    void* addrAdd = dlsym(lib, kAddInitialScript);
    const char* addError = dlerror();

    OSMIUM_LOGI("symbol lookup: LoadURLImpl=%p AddInitialScript=%p",
                addrLoad, addrAdd);
    if (loadError) OSMIUM_LOGE("LoadURLImpl dlsym error: %s", loadError);
    if (addError) OSMIUM_LOGE("AddInitialScript dlsym error: %s", addError);

    if (!addrLoad || !addrAdd) {
        OSMIUM_LOGE("install refused: required symbol address is null");
        return false;
    }

    g_addInitial = reinterpret_cast<AddInitialScriptFn>(addrAdd);
    int rc = hook(addrLoad, reinterpret_cast<void*>(&detourLoadURLImpl),
                  reinterpret_cast<void**>(&g_origLoadURLImpl), PL_HOOK_PRIORITY_NORMAL);
    g_installed = (rc == 0 && g_origLoadURLImpl != nullptr);

    OSMIUM_LOGI("hook result: target=%p rc=%d original=%p installed=%d",
                addrLoad, rc, reinterpret_cast<void*>(g_origLoadURLImpl),
                static_cast<int>(g_installed));

    if (!g_installed) {
        g_addInitial = nullptr;
        OSMIUM_LOGE("hook installation failed; original pointer was not established");
    }
    return g_installed;
}

void remove() {
    // The pinned legacy hook API does not expose an unhook operation here.
    // Do not clear the original pointer while the detour may still be active.
    OSMIUM_LOGI("remove requested; hook remains resident until module unload");
}
}  // namespace osmium::inject
