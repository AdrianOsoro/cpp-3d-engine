// What others do to bodies: pushes at once, forces that act through a whole step with what a body drags along meanwhile, and taking back what was done.
#include <algorithm>
#include <numeric>
#include <utility>

#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {
constexpr float kBorne = 20;    // times what it weighs may lie on a body before it is made more sluggish: it sinks in by 8 mm then
constexpr float kUnder = 0.3f;  // the sine of how steep a side may be for something to lie on it
constexpr int kLayers = 64;     // that lie on each other, at most
}  // namespace

void World::push(BodyId id, Vec3 push, Vec3 from_middle) {
    wake(id);
    note(id, push, cross(from_middle, push));
    bear(id, push, from_middle);
}
void World::note(BodyId id, Vec3 push, Vec3 turning) {
    if (bodies_[id.slot].lead != id.slot) {
        new_hits_.push_back({id, push, turning});
    }
}
void World::push_and_turn(BodyId id, Vec3 push, Vec3 turning) {
    wake(id);
    note(id, push, turning);
    change(bodies_[bodies_[id.slot].lead], push, turning + cross(from_lead(id), push));
}
void World::bear(BodyId id, Vec3 push, Vec3 from_middle) {
    Body& b = bodies_[bodies_[id.slot].lead];
    if (!b.asleep) {
        b.velocity = b.velocity + push * b.per_kilo;
        b.spin = b.spin + b.loose * cross(from_middle + from_lead(id), push);
    }
}

void World::carry(BodyId id, Vec3 force, Vec3 turning, float along) {
    Body& b = bodies_[bodies_[id.slot].lead];
    if (b.per_kilo > 0) {
        if (b.asleep && (force != Vec3{} || turning != Vec3{} || along != 0)) {
            stirred_.push_back(bodies_[id.slot].lead);  // the next step looks whether that wakes it, once all is added up
        }
        const Vec3 turns = turning + cross(from_lead(id), force);
        b.force = b.force + force, b.turning = b.turning + turns, b.along += along;
        b.asked.force = b.asked.force + force, b.asked.turning = b.asked.turning + turns, b.asked.along += along;
    }
}
void World::carry_awake(BodyId id, Vec3 force, Vec3 turning, float along) {
    Body& b = bodies_[bodies_[id.slot].lead];
    if (b.per_kilo > 0) {
        if (b.asleep) {
            stirred_.push_back(bodies_[id.slot].lead);  // it counts only if something else wakes it
        }
        b.force = b.force + force, b.turning = b.turning + turning + cross(from_lead(id), force), b.along += along;
    }
}

void World::carry_awake(std::span<const Carried> what) {
    for (const Carried& c : what) {
        if (alive(c.body)) {
            carry_awake(c.body, c.force, c.turning);
        }
    }
}

void World::lean(BodyId one_of, BodyId two_of) {
    const BodyId one = whole(one_of), two = whole(two_of);
    if (bodies_[one.slot].per_kilo > 0 && bodies_[two.slot].per_kilo > 0) {
        leaning_.push_back({one, two});
        if (bodies_[one.slot].asleep != bodies_[two.slot].asleep) {
            wake_group(one.slot), wake_group(two.slot);
        }
    }
}

