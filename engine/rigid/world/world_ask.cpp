// What one can ask the world: what lies on a way, what touches a shape, what is near. Nothing here changes it, so many threads may ask at once.
#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/rigid/shapes/ray.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

// A body, or the whole to which it belongs.
bool World::is(BodyId asked, std::uint32_t slot) const {
    const std::uint32_t whole = bodies_[slot].lead;
    return (asked.slot == slot && asked.round == bodies_[slot].round) || (asked.slot == whole && asked.round == bodies_[whole].round);
}

bool World::is_asked(std::uint32_t slot, const Asking& asking) const {
    const Body& b = bodies_[slot];
    return b.alive && b.limbs.empty() && (b.layers & asking.layers) != 0 && !is(asking.but, slot);
}

// Those whose boxes touch this one, in the order of the bodies: who asks counts on that, so that the same world always gives the same answer.
std::span<const std::uint32_t> World::near(const Place& low, const Place& high, During time) const {
    thread_local std::vector<std::uint32_t> found;
    found.clear();
    const Box box = box_round(low, high);
    const auto note = [&](std::uint32_t slot) {
        // The tree keeps boxes a little larger, and how much depends on what has happened. The answer must depend only on where things are.
        if (touch_each_other(place_of(slot, time), box)) {
            found.push_back(slot);
        }
    };
    still_.touching(box, note);
    awake_places_.touching(box, note);
    std::ranges::sort(found);
    return found;
}

float World::gives(BodyId id, Vec3 from_middle, Vec3 push) const {
    const Body& b = lead(id);
    const Vec3 arm = from_middle + from_lead(id);
    return b.per_kilo > 0 ? b.per_kilo + dot(cross(b.loose * cross(arm, push), arm), push) : 0;
}

std::optional<Met> World::first_on(Place from, Vec3 way, float radius, const Asking& asking) const {
    std::optional<Met> met;
    float first = 1;
    const Vec3 half_way = way * 0.5f;
    const float around = length(half_way) + radius;
    const auto look_at = [&](std::uint32_t i) {
        const Body& b = bodies_[i];
        const Vec3 start = from - b.where.at, middle = start + half_way;
        if (!is_asked(i, asking) || (!b.ground && dot(middle, middle) > (around + b.reach) * (around + b.reach))) {
            return first;
        }
        Vec3 out;
        float part = 1;
        if (b.ground) {
            const Quat in = back(b.where.turn);
            const Vec3 at = engine::turned(in, start), by = engine::turned(in, way);
            part = radius > 0 ? b.ground->stops_ball(at, by, radius, &out) : b.ground->stops(at, by, 0, &out);
            out = part < 1 ? engine::turned(b.where.turn, out) : out;
        } else {
            part = radius > 0 ? ball_enters(b.solid, b.where.turn, start, way, radius, &out) : enters(b.solid, b.where.turn, start, way, &out);
        }
        if (part < first || (met && part == first && i < met->body.slot)) {  // of two at once the first in the order of the bodies
            first = part;
            met = Met{.body = {i, b.round}, .part = part, .at = from + (way * part - out * radius), .out = out};
        }
        return first;
    };
    still_.on_way(from, way, radius, look_at);
    const Vec3 wide{radius, radius, radius}, low{std::min(way.x, 0.0f), std::min(way.y, 0.0f), std::min(way.z, 0.0f)}, high{std::max(way.x, 0.0f), std::max(way.y, 0.0f), std::max(way.z, 0.0f)};
    awake_places_.touching(box_round(from + (low - wide), from + (high + wide)), look_at);
    return met;
}

void World::meet(const Solid& solid, const Transform& where, float reach, std::vector<Meeting>& out, const Asking& asking, Fine fine) const {
    std::vector<Touch> found;
    const float around = length(outside(solid)) + reach;
    const Vec3 all_round{around, around, around};
    for (const std::uint32_t i : near(where.at + all_round * -1, where.at + all_round, During::now)) {
        const Body& b = bodies_[i];
        const Vec3 offset = where.at - b.where.at;
        if (!is_asked(i, asking) || (!b.ground && dot(offset, offset) > (around + b.reach) * (around + b.reach))) {
            continue;
        }
        found.clear();
        if (b.ground) {
            const Quat in = back(b.where.turn);
            b.ground->touch(solid, in * where.turn, engine::turned(in, offset), reach, found, fine);
        } else {
            found.push_back(rigid::touch(b.solid, b.where.turn, solid, where.turn, offset, reach, fine));
        }
        for (const Touch& t : found) {
            const auto to_world = [&](Vec3 v) { return b.ground ? engine::turned(b.where.turn, v) : v; };
            for (int k = 0; k < t.count; ++k) {
                const TouchPoint& p = t.point[static_cast<std::size_t>(k)];
                const Vec3 on_body = to_world(p.on_a);
                out.push_back({{i, b.round}, to_world(t.away), p.gap, to_world(p.on_b), on_body, velocity({i, b.round}) + cross(spin({i, b.round}), on_body)});
            }
        }
    }
}

void World::passing(Place middle, float reach, std::vector<Passing>& out) const {
    const Vec3 all_round{reach, reach, reach};
    for (const std::uint32_t i : near(middle + all_round * -1, middle + all_round, During::last_step)) {
        const Body& b = bodies_[i];
        if (!b.alive || !b.limbs.empty() || bodies_[b.lead].per_kilo <= 0) {
            continue;
        }
        const Vec3 half_way = b.moved * 0.5f, offset = b.where.at - middle - half_way;  // from the middle of its way
        const float all = reach + b.reach + length(half_way);
        if (dot(offset, offset) <= all * all) {
            out.push_back({{i, b.round}, b.solid, b.where, b.moved});
        }
    }
}

void World::around(Place middle, float reach, std::vector<Standing>& out, const Asking& asking) const {
    const Vec3 all_round{reach, reach, reach};
    for (const std::uint32_t i : near(middle + all_round * -1, middle + all_round, During::now)) {
        const Body& b = bodies_[i];
        const Vec3 offset = b.where.at - middle;
        if (is_asked(i, asking) && (b.ground || dot(offset, offset) <= (reach + b.reach) * (reach + b.reach))) {  // ground may lie far from its own middle
            out.push_back({{i, b.round}, b.solid, b.where, b.ground.get(), b.reach, bodies_[b.lead].per_kilo > 0});
        }
    }
}

}  // namespace engine::rigid
