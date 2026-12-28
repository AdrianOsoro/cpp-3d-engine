// Plays every sound and shows every particle the simulation knows to one player of a throwaway server, and tries the sky,
// fireworks, lightning, searches and lamps. The plugin refuses whatever this version of the game does not have:
//   test_senses PLAYER X,Y,Z    the player must be there, and the chunk loaded
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <print>
#include <string>
#include <thread>

#include "life/census.hpp"
#include "life/mixer.hpp"
#include "net/life_bridge.hpp"

namespace {

using namespace std::chrono_literals;

int failures = 0;
void expect(bool condition, std::string_view what) {
    std::println("{} {}", condition ? "ok:    " : "FAILED:", what);
    failures += condition ? 0 : 1;
}

int run(const std::string& player, const sense::Place& at) {
    LifeBridge bridge;
    const auto once = [&](const sense::Orders& senses) {
        Orders orders;
        orders.senses = senses;
        return bridge.carry_out(orders, 3).senses;
    };
    sense::Orders all;
    for (const sense::Voice& v : sense::voices()) {
        all.sounds.push_back({player, std::string(v.name), sense::Slider::ambient, 0.5F, 1, at, 0});
    }
    for (const char* type : {"splash", "white_smoke", "cloud", "snowflake", "tinted_leaves", "firefly", "dust"}) {
        all.particles.push_back({player, type, 3, at, 1, 1, 1, 0.01F, 0xffb59a6c, 2});
    }
    once(all);
    std::println("sent {} sounds and {} particles", all.sounds.size(), all.particles.size());

    // The clock: half the usual speed, then set, and it goes on from there.
    sense::Orders sky;
    sky.clock = sense::Clock{3 * 24000 + 14500, 0.5F};
    const long long set = once(sky).time.value_or(-1);
    const auto start = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(4s);
    sky.clock = sense::Clock{-1, 0.5F};
    const long long later = once(sky).time.value_or(-1);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::println("the clock went from {} to {} in {:.1f} s", set, later, seconds);
    expect(set >= 3 * 24000 + 14500 && set < 3 * 24000 + 14510 && std::abs(static_cast<double>(later - set) - seconds * 10) < 6, "a day at half speed");

    sense::Orders show;
    show.rain = {{player, sense::Shown::rain}};
    show.bursts = {{{at.x + 20, at.y + 30, at.z}, 1, 0xff0000, 0xffff00, true, true}, {{at.x, at.y + 30, at.z + 20}, 3, 0x00ff00, 0x0000ff, false, false}};
    show.lightning = {{at.x + 10, 0, at.z + 10}};
    show.searches = {{static_cast<int>(std::floor(at.x / 16)), static_cast<int>(std::floor(at.z / 16))}, {100000, 100000}};
    const sense::Answers seen = once(show);
    expect(seen.found.size() == 2 && seen.found[0].loaded && !seen.found[1].loaded, "a loaded chunk was searched, a far one was not");
    if (seen.found.empty() || !seen.found[0].loaded) {
        return 1;
    }
    for (std::size_t i = 0; i < census::sought.size(); ++i) {
        const auto& kind = seen.found[0].kinds[i];
        std::println("  {:42} {:6} there, {} places given", census::sought[i].names, kind.total, kind.cells.size());
    }
    std::vector<sense::Cell> lamps = seen.found[0].kinds[census::sea_lamps].cells;
    lamps.resize(std::min<std::size_t>(lamps.size(), 40));
    if (!lamps.empty()) {
        sense::Orders off, on;
        off.looks = {{player, "light_gray_concrete", lamps}};
        on.looks = {{player, "", lamps}};
        once(off);
        std::this_thread::sleep_for(1s);
        once(on);
        once(off);  // left dark: the plugin has to put them back when we leave
    }
    std::println("switched {} lamps off, on and off", lamps.size());
    std::this_thread::sleep_for(1s);
    // A player who is not there is no error.
    sense::Orders nobody;
    nobody.sounds = {{"Nobody_1", "block.bell.use", sense::Slider::blocks, 1, 1, at, 77}};
    nobody.rain = {{"Nobody_1", sense::Shown::clear}};
    nobody.shine = {123456};
    once(nobody);
    try {
        sense::Orders wrong;
        wrong.sounds = {{player, "no.such.sound", sense::Slider::blocks, 1, 1, at, 0}};
        once(wrong);
        expect(false, "a sound that does not exist is refused");
    } catch (const RequestError& error) {
        expect(error.code == 10, "a sound that does not exist is refused");
    }
    return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    sense::Place at;
    if (argc != 3 || std::sscanf(argv[2], "%lf,%lf,%lf", &at.x, &at.y, &at.z) != 3) {
        std::println(stderr, "usage: test_senses PLAYER X,Y,Z");
        return 2;
    }
    try {
        return run(argv[1], at);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
