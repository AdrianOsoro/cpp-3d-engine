// A library that stands between SDL and Vulkan and writes down which names Vulkan is told. It changes nothing: every call goes
// on to the real one. SDL is pointed at it by the environment, SDL_VULKAN_LIBRARY; see names_arrive.cmake.
#include <dlfcn.h>

#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {

// The few things needed from Vulkan's headers, which are not here.
struct ObjectName {
    std::int32_t type;
    const void* next;
    std::int32_t kind;
    std::uint64_t object;
    const char* name;
};
struct Label {
    std::int32_t type;
    const void* next;
    const char* name;
    float colour[4];
};
using Function = void (*)();
using Find = Function (*)(void*, const char*);
using SetName = std::int32_t (*)(void*, const ObjectName*);
using Begin = void (*)(void*, const Label*);

Find find_for_device = nullptr;
SetName set_name = nullptr;
Begin begin = nullptr;

std::int32_t hear_name(void* device, const ObjectName* said) {
    const char* const kind = said->kind == 9 ? "buffer" : said->kind == 10 ? "texture" : said->kind == 15 ? "shader" : said->kind == 19 ? "pipeline" : said->kind == 21 ? "sampler" : "other";
    std::printf("heard %s: %s\n", kind, said->name == nullptr ? "" : said->name);
    return set_name(device, said);
}
void hear_label(void* commands, const Label* said) {
    std::printf("heard pass: %s\n", said->name);
    begin(commands, said);
}

Function heard(std::string_view name, Function real);
Function device_function(void* device, const char* name) { return heard(name, find_for_device(device, name)); }

Function heard(std::string_view name, Function real) {
    if (real == nullptr) {
        return nullptr;
    }
    if (name == "vkGetDeviceProcAddr") {
        find_for_device = reinterpret_cast<Find>(real);
        return reinterpret_cast<Function>(device_function);
    }
    if (name == "vkSetDebugUtilsObjectNameEXT") {
        set_name = reinterpret_cast<SetName>(real);
        return reinterpret_cast<Function>(hear_name);
    }
    if (name == "vkCmdBeginDebugUtilsLabelEXT") {
        begin = reinterpret_cast<Begin>(real);
        return reinterpret_cast<Function>(hear_label);
    }
    return real;
}

}  // namespace

extern "C" [[gnu::visibility("default")]] Function vkGetInstanceProcAddr(void* instance, const char* name) {
    static void* const vulkan = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    static const Find real = vulkan == nullptr ? nullptr : reinterpret_cast<Find>(dlsym(vulkan, "vkGetInstanceProcAddr"));
    return real == nullptr ? nullptr : heard(name, real(instance, name));
}
