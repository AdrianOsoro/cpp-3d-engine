// tools/card_clock.cpp between a program and a card whose clock the test moves on: it reckons with the tick that the card names, and a picture has all
// parts up to its hand-in, also those after the light has become colours. The old sum, by which engine/baseline was measured, with its tick of 10 nanoseconds, is still there under its old name.
#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "engine/tests/check.hpp"

namespace {

using Function = void (*)();
using Find = Function (*)(void*, const char*);
struct Label {
    std::int32_t type = 0;
    const void* next = nullptr;
    const char* name = nullptr;
    float colour[4]{};
};

void* library(const char* path) {
    void* const out = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    CHECK(out != nullptr);
    return out;
}

constexpr int kPictures = 3000;
constexpr std::uint64_t kMeshes = 40'000, kWorld = 400'000, kColours = 80'000, kLarger = 120'000, kScreen = 20'000;
std::uint64_t letters(int picture) { return std::uint64_t{20'000} * (1 + static_cast<std::uint64_t>(picture % 3)); }

// What a program does that draws so many pictures.
void play(const char* vulkan_file, const char* clock_file) {
    void *const vulkan = library(vulkan_file), *const clock = library(clock_file);
    const auto pass = reinterpret_cast<void (*)(std::uint64_t)>(dlsym(vulkan, "fake_ticks_pass"));
    const auto find = reinterpret_cast<Find>(dlsym(clock, "vkGetInstanceProcAddr"));
    int card = 0, commands = 0, queue = 0;
    void* device = nullptr;
    CHECK(reinterpret_cast<std::int32_t (*)(void*, const void*, const void*, void**)>(find(&card, "vkCreateDevice"))(&card, nullptr, nullptr, &device) == 0);
    const auto find_for_device = reinterpret_cast<Find>(find(&card, "vkGetDeviceProcAddr"));
    const auto begin = reinterpret_cast<void (*)(void*, const Label*)>(find_for_device(device, "vkCmdBeginDebugUtilsLabelEXT"));
    const auto end = reinterpret_cast<void (*)(void*)>(find_for_device(device, "vkCmdEndDebugUtilsLabelEXT"));
    const auto submit = reinterpret_cast<std::int32_t (*)(void*, std::uint32_t, const void*, std::uint64_t)>(find_for_device(device, "vkQueueSubmit"));
    const auto part = [&](const char* name, std::uint64_t ticks) {
        Label label;
        label.name = name;
        begin(&commands, &label);
        pass(ticks);
        end(&commands);
        pass(7);  // between two parts, and in none
    };
    const auto hand_in = [&] { CHECK(submit(&queue, 1, nullptr, 0) == 0); };

    for (int i = 0; i < kPictures; ++i) {
        part("send meshes", kMeshes);
        hand_in();
        part("world", kWorld);
        part("light to colours", kColours);
        part("FSR 1: enlarge", kLarger);
        part("menu and letters", letters(i));
        hand_in();
        part("to the screen", kScreen);
        hand_in();
    }
}

}  // namespace

int main(int argc, char** argv) {
    CHECK(argc == 3);
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("engine_card_clock_test_" + std::to_string(getpid()));
    std::filesystem::create_directories(folder);
    const std::filesystem::path sums = folder / "sums", said = folder / "said";
    setenv("CARD_CLOCK_PICTURES", sums.c_str(), 1);
    // In a process of its own: the clock reports when it ends, and with the sanitizers a library may stay until the very end.
    const pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        CHECK(std::freopen(said.c_str(), "w", stdout) != nullptr);
        play(argv[1], argv[2]);
        return 0;
    }
    int how = -1;
    CHECK(waitpid(child, &how, 0) == child && how == 0);

    const auto milliseconds = [](std::uint64_t ticks, double nanoseconds_a_tick) { return static_cast<double>(ticks) * nanoseconds_a_tick / 1e6; };
    std::ifstream file(sums);
    int lines = 0;
    for (double old = 0, whole = 0; file >> old >> whole; ++lines) {
        const std::uint64_t before = lines == 0 ? 0 : kScreen, left_over = lines == 0 ? 0 : kLarger + letters(lines - 1) + kScreen;
        CHECK(std::abs(old - milliseconds(left_over + kMeshes + kWorld + kColours, 10)) < 1e-3);
        CHECK(std::abs(whole - milliseconds(before + kMeshes + kWorld + kColours + kLarger + letters(lines), 25)) < 1e-3);
    }
    CHECK(file.eof() && lines > 2000);
    std::ifstream report(said);
    const std::string words{std::istreambuf_iterator<char>(report), {}};
    CHECK(words.contains("a whole picture ") && words.contains("a picture until hand-in ") && words.contains("menu and letters "));
    std::filesystem::remove_all(folder);
}
