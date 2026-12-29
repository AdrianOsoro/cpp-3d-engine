// Counts what a program asks of the general heap, for each thread. A frame in which nothing new happens should ask for nothing:
// the heap is shared by all threads, so its price in a frame depends on what the others do just then.
//
// Only programs that link `engine_measure` are counted; all others have none of this in them. It counts new and delete, and so
// all of the standard library's containers. With a sanitizer it listens to the sanitizer's own heap instead, whose checks all
// stay as they are, and which also tells of malloc() in C libraries.
//
//   heap::Meter meter;
//   ...                                    // a frame
//   const heap::Count frame = meter.next_frame();
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace engine::heap {

struct Count {
    std::uint64_t asked = 0, given_back = 0;  // how many times
    std::uint64_t bytes = 0;                  // asked for

    friend Count operator-(const Count& a, const Count& b) { return {a.asked - b.asked, a.given_back - b.given_back, a.bytes - b.bytes}; }
    friend bool operator==(const Count&, const Count&) = default;
};

// Since the thread began.
Count of_this_thread();
// One entry for each thread that ever used the heap, in the order in which they first did; those that have ended stay. After
// kThreads of them, all further ones share the last entry.
inline constexpr std::size_t kThreads = 256;
std::vector<Count> of_all_threads();

// What the calling thread asked for from one call to the next.
class Meter {
public:
    Count next_frame() {
        const Count now = of_this_thread(), frame = now - before_;
        before_ = now;
        return frame;
    }

private:
    Count before_ = of_this_thread();
};

}  // namespace engine::heap
