// What others do to bodies: pushes at once, forces that act through a whole step with what a body drags along meanwhile, and taking back what was done.
#include <algorithm>
#include <numeric>

#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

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

// What is dragged along makes the body heavier against every push, also that of a contact. But it does not weigh more, so that much of gravity is
// taken back; and whoever lies on the bottom of a lake presses on it with their own weight less the lift, and not with more.
void World::take_up() {
    alone_.clear();
    for (const std::uint32_t i : moving_) {
        Body& b = bodies_[i];
        b.pressed = carries(b);
        b.bore = b.asked, b.asked = {};
        if (!b.pressed) {
            continue;
        }
        alone_.push_back({i, b.per_kilo, b.heavy});
        const float more = 1 + b.along * b.per_kilo;
        b.per_kilo /= more;
        b.heavy = b.heavy * more;
        set_loose(b);
        b.lift = (b.force - rules_.gravity * b.along) * b.per_kilo;
        b.twist = b.loose * b.turning;
    }
}

void World::put_down() {
    for (const Alone& was : alone_) {
        Body& b = bodies_[was.body];
        b.per_kilo = was.per_kilo;
        b.heavy = was.heavy;
        set_loose(b);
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
