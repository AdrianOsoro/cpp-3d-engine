#include "engine/tools/play/test_run.hpp"

#include <algorithm>
#include <cstdio>
#include <print>
#include <vector>

#include "render/png.hpp"

namespace tools {

using namespace engine;

bool TestRun::step(Session& session, const Now& now, Actions& actions) {
    picture_.reset();
    const double seconds = this->seconds(now.frame);
    if (is_listed()) {
        if (list_.done()) {
            std::println("the list was played to its end");
            return false;
        }
        picture_ = list_.step({.eye = session.eye(), .feet = session.feet(), .yaw = session.gaze().yaw, .pitch = session.gaze().pitch,
                               .all_loaded = now.land_seen && session.loader().state().all_there(), .menu_open = now.menu_open, .trouble = now.trouble,
                               .name_of_cell = [&](Int3 cell) { return session.name_of_cell(cell); }},
                              actions);
        return true;
    }
    if (!options_.is_test()) {
        return true;
    }
    if (now.all_there) {
        if (options_.route.empty()) {
            actions.forward = options_.most_requests ? 0 : 1;
        } else if (!runner_.run(session.eye(), session.gaze().yaw, seconds, actions)) {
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

void TestRun::keep_picture(CardPainter& painter) {
    if (picture_) {
        write_png(options_.picture.parent_path() / (*picture_ + ".png"), painter.width(), painter.height(), painter.rgb());
    }
}

void TestRun::finish(Session& session, CardPainter& painter) {
    if (!options_.is_test()) {
        return;
    }
    if (!measured_.frames.empty()) {
        measured_.print(painter, session.loader().state());
        if (std::vector<double> times = session.creature_steps().all; !times.empty()) {
            std::ranges::sort(times);
            std::println("{} creatures: half of the steps took less than {:.2f} ms, 99 % less than {:.2f} ms, the longest {:.2f} ms", session.creatures(), times[times.size() / 2], times[times.size() * 99 / 100], times.back());
        }
    }
    if (!options_.route.empty()) {
        std::println("{} of {} places reached; at {:.0f} {:.0f} {:.0f} after {:.0f} s", runner_.reached(), options_.route.size() / 2, session.eye().x, session.eye().y, session.eye().z, measured_.seconds);
    }
    write_png(options_.picture, painter.width(), painter.height(), painter.rgb());
}

}  // namespace tools
