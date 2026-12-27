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
// ASSUNÇÃO: LoadURLImpl e AddInitialScript retornam void. O thunk LoadURL observado no binário 26.71 é um tail-branch de 8 bytes; o corpo LoadURLImpl tem 2560 bytes. A ABI de retorno ainda requer validação em runtime/disassembly.
using LoadURLImplFn = void (*)(void* self, const char* url, bool forceReload);
using AddInitialScriptFn = void (*)(void* self, const char* script);

constexpr const char* kLoadURLImpl = "_ZN6cohtml8ViewImpl11LoadURLImplEPKcb";
constexpr const char* kAddInitialScript = "_ZN6cohtml8ViewImpl16AddInitialScriptEPKc";

LoadURLImplFn g_origLoadURLImpl = nullptr;
AddInitialScriptFn g_addInitial = nullptr;
bool g_installed = false;
std::atomic<bool> g_loggedFirstInject{false};

void detourLoadURLImpl(void* self, const char* url, bool forceReload) {
    // Só instrumenta a UI hbui (Settings etc.). Outras views seguem intactas.
    if (g_addInitial && url && std::strstr(url, "hbui") != nullptr) {
        g_addInitial(self, kPayload);
        // Registrar a URL real ajuda a identificar qual view hbui recebe o script.
        if (!g_loggedFirstInject.exchange(true)) {
            char msg[320];
            std::snprintf(msg, sizeof(msg), "inject: payload queued for hbui URL=%.240s", url);
            osmium::android::log_info(msg);
        }
    }
    g_origLoadURLImpl(self, url, forceReload);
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
    void* addrLoad = dlsym(lib, kLoadURLImpl);
    void* addrAdd = dlsym(lib, kAddInitialScript);
    char msg[256];
    std::snprintf(msg, sizeof(msg), "inject: symbols LoadURLImpl=%p AddInitialScript=%p",
                  addrLoad, addrAdd);
    osmium::android::log_info(msg);
    if (!addrLoad || !addrAdd) {
        osmium::android::log_warn("inject: refused: required symbol not exported");
        return false;
    }
    g_addInitial = reinterpret_cast<AddInitialScriptFn>(addrAdd);
    int rc = hook(addrLoad, reinterpret_cast<void*>(&detourLoadURLImpl),
                  reinterpret_cast<void**>(&g_origLoadURLImpl), PL_HOOK_PRIORITY_NORMAL);
    g_installed = (rc == 0 && g_origLoadURLImpl != nullptr);
    std::snprintf(msg, sizeof(msg), "inject: LoadURLImpl hook rc=%d original=%p installed=%d",
                  rc, reinterpret_cast<void*>(g_origLoadURLImpl), int(g_installed));
    osmium::android::log_info(msg);
    if (!g_installed) osmium::android::log_warn("inject: hook not installed; game unchanged");
    return g_installed;
}

void remove() {
    g_installed = false;
    osmium::android::log_info("inject: removed");
}
}  // namespace osmium::inject
