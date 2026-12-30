// Forces that act through a whole step, and what a body drags along meanwhile.
#include "engine/rigid/world.hpp"

namespace engine::rigid {

void World::carry(BodyId id, Vec3 force, Vec3 turning, float along) {
    Body& b = bodies_[bodies_[id.slot].lead];
    if (!b.asleep && b.per_kilo > 0) {
        b.force = b.force + force;
        b.turning = b.turning + turning + cross(from_lead(id), force);
        b.along += along;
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
        if (b.force == Vec3{} && b.turning == Vec3{} && b.along == 0) {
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

}  // namespace engine::rigid
