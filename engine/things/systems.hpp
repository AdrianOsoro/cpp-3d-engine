// What a game does to its things in each step, as a list of systems. Each says what it reads and what it writes:
//   Systems systems;
//   systems.add<const Wind, Motion>("wind", [](Things& things, Jobs& jobs, float seconds) { things.each<const Wind, Motion>(jobs, ...); });
//   systems.add<const Motion, Pose>("move", ...);
//   systems.add<Hunger>("hunger", ...);
//   systems.run(things, jobs, seconds);
// Two of them run at the same time unless one writes what the other touches; then the one that was added first goes first. So "hunger" runs
// beside the other two, and the result is always what one after another would give, on any number of threads.
//
// What a system has not declared it cannot reach: Things::get(), set() and each() throw std::logic_error, and always, not only when it goes wrong.
// For what is not kept in the store, such as the world of rigid bodies, an empty struct can stand in the list: struct TheBodies {};
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/profiler.hpp"
#include "engine/things/things.hpp"

namespace engine {

class Systems {
public:
    using Work = std::function<void(Things&, Jobs&, float seconds)>;

    // `name`: a text in the code, for the profiler and for errors. `Data`: const for what is only read.
    // What loops make and remove with Later happens after the last system, in the order of the systems.
    template <ThingData... Data>
    void add(profiler::Name name, Work work) {
        static_assert(sizeof...(Data) > 0, "a system that touches nothing? If it is something outside of the store, let an empty struct stand for it");
        add(name, {.reads = (std::uint64_t{0} | ... | (std::is_const_v<Data> ? things_detail::bit_of<Data>() : 0)),
             .writes = (std::uint64_t{0} | ... | (std::is_const_v<Data> ? 0 : things_detail::bit_of<Data>()))}, std::move(work));
    }
    // One that may do anything, also make, remove and arrange at once. Those before it are done by then, and those after it wait.
    void add_alone(profiler::Name name, Work work) { add(name, {.alone = true}, std::move(work)); }

    // All of them once. If some throw, those that wait for them do not run, the others do, what was to be made and removed is forgotten,
    // and the error of the first is thrown here.
    void run(Things& things, Jobs& jobs, float seconds);

    std::size_t size() const { return systems_.size(); }
    std::string order() const;  // for people: each system on a line of its own, and for which others it waits

private:
    struct System {
        profiler::Name name;
        things_detail::Access access;
        Work work;
        std::unique_ptr<Later> later;  // stays where it is when the list grows; so does the next
        std::unique_ptr<JobCounter> done;
        std::vector<std::size_t> after;  // those it has to wait for. Not those for which one of these waits already
        std::vector<JobCounter*> wait_for;
    };
    void add(profiler::Name name, things_detail::Access access, Work work);
    std::vector<System> systems_;
};

}  // namespace engine
