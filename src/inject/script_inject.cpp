#include "script_inject.h"
#include "osmium_inject_payload.h"
#include "../overlay.hpp"
#include <pl/legacy/LegacyHook.h>
#include <android/log.h>
#include <dlfcn.h>
#include <cstring>
#include <atomic>
#include <algorithm>
#include <iterator>
#include <cstdio>
#include <cstdarg>
#include <cstddef>
#include <mutex>
#include <new>
#include <vector>
#include "../platform/storage.h"

#define OSMIUM_INJECT_TAG "OsmiumInject"

namespace cohtml {
class ArgumentsBinder;
class IEventHandler {
public:
    virtual ~IEventHandler() = default;
    virtual void Invoke(ArgumentsBinder* binder) = 0;
    virtual const void* GetTarget() = 0;
    virtual void SetTarget(void* target) = 0;
    static void* operator new(std::size_t size);
    static void operator delete(void* memory) noexcept;
};
}

namespace {
using CohtmlAllocFn = void* (*)(std::size_t);
using CohtmlFreeFn = void (*)(void*);
std::atomic<CohtmlAllocFn> g_cohtmlAlloc{nullptr};
std::atomic<CohtmlFreeFn> g_cohtmlFree{nullptr};

void inject_log(int priority, const char* level,
                void (*file_logger)(const char*) noexcept,
                const char* format, ...) noexcept {
    char message[768]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    __android_log_print(priority, OSMIUM_INJECT_TAG, "%s", message);
    if (file_logger) file_logger(message);
}
#define OSMIUM_LOGI(...) inject_log(ANDROID_LOG_INFO, "INFO", osmium::android::log_info, __VA_ARGS__)
#define OSMIUM_LOGW(...) inject_log(ANDROID_LOG_WARN, "WARN", osmium::android::log_warn, __VA_ARGS__)
#define OSMIUM_LOGE(...) inject_log(ANDROID_LOG_ERROR, "ERROR", osmium::android::log_error, __VA_ARGS__)

enum class Option : unsigned char { RenderScale, EntityShadows, FastLeaves };

bool apply_option(Option option, int value) noexcept {
    try {
        int renderScale = overlay_upscale_percent();
        bool entityShadows = overlay_entity_shadows();
        bool fastLeaves = overlay_fast_leaves();
        switch (option) {
            case Option::RenderScale:
                if (value != 0 && value != 75 && value != 66 && value != 55 &&
                    value != 50 && value != 45) return false;
                renderScale = value;
                break;
            case Option::EntityShadows:
                if (value != 0 && value != 1) return false;
                entityShadows = value != 0;
                break;
            case Option::FastLeaves:
                if (value != 0 && value != 1) return false;
                fastLeaves = value != 0;
                break;
        }

        const bool saved = overlay_apply(
            overlay_vsync(), overlay_anisotropy(), overlay_lighter(),
            overlay_diagnostics(), overlay_fps(), overlay_corner(), overlay_pt(),
            overlay_cap(), overlay_detailed(), overlay_pause_cap(),
            overlay_frame_stats(), overlay_ui_scale(), overlay_pacing(),
            overlay_native_distance(), overlay_native_msaa(), overlay_native_leaves(),
            overlay_chunk_culler(), overlay_particle_percent(), overlay_buffer_reuse(),
            overlay_live_mask(), renderScale, overlay_entity_radius(),
            overlay_beacon_radius(), entityShadows, overlay_entity_occlusion(),
            fastLeaves, overlay_chunk_mesh(), overlay_hud_performance());
        return saved;
    } catch (...) {
        return false;
    }
}
}

void* cohtml::IEventHandler::operator new(std::size_t size) {
    const auto allocator = g_cohtmlAlloc.load(std::memory_order_acquire);
    if (!allocator) throw std::bad_alloc();
    void* memory = allocator(size);
    if (!memory) throw std::bad_alloc();
    return memory;
}
void cohtml::IEventHandler::operator delete(void* memory) noexcept {
    if (!memory) return;
    const auto deallocator = g_cohtmlFree.load(std::memory_order_acquire);
    if (deallocator) deallocator(memory);
}

