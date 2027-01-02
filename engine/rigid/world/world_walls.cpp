// The last safeguard for what is fast: no middle ever gets into another body. The contacts look ahead as well, but they think of flat surfaces and of
// bodies that hardly turn; a small one that hits a wall at a slant spins like a drill.
#include <algorithm>
#include <cmath>

#include "engine/rigid/shapes/on_way.hpp"
#include "engine/rigid/shapes/ray.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

// How much of `way` a point can go from `start`, both counted from the wall's middle, until it enters the wall made thicker by `core`. Where it is so
// close already that it is in that, half of what is left until the wall itself, so that it never gets there. 1: it does not meet it.
// What a force of carry() has `pressed` on comes back step after step and would halve its way until no number is small enough to keep it outside. So it
// never goes more than half of what is left, and not towards a wall that is as near as half of `core`.
float free_part(const Solid& solid, const Ground* ground, Quat turn, Vec3 start, Vec3 way, float core, Fine fine, bool pressed, Vec3& out) {
    const auto until = [&](float thicker, Vec3 by) {
        if (ground != nullptr) {
            const float enter = ground->stops(turned(back(turn), start), turned(back(turn), by), thicker, &out, fine);
            out = enter < 1 ? turned(turn, out) : out;
            return enter == 0 ? 1.0f : enter;
        }
        Solid grown = solid;
        grown.half = grown.half + (grown.shape == Shape::box ? Vec3{thicker, thicker, thicker} : Vec3{thicker, 0, 0});
        return enters(grown, turn, start, by, &out);
    };
    if (const float enter = until(core, way); enter < 1) {
        return enter;
    }
    if (pressed) {
        const float half = until(0, way * 2);  // of the way until the wall itself
        return half == 1 || half * 2 * std::abs(dot(way, out)) > core / 2 ? half : 0;
    }
    const float at_wall = until(0, way);
    return at_wall < 1 ? at_wall / 2 : 1;
}

}  // namespace

// Halves of halves come to nothing as well, only later. So a middle that is pressed on is lifted back to where it is `least` away from the wall. Ground
// of triangles cannot say in which direction that would be.
void World::keep_off(std::uint32_t slot, const Body& wall, float least) {
    if (wall.ground) {
        return;
    }
    const Vec3 at = bodies_[slot].where.at - wall.where.at, off = at - nearest_in(wall.solid, wall.where.turn, at);
    if (const float is = length(off); is > 0 && is < least) {
        shift(slot, off * (least / is - 1));
    }
}

void World::stop_at_walls() {
    slid_.clear();
    for (const std::uint64_t pair : pairs_) {
        const auto one = static_cast<std::uint32_t>(pair >> 32), two = static_cast<std::uint32_t>(pair);
        // The wall is what does not move, or of two that fly at each other the larger one.
        const auto moves = [&](std::uint32_t slot) { return bodies_[bodies_[slot].lead].per_kilo > 0; };
        const bool first_is_wall = !moves(one) || (moves(two) && thinnest(bodies_[one].solid) > thinnest(bodies_[two].solid));
        const std::uint32_t whose = first_is_wall ? one : two, who = first_is_wall ? two : one;
        const Body &wall = bodies_[whose], &b = bodies_[who];
        const float thin = thinnest(b.solid);
        const Fine fine = fine_of(wall, b);
        const Vec3 nearing = b.moved - wall.moved;
        // Only one bone of a person would be put back, by as much as 16 cm at 10 m/s, and that tears its joints open. At a wall that has to be. Two that
        // move are left to their contacts, which push them apart, and the joints have the last word.
        const auto held = [&](std::uint32_t slot) { return moves(slot) && bodies_[bodies_[slot].lead].family != UINT32_MAX; };
        const bool pressed = bodies_[b.lead].pressed && !moves(whose);  // then it may also creep in, too slowly for the others to be looked at
        if (!moves(who) || (!pressed && length(nearing) < thin / 4) || (held(who) && moves(whose))) {
            continue;
        }
        const Vec3 start = b.where.at - wall.where.at - nearing;
        Vec3 out;
        const float enter = free_part(wall.solid, wall.ground.get(), wall.where.turn, start, nearing, thin / 4, fine, pressed, out);
        if (enter == 1) {
            if (pressed) {
                keep_off(who, wall, thin / 8);
            }
            continue;
        }
        if (held(whose)) {
            shift(who, nearing * (enter - 1));  // a loose ball stops at the person, who stays in one piece
        } else {
            for (const std::uint32_t slot : {who, whose}) {  // both back to where they met; what never moves has moved by nothing
                shift(slot, bodies_[slot].moved * (enter - 1));
            }
        }
        // The rest of the way goes along the wall, or what scrapes round an edge would hang there. Only once in a step: nobody has looked whether
        // another wall stands beside that way, and the next one that does stops it for good.
        if (moves(whose) || std::ranges::find(slid_, who) != slid_.end()) {
            continue;
        }
        const Vec3 rest = nearing * (1 - enter), along = rest - out * std::min(dot(rest, out), 0.0f);
        shift(who, along * free_part(wall.solid, wall.ground.get(), wall.where.turn, start + nearing * enter, along, thin / 4, fine, pressed, out));
        if (pressed) {
            keep_off(who, wall, thin / 8);
        }
        slid_.push_back(who);
    }
}

}  // namespace engine::rigid
