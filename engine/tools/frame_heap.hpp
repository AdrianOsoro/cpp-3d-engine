// How often the frames of a game ask the heap for memory, and in a test also where (see engine/measure). Built without
// ENGINE_COUNT_HEAP all of it does nothing and nothing of it is in the program.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "engine/measure/heap_count.hpp"
#include "engine/measure/heap_places.hpp"

#ifndef ENGINE_COUNT_HEAP
#define ENGINE_COUNT_HEAP 0
#endif

namespace tools {

template <bool kOn>
class FrameHeapIf {
public:
    static constexpr bool kCounts = false;
    void next_frame(bool) {}
    void add_line(std::string&) const {}
    std::string report() { return "This program was built without ENGINE_COUNT_HEAP\n"; }
    double average() const { return 0; }
};

template <>
class FrameHeapIf<true> {
public:
    static constexpr bool kCounts = true;

    // At the start of each frame. While `notes` is true, the frame that begins now is part of the report.
    void next_frame(bool notes) {
        last_ = meter_.next_frame().asked;
        if (notes && !record_) {
            record_.emplace();
        } else if (record_) {
            notes ? record_->go_on() : record_->pause();
        }
        frames_ += notes ? 1 : 0;
    }
    // For the screen: the frame before this one.
    void add_line(std::string& out) const { std::format_to(std::back_inserter(out), "\n{} requests for memory in a frame", last_); }

    // At the end: how often a frame asked, and the busiest places. The driver of the card and SDL are counted apart, because
    // nobody here can change them. They only show with a sanitizer, for they ask with malloc().
    std::string report() {
        if (!record_ || frames_ == 0) {
            return "No frame was counted\n";
        }
        record_->pause();
        const auto frames = static_cast<double>(frames_);
        std::uint64_t own = 0, others = 0;
        std::string places;
        std::size_t shown = 0;
        for (const engine::heap::Place& place : record_->places()) {
            if (place.functions.empty() || place.functions.front().starts_with('[')) {
                others += place.asked;
                continue;
            }
            own += place.asked;
            if (++shown <= kShown) {
                places += std::format("  {:8.3f}  ", static_cast<double>(place.asked) / frames);
                for (std::size_t i = 0; i < place.functions.size(); ++i) {
                    places += (i == 0 ? "" : " < ") + place.functions[i];
                }
                places += '\n';
            }
        }
        average_ = static_cast<double>(own) / frames;
        return std::format("{:.2f} requests for memory a frame, and {:.2f} by the driver and SDL, in {} frames\n", average_, static_cast<double>(others) / frames, frames_) + places;
    }
    double average() const { return average_; }  // of our own, after report()

private:
    static constexpr std::size_t kShown = 12;
    engine::heap::Meter meter_;
    std::optional<engine::heap::Record> record_;
    std::uint64_t last_ = 0, frames_ = 0;
    double average_ = 0;
};
using FrameHeap = FrameHeapIf<ENGINE_COUNT_HEAP != 0>;

}  // namespace tools
