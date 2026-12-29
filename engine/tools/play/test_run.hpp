// Plays in the player's place with --test: straight ahead, along a --route, or by a --list. Without --test it does nothing.
#pragma once

#include <optional>
#include <string>
#include <string_view>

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
    explicit TestRun(const Options& options) : options_(options), list_(options.list.empty() ? PlayList() : PlayList(options.list)), runner_(options.route) {
        measured_.frames.reserve(is_measured() ? 100'000 : 0);  // or its growing would count as the game's requests for memory
    }

    bool is_listed() const { return !options_.list.empty(); }
    bool is_measured() const { return options_.is_test() && !is_listed(); }
    // How far the world moves on in this frame.
    double seconds(const engine::FramePace::Frame& frame) const { return is_listed() ? PlayList::kFrame : frame.world; }

    struct Now {
        const engine::FramePace::Frame& frame;
        const FrameParts& last;  // of the frame before
        bool land_seen = false, all_there = false, menu_open = false;
        std::string_view trouble = {};  // why the last world could not be entered
    };
    // Presses the keys of this frame. False when the test is over.
    bool step(Session& session, const Now& now, engine::Actions& actions);
    void begin_measuring() { measured_.scopes = engine::profiler::scopes(); }  // everything is loaded
    // The land should have been there long ago.
    bool waits_too_long(double since_start, bool all_there) const;

    void keep_picture(engine::CardPainter& painter);  // if the list wants one of this frame
    void finish(Session& session, engine::CardPainter& painter);  // says what was measured, and keeps the last picture

private:
    // Seconds within which everything must have been loaded. With AddressSanitizer that took 129 to more than 180 beside other work.
#ifdef __SANITIZE_ADDRESS__
    static constexpr double kStarts = 600;
#else
    static constexpr double kStarts = 180;
#endif

    const Options& options_;
    PlayList list_;
    Runner runner_;
    Measured measured_;
    std::optional<std::string> picture_;
};

}  // namespace tools
