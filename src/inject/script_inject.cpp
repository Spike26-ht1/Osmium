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

enum class Option : unsigned char { RenderScale, EntityShadows, FastLeaves, VSync, ShowFps, FpsCorner, FpsCap, GuiScale, Anisotropy, LighterMipmap, PauseCap, EntityDistance, EntityOcclusion, CaveCulling, BeaconRadius, StateAck };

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
using AdvanceFn = void (*)(void* self, double deltaSeconds);
using ExecuteScriptFn = void (*)(void* self, const char* script);

constexpr const char* kLoadURLImpl =
    "_ZN6cohtml8ViewImpl11LoadURLImplEPKcb";
constexpr const char* kAddInitialScript =
    "_ZN6cohtml8ViewImpl16AddInitialScriptEPKc";
constexpr const char* kRegisterForEvent =
    "_ZN6cohtml8ViewImpl16RegisterForEventEPKcPNS_13IEventHandlerE";
constexpr const char* kIsReadyForBindings =
    "_ZNK6cohtml8ViewImpl18IsReadyForBindingsEv";
constexpr const char* kAdvance =
    "_ZN6cohtml8ViewImpl7AdvanceEd";
constexpr const char* kExecuteScript =
    "_ZN6cohtml8ViewImpl13ExecuteScriptEPKc";
constexpr const char* kIEventHandlerNew = "_ZN6cohtml13IEventHandlernwEm";
constexpr const char* kIEventHandlerDelete = "_ZN6cohtml13IEventHandlerdlEPv";

LoadURLImplFn g_origLoadURLImpl = nullptr;
AddInitialScriptFn g_addInitial = nullptr;
RegisterForEventFn g_registerForEvent = nullptr;
IsReadyForBindingsFn g_isReadyForBindings = nullptr;
IsReadyForBindingsFn g_originalIsReadyForBindings = nullptr;
AdvanceFn g_origAdvance = nullptr;
ExecuteScriptFn g_executeScript = nullptr;
std::atomic<void*> g_settingsView{nullptr};
std::atomic<bool> g_nativeStateAck{false};
std::atomic<unsigned> g_nativeStateDispatchAttempts{0};
std::atomic<unsigned> g_settingsAdvanceFrames{0};
std::atomic<std::uint64_t> g_registrationFailureLoggedMask{0};
std::atomic<bool> g_bridgeUnavailableLogged{false};
std::atomic<std::uint64_t> g_lastLoggedRegistrationMask{~std::uint64_t{0}};
std::atomic<int> g_lastSettingsReadyState{-1};
bool g_readyHookInstalled = false;
bool g_installed = false;
std::atomic<bool> g_loggedFirstInject{false};
std::mutex g_viewMutex;
struct RegisteredView { void* self; std::uint64_t mask; };
std::vector<RegisteredView> g_registeredViews;

class OptionEvent final : public cohtml::IEventHandler {
public:
    OptionEvent(Option option, int value) noexcept : option_(option), value_(value) {}
    void Invoke(cohtml::ArgumentsBinder*) override {
        if (option_ == Option::StateAck) {
            g_nativeStateAck.store(true, std::memory_order_release);
            OSMIUM_LOGI("native Settings JavaScript acknowledgement received");
            return;
        }
        const auto option = static_cast<unsigned>(option_);
        overlay_queue_native_option(option, value_);
        OSMIUM_LOGI("native option event queued: option=%u value=%d",
                    option, value_);
    }
    const void* GetTarget() override { return target_; }
    void SetTarget(void* target) override { target_ = target; }
private:
    Option option_;
    int value_;
    void* target_ = nullptr;
};

