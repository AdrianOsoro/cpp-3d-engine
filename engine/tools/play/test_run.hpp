// Plays in the player's place with --test: straight ahead, along a --route, or by a --list. Without --test it does nothing.
#pragma once

#include <optional>
#include <string>

#include "engine/base/frame_pace.hpp"
#include "engine/base/profiler.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/platform/actions.hpp"
#include "engine/tools/play/measured.hpp"
#include "engine/tools/play/options.hpp"
#include "engine/tools/play/play_list.hpp"
#include "engine/tools/play/runner.hpp"
#include "engine/tools/play/session.hpp"

namespace tools {

class TestRun {
public:
    explicit TestRun(const Options& options) : options_(options), list_(options.list.empty() ? PlayList() : PlayList(options.list)), runner_(options.route) {}

    bool is_listed() const { return !options_.list.empty(); }
    // How far the world moves on in this frame.
    double seconds(const engine::FramePace::Frame& frame) const { return is_listed() ? PlayList::kFrame : frame.world; }

    struct Now {
        const engine::FramePace::Frame& frame;
        const FrameParts& last;  // of the frame before
        const engine::CardPainter& painter;
        bool land_seen = false, all_there = false;
    };
    // Presses the keys of this frame. False when the test is over.
    bool step(Session& session, const Now& now, engine::Actions& actions);
    void begin_measuring() { measured_.scopes = engine::profiler::scopes(); }  // everything is loaded
    // The land should have been there long ago.
    bool waits_too_long(double since_start, bool all_there) const;

    void keep_picture(engine::CardPainter& painter);  // if the list wants one of this frame
    void finish(Session& session, engine::CardPainter& painter);  // says what was measured, and keeps the last picture

private:
    static constexpr double kStarts = 180;  // seconds within which everything must have been loaded

    const Options& options_;
    PlayList list_;
    Runner runner_;
    Measured measured_;
    std::optional<std::string> picture_;
};

}  // namespace tools
