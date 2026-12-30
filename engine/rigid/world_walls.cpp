// The last safeguard for what is fast: no middle ever gets into another body. The contacts look ahead as well, but they think of flat surfaces and of
// bodies that hardly turn; a small one that hits a wall at a slant spins like a drill.
#include <algorithm>

#include "engine/rigid/on_way.hpp"
#include "engine/rigid/ray.hpp"
#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

namespace {

// How much of `way` a point can go from `start`, both counted from the wall's middle, until it enters the wall made thicker by `core`. Where it is so
// close already that it is in that, half of what is left until the wall itself, so that it never gets there. 1: it does not meet it.
float free_part(const Solid& solid, const Ground* ground, Quat turn, Vec3 start, Vec3 way, float core, Vec3& out) {
    const auto until = [&](float thicker) {
        if (ground != nullptr) {
            const float enter = ground->stops(turned(back(turn), start), turned(back(turn), way), thicker, &out);
            out = enter < 1 ? turned(turn, out) : out;
            return enter == 0 ? 1.0f : enter;
        }
        Solid grown = solid;
        grown.half = grown.half + (grown.shape == Shape::box ? Vec3{thicker, thicker, thicker} : Vec3{thicker, 0, 0});
        return enters(grown, turn, start, way, &out);
    };
    if (const float enter = until(core); enter < 1) {
        return enter;
    }
    const float at_wall = until(0);
    return at_wall < 1 ? at_wall / 2 : 1;
}

}  // namespace

void World::stop_at_walls() {
    slid_.clear();
    for (const std::uint64_t pair : pairs_) {
        const auto one = static_cast<std::uint32_t>(pair >> 32), two = static_cast<std::uint32_t>(pair);
        // The wall is what does not move, or of two that fly at each other the larger one.
        const bool first_is_wall = bodies_[one].per_kilo == 0 || (bodies_[two].per_kilo > 0 && thinnest(bodies_[one].solid) > thinnest(bodies_[two].solid));
        Body& wall = bodies_[first_is_wall ? one : two];
        Body& b = bodies_[first_is_wall ? two : one];
        const float thin = thinnest(b.solid);
        const Vec3 nearing = b.moved - wall.moved;
        if (b.per_kilo == 0 || length(nearing) < thin / 4 || one_family(one, two)) {  // what hangs together would be torn apart
            continue;
        }
        const Vec3 start = b.where.at - wall.where.at - nearing;
        Vec3 out;
        const float enter = free_part(wall.solid, wall.ground.get(), wall.where.turn, start, nearing, thin / 4, out);
        if (enter == 1) {
            continue;
        }
        for (Body* const body : {&b, &wall}) {  // both back to where they met; what never moves has moved by nothing
            const Vec3 too_far = body->moved * (1 - enter);
            body->where.at = body->where.at + (Vec3{} - too_far);
            body->moved = body->moved - too_far;
        }
        // The rest of the way goes along the wall, or what scrapes round an edge would hang there. Only once in a step: nobody has looked whether
        // another wall stands beside that way, and the next one that does stops it for good.
        const auto who = first_is_wall ? two : one;
        if (wall.per_kilo > 0 || std::ranges::find(slid_, who) != slid_.end()) {
            continue;
        }
        const Vec3 rest = nearing * (1 - enter), along = rest - out * std::min(dot(rest, out), 0.0f);
        const Vec3 slides = along * free_part(wall.solid, wall.ground.get(), wall.where.turn, start + nearing * enter, along, thin / 4, out);
        b.where.at = b.where.at + slides;
        b.moved = b.moved + slides;
        slid_.push_back(who);
    }
}

}  // namespace engine::rigid
