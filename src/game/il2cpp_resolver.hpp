#pragma once
#include <cstdint>
#include <string>
#include <atomic>
#include <Windows.h>

namespace pumkim::il2cpp {

struct Il2CppClass;
struct Il2CppDomain;
struct Il2CppThread;
struct Il2CppImage;
struct Il2CppAssembly;
struct MethodInfo;
struct FieldInfo;
struct Il2CppType;
struct Il2CppObject;

using fn_il2cpp_domain_get = Il2CppDomain* (*)();
using fn_il2cpp_domain_assembly_open = Il2CppAssembly* (*)(Il2CppDomain* domain, const char* name);
using fn_il2cpp_assembly_get_image = Il2CppImage* (*)(Il2CppAssembly* assembly);
using fn_il2cpp_class_from_name = Il2CppClass* (*)(Il2CppImage* image, const char* namespaze, const char* name);
using fn_il2cpp_class_get_method_from_name = MethodInfo* (*)(Il2CppClass* klass, const char* name, int argsCount);
using fn_il2cpp_class_get_field_from_name = FieldInfo* (*)(Il2CppClass* klass, const char* name);
using fn_il2cpp_field_static_get_value = void (*)(FieldInfo* field, void* value);
using fn_il2cpp_field_get_offset = size_t (*)(FieldInfo* field);
using fn_il2cpp_thread_attach = Il2CppThread* (*)(Il2CppDomain* domain);
using fn_il2cpp_runtime_class_init = void (*)(Il2CppClass* klass);
using fn_il2cpp_class_get_type = const Il2CppType* (*)(Il2CppClass* klass);
using fn_il2cpp_type_get_object = Il2CppObject* (*)(const Il2CppType* type);

struct Api {
    fn_il2cpp_domain_get domain_get{};
    fn_il2cpp_domain_assembly_open domain_assembly_open{};
    fn_il2cpp_assembly_get_image assembly_get_image{};
    fn_il2cpp_class_from_name class_from_name{};
    fn_il2cpp_class_get_method_from_name class_get_method_from_name{};
    fn_il2cpp_class_get_field_from_name class_get_field_from_name{};
    fn_il2cpp_field_static_get_value field_static_get_value{};
    fn_il2cpp_field_get_offset field_get_offset{};
    fn_il2cpp_thread_attach thread_attach{};
    fn_il2cpp_runtime_class_init runtime_class_init{};
    fn_il2cpp_class_get_type class_get_type{};
    fn_il2cpp_type_get_object type_get_object{};

    HMODULE gameAssembly{nullptr};
    Il2CppDomain* domain{nullptr};
    Il2CppImage* assemblyCSharpImage{nullptr}; // Assembly-CSharp
    std::atomic<bool> ready{false};
};

Api& Get();
bool Init();
bool AttachCurrentThread();

Il2CppClass* FindClass(const char* namespaze, const char* name);
uintptr_t GetStaticFieldValue(Il2CppClass* klass, const char* fieldName);
uintptr_t GetStaticFieldValue(const char* namespaze, const char* className, const char* fieldName);

uintptr_t GetGameAssemblyBase();

} // namespace pumkim::il2cpp
