#include "engine/tools/play/measured.hpp"

#include <algorithm>
#include <ctime>
#include <print>

#include "engine/base/profiler.hpp"

namespace tools {

using namespace engine;

double worked_by_this_thread() {
    timespec now{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return static_cast<double>(now.tv_sec) * 1e3 + static_cast<double>(now.tv_nsec) / 1e6;
}

void Measured::note(const Frame& frame, const LoadState& state, const FrameParts& parts) {
    if (frame.halted) {
        ++halts;
        halted += frame.passed;
    } else {
        frames.push_back(frame.passed);
        worked.push_back(parts.worked);
        if (frame.passed > longest) {
            longest = frame.passed;
            of_longest = parts;
        }
        seconds += frame.passed;
    }
    gaps += state.gaps > 0 ? 1 : 0;
    late += state.late > 0 ? 1 : 0;
    most_late = std::max(most_late, state.late);
}

void Measured::print(const PictureNumbers& drawn, const LoadState& state) {
    std::ranges::sort(frames);
    std::println("{} frames of {} x {}, {:.2f} ms each, one in a hundred longer than {:.2f} ms, longest {:.2f} ms; {} triangles, {} commands in {} calls; {:.0f} MB on the card for the meshes of the land, {:.0f} MB for shadow maps", frames.size(),
                 drawn.width, drawn.height, seconds * 1000 / static_cast<double>(frames.size()), frames[frames.size() * 99 / 100] * 1000, frames.back() * 1000, drawn.triangles,
                 drawn.commands, drawn.calls, static_cast<double>(drawn.reserved_bytes) / 1e6, static_cast<double>(drawn.shadow_bytes) / 1e6);
    std::ranges::sort(worked);
    std::println("the thread of the frames worked {:.2f} ms in the middle one, in one of a hundred longer than {:.2f} ms", worked[worked.size() / 2], worked[worked.size() * 99 / 100]);
    std::println("the card was done {:.2f} ms after the last picture was handed in", drawn.seconds_until_done * 1000);
    if (ENGINE_PROFILER != 0) {
        const double each = static_cast<double>(profiler::scopes() - scopes) / static_cast<double>(frames.size()), cost = profiler::seconds_of_a_scope();
        std::println("the profiler: {:.0f} scopes a frame on all threads, {:.0f} ns each, {:.3f} % of a frame", each, cost * 1e9, each * cost * static_cast<double>(frames.size()) / seconds * 100);
    }
    std::println("in the longest frame: game {:.1f} ms, {:.1f} of it for the creatures; choosing what is seen {:.1f}; painting and showing {:.1f}. In all of it this thread worked {:.1f} ms",
                 of_longest.game, of_longest.creatures, of_longest.choosing, of_longest.painting, of_longest.worked);
    std::println("{} pictures with a gap, {} with something too coarse ({} places at worst); {:.0f} MB of world at most", gaps, late, most_late, static_cast<double>(state.most_memory) / 1e6);
    if (halts > 0) {
        std::println("left out: {} halts, {:.0f} ms together", halts, halted * 1000);
    }
}

}  // namespace tools
