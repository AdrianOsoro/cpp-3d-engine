// Of Vulkan only what tools/card_clock.cpp asks for. The clock of this card stands still until the test moves it on, and a tick of it lasts 25 nanoseconds.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace {

std::uint64_t now = 1000;
std::array<std::uint64_t, 1 << 16> written{};

using Function = void (*)();
template <typename Real>
Function plain(Real* real) { return reinterpret_cast<Function>(real); }

void tell_properties(void*, std::byte* to) {
    constexpr std::size_t kTimestampPeriod = 720;  // in VkPhysicalDeviceProperties: limits.timestampPeriod
    const float nanoseconds = 25;
    std::memcpy(to + kTimestampPeriod, &nanoseconds, sizeof(nanoseconds));
}
std::int32_t create_device(void*, const void*, const void*, void** device) {
    *device = &now;
    return 0;
}
std::int32_t create_pool(void*, const void*, const void*, std::uint64_t* pool) {
    *pool = 1;
    return 0;
}
void write(void*, std::uint32_t, std::uint64_t, std::uint32_t at) { written[at] = now; }
std::int32_t results(void*, std::uint64_t, std::uint32_t first, std::uint32_t count, std::size_t, void* to, std::uint64_t, std::uint32_t) {
    std::memcpy(to, &written[first], count * sizeof(written[0]));
    return 0;
}
void reset(void*, std::uint64_t, std::uint32_t, std::uint32_t) {}
void begin(void*, const void*) {}
void end(void*) {}
std::int32_t submit(void*, std::uint32_t, const void*, std::uint64_t) { return 0; }

Function of_device(void*, const char* name) {
    const std::string_view wanted = name;
    return wanted == "vkCreateQueryPool" ? plain(create_pool)
         : wanted == "vkCmdResetQueryPool" ? plain(reset)
         : wanted == "vkCmdWriteTimestamp" ? plain(write)
         : wanted == "vkGetQueryPoolResults" ? plain(results)
         : wanted == "vkCmdBeginDebugUtilsLabelEXT" ? plain(begin)
         : wanted == "vkCmdEndDebugUtilsLabelEXT" ? plain(end)
         : wanted == "vkQueueSubmit" ? plain(submit)
                                     : nullptr;
}

}  // namespace

extern "C" [[gnu::visibility("default")]] Function vkGetInstanceProcAddr(void*, const char* name) {
    const std::string_view wanted = name;
    return wanted == "vkCreateDevice" ? plain(create_device) : wanted == "vkGetPhysicalDeviceProperties" ? plain(tell_properties) : wanted == "vkGetDeviceProcAddr" ? plain(of_device) : nullptr;
}
extern "C" [[gnu::visibility("default")]] void fake_ticks_pass(std::uint64_t ticks) { now += ticks; }
