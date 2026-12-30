// Whole small games through run(), with the real graphics card and a window on SDL's invisible desktop: what is drawn, what the
// program returns, and what is saved when something throws.
#include "engine/app/run.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/base/quietly.hpp"
#include "engine/change/world_save.hpp"
#include "engine/measure/heap_places.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / ("engine_run_test_" + std::to_string(getpid()));

AppRules hidden(std::string title) { return {.title = std::move(title), .width = 320, .height = 200, .desktop = Desktop::none, .step_each_picture = true}; }

// Counts its steps in a world that it saves when it ends, whatever the reason.
class Counting final : public Game {
public:
    Counting(Host& host, const std::filesystem::path& folder, std::string throws_in, bool broken_save = false) : host_(host), save_(folder, 32), throws_in_(std::move(throws_in)), broken_save_(broken_save) {
        keep_driver_loaded();
        fail("constructor");
    }
    ~Counting() override {
        quietly("saving", [&] {
            if (broken_save_) {
                throw std::runtime_error("the disk is full");
            }
            save_.keep("steps", Bytes{steps_});
            if (const std::string problem = save_.save(); !problem.empty()) {
                throw std::runtime_error(problem);
            }
        });
    }
    void step(const Actions&) override {
        if (++steps_ == 5) {
            fail("step");
        }
    }
    void draw(Picture&, double) override {
        if (steps_ == 5) {
            fail("draw");
            host_.leave(3);
        }
    }

private:
    void fail(std::string_view here) const {
        if (throws_in_ == here) {
            throw std::runtime_error("lost in " + throws_in_);
        }
    }
    Host& host_;
    WorldSave save_;
    std::string throws_in_;
    bool broken_save_;
    std::uint8_t steps_ = 0;
};

std::optional<Bytes> saved_in(const std::filesystem::path& folder) { return std::filesystem::exists(folder) ? WorldSave(folder, 32).kept("steps") : std::nullopt; }

// False if there is no card.
bool test_trouble() {
    for (const std::string where : {"nowhere", "step", "draw", "constructor"}) {
        const std::filesystem::path folder = kFolder / where;
        AppRules rules = hidden("trouble");
        rules.traces = folder / "traces";
        const int code = run(rules, [&](Host& host) { return std::make_unique<Counting>(host, folder, where); });
        if (code == kNoCard) {
            return false;
        }
        CHECK(code == (where == "nowhere" ? 3 : kFailed));
        CHECK(std::filesystem::exists(folder / "traces/crash.json") == (where != "nowhere"));
        const std::optional<Bytes> saved = saved_in(folder);
        CHECK(where == "constructor" ? !saved : saved && *saved == Bytes{5});
    }
    // The saving fails as well: the first trouble is still told, and the program goes on to its end.
    // The log has both. And that no folder can be made for the traces keeps nobody from playing.
    std::ofstream(kFolder / "a_file") << "no folder can be made in here";
    AppRules rules = hidden("My Trouble");
    rules.traces = kFolder / "a_file/traces";
    rules.logs = kFolder / "logs";
    CHECK(run(rules, [&](Host& host) { return std::make_unique<Counting>(host, kFolder / "full", "step", true); }) == kFailed);
    CHECK(!saved_in(kFolder / "full"));
    const auto log = std::filesystem::directory_iterator(rules.logs);
    CHECK(log != std::filesystem::directory_iterator() && log->path().filename().string().starts_with("my_trouble"));
    std::ifstream file(log->path());
    const std::string told(std::istreambuf_iterator<char>(file), {});
    CHECK(told.contains("there will be none: no folder") && told.contains("saving: the disk is full") && told.contains("lost in step"));
    // Nor does a log that cannot be written.
    rules.logs = kFolder / "a_file/logs";
    CHECK(run(rules, [&](Host& host) { return std::make_unique<Counting>(host, kFolder / "no_log", "nowhere"); }) == 3);
    return true;
}

