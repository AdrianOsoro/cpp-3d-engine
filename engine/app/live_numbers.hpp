// How the computer is doing while a game runs: frames, threads, graphics card and memory. For a panel of a developers' tool, or as text.
#pragma once

#include <array>
#include <cstddef>

#include "engine/app/game.hpp"
#include "engine/platform/knobs.hpp"

namespace engine {

class LiveNumbers {
public:
    void step(Host& host, double passed);  // once in each frame, `passed` as in Frame
    void fill(Knobs& knobs, const Host& host) const;

    double busy() const { return busy_; }  // the share of all threads' time in which they had jobs, 0 to 1, over the last quarter of a second
    std::size_t memory() const { return memory_; }  // bytes, see memory_now()

private:
    static constexpr double kEvery = 0.25;  // seconds; more often nobody could read it
    double since_ = 0, busy_before_ = 0, busy_ = 0;
    std::size_t memory_ = 0;
    bool begun_ = false;
};

}  // namespace engine
