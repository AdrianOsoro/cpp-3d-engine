// What a --test measures while it plays.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/world_loader.hpp"

namespace tools {

double worked_by_this_thread();  // milliseconds; without the time in which it waited, for the card or for its turn on the processor

// Where the time of a frame went, in milliseconds. `creatures` is a part of `game`; `worked` is measured over all of it.
struct FrameParts {
    double game = 0, creatures = 0, choosing = 0, painting = 0, worked = 0;
};

// How long the creatures take in a step, once all of them are there.
struct StepTimes {
    std::vector<double> all;  // milliseconds
    double in_this_frame = 0;
    void note(double milliseconds) {
        in_this_frame += milliseconds;
        if (all.size() < 100'000) {
            all.push_back(milliseconds);
        }
    }
};

// What a --test has seen, one entry for each frame.
struct Measured {
    std::vector<double> frames;                     // seconds
    std::vector<double> worked;                     // milliseconds of the processor in each, on the thread that makes the frames
    double seconds = 0, halted = 0;                 // halts are no frames, and their time is counted apart
    std::size_t halts = 0;
    std::size_t gaps = 0, late = 0, most_late = 0;  // pictures with a gap, with something too coarse, and how much at worst
    std::uint64_t scopes = 0;                       // of the profiler, before the first of these frames

    FrameParts of_longest;
    double longest = 0;

    void note(const engine::Frame& frame, const engine::LoadState& state, const FrameParts& parts);
    void print(const engine::PictureNumbers& drawn, const engine::LoadState& state);  // sorts the frames
};

}  // namespace tools