// Two boxes on the screen, some of the time.
class Boxes final : public Game {
public:
    Boxes(Host& host, bool& seen, std::uint64_t& asked) : host_(host), seen_(seen), asked_(asked) {}
    void frame(Actions&, const Frame&) override {
        ++frames_;
        if (frames_ == kWarm) {
            record_.emplace();
        } else if (frames_ == kLast) {
            for (const heap::Place& place : record_->places()) {
                // With a sanitizer malloc() is counted as well, and with it what the driver and its checks do for themselves. No one
                // here can change that. Whatever a function of ours asks for has that function's name in front.
                const bool others = !place.functions.empty() && std::ranges::any_of(kOthers, [&](std::string_view library) { return place.functions.front().starts_with(library); });
                if (!others) {
                    asked_ += place.asked;
                    std::println("the heap was asked {} times by {}", place.asked, place.functions);
                }
            }
            record_.reset();
        }
        if (frames_ == kLast) {
            host_.take_picture([&](int width, int height, std::span<const std::uint8_t> rgb) {
                const auto at = [&](int x, int y) {
                    const std::size_t i = 3 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x));
                    return std::array{rgb[i], rgb[i + 1], rgb[i + 2]};
                };
                CHECK(width == 320 && height == 200 && rgb.size() == 3 * 320 * 200);
                constexpr std::array<std::uint8_t, 3> kRed{255, 0, 0}, kBlue{0, 0, 255};
                CHECK(at(15, 15) == kRed && at(35, 15) == kBlue && at(25, 15) != kRed && at(25, 15) != kBlue);
                seen_ = true;
            });
            host_.leave();
        }
    }
    void step(const Actions&) override {}
    void draw(Picture& picture, double) override {
        CHECK(picture.width == 320 && picture.height == 200);
        picture.flat.box(10, 10, 10, 10, {255, 0, 0});
        picture.flat.box(30, 10, 10, 10, {0, 0, 255});
        picture.lines.line({0, 0, -5}, {1, 0, -5}, {0, 255, 0});
    }

private:
    static constexpr int kWarm = 60, kLast = 300;
    static constexpr std::array<std::string_view, 5> kOthers{"[libvulkan_", "[libdrm_amdgpu.", "[libVkLayer_", "[libVulkanSafeStruct.", "[libSDL3."};
    Host& host_;
    bool& seen_;
    std::uint64_t& asked_;
    std::optional<heap::Record> record_;  // so that the test says who it was
    int frames_ = 0;
};

void test_picture() {
    bool seen = false;
    std::uint64_t asked = 0;
    CHECK(run(hidden("boxes"), [&](Host& host) { return std::make_unique<Boxes>(host, seen, asked); }) == 0);
    std::println("240 frames alike asked the heap {} times", asked);
    CHECK(seen && asked == 0);
}

// A tool without a window leaves the same behind as a game, and needs no card.
void test_without_window() {
    const std::filesystem::path folder = kFolder / "tool";
    const AppRules rules{.title = "tool", .traces = folder / "traces", .logs = folder / "logs"};
    CHECK(run_without_window(rules, [] { return 5; }) == 5 && !std::filesystem::exists(rules.traces / "crash.json"));
    std::filesystem::remove_all(rules.logs);
    CHECK(run_without_window(rules, []() -> int { throw std::runtime_error("lost in the tool"); }) == kFailed && std::filesystem::exists(rules.traces / "crash.json"));
    std::ifstream file(std::filesystem::directory_iterator(rules.logs)->path());
    CHECK(std::string(std::istreambuf_iterator<char>(file), {}).contains("lost in the tool"));
}

}  // namespace

int main() {
    test_without_window();
    if (!test_trouble()) {
        std::filesystem::remove_all(kFolder);
        return kNoCard;
    }
    test_picture();
    std::filesystem::remove_all(kFolder);
    std::println("small games through run(): all good");
}