struct EventSpec { const char* name; Option option; int value; std::uint64_t bit; };
constexpr EventSpec kOptionEvents[] = {
    {"osmium:set:renderScale:0", Option::RenderScale, 0, 1ull << 0},
    {"osmium:set:renderScale:75", Option::RenderScale, 75, 1ull << 1},
    {"osmium:set:renderScale:66", Option::RenderScale, 66, 1ull << 2},
    {"osmium:set:renderScale:55", Option::RenderScale, 55, 1ull << 3},
    {"osmium:set:renderScale:50", Option::RenderScale, 50, 1ull << 4},
    {"osmium:set:renderScale:45", Option::RenderScale, 45, 1ull << 5},
    {"osmium:set:entityShadows:1", Option::EntityShadows, 1, 1ull << 6},
    {"osmium:set:entityShadows:0", Option::EntityShadows, 0, 1ull << 7},
    {"osmium:set:fastLeaves:1", Option::FastLeaves, 1, 1ull << 8},
    {"osmium:set:fastLeaves:0", Option::FastLeaves, 0, 1ull << 9},
    {"osmium:set:vsync:-1", Option::VSync, -1, 1ull << 10},
    {"osmium:set:vsync:0", Option::VSync, 0, 1ull << 11},
    {"osmium:set:vsync:1", Option::VSync, 1, 1ull << 12},
    {"osmium:set:showFps:1", Option::ShowFps, 1, 1ull << 13},
    {"osmium:set:showFps:0", Option::ShowFps, 0, 1ull << 14},
    {"osmium:set:fpsCorner:0", Option::FpsCorner, 0, 1ull << 15},
    {"osmium:set:fpsCorner:1", Option::FpsCorner, 1, 1ull << 16},
    {"osmium:set:fpsCorner:2", Option::FpsCorner, 2, 1ull << 17},
    {"osmium:set:fpsCorner:3", Option::FpsCorner, 3, 1ull << 18},
    {"osmium:set:fpsCap:0", Option::FpsCap, 0, 1ull << 19},
    {"osmium:set:fpsCap:30", Option::FpsCap, 30, 1ull << 20},
    {"osmium:set:fpsCap:45", Option::FpsCap, 45, 1ull << 21},
    {"osmium:set:fpsCap:60", Option::FpsCap, 60, 1ull << 22},
    {"osmium:set:fpsCap:90", Option::FpsCap, 90, 1ull << 23},
    {"osmium:set:fpsCap:120", Option::FpsCap, 120, 1ull << 24},
    {"osmium:set:guiScale:85", Option::GuiScale, 85, 1ull << 25},
    {"osmium:set:guiScale:100", Option::GuiScale, 100, 1ull << 26},
    {"osmium:set:guiScale:115", Option::GuiScale, 115, 1ull << 27},
    {"osmium:set:guiScale:130", Option::GuiScale, 130, 1ull << 28},
    {"osmium:set:anisotropy:0", Option::Anisotropy, 0, 1ull << 29},
    {"osmium:set:anisotropy:1", Option::Anisotropy, 1, 1ull << 30},
    {"osmium:set:anisotropy:2", Option::Anisotropy, 2, 1ull << 31},
    {"osmium:set:anisotropy:4", Option::Anisotropy, 4, 1ull << 32},
    {"osmium:set:anisotropy:8", Option::Anisotropy, 8, 1ull << 33},
    {"osmium:set:anisotropy:16", Option::Anisotropy, 16, 1ull << 34},
    {"osmium:set:lighterMipmap:1", Option::LighterMipmap, 1, 1ull << 35},
    {"osmium:set:lighterMipmap:0", Option::LighterMipmap, 0, 1ull << 36},
    {"osmium:set:pauseCap:0", Option::PauseCap, 0, 1ull << 37},
    {"osmium:set:pauseCap:15", Option::PauseCap, 15, 1ull << 38},
    {"osmium:set:pauseCap:30", Option::PauseCap, 30, 1ull << 39},
    {"osmium:set:pauseCap:45", Option::PauseCap, 45, 1ull << 40},
    {"osmium:set:entityDistance:0", Option::EntityDistance, 0, 1ull << 41},
    {"osmium:set:entityDistance:48", Option::EntityDistance, 48, 1ull << 42},
    {"osmium:set:entityDistance:24", Option::EntityDistance, 24, 1ull << 43},
    {"osmium:set:entityOcclusion:0", Option::EntityOcclusion, 0, 1ull << 44},
    {"osmium:set:entityOcclusion:1", Option::EntityOcclusion, 1, 1ull << 45},
    {"osmium:set:caveCulling:0", Option::CaveCulling, 0, 1ull << 46},
    {"osmium:set:caveCulling:1", Option::CaveCulling, 1, 1ull << 47},
    {"osmium:set:beaconRadius:0", Option::BeaconRadius, 0, 1ull << 48},
    {"osmium:set:beaconRadius:16", Option::BeaconRadius, 16, 1ull << 49},
    {"osmium:set:beaconRadius:32", Option::BeaconRadius, 32, 1ull << 50},
    {"osmium:set:beaconRadius:48", Option::BeaconRadius, 48, 1ull << 51},
    {"osmium:state:ack", Option::StateAck, 0, 1ull << 52},
};
constexpr std::uint64_t kAllNativeEventsMask =
    (std::uint64_t{1} << (sizeof(kOptionEvents) / sizeof(kOptionEvents[0]))) - 1;

