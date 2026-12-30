#include "engine/things/events.hpp"

#include <atomic>
#include <cstring>
#include <utility>

namespace engine {

unsigned things_detail::new_event_kind() {
    static std::atomic<unsigned> used = 0;
    return used++;
}

void Events::tell(unsigned kind, const void* event, std::size_t bytes) {
    if (kind >= kinds_.size()) {
        kinds_.resize(kind + 1);
    }
    std::vector<std::byte>& next = kinds_[kind].next;
    const std::size_t at = next.size();
    next.resize(at + bytes);
    std::memcpy(next.data() + at, event, bytes);
}

void Events::next_step() {
    for (Kind& kind : kinds_) {
        std::swap(kind.now, kind.next);  // both keep their memory
        kind.next.clear();
    }
}

void Events::clear() {
    for (Kind& kind : kinds_) {
        kind.now.clear(), kind.next.clear();
    }
}

}  // namespace engine
