// Between heap_count.cpp and heap_places.cpp alone.
#pragma once

namespace engine::heap {

class Record;
inline constinit thread_local Record* recording = nullptr;
inline constinit thread_local bool looks_away = false;  // while the counter itself needs memory

struct LookAway {
    LookAway() : before(looks_away) { looks_away = true; }
    ~LookAway() { looks_away = before; }
    LookAway(const LookAway&) = delete;
    LookAway& operator=(const LookAway&) = delete;
    bool before;
};

}  // namespace engine::heap