std::uint64_t registerNativeEvents(void* self) noexcept {
    if (!self || !g_registerForEvent ||
        !g_cohtmlAlloc.load(std::memory_order_acquire) ||
        !g_cohtmlFree.load(std::memory_order_acquire)) {
        if (!g_bridgeUnavailableLogged.exchange(true, std::memory_order_acq_rel)) {
            OSMIUM_LOGW("native option bridge unavailable: RegisterForEvent or Cohtml allocator missing");
        }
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

        if (it->mask == kAllNativeEventsMask) return 0;

        std::uint64_t registeredNow = 0;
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
                g_registrationFailureLoggedMask.fetch_and(~spec.bit, std::memory_order_acq_rel);
            } else {
                // RegisterForEvent takes ownership of the handler; do not free it after the call.
                const auto previousFailures =
                    g_registrationFailureLoggedMask.fetch_or(spec.bit, std::memory_order_acq_rel);
                if ((previousFailures & spec.bit) == 0) {
                    OSMIUM_LOGW("native option event registration returned a null handle: %s", spec.name);
                }
            }
        }
        const auto previousLoggedMask =
            g_lastLoggedRegistrationMask.exchange(it->mask, std::memory_order_acq_rel);
        if (registeredNow != 0 || previousLoggedMask != it->mask) {
            OSMIUM_LOGI("native option bridge: view=%p registered_now=%u total_mask=0x%llX expected_mask=0x%llX",
                        self, static_cast<unsigned>(__builtin_popcountll(registeredNow)),
                        static_cast<unsigned long long>(it->mask),
                        static_cast<unsigned long long>(kAllNativeEventsMask));
        }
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
    if (self && self == g_settingsView.load(std::memory_order_acquire)) {
        const int state = ready ? 1 : 0;
        const int previous = g_lastSettingsReadyState.exchange(state, std::memory_order_acq_rel);
        if (previous != state) {
            OSMIUM_LOGI("Settings bindings readiness changed: view=%p ready=%d",
                        self, static_cast<int>(ready));
        }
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
        g_nativeStateAck.store(false, std::memory_order_release);
        g_nativeStateDispatchAttempts.store(0, std::memory_order_release);
        g_settingsAdvanceFrames.store(0, std::memory_order_release);
        g_lastLoggedRegistrationMask.store(~std::uint64_t{0}, std::memory_order_release);
        g_lastSettingsReadyState.store(-1, std::memory_order_release);
    } catch (...) {
        OSMIUM_LOGE("could not prepare the Settings view for native event registration");
    }
}

bool allNativeEventsRegistered(void* self) noexcept {
    try {
        std::lock_guard<std::mutex> guard(g_viewMutex);
        const auto it = std::find_if(g_registeredViews.begin(), g_registeredViews.end(),
            [self](const RegisteredView& item) { return item.self == self; });
        return it != g_registeredViews.end() && it->mask == kAllNativeEventsMask;
    } catch (...) {
        return false;
    }
}

void publishNativeSettings(void* self) noexcept {
    if (!self || !g_executeScript ||
        g_nativeStateAck.load(std::memory_order_acquire) ||
        !allNativeEventsRegistered(self)) return;

    const unsigned attempt =
        g_nativeStateDispatchAttempts.fetch_add(1, std::memory_order_acq_rel) + 1;
    if (attempt != 1 && (attempt % 30) != 0) return;

    const unsigned hooks = overlay_hook_mask();
    char script[1400]{};
    const int length = std::snprintf(
        script, sizeof(script),
        "window.__osmiumApplyState&&window.__osmiumApplyState({"
        "nativeBridgeReady:true,"
        "vsync:%d,showFps:%d,entityShadows:%d,fpsCorner:%d,fpsCap:%d,"
        "guiScale:%d,anisotropy:%d,lighterMipmap:%d,renderScale:%d,"
        "pauseCap:%d,entityDistance:%d,entityOcclusion:%d,fastLeaves:%d,"
        "caveCulling:%d,beaconRadius:%d,"
        "capabilities:{vsync:%d,quality:%d,renderScale:%d,entityDistance:%d,"
        "caveCulling:%d,beaconRadius:%d}});",
        overlay_vsync(), overlay_fps() ? 1 : 0, overlay_entity_shadows() ? 1 : 0,
        overlay_corner(), overlay_cap(), overlay_ui_scale(), overlay_anisotropy(),
        overlay_lighter() ? 1 : 0, overlay_upscale_percent(), overlay_pause_cap(),
        overlay_entity_radius(), overlay_entity_occlusion() ? 1 : 0,
        overlay_fast_leaves() ? 1 : 0, overlay_chunk_culler() ? 1 : 0,
        overlay_beacon_radius(), (hooks & 2u) != 0, (hooks & 1020u) != 0,
        overlay_upscale_available() ? 1 : 0, overlay_entity_available() ? 1 : 0,
        overlay_culler_available() ? 1 : 0, overlay_beacon_available() ? 1 : 0);
    if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(script)) {
        OSMIUM_LOGE("native settings snapshot serialization failed");
        return;
    }

    g_executeScript(self, script);
    if (attempt == 1) {
        OSMIUM_LOGI("native settings snapshot dispatched; awaiting JavaScript state acknowledgement");
    }
}
void onSettingsViewAdvance(void* self) noexcept {
    if (!self || self != g_settingsView.load(std::memory_order_acquire) ||
        !g_originalIsReadyForBindings) return;

    const bool ready = g_originalIsReadyForBindings(self);
    const int state = ready ? 1 : 0;
    const int previous = g_lastSettingsReadyState.exchange(state, std::memory_order_acq_rel);
    if (previous != state) {
        OSMIUM_LOGI("Settings bindings readiness changed during ViewImpl::Advance: view=%p ready=%d",
                    self, static_cast<int>(ready));
    }
    if (!ready) return;

    const unsigned frame = g_settingsAdvanceFrames.fetch_add(1, std::memory_order_acq_rel);
    if (frame == 0 || (frame % 30u) == 0) {
        registerNativeEvents(self);
    }
    publishNativeSettings(self);
}

