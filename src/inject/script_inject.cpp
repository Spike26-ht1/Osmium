#include "script_inject.h"
#include "osmium_inject_payload.h"
#include <pl/legacy/LegacyHook.h>
#include <dlfcn.h>
#include <cstring>
#include "../platform/storage.h"
#include <atomic>
#include <cstdio>

// Usa a declaração e a prioridade oficiais do Preloader fixado no workflow.

namespace osmium::inject {
namespace {
// Assinaturas de membro: o ponteiro 'this' é o primeiro argumento (ABI Itanium).
// ASSUNÇÃO: LoadURL e AddInitialScript retornam void. Confirmar por disassembly antes do release.
using LoadURLFn = void (*)(void* self, const char* url);
using AddInitialScriptFn = void (*)(void* self, const char* script);

constexpr const char* kLoadURL = "_ZN6cohtml8ViewImpl7LoadURLEPKc";
constexpr const char* kAddInitialScript = "_ZN6cohtml8ViewImpl16AddInitialScriptEPKc";

LoadURLFn g_origLoadURL = nullptr;
AddInitialScriptFn g_addInitial = nullptr;
bool g_installed = false;
std::atomic<bool> g_loggedFirstInject{false};

void detourLoadURL(void* self, const char* url) {
    // Só instrumenta a UI hbui (Settings etc.). Outras views seguem intactas.
    if (g_addInitial && url && std::strstr(url, "hbui") != nullptr) {
        g_addInitial(self, kPayload);
        // Log de lifecycle: apenas a primeira injeção da sessão (sem spam por navegação).
        if (!g_loggedFirstInject.exchange(true)) {
            osmium::android::log_info("inject: hbui view received osmium payload");
        }
    }
    g_origLoadURL(self, url);
}
}  // namespace

bool install(void* pl_hook_fn) {
    if (g_installed) return true;
    osmium::android::log_info("inject: install begin");
    auto hook = reinterpret_cast<decltype(&pl_hook)>(pl_hook_fn);
    if (!hook) {
        osmium::android::log_warn("inject: refused: pl_hook unavailable");
        return false;
    }
    void* lib = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
    if (!lib) {
        osmium::android::log_warn("inject: refused: libminecraftpe.so not loaded");
        return false;
    }
    void* addrLoad = dlsym(lib, kLoadURL);
    void* addrAdd = dlsym(lib, kAddInitialScript);
    char msg[256];
    std::snprintf(msg, sizeof(msg), "inject: symbols LoadURL=%p AddInitialScript=%p",
                  addrLoad, addrAdd);
    osmium::android::log_info(msg);
    if (!addrLoad || !addrAdd) {
        osmium::android::log_warn("inject: refused: required symbol not exported");
        return false;
    }
    g_addInitial = reinterpret_cast<AddInitialScriptFn>(addrAdd);
    int rc = hook(addrLoad, reinterpret_cast<void*>(&detourLoadURL),
                  reinterpret_cast<void**>(&g_origLoadURL), PL_HOOK_PRIORITY_NORMAL);
    g_installed = (rc == 0 && g_origLoadURL != nullptr);
    std::snprintf(msg, sizeof(msg), "inject: LoadURL hook rc=%d original=%p installed=%d",
                  rc, reinterpret_cast<void*>(g_origLoadURL), int(g_installed));
    osmium::android::log_info(msg);
    if (!g_installed) osmium::android::log_warn("inject: hook not installed; game unchanged");
    return g_installed;
}

void remove() {
    g_installed = false;
    osmium::android::log_info("inject: removed");
}
}  // namespace osmium::inject
