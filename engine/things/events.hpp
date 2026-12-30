// What has happened, for whoever wants to know: somebody landed, a door opened. An event is any plain struct.
//
//   struct Landed { Thing who; float hard; };
//   later.tell(Landed{thing, 3});                                    // in a loop or a system, on any thread
//   things.tell(Landed{thing, 3});                                   // anywhere else
//   things.next_step();                                              // once in each step, before the systems
//   for (const Landed& landed : things.told<Landed>()) { ... }       // any number of readers, also many at once
//
// An event told in one step can be read during the whole of the next one, by everybody, and then it is gone. So nobody misses one because they run too
// early, nobody reads one twice, and what an event leads to cannot lead to more in the same step. The order is that in which one thread would have told
// them, on any number of threads.
#pragma once

#include <cstddef>
#include <span>
#include <type_traits>
#include <vector>

namespace engine {

// As for things: it is moved about as bytes, so it holds no pointers to what may be gone by then.
template <typename T>
concept EventData = std::is_trivially_copyable_v<T> && std::is_object_v<T> && alignof(T) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__;

namespace things_detail {
unsigned new_event_kind();
template <typename T>
unsigned event_kind_of() {
    static const unsigned number = new_event_kind();  // in order of first use, as with kinds of data; there is no limit to them
    return number;
}
}  // namespace things_detail

// Things has one of these. By itself it serves whoever has no things. Telling is for one thread at a time, reading for any number.
class Events {
public:
    template <EventData Event>
    void tell(const Event& event) { tell(things_detail::event_kind_of<Event>(), &event, sizeof(Event)); }
    void tell(unsigned kind, const void* event, std::size_t bytes);
    // Holds until next_step().
    template <EventData Event>
    std::span<const Event> told() const {
        const unsigned kind = things_detail::event_kind_of<Event>();
        if (kind >= kinds_.size()) {
            return {};
        }
        const std::vector<std::byte>& all = kinds_[kind].now;
        return {reinterpret_cast<const Event*>(all.data()), all.size() / sizeof(Event)};
    }
    void next_step();
    void clear();

private:
    struct Kind {
        std::vector<std::byte> now, next;
    };
    std::vector<Kind> kinds_;
};

}  // namespace engine
