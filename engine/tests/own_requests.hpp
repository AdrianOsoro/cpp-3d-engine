// Who asked the heap while something was drawn: us, or the graphics card's driver.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <print>
#include <string_view>

#include "engine/measure/heap_places.hpp"

namespace engine {

// How often the heap was asked by anything but the driver, SDL and Vulkan's checks; says on the terminal by whom. With a sanitizer
// malloc() is counted as well, and with it what those do for themselves. No one here can change that. Whatever a function of ours asks for
// has that function's name in front.
inline std::uint64_t own_requests(const heap::Record& record) {
    constexpr std::array<std::string_view, 5> kOthers{"[libvulkan_", "[libdrm_amdgpu.", "[libVkLayer_", "[libVulkanSafeStruct.", "[libSDL3."};
    std::uint64_t asked = 0;
    for (const heap::Place& place : record.places()) {
        const bool others = !place.functions.empty() && std::ranges::any_of(kOthers, [&](std::string_view library) { return place.functions.front().starts_with(library); });
        if (!others) {
            asked += place.asked;
            std::println("the heap was asked {} times by {}", place.asked, place.functions);
        }
    }
    return asked;
}

}  // namespace engine
