#include "engine/card/checks.hpp"

#ifdef ENGINE_DEBUG

#include <SDL3/SDL_vulkan.h>
#include <dlfcn.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <print>
#include <string_view>
#include <vector>

namespace engine {
namespace {

// The two things needed from Vulkan's headers, which are not here otherwise.
struct LayerProperties {
    char name[256];
    std::uint32_t version, own_version;
    char description[256];
};
using ListLayers = std::int32_t (*)(std::uint32_t*, LayerProperties*);

bool vulkan_knows_them() {
    if (!SDL_Vulkan_LoadLibrary(nullptr)) {
        return false;
    }
    using Function = void (*)();
    using Find = Function (*)(VkInstance, const char*);
    const auto find = reinterpret_cast<Find>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    const auto list = find == nullptr ? nullptr : reinterpret_cast<ListLayers>(find(nullptr, "vkEnumerateInstanceLayerProperties"));
    bool found = false;
    if (list != nullptr) {
        std::uint32_t count = 0;
        list(&count, nullptr);
        std::vector<LayerProperties> layers(count);
        list(&count, layers.data());
        found = std::ranges::any_of(layers, [](const LayerProperties& layer) { return std::string_view(layer.name) == "VK_LAYER_KHRONOS_validation"; });
    }
    SDL_Vulkan_UnloadLibrary();
    return found;
}

}  // namespace

bool find_checks() {
#ifdef ENGINE_CHECKS_DESCRIBED
    // Libraries that are already loaded are found by name, wherever they lie.
    for (const char* needed : {ENGINE_CHECKS_NEED "/libVulkanLayerSettings.so", ENGINE_CHECKS_NEED "/libVulkanSafeStruct.so"}) {
        if (dlopen(needed, RTLD_NOW | RTLD_LOCAL) == nullptr) {
            std::println(stderr, "Vulkan's checks: {}", dlerror());
        }
    }
    setenv("VK_ADD_LAYER_PATH", ENGINE_CHECKS_DESCRIBED, 0);
#endif
    const bool found = vulkan_knows_them();
    if (!found) {
        std::println(stderr, "a debug build, but without Vulkan's checks: scripts/get-engine-packages.sh --checks fetches them");
    }
    return true;  // SDL has checks of its own
}

}  // namespace engine

#else

bool engine::find_checks() { return false; }

#endif
