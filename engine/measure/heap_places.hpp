// Where in the program the heap is asked, for a test or a tool that has found too much (see heap_count.hpp). Each request costs
// a walk up the stack, some microseconds, so this is nothing for a game that runs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <stacktrace>
#include <string>
#include <string_view>
#include <vector>

namespace engine::heap {

struct Place {
    // The function that asked and those that called it, innermost first. The standard library's are left out: that a vector
    // grew says little, whose vector it was says all. Functions that the compiler made part of others are missing, more of them in a
    // release build.
    std::vector<std::string> functions;
    std::uint64_t asked = 0, bytes = 0;
};

// Notes every request of the thread that made it, for as long as it lives. Only one at a time on a thread. What it needs itself
// is not counted.
class Record {
public:
    Record();
    ~Record();
    Record(const Record&) = delete;
    Record& operator=(const Record&) = delete;

    void pause() { paused_ = true; }
    void go_on() { paused_ = false; }
    std::vector<Place> places(std::size_t callers = 3) const;  // the busiest first

    void note(std::size_t bytes);  // for heap_count.cpp

private:
    struct Request {
        std::stacktrace stack;
        std::uint64_t asked = 0, bytes = 0;
    };
    std::vector<Request> requests_;  // equal stacks are one entry
    bool paused_ = false;
};

// "engine::Flat::box" from "void engine::Flat::box(int, int, int, int, engine::Colour)", without arguments and templates.
std::string name_only(std::string_view function);

}  // namespace engine::heap
