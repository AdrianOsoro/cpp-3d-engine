// What one can ask the world: what lies on a way, what touches a shape, what is near. Nothing here changes it, so many threads may ask at once.
#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/rigid/ray.hpp"
#include "engine/rigid/world.hpp"
#include "engine/rigid/world_parts.hpp"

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
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        const Vec3 start = from - b.where.at, middle = start + half_way;
        if (!is_asked(i, asking) || (!b.ground && dot(middle, middle) > (around + b.reach) * (around + b.reach))) {
            continue;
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
        if (part < first) {
            first = part;
            met = Met{.body = {i, b.round}, .part = part, .at = from + (way * part - out * radius), .out = out};
        }
    }
    return met;
}

void World::meet(const Solid& solid, const Transform& where, float reach, std::vector<Meeting>& out, const Asking& asking) const {
    std::vector<Touch> found;
    const float around = length(outside(solid)) + reach;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        const Vec3 offset = where.at - b.where.at;
        if (!is_asked(i, asking) || (!b.ground && dot(offset, offset) > (around + b.reach) * (around + b.reach))) {
            continue;
        }
        found.clear();
        if (b.ground) {
            const Quat in = back(b.where.turn);
            b.ground->touch(solid, in * where.turn, engine::turned(in, offset), reach, found);
        } else {
            found.push_back(rigid::touch(b.solid, b.where.turn, solid, where.turn, offset, reach));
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
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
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
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        const Vec3 offset = b.where.at - middle;
        if (is_asked(i, asking) && (b.ground || dot(offset, offset) <= (reach + b.reach) * (reach + b.reach))) {  // ground may lie far from its own middle
            out.push_back({{i, b.round}, b.solid, b.where, b.ground.get(), b.reach, bodies_[b.lead].per_kilo > 0});
        }
    }
}

}  // namespace engine::rigid
