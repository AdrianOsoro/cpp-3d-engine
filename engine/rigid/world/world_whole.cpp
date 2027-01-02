// Wholes: several solids that are one body, such as a table, a hammer or a wall of blocks. Each solid keeps a slot of its own, so that everybody who
// looks for bodies finds it as any other, but it has no weight there: what pushes it pushes the whole, which has a slot without a solid.
#include <algorithm>
#include <stdexcept>

#include "engine/rigid/shapes/hull_touch.hpp"
#include "engine/rigid/shapes/weight.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

Solid solid_in(const Setup& s) {
    if (!s.hull && s.solid.shape == Shape::hull) {
        throw std::invalid_argument("a body keeps its hull: give it as Setup::hull, not as its solid");
    }
    if (s.hull) {
        ready_for_hulls();
        return solid_of(*s.hull);
    }
    return s.solid;
}

Heavy weight_in(const Setup& s) {
    if (!s.weight) {
        return {weight_of(solid_in(s), s.density), {}};
    }
    if (s.ground) {
        throw std::invalid_argument("ground never moves, so it cannot have a weight of its own");
    }
    (void)solid_in(s);
    return checked(*s.weight);
}

BodyId World::add_whole(std::span<const Setup> parts, Vec3 velocity, Vec3 spin) {
    if (parts.empty() || std::ranges::any_of(parts, [](const Setup& s) { return s.ground != nullptr; })) {
        throw std::invalid_argument("a whole is made of solids, not of ground");
    }
    const Place from = parts.front().where.at;
    const bool moves = std::ranges::all_of(parts, [](const Setup& s) { return s.density > 0 || s.weight; });
    std::vector<Heavy> heavy;
    for (const Setup& s : parts) {
        const Heavy own = moves || s.weight ? weight_in(s) : Heavy{weight_of(solid_in(s), 1), {}};
        heavy.push_back({own.weight, Local{s.where.at - from, evened(s.where.turn)} * own.at});
    }
    const Together all = together(heavy);
    const std::uint32_t lead = take_slot();
    bodies_[lead].where = {from + all.at.at, all.at.turn};
    if (moves) {
        bodies_[lead].per_kilo = 1 / all.weight.mass, bodies_[lead].heavy = all.weight.heavy;
        bodies_[lead].velocity = velocity, bodies_[lead].spin = spin;
    }
    if (moves) {
        is_awake(lead);
    }
    set_loose(bodies_[lead]);
    std::vector<std::uint32_t> limbs;
    float reach = 0, size = rules_.coarsest;
    for (const Setup& s : parts) {
        const std::uint32_t slot = take_slot();
        Body& b = bodies_[slot];
        const Body& whole = bodies_[lead];
        dress(b, s);
        b.lead = lead;
        const Quat in = back(whole.where.turn);
        b.lies = {engine::turned(in, b.where.at - whole.where.at), in * b.where.turn};
        reach = std::max(reach, length(b.lies.at) + b.reach), size = std::min(size, b.size);
        limbs.push_back(slot);
    }
    bodies_[lead].reach = reach, bodies_[lead].size = size, bodies_[lead].sleeps = std::ranges::all_of(parts, &Setup::sleeps);
    bodies_[lead].limbs = std::move(limbs);
    follow(bodies_[lead]);
    each_solid(lead, [&](std::uint32_t slot) { still_.put(slot, place_of(slot, During::last_step)); });
    ++alive_;
    return {lead, bodies_[lead].round};
}

BodyId World::whole(BodyId id) const {
    const std::uint32_t lead = bodies_[id.slot].lead;
    return {lead, bodies_[lead].round};
}

BodyId World::limb(BodyId whole, std::size_t i) const {
    const std::uint32_t slot = bodies_[whole.slot].limbs[i];
    return {slot, bodies_[slot].round};
}

// The limbs go where their whole went. What they did in this step is known from where they were.
void World::follow(const Body& whole) {
    for (const std::uint32_t slot : whole.limbs) {
        Body& b = bodies_[slot];
        const Vec3 arm = engine::turned(whole.where.turn, b.lies.at);
        const Place at = whole.where.at + arm;
        b.moved = at - b.where.at;
        b.where = {at, evened(whole.where.turn * b.lies.turn)};
        b.velocity = whole.velocity + cross(whole.spin, arm);
        b.spin = whole.spin;
    }
}

void World::shift(std::uint32_t slot, Vec3 by) {
    Body& lead = bodies_[bodies_[slot].lead];
    lead.where.at = lead.where.at + by, lead.moved = lead.moved + by;
    for (const std::uint32_t limb : lead.limbs) {
        bodies_[limb].where.at = bodies_[limb].where.at + by, bodies_[limb].moved = bodies_[limb].moved + by;
    }
}

}  // namespace engine::rigid
