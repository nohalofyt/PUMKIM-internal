#include "il2cpp_resolver.hpp"
#include "offsets.hpp"
#include "../util/logger.hpp"
#include "../util/memory.hpp"
#include "../util/safe_call.hpp"
#include <mutex>
#include <atomic>

namespace pumkim::il2cpp {

static Api g_api;
static thread_local bool t_attached = false;
static std::mutex g_initMutex;
static std::atomic<bool> g_initTried{false};

Api& Get() { return g_api; }

template<typename T>
static T ResolveExport(HMODULE mod, const char* name) {
    auto p = GetProcAddress(mod, name);
    return reinterpret_cast<T>(p);
}

bool Init() {
    if (g_api.ready.load(std::memory_order_acquire)) return true;

    std::lock_guard<std::mutex> lk(g_initMutex);
    if (g_api.ready.load(std::memory_order_acquire)) return true;
    if (g_initTried.load() && !g_api.gameAssembly) return false;

    g_initTried.store(true);

    g_api.gameAssembly = GetModuleHandleW(L"GameAssembly.dll");
    if (!g_api.gameAssembly) {
        static bool logged = false;
        if (!logged) { log::Error("GameAssembly.dll nao encontrada."); logged = true; }
        return false;
    }

    g_api.domain_get = ResolveExport<fn_il2cpp_domain_get>(g_api.gameAssembly, "il2cpp_domain_get");
    g_api.domain_assembly_open = ResolveExport<fn_il2cpp_domain_assembly_open>(g_api.gameAssembly, "il2cpp_domain_assembly_open");
    g_api.assembly_get_image = ResolveExport<fn_il2cpp_assembly_get_image>(g_api.gameAssembly, "il2cpp_assembly_get_image");
    g_api.class_from_name = ResolveExport<fn_il2cpp_class_from_name>(g_api.gameAssembly, "il2cpp_class_from_name");
    g_api.class_get_method_from_name = ResolveExport<fn_il2cpp_class_get_method_from_name>(g_api.gameAssembly, "il2cpp_class_get_method_from_name");
    g_api.class_get_field_from_name = ResolveExport<fn_il2cpp_class_get_field_from_name>(g_api.gameAssembly, "il2cpp_class_get_field_from_name");
    g_api.field_static_get_value = ResolveExport<fn_il2cpp_field_static_get_value>(g_api.gameAssembly, "il2cpp_field_static_get_value");
    g_api.field_get_offset = ResolveExport<fn_il2cpp_field_get_offset>(g_api.gameAssembly, "il2cpp_field_get_offset");
    g_api.thread_attach = ResolveExport<fn_il2cpp_thread_attach>(g_api.gameAssembly, "il2cpp_thread_attach");
    g_api.runtime_class_init = ResolveExport<fn_il2cpp_runtime_class_init>(g_api.gameAssembly, "il2cpp_runtime_class_init");
    g_api.class_get_type = ResolveExport<fn_il2cpp_class_get_type>(g_api.gameAssembly, "il2cpp_class_get_type");
    g_api.type_get_object = ResolveExport<fn_il2cpp_type_get_object>(g_api.gameAssembly, "il2cpp_type_get_object");

    if (!g_api.domain_get || !g_api.class_from_name || !g_api.class_get_field_from_name || !g_api.field_static_get_value) {
        log::Error("Exports IL2CPP essenciais ausentes.");
        return false;
    }

    g_api.domain = pumkim::safe::Run([&]() -> Il2CppDomain* {
        return g_api.domain_get();
    }, static_cast<Il2CppDomain*>(nullptr));
    if (!g_api.domain) {
        log::Error("il2cpp_domain_get retornou null.");
        return false;
    }

    AttachCurrentThread();

    // Assembly-CSharp image
    if (g_api.domain_assembly_open && g_api.assembly_get_image) {
        Il2CppAssembly* ass = pumkim::safe::Run([&]() -> Il2CppAssembly* {
            return g_api.domain_assembly_open(g_api.domain, "Assembly-CSharp");
        }, static_cast<Il2CppAssembly*>(nullptr));
        if (ass) {
            g_api.assemblyCSharpImage = pumkim::safe::Run([&]() -> Il2CppImage* {
                return g_api.assembly_get_image(ass);
            }, static_cast<Il2CppImage*>(nullptr));
        }
    }

    const bool ok = (g_api.assemblyCSharpImage != nullptr);
    g_api.ready.store(ok, std::memory_order_release);
    if (!ok) {
        log::Error("Nao foi possivel obter image Assembly-CSharp.");
    } else {
        log::Info("IL2CPP pronto. GameAssembly=0x%p", g_api.gameAssembly);
    }
    return ok;
}

bool AttachCurrentThread() {
    if (!g_api.thread_attach || !g_api.domain) return false;
    if (t_attached) return true;
    const bool ok = pumkim::safe::Run([&]() {
        g_api.thread_attach(g_api.domain);
    });
    if (ok) t_attached = true;
    return ok;
}

Il2CppClass* FindClass(const char* namespaze, const char* name) {
    if (!g_api.ready.load(std::memory_order_acquire) || !g_api.class_from_name || !g_api.assemblyCSharpImage) return nullptr;
    AttachCurrentThread();
    return pumkim::safe::Run([&]() -> Il2CppClass* {
        return g_api.class_from_name(g_api.assemblyCSharpImage, namespaze, name);
    }, static_cast<Il2CppClass*>(nullptr));
}

uintptr_t GetStaticFieldValue(Il2CppClass* klass, const char* fieldName) {
    if (!g_api.ready.load(std::memory_order_acquire) || !klass || !g_api.class_get_field_from_name || !g_api.field_static_get_value) return 0;
    AttachCurrentThread();
    return pumkim::safe::Run([&]() -> uintptr_t {
        if (g_api.runtime_class_init) g_api.runtime_class_init(klass);
        FieldInfo* field = g_api.class_get_field_from_name(klass, fieldName);
        if (!field) return 0;
        uintptr_t value = 0;
        g_api.field_static_get_value(field, &value);
        return value;
    }, uintptr_t{0});
}

uintptr_t GetStaticFieldValue(const char* namespaze, const char* className, const char* fieldName) {
    Il2CppClass* k = FindClass(namespaze, className);
    if (!k) return 0;
    return GetStaticFieldValue(k, fieldName);
}

uintptr_t GetGameAssemblyBase() {
    return reinterpret_cast<uintptr_t>(g_api.gameAssembly);
}

} // namespace pumkim::il2cpp
