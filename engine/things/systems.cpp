#include "engine/things/systems.hpp"

#include <exception>
#include <utility>

namespace engine {

namespace {

bool in_each_others_way(const things_detail::Access& a, const things_detail::Access& b) {
    return a.alone || b.alone || (a.writes & (b.reads | b.writes)) != 0 || (b.writes & a.reads) != 0;
}

}  // namespace

void Systems::add(profiler::Name name, things_detail::Access access, Work work) {
    System fresh{.name = name, .access = access, .work = std::move(work), .later = std::make_unique<Later>(), .done = std::make_unique<JobCounter>(), .after = {}, .wait_for = {}};
    fresh.access.name = name.text();
    fresh.access.later = fresh.later.get();
    std::vector<bool> known(systems_.size());  // whether it waits for that one, be it through others
    for (std::size_t i = systems_.size(); i-- > 0;) {
        if (!known[i]) {
            if (!in_each_others_way(systems_[i].access, fresh.access)) {
                continue;
            }
            fresh.after.push_back(i);
            fresh.wait_for.push_back(systems_[i].done.get());
            known[i] = true;
        }
        for (const std::size_t before : systems_[i].after) {
            known[before] = true;
        }
    }
    systems_.push_back(std::move(fresh));
}

void Systems::run(Things& things, Jobs& jobs, float seconds) {
    const Timed timed("systems");
    for (System& system : systems_) {
        jobs.run_after(system.wait_for, [&system, &things, &jobs, seconds] {
            const Timed timed_one(system.name);
            struct Declared {  // for as long as the system runs
                const void* before;
                explicit Declared(const things_detail::Access& access) : before(std::exchange(job_context, &access)) {}
                ~Declared() { job_context = before; }
                Declared(const Declared&) = delete;
                Declared& operator=(const Declared&) = delete;
            } const declared(system.access);
            system.work(things, jobs, seconds);
        }, system.done.get());
    }
    std::exception_ptr error;
    for (const System& system : systems_) {
        try {
            jobs.wait(*system.done);
        } catch (...) {
            error = error ? error : std::current_exception();
        }
    }
    for (const System& system : systems_) {
        if (!error) {
            things.carry_out(*system.later);
        }
        system.later->clear();
    }
    if (error) {
        std::rethrow_exception(error);
    }
}

std::string Systems::order() const {
    std::string out;
    for (const System& system : systems_) {
        out += system.access.name;
        for (std::size_t i = system.after.size(); i-- > 0;) {
            out += i + 1 == system.after.size() ? " after " : ", ";
            out += systems_[system.after[i]].access.name;
        }
        out += '\n';
    }
    return out;
}

}  // namespace engine
