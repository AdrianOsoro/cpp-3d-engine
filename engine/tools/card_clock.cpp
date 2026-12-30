// How long each part of a picture takes on the graphics card, by the card's own clock. SDL offers no such thing, so this library
// stands between SDL and Vulkan, as tests/names_heard.cpp does: where SDL tells Vulkan the name of a pass, it has the card write down
// the time. At the end it prints for each name how often it ran, the median, what 99 of 100 stay under and the longest. No picture changes.
// "a whole picture" is the sum of all parts up to "light to colours"; CARD_CLOCK_PICTURES names a file for these sums, one to a line, so
// that two runs of the same walk can be compared picture by picture.
//   SDL_VULKAN_LIBRARY=build/engine/libengine_card_clock.so build/engine/engine_card_look ...
// The program has to open the card as careful, or SDL passes on no names. The times are those of one part after another; where the
// card works on two at once, the second gets only what it takes longer.
#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <numeric>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// The few things needed from Vulkan's headers, which are not here.
using Handle = void*;
struct PoolInfo {
    std::int32_t type = 11;
    const void* next = nullptr;
    std::uint32_t flags = 0;
    std::int32_t kind = 2;  // times
    std::uint32_t count = 0, statistics = 0;
};
struct Label {
    std::int32_t type;
    const void* next;
    const char* name;
    float colour[4];
};
constexpr std::uint32_t kAllDone = 0x2000, k64Bits = 1;  // when everything before is finished; how the answer is given
using Function = void (*)();
using Find = Function (*)(Handle, const char*);
using Begin = void (*)(Handle, const Label*);
using End = void (*)(Handle);
using CreatePool = std::int32_t (*)(Handle, const PoolInfo*, const void*, std::uint64_t*);
using Reset = void (*)(Handle, std::uint64_t, std::uint32_t, std::uint32_t);
using Write = void (*)(Handle, std::uint32_t, std::uint64_t, std::uint32_t);
using Results = std::int32_t (*)(Handle, std::uint64_t, std::uint32_t, std::uint32_t, std::size_t, void*, std::uint64_t, std::uint32_t);

constexpr std::uint32_t kInside = 16;    // questions for each outer part and what lies within it, two for each name
constexpr std::uint32_t kKept = 2048;    // outer parts before their places are used again: far more than the card has under way
constexpr double kNanosecondsATick = 10;  // of AMD's cards since 2015; for others see VkPhysicalDeviceLimits::timestampPeriod

struct Part {
    std::string name;
    std::uint32_t first = 0;
    bool waiting = false;
};

Handle device = nullptr;
std::uint64_t pool = 0;
std::array<Part, std::size_t{kKept} * kInside / 2> parts;
std::uint32_t block = 0, used = 0;
std::vector<std::uint32_t> open;
std::map<std::string, std::vector<double>> times;
std::vector<double> pictures;
double picture = 0;  // so far

Find find_for_device = nullptr;
Begin begin = nullptr;
End end = nullptr;

template <typename Wanted>
Wanted of_device(const char* name) {
    return reinterpret_cast<Wanted>(find_for_device(device, name));
}

// `outer`: it does not lie within another part, whose time holds this one's already.
void take(Part& part, bool outer) {
    static const auto results = of_device<Results>("vkGetQueryPoolResults");
    std::array<std::uint64_t, 2> ticks{};
    if (part.waiting && results(device, pool, part.first, 2, sizeof(ticks), ticks.data(), sizeof(ticks[0]), k64Bits) == 0) {
        const double took = static_cast<double>(ticks[1] - ticks[0]) * kNanosecondsATick / 1e6;
        times[part.name].push_back(took);
        picture += outer ? took : 0;
        if (part.name == "light to colours") {
            pictures.push_back(std::exchange(picture, 0));
        }
    }
    part.waiting = false;
}

void begins(Handle commands, const Label* label) {
    begin(commands, label);
    static const auto reset = of_device<Reset>("vkCmdResetQueryPool");
    static const auto write = of_device<Write>("vkCmdWriteTimestamp");
    if (pool == 0) {
        PoolInfo info;
        info.count = kKept * kInside;
        of_device<CreatePool>("vkCreateQueryPool")(device, &info, nullptr, &pool);
    }
    if (open.empty()) {  // only here, since within a render pass nothing may be reset
        block = (block + 1) % kKept;
        used = 0;
        for (std::uint32_t i = 0; i < kInside / 2; ++i) {
            take(parts[block * kInside / 2 + i], i == 0);
        }
        reset(commands, pool, block * kInside, kInside);
    }
    const std::uint32_t which = used < kInside / 2 ? block * kInside / 2 + used++ : UINT32_MAX;
    open.push_back(which);
    if (which != UINT32_MAX) {
        parts[which] = {label->name, which * 2, true};
        write(commands, kAllDone, pool, which * 2);
    }
}

void ends(Handle commands) {
    static const auto write = of_device<Write>("vkCmdWriteTimestamp");
    if (!open.empty()) {
        if (open.back() != UINT32_MAX) {
            write(commands, kAllDone, pool, open.back() * 2 + 1);
        }
        open.pop_back();
    }
    end(commands);
}

struct Report {
    ~Report() {
        if (const char* const path = std::getenv("CARD_CLOCK_PICTURES")) {
            if (std::FILE* const file = std::fopen(path, "w")) {
                std::ranges::for_each(pictures, [&](double took) { std::fprintf(file, "%.4f\n", took); });
                std::fclose(file);
            }
        }
        if (!pictures.empty()) {
            times["a whole picture"] = pictures;
        }
        for (auto& [name, list] : times) {
            std::ranges::sort(list);
            std::printf("card clock  %-28s %6zu times, %7.3f ms, 99 %% under %7.3f, the longest %7.3f, together %8.1f\n", name.c_str(), list.size(), list[list.size() / 2], list[list.size() * 99 / 100], list.back(),
                        std::accumulate(list.begin(), list.end(), 0.0));
        }
    }
} report;

Function heard(std::string_view name, Function real);
Function device_function(Handle of, const char* name) {
    device = of;
    return heard(name, find_for_device(of, name));
}

Function heard(std::string_view name, Function real) {
    if (real == nullptr) {
        return nullptr;
    }
    if (name == "vkGetDeviceProcAddr") {
        find_for_device = reinterpret_cast<Find>(real);
        return reinterpret_cast<Function>(device_function);
    }
    if (name == "vkCmdBeginDebugUtilsLabelEXT") {
        begin = reinterpret_cast<Begin>(real);
        return reinterpret_cast<Function>(begins);
    }
    if (name == "vkCmdEndDebugUtilsLabelEXT") {
        end = reinterpret_cast<End>(real);
        return reinterpret_cast<Function>(ends);
    }
    return real;
}

}  // namespace

extern "C" [[gnu::visibility("default")]] Function vkGetInstanceProcAddr(Handle instance, const char* name) {
    static void* const vulkan = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    static const auto real = vulkan == nullptr ? nullptr : reinterpret_cast<Find>(dlsym(vulkan, "vkGetInstanceProcAddr"));
    return real == nullptr ? nullptr : heard(name, real(instance, name));
}