void detourAdvance(void* self, double deltaSeconds) {
    const auto original = g_origAdvance;
    if (!original) return;
    original(self, deltaSeconds);
    onSettingsViewAdvance(self);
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
    if (settingsView && g_originalIsReadyForBindings) {
        const bool ready = g_originalIsReadyForBindings(self);
        const int state = ready ? 1 : 0;
        const int previous = g_lastSettingsReadyState.exchange(state, std::memory_order_acq_rel);
        if (previous != state) {
            OSMIUM_LOGI("Settings bindings readiness after LoadURLImpl: view=%p ready=%d",
                        self, static_cast<int>(ready));
        }
        if (ready) registerNativeEvents(self);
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
    auto advance = reinterpret_cast<AdvanceFn>(dlsym(lib, kAdvance));
    auto executeScript = reinterpret_cast<ExecuteScriptFn>(dlsym(lib, kExecuteScript));
    auto handlerNew = reinterpret_cast<CohtmlAllocFn>(dlsym(lib, kIEventHandlerNew));
    auto handlerDelete = reinterpret_cast<CohtmlFreeFn>(dlsym(lib, kIEventHandlerDelete));

    OSMIUM_LOGI("symbol lookup: LoadURLImpl=%p AddInitialScript=%p RegisterForEvent=%p IsReadyForBindings=%p Advance=%p ExecuteScript=%p IEventHandlerNew=%p IEventHandlerDelete=%p",
                addrLoad, addrAdd, reinterpret_cast<void*>(registerEvent),
                reinterpret_cast<void*>(isReady), reinterpret_cast<void*>(advance),
                reinterpret_cast<void*>(executeScript), reinterpret_cast<void*>(handlerNew),
                reinterpret_cast<void*>(handlerDelete));
    if (loadError) OSMIUM_LOGE("LoadURLImpl dlsym error: %s", loadError);
    if (addError) OSMIUM_LOGE("AddInitialScript dlsym error: %s", addError);
    if (!addrLoad || !addrAdd) {
        OSMIUM_LOGE("install refused: required URL/script symbol address is null");
        return false;
    }

    g_registerForEvent = registerEvent;
    g_isReadyForBindings = isReady;
    g_executeScript = executeScript;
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

    bool advanceHookInstalled = false;
    if (advance) {
        const int advanceRc = hook(reinterpret_cast<void*>(advance),
            reinterpret_cast<void*>(&detourAdvance),
            reinterpret_cast<void**>(&g_origAdvance), PL_HOOK_PRIORITY_NORMAL);
        advanceHookInstalled = advanceRc == 0 && g_origAdvance != nullptr;
        OSMIUM_LOGI("ViewImpl::Advance hook result: rc=%d original=%p installed=%d",
                    advanceRc, reinterpret_cast<void*>(g_origAdvance),
                    static_cast<int>(advanceHookInstalled));
    } else {
        OSMIUM_LOGE("ViewImpl::Advance symbol missing; deferred Settings readiness cannot be observed");
    }
    if (!executeScript) {
        OSMIUM_LOGW("ViewImpl::ExecuteScript symbol missing; native Settings values will not be synchronized");
    }

    OSMIUM_LOGI("LoadURLImpl hook result: target=%p rc=%d original=%p installed=%d",
                addrLoad, rc, reinterpret_cast<void*>(g_origLoadURLImpl),
                static_cast<int>(g_installed));

    if (!g_installed) {
        g_addInitial = nullptr;
        g_registerForEvent = nullptr;
        g_isReadyForBindings = nullptr;
        g_originalIsReadyForBindings = nullptr;
        g_origAdvance = nullptr;
        g_executeScript = nullptr;
        g_readyHookInstalled = false;
        g_nativeStateAck.store(false, std::memory_order_release);
        g_nativeStateDispatchAttempts.store(0, std::memory_order_release);
        g_settingsAdvanceFrames.store(0, std::memory_order_release);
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
