#include "engine/rigid/effects/zones.hpp"

#include <algorithm>
#include <tuple>

#include "engine/rigid/shapes/on_way.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

// Who is inside goes only when they are this far out. Else a crate that rests on the edge and trembles would come and go all the time.
constexpr float kOut = 0.01F;  // metres

auto order(const Visitor& who) { return std::tuple(who.is_guest, who.guest, who.body.slot, who.body.round); }

}  // namespace

ZoneId Zones::add(const Solid& solid, const Transform& where) {
    if (free_.empty()) {
        free_.push_back(static_cast<std::uint32_t>(zones_.size()));
        zones_.emplace_back();
    }
    const std::uint32_t slot = free_.back();
    free_.pop_back();
    Zone& zone = zones_[slot];
    zone.solid = solid, zone.where = where, zone.alive = true;
    zone.inside.clear();
    return {slot, zone.round};
}

bool Zones::remove(ZoneId id) {
    if (!alive(id)) {
        return false;
    }
    Zone& zone = zones_[id.slot];
    zone.alive = false, ++zone.round;
    free_.push_back(id.slot);
    return true;
}

void Zones::see(const Zone& zone, const Visitor& who, const Solid& solid, const Transform& where, Vec3 moved) {
    const bool was = std::ranges::binary_search(zone.inside, order(who), {}, order);
    if (touches(zone.solid, zone.where, solid, where, was ? kOut : 0)) {
        seen_.push_back({who, true});
    } else if (!was && length(moved) > thinnest(solid)) {
        Places places;
        if (touches_on_way(zone.solid, zone.where, solid, where, moved, 0, &places)) {
            seen_.push_back({who, false});
        } else if (places.wanted > places.most) {
            ++coarse_;
        }
    }
}

void Zones::compare(std::uint32_t slot) {
    Zone& zone = zones_[slot];
    const ZoneId id{slot, zone.round};
    std::size_t old = 0;
    const auto gone_before = [&](const Seen* next) {
        for (; old < zone.inside.size() && (next == nullptr || order(zone.inside[old]) < order(next->who)); ++old) {
            events_.push_back({id, zone.inside[old], false});
        }
    };
    for (const Seen& seen : seen_) {
        gone_before(&seen);
        if (old < zone.inside.size() && zone.inside[old] == seen.who) {
            ++old;  // still there
            continue;
        }
        events_.push_back({id, seen.who, true});
        if (!seen.stays) {
            events_.push_back({id, seen.who, false});
        }
    }
    gone_before(nullptr);
    zone.inside.clear();
    for (const Seen& seen : seen_) {
        if (seen.stays) {
            zone.inside.push_back(seen.who);
        }
    }
}

std::span<const ZoneEvent> Zones::look(const World& world, std::span<const Guest> guests) {
    events_.clear();
    guests_.assign(guests.begin(), guests.end());
    std::ranges::sort(guests_, {}, &Guest::name);
    for (std::uint32_t slot = 0; slot < zones_.size(); ++slot) {
        const Zone& zone = zones_[slot];
        if (!zone.alive) {
            continue;
        }
        near_.clear(), seen_.clear();
        world.passing(zone.where.at, length(outside(zone.solid)) + kOut, near_);
        for (const Passing& p : near_) {
            see(zone, {.body = p.body}, p.solid, p.where, p.moved);
        }
        for (const Guest& guest : guests_) {
            see(zone, {.body = {}, .guest = guest.name, .is_guest = true}, guest.solid, guest.where, guest.moved);
        }
        compare(slot);
    }
    return events_;
}

}  // namespace engine::rigid