// The solver asks one contact after another, and each hears of the others only through the speeds of its two bodies. So what a light body has to carry gets
// through it in steps as small as the light one is, and each contact is a spring that fits the lighter of its two: it gives by 0.28 mm for each times
// its own weight that lies on it. Under one 200 times as heavy a crate sank in by 12 to 15 cm, under a heavier one until nothing was left to see.
// What lies between the ground and its load hardly moves, so nobody can tell how hard it would be to move. So it is made as sluggish as a kBorne-th of
// its load. All that rests on N bodies leans on each with an Nth, so what stands on many light rollers gets slower by 1 / kBorne at most.
void World::find_loads() {
    const float pull = length(rules_.gravity);
    crowds_.assign(names_.size(), {});
    for (const std::uint32_t i : moving_) {
        Crowd& c = crowds_[rank_[island(i)]];
        const float mass = 1 / bodies_[i].per_kilo;
        c.least = c.all == 0 ? mass : std::min(c.least, mass);
        c.all += mass;
        bodies_[i].bears = 0;
    }
    const auto matters = [](const Crowd& c) { return c.all > (1 + kBorne) * c.least; };
    if (pull == 0 || std::ranges::none_of(crowds_, matters)) {
        return;
    }
    const Vec3 up = rules_.gravity * (-1 / pull);
    resting_.clear();
    shares_.resize(bodies_.size()), next_bears_.resize(bodies_.size());
    for (const std::uint32_t i : moving_) {
        shares_[i] = next_bears_[i] = 0;
    }
    for (const std::uint32_t k : order_) {
        const Contact& c = contacts_[k];
        const float rises = dot(c.away, up);
        const std::uint32_t above = rises > 0 ? c.b : c.a, below = rises > 0 ? c.a : c.b;
        if (std::abs(rises) > kUnder && bodies_[above].per_kilo > 0 && matters(crowds_[rank_[island(above)]])) {
            resting_.push_back({above, bodies_[below].per_kilo > 0 ? below : UINT32_MAX});
        }
    }
    // Two wholes may touch with many limbs, and they still are two.
    std::ranges::sort(resting_, {}, [](const Resting& r) { return static_cast<std::uint64_t>(r.above) << 32 | r.below; });
    resting_.erase(std::ranges::unique(resting_, {}, [](const Resting& r) { return static_cast<std::uint64_t>(r.above) << 32 | r.below; }).begin(), resting_.end());
    for (const Resting& r : resting_) {
        shares_[r.above] += 1;
    }
    // Each passes on what it weighs and what it bears, from one to the next, until nothing changes. Where each of a ring lies on the next that has no end.
    bool changes = true;
    std::uint32_t deepest = 0;  // on whom more and more lies the longer one counts
    const int most = rules_.exact ? std::max(kLayers, static_cast<int>(moving_.size())) : kLayers;  // none has more below it than there are
    for (int round = 0; round < most && changes; ++round) {
        for (const Resting& r : resting_) {
            if (r.below != UINT32_MAX) {
                next_bears_[r.below] += (1 / bodies_[r.above].per_kilo + bodies_[r.above].bears) / shares_[r.above];
            }
        }
        changes = false;
        for (const Resting& r : resting_) {
            if (r.below != UINT32_MAX && next_bears_[r.below] != 0) {
                Body& b = bodies_[r.below];
                if (next_bears_[r.below] != b.bears) {
                    changes = true, deepest = r.below;
                }
                b.bears = std::exchange(next_bears_[r.below], 0.0f);
            }
        }
    }
    if (changes) {
        told_.push_back({Limit::layers, static_cast<double>(most), body_of(deepest)});
    }
    for (const std::uint32_t i : moving_) {  // what falls together with its load does not carry it
        bodies_[i].bears = shares_[i] > 0 ? std::min(bodies_[i].bears, crowds_[rank_[island(i)]].all) : 0;
    }
}

// What is dragged along makes the body heavier against every push, also that of a contact. But it does not weigh more, so that much of gravity is
// taken back; and whoever lies on the bottom of a lake presses on it with their own weight less the lift, and not with more.
void World::take_up() {
    alone_.clear();
    for (const std::uint32_t i : moving_) {
        Body& b = bodies_[i];
        b.pressed = carries(b);
        b.bore = b.asked, b.asked = {};
        const float more_for_load = std::max(0.0f, b.bears / kBorne - 1 / b.per_kilo - b.along), along = b.along + more_for_load;
        if (more_for_load > 0) {
            told_.push_back({Limit::burdened, static_cast<double>(more_for_load), body_of(i)});
        }
        if (!b.pressed && along == 0) {
            continue;
        }
        alone_.push_back({i, b.per_kilo, b.heavy});
        const float more = 1 + along * b.per_kilo;
        b.per_kilo /= more;
        b.heavy = b.heavy * more;
        set_loose(b);
        b.lift = (b.force - rules_.gravity * along) * b.per_kilo;
        b.twist = b.loose * b.turning;
    }
}

void World::put_down() {
    for (const Alone& was : alone_) {
        Body& b = bodies_[was.body];
        b.per_kilo = was.per_kilo;
        b.heavy = was.heavy;
        set_loose(b);
        b.rises = b.pressed ? b.lift : Vec3{};
        b.force = b.turning = b.lift = b.twist = {};
        b.along = 0;
    }
}

void World::undo(std::span<const Undo> what) {
    std::vector<std::uint32_t> root(bodies_.size());
    std::iota(root.begin(), root.end(), 0u);
    const auto find = [&](std::uint32_t i) {
        while (root[i] != i) {
            i = root[i] = root[root[i]];
        }
        return i;
    };
    const auto join = [&](std::uint32_t a, std::uint32_t b) {
        if (bodies_[a].per_kilo > 0 && bodies_[b].per_kilo > 0) {  // what never moves passes nothing on
            const std::uint32_t one = find(a), two = find(b);
            root[std::max(one, two)] = std::min(one, two);
        }
    };
    for (const Contact& c : contacts_) {
        if (std::any_of(c.point.begin(), c.point.begin() + c.count, [](const Contact::Point& p) { return p.most_push > 0; })) {
            join(c.a, c.b);
        }
    }
    for (const Joint& j : joints_) {
        if (j.alive) {
            join(bodies_[j.a].lead, bodies_[j.b].lead);
        }
    }
    std::vector<float> kept(bodies_.size(), 1);
    for (const Undo& u : what) {
        float& all = kept[find(bodies_[u.body.slot].lead)];
        all = std::min(all, std::clamp(u.kept, 0.0f, 1.0f));
    }
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        Body& b = bodies_[i];
        if (const float part = kept[find(i)]; part < 1 && b.alive && b.lead == i && b.per_kilo > 0 && !b.asleep) {
            b.velocity = b.came + (b.velocity - b.came) * part, b.spin = b.came_spin + (b.spin - b.came_spin) * part;
        }
    }
}

}  // namespace engine::rigid
