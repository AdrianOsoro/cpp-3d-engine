#include "engine/rigid/knocks.hpp"

#include <algorithm>
#include <cstddef>

namespace engine::rigid {

void find_knocks(const World& world, float from, std::vector<Knock>& out) {
    const std::size_t begins = out.size();
    for (const World::Contact& contact : world.contacts()) {
        Knock knock{.a = world.body_of(contact.limb_a), .b = world.body_of(contact.limb_b), .at = {}, .away = contact.away};
        for (int i = 0; i < contact.count; ++i) {
            const World::Contact::Point& point = contact.point[static_cast<std::size_t>(i)];
            if (point.most_push <= 0) {
                continue;  // near, but they have not met
            }
            knock.push += std::max(0.0f, dot(point.given, contact.away));
            if (-point.coming > knock.speed) {
                knock.speed = -point.coming;
                knock.at = world.where(world.body_of(contact.a)).at + point.on_a;
            }
        }
        if (knock.speed <= from || knock.push <= 0) {
            continue;
        }
        // With hilly ground two bodies have a contact for each direction. One sound is enough: the harder one.
        const auto same = std::find_if(out.begin() + static_cast<std::ptrdiff_t>(begins), out.end(), [&](const Knock& other) { return other.a == knock.a && other.b == knock.b; });
        if (same == out.end()) {
            out.push_back(knock);
        } else if (knock.push > same->push) {
            *same = knock;
        }
    }
}

}  // namespace engine::rigid
