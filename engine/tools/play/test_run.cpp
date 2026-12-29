#include "engine/tools/play/test_run.hpp"

#include <malloc.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <string>
#include <utility>
#include <vector>

#include "render/png.hpp"

namespace tools {

using namespace engine;

namespace {

std::string memory_now(const LoadState& state, const PictureNumbers& picture) {
    std::ifstream numbers("/proc/self/statm");
    std::size_t all = 0, resident = 0;
    numbers >> all >> resident;
    const auto files = std::distance(std::filesystem::directory_iterator("/proc/self/fd"), std::filesystem::directory_iterator()) - 1;  // without the one that looks
    const struct mallinfo2 heap = mallinfo2();
    return std::format("{} MB in all, {} MB in use, {} MB of world, {} MB on the card, {} files open", resident * static_cast<std::size_t>(sysconf(_SC_PAGESIZE)) / 1'000'000,
                       (heap.uordblks + heap.hblkhd) / 1'000'000, state.memory / 1'000'000,
                       picture.reserved_bytes / 1'000'000, files);
}

Host::Take to_file(std::filesystem::path path) {
    return [path = std::move(path)](int width, int height, std::span<const std::uint8_t> rgb) { write_png(path, width, height, rgb); };
}

}  // namespace

bool TestRun::step(Session& session, const Now& now, Actions& actions, Host& host) {
    if (is_listed()) {
        if (list_.done()) {
            std::println("the list was played to its end");
            return false;
        }
        const std::optional<std::string> picture = list_.step({.eye = session.eye(), .feet = session.feet(), .yaw = session.gaze().yaw, .pitch = session.gaze().pitch,
                               .all_loaded = now.land_seen && session.loader().state().all_there() && host.numbers().sky_ready, .menu_open = now.menu_open, .trouble = now.trouble,
                               .name_of_cell = [&](Int3 cell) { return session.name_of_cell(cell); },
                               .memory = [&] { return memory_now(session.loader().state(), host.numbers()); }},
                              actions);
        if (picture) {
            host.take_picture(to_file(options_.picture.parent_path() / (*picture + ".png")));
        }
        return true;
    }
    if (!options_.is_test()) {
        return true;
    }
    if (now.all_there) {
        if (options_.route.empty()) {
            actions.forward = options_.most_requests ? 0 : 1;
        } else if (!runner_.run(session.eye(), session.gaze().yaw, now.frame.seconds, actions)) {
            return false;
        }
        measured_.note(now.frame, session.loader().state(), now.last);
    }
    return measured_.seconds < options_.test[0];
}

bool TestRun::waits_too_long(double since_start, bool all_there) const {
    if (!options_.is_test() || is_listed() || all_there || since_start <= kStarts) {
        return false;
    }
    std::println(stderr, "after {:.0f} s the land round the start is still not there", since_start);
    return true;
}

void TestRun::finish(Session& session, Host& host) {
    if (!options_.is_test()) {
        return;
    }
    if (!measured_.frames.empty()) {
        measured_.print(host.numbers(), session.loader().state());
        if (std::vector<double> times = session.creature_steps().all; !times.empty()) {
            std::ranges::sort(times);
            std::println("{} creatures: half of the steps took less than {:.2f} ms, 99 % less than {:.2f} ms, the longest {:.2f} ms", session.creatures(), times[times.size() / 2], times[times.size() * 99 / 100], times.back());
        }
    }
    if (!options_.route.empty()) {
        std::println("{} of {} places reached; at {:.0f} {:.0f} {:.0f} after {:.0f} s", runner_.reached(), options_.route.size() / 2, session.eye().x, session.eye().y, session.eye().z, measured_.seconds);
    }
    host.take_picture(to_file(options_.picture));
}

}  // namespace tools
