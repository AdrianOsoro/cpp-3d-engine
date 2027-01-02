#include "engine/rigid/effects/knocks.hpp"

#include <algorithm>
#include <cstddef>

namespace engine::rigid {

namespace {

Knock* same_two(std::vector<Knock>& all, const Knock& knock) {
    const auto found = std::ranges::find_if(all, [&](const Knock& other) { return other.a == knock.a && other.b == knock.b; });
    return found == all.end() ? nullptr : &*found;
}

}  // namespace

const std::vector<Knock>& Knocks::find(const World& world, float from) {
    done_.clear();
    before_.swap(braked_), braked_.clear();
    for (const World::Contact& contact : world.contacts()) {
        const BodyId a = world.body_of(contact.a), b = world.body_of(contact.b);
        Knock knock{.a = world.body_of(contact.limb_a), .b = world.body_of(contact.limb_b), .at = {}, .away = contact.away};
        bool comes_on = false;
        for (int i = 0; i < contact.count; ++i) {
            const World::Contact::Point& point = contact.point[static_cast<std::size_t>(i)];
            if (point.most_push <= 0) {
                continue;  // near, but they have not met
            }
            knock.push += std::max(0.0f, dot(point.given, contact.away));
            if (-point.coming > knock.speed) {
                const Vec3 now = world.velocity(b) + cross(world.spin(b), point.on_b) - world.velocity(a) - cross(world.spin(a), point.on_a);
                knock.speed = -point.coming, knock.at = world.where(a).at + point.on_a;
                comes_on = -dot(now, contact.away) > from;
                knock.back = std::max(0.0f, dot(now, contact.away));
            }
        }
        if (knock.push <= 0) {
            continue;
        }
        if (const Knock* const first_half = same_two(before_, knock)) {
            knock.push += first_half->push, knock.speed = std::max(knock.speed, first_half->speed);
        }
        if (knock.speed <= from) {
            continue;
        }
        // With hilly ground two bodies have a contact for each direction. One sound is enough: the harder one.
        std::vector<Knock>& to = comes_on ? braked_ : done_;
        Knock* const known = same_two(to, knock);
        if (known == nullptr) {
            to.push_back(knock);
        } else if (knock.push > known->push) {
            *known = knock;
        }
    }
    return done_;
}

}  // namespace engine::rigid