namespace osmium::inject {
namespace {
using LoadURLImplFn = void (*)(void* self, const char* url, bool forceReload);
using AddInitialScriptFn = void (*)(void* self, const char* script);
using RegisterForEventFn = void* (*)(void* self, const char* name, cohtml::IEventHandler* handler);
using IsReadyForBindingsFn = bool (*)(void* self);

constexpr const char* kLoadURLImpl =
    "_ZN6cohtml8ViewImpl11LoadURLImplEPKcb";
constexpr const char* kAddInitialScript =
    "_ZN6cohtml8ViewImpl16AddInitialScriptEPKc";
constexpr const char* kRegisterForEvent =
    "_ZN6cohtml8ViewImpl16RegisterForEventEPKcPNS_13IEventHandlerE";
constexpr const char* kIsReadyForBindings =
    "_ZNK6cohtml8ViewImpl18IsReadyForBindingsEv";
constexpr const char* kIEventHandlerNew = "_ZN6cohtml13IEventHandlernwEm";
constexpr const char* kIEventHandlerDelete = "_ZN6cohtml13IEventHandlerdlEPv";

LoadURLImplFn g_origLoadURLImpl = nullptr;
AddInitialScriptFn g_addInitial = nullptr;
RegisterForEventFn g_registerForEvent = nullptr;
IsReadyForBindingsFn g_isReadyForBindings = nullptr;
IsReadyForBindingsFn g_originalIsReadyForBindings = nullptr;
std::atomic<void*> g_settingsView{nullptr};
bool g_readyHookInstalled = false;
bool g_installed = false;
std::atomic<bool> g_loggedFirstInject{false};
std::mutex g_viewMutex;
struct RegisteredView { void* self; unsigned mask; };
std::vector<RegisteredView> g_registeredViews;

class OptionEvent final : public cohtml::IEventHandler {
public:
    OptionEvent(Option option, int value) noexcept : option_(option), value_(value) {}
    void Invoke(cohtml::ArgumentsBinder*) override {
        const bool ok = apply_option(option_, value_);
        OSMIUM_LOGI("native option event: option=%u value=%d saved=%d",
                    static_cast<unsigned>(option_), value_, static_cast<int>(ok));
    }
    const void* GetTarget() override { return target_; }
    void SetTarget(void* target) override { target_ = target; }
private:
    Option option_;
    int value_;
    void* target_ = nullptr;
};

struct EventSpec { const char* name; Option option; int value; unsigned bit; };
constexpr EventSpec kOptionEvents[] = {
    {"osmium:set:renderScale:0",  Option::RenderScale, 0, 1u << 0},
    {"osmium:set:renderScale:75", Option::RenderScale, 75, 1u << 1},
    {"osmium:set:renderScale:66", Option::RenderScale, 66, 1u << 2},
    {"osmium:set:renderScale:55", Option::RenderScale, 55, 1u << 3},
    {"osmium:set:renderScale:50", Option::RenderScale, 50, 1u << 4},
    {"osmium:set:renderScale:45", Option::RenderScale, 45, 1u << 5},
    {"osmium:set:entityShadows:1", Option::EntityShadows, 1, 1u << 6},
    {"osmium:set:entityShadows:0", Option::EntityShadows, 0, 1u << 7},
    {"osmium:set:fastLeaves:1", Option::FastLeaves, 1, 1u << 8},
    {"osmium:set:fastLeaves:0", Option::FastLeaves, 0, 1u << 9},
};

unsigned registerNativeEvents(void* self) noexcept {
    if (!self || !g_registerForEvent ||
        !g_cohtmlAlloc.load(std::memory_order_acquire) ||
        !g_cohtmlFree.load(std::memory_order_acquire)) {
        OSMIUM_LOGW("native option bridge unavailable: RegisterForEvent or Cohtml allocator missing");
        return 0;
    }

    try {
        std::lock_guard<std::mutex> guard(g_viewMutex);
        auto it = std::find_if(g_registeredViews.begin(), g_registeredViews.end(),
            [self](const RegisteredView& item) { return item.self == self; });
        if (it == g_registeredViews.end()) {
            g_registeredViews.push_back({self, 0});
            it = std::prev(g_registeredViews.end());
        }

        unsigned registeredNow = 0;
        for (const auto& spec : kOptionEvents) {
            if (it->mask & spec.bit) continue;
            OptionEvent* handler = nullptr;
            try { handler = new OptionEvent(spec.option, spec.value); }
            catch (...) {
                OSMIUM_LOGE("native option handler allocation failed: %s", spec.name);
                continue;
            }
            void* handle = g_registerForEvent(self, spec.name, handler);
            if (handle) {
                it->mask |= spec.bit;
                registeredNow |= spec.bit;
            } else {
                // RegisterForEvent takes ownership of the handler; do not free it after the call.
                OSMIUM_LOGW("native option event registration returned a null handle: %s", spec.name);
            }
        }
        OSMIUM_LOGI("native option bridge: view=%p registered_now=%u total_mask=0x%X",
                    self, static_cast<unsigned>(__builtin_popcount(registeredNow)), it->mask);
        return registeredNow;
    } catch (...) {
        OSMIUM_LOGE("native option bridge registration raised an exception");
        return 0;
    }
}

bool detourIsReadyForBindings(void* self) {
    const auto original = g_originalIsReadyForBindings;
    if (!original) return false;
    const bool ready = original(self);
    if (ready && self && self == g_settingsView.load(std::memory_order_acquire)) {
        registerNativeEvents(self);
    }
    return ready;
}

void prepareSettingsView(void* self) noexcept {
    if (!self) return;
    try {
        std::lock_guard<std::mutex> guard(g_viewMutex);
        auto it = std::find_if(g_registeredViews.begin(), g_registeredViews.end(),
            [self](const RegisteredView& item) { return item.self == self; });
        if (it == g_registeredViews.end()) g_registeredViews.push_back({self, 0});
        else it->mask = 0; // new hbui document load resets this view's event mask
        g_settingsView.store(self, std::memory_order_release);
    } catch (...) {
        OSMIUM_LOGE("could not prepare the Settings view for native event registration");
    }
}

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

