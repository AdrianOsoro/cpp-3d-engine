// Wholes: several solids that are one body, such as a table, a hammer or a wall of blocks. Each solid keeps a slot of its own, so that everybody who
// looks for bodies finds it as any other, but it has no weight there: what pushes it pushes the whole, which has a slot without a solid.
#include <algorithm>
#include <stdexcept>

#include "engine/rigid/weight.hpp"
#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

BodyId World::add_whole(std::span<const Setup> parts, Vec3 velocity, Vec3 spin) {
    if (parts.empty() || std::ranges::any_of(parts, [](const Setup& s) { return s.ground != nullptr; })) {
        throw std::invalid_argument("a whole is made of solids, not of ground");
    }
    const Place from = parts.front().where.at;
    const bool moves = std::ranges::all_of(parts, [](const Setup& s) { return s.density > 0; });
    std::vector<Heavy> heavy;
    for (const Setup& s : parts) {
        heavy.push_back({weight_of(s.solid, moves ? s.density : 1), {s.where.at - from, evened(s.where.turn)}});
    }
    const Together all = together(heavy);
    const std::uint32_t lead = take_slot();
    bodies_[lead].where = {from + all.at.at, all.at.turn};
    if (moves) {
        bodies_[lead].per_kilo = 1 / all.weight.mass, bodies_[lead].heavy = all.weight.heavy;
        bodies_[lead].velocity = velocity, bodies_[lead].spin = spin;
    }
    set_loose(bodies_[lead]);
    std::vector<std::uint32_t> limbs;
    float reach = 0;
    for (const Setup& s : parts) {
        const std::uint32_t slot = take_slot();
        Body& b = bodies_[slot];
        const Body& whole = bodies_[lead];
        dress(b, s);
        b.lead = lead;
        const Quat in = back(whole.where.turn);
        b.lies = {engine::turned(in, b.where.at - whole.where.at), in * b.where.turn};
        reach = std::max(reach, length(b.lies.at) + b.reach);
        limbs.push_back(slot);
    }
    bodies_[lead].reach = reach;
    bodies_[lead].limbs = std::move(limbs);
    follow(bodies_[lead]);
    note_place(lead);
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

void World::note_place(std::uint32_t slot) {
    const Body& lead = bodies_[bodies_[slot].lead];
    const auto note = [&](std::uint32_t one) {
        const Body& b = bodies_[one];
        const Bound now = bound_of(one, 0);
        // On its way it was also there where it came from, and turned otherwise.
        const float turned = 2 * std::hypot(lead.turned.x, lead.turned.y, lead.turned.z) * b.reach;
        const Vec3 low{std::min(-b.moved.x, 0.0f) - turned, std::min(-b.moved.y, 0.0f) - turned, std::min(-b.moved.z, 0.0f) - turned};
        const Vec3 high{std::max(-b.moved.x, 0.0f) + turned, std::max(-b.moved.y, 0.0f) + turned, std::max(-b.moved.z, 0.0f) + turned};
        places_.put(one, box_round(Place{now.x0, now.y0, now.z0} + low, Place{now.x1, now.y1, now.z1} + high));
    };
    if (lead.limbs.empty()) {
        note(slot);
    }
    for (const std::uint32_t limb : lead.limbs) {
        note(limb);
    }
}

}  // namespace engine::rigid