    // The Settings/menu document is the observed 26.71 hbui/index.html view.
    constexpr const char* kSettingsViewUrl = "ui://./hbui/index.html";
    const bool settingsView = std::strstr(url, kSettingsViewUrl) != nullptr;
    if (!settingsView) {
        if (self == g_settingsView.load(std::memory_order_acquire)) {
            g_settingsView.store(nullptr, std::memory_order_release);
        }
        OSMIUM_LOGI("view skipped: url=%s (not the Settings/menu document)", url);
    } else {
        prepareSettingsView(self);
        OSMIUM_LOGI("Settings view matched: self=%p url=%s", self, url);
        if (g_addInitial) {
            OSMIUM_LOGI("payload dispatch begin: bytes=%zu", sizeof(kPayload) - 1);
            g_addInitial(self, kPayload);
            OSMIUM_LOGI("payload dispatch returned; JavaScript execution is not yet confirmed");
            if (!g_loggedFirstInject.exchange(true)) {
                OSMIUM_LOGI("AddInitialScript invoked for Settings view; payload_bytes=%zu",
                            sizeof(kPayload) - 1);
            }
        } else {
            OSMIUM_LOGE("Settings view matched but AddInitialScript pointer is null");
        }
    }

    original(self, url, forceReload);
    if (settingsView && g_originalIsReadyForBindings &&
        g_originalIsReadyForBindings(self)) {
        registerNativeEvents(self);
    }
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
    auto registerEvent = reinterpret_cast<RegisterForEventFn>(dlsym(lib, kRegisterForEvent));
    auto isReady = reinterpret_cast<IsReadyForBindingsFn>(dlsym(lib, kIsReadyForBindings));
    auto handlerNew = reinterpret_cast<CohtmlAllocFn>(dlsym(lib, kIEventHandlerNew));
    auto handlerDelete = reinterpret_cast<CohtmlFreeFn>(dlsym(lib, kIEventHandlerDelete));

    OSMIUM_LOGI("symbol lookup: LoadURLImpl=%p AddInitialScript=%p RegisterForEvent=%p IsReadyForBindings=%p IEventHandlerNew=%p IEventHandlerDelete=%p",
                addrLoad, addrAdd, reinterpret_cast<void*>(registerEvent),
                reinterpret_cast<void*>(isReady), reinterpret_cast<void*>(handlerNew),
                reinterpret_cast<void*>(handlerDelete));
    if (loadError) OSMIUM_LOGE("LoadURLImpl dlsym error: %s", loadError);
    if (addError) OSMIUM_LOGE("AddInitialScript dlsym error: %s", addError);
    if (!addrLoad || !addrAdd) {
        OSMIUM_LOGE("install refused: required URL/script symbol address is null");
        return false;
    }

    g_registerForEvent = registerEvent;
    g_isReadyForBindings = isReady;
    g_cohtmlAlloc.store(handlerNew, std::memory_order_release);
    g_cohtmlFree.store(handlerDelete, std::memory_order_release);
    if (!registerEvent || !handlerNew || !handlerDelete) {
        OSMIUM_LOGW("native option bridge symbols incomplete; catalog can load without native controls");
    }

    g_addInitial = reinterpret_cast<AddInitialScriptFn>(addrAdd);
    int rc = hook(addrLoad, reinterpret_cast<void*>(&detourLoadURLImpl),
                  reinterpret_cast<void**>(&g_origLoadURLImpl), PL_HOOK_PRIORITY_NORMAL);
    g_installed = (rc == 0 && g_origLoadURLImpl != nullptr);

    if (isReady) {
        const int readyRc = hook(reinterpret_cast<void*>(isReady),
            reinterpret_cast<void*>(&detourIsReadyForBindings),
            reinterpret_cast<void**>(&g_originalIsReadyForBindings),
            PL_HOOK_PRIORITY_NORMAL);
        g_readyHookInstalled = readyRc == 0 && g_originalIsReadyForBindings != nullptr;
        OSMIUM_LOGI("IsReadyForBindings hook result: rc=%d original=%p installed=%d",
                    readyRc, reinterpret_cast<void*>(g_originalIsReadyForBindings),
                    static_cast<int>(g_readyHookInstalled));
    } else {
        OSMIUM_LOGW("IsReadyForBindings symbol missing; native events may not register");
    }

    OSMIUM_LOGI("LoadURLImpl hook result: target=%p rc=%d original=%p installed=%d",
                addrLoad, rc, reinterpret_cast<void*>(g_origLoadURLImpl),
                static_cast<int>(g_installed));

    if (!g_installed) {
        g_addInitial = nullptr;
        g_registerForEvent = nullptr;
        g_isReadyForBindings = nullptr;
        g_originalIsReadyForBindings = nullptr;
        g_readyHookInstalled = false;
        g_settingsView.store(nullptr, std::memory_order_release);
        g_cohtmlAlloc.store(nullptr, std::memory_order_release);
        g_cohtmlFree.store(nullptr, std::memory_order_release);
        OSMIUM_LOGE("hook installation failed; original pointer was not established");
    }
    return g_installed;
}

void remove() {
    // The existing resident hook policy is unchanged; view-owned handlers remain owned by Cohtml.
    OSMIUM_LOGI("remove requested; hook remains resident until module unload");
}
}  // namespace osmium::inject
