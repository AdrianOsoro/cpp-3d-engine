#include "engine/view/sun_view.hpp"

#include <algorithm>
#include <cmath>

namespace engine {

namespace {

// How many frames a map may wait if only its casters have changed. The wider a map, the coarser it is and the further away is
// what it shows: there nobody notices a shadow that comes a third of a second late.
constexpr std::array<int, kMostSunMaps> kPatience{1, 3, 8, 20};

double dot(Place a, Place b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Place cross(Place a, Place b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Place unit(Place a) {
    const double by = 1 / std::sqrt(dot(a, a));
    return {a.x * by, a.y * by, a.z * by};
}

}  // namespace

SunRules sun_rules(ShadowQuality quality) {
    switch (quality) {
        case ShadowQuality::normal: return {4, 2048, {24, 96, 384, 1536}};
        case ShadowQuality::fine: return {4, 4096, {32, 128, 512, 2048}};
        case ShadowQuality::off: break;
    }
    return {};
}

SunAxes::SunAxes(Vec3 to_sun) {
    away = unit(Place{-static_cast<double>(to_sun.x), -static_cast<double>(to_sun.y), -static_cast<double>(to_sun.z)});
    const bool overhead = std::abs(away.y) > 0.999;  // then "up" does not say which way to turn
    right = unit(cross(away, overhead ? Place{0, 0, -1} : Place{0, 1, 0}));
    up = cross(right, away);
}

Place SunAxes::seen(Place from, Place to) const {
    const Place way{to.x - from.x, to.y - from.y, to.z - from.z};
    return {dot(way, right), dot(way, up), dot(way, away)};
}

Place sun_map_middle(const SunAxes& axes, const SunRules& rules, std::size_t map, Place eye) {
    const Place at = axes.seen({}, eye);
    const auto whole = [](double value, double step) { return std::round(value / step) * step; };
    // The depth need not be so fine, but it has steps as well, so that the numbers in the map stay the same too.
    const double x = whole(at.x, rules.texel(map)), y = whole(at.y, rules.texel(map)), z = whole(at.z, rules.radius[map] / 16);
    const auto along = [&](double right, double up, double away) { return right * x + up * y + away * z; };
    return {along(axes.right.x, axes.up.x, axes.away.x), along(axes.right.y, axes.up.y, axes.away.y), along(axes.right.z, axes.up.z, axes.away.z)};
}

bool sun_map_sees(const SunAxes& axes, const SunRules& rules, std::size_t map, Place middle, Place low, double edge) {
    const double half = edge / 2;
    const Place at = axes.seen(middle, {low.x + half, low.y + half, low.z + half});
    const auto reach = [&](Place axis) { return half * (std::abs(axis.x) + std::abs(axis.y) + std::abs(axis.z)); };
    const double radius = rules.radius[map];
    return std::abs(at.x) < radius + reach(axes.right) && std::abs(at.y) < radius + reach(axes.up) && at.z < radius * kDeep + reach(axes.away);
}

void SunTurns::casters_changed() {
    for (Map& map : maps_) {
        map.changed = true;
    }
}

std::size_t SunTurns::next(const SunAxes& axes, const SunRules& rules, Place eye, std::array<SunTurn, kMostSunMaps>& out) {
    std::size_t count = 0;
    std::optional<std::size_t> best;
    double most = 0;
    const auto moved = [&](std::size_t i) {  // 1: it would no longer reach far enough
        const Place middle = *maps_[i].middle, way{eye.x - middle.x, eye.y - middle.y, eye.z - middle.z};
        return std::sqrt(dot(way, way)) / (rules.radius[i] * kMayMove[i]);
    };
    const auto draw = [&](std::size_t i) {
        // From half the way on it moves, as soon as no other map needs its turn more, so that seldom two fall into one frame.
        const bool moves = !maps_[i].middle || moved(i) > 0.5;
        const Place middle = moves ? sun_map_middle(axes, rules, i, eye) : *maps_[i].middle;
        out[count++] = {i, middle, moves};
        maps_[i] = {middle, false, 0};
    };
    for (std::size_t i = 0; i < rules.maps; ++i) {
        Map& map = maps_[i];
        ++map.waited;
        if (!map.middle || moved(i) > 1) {
            draw(i);
            continue;
        }
        const double urgency = std::max(moved(i) > 0.5 ? 2 * moved(i) : 0.0, map.changed ? static_cast<double>(map.waited) / kPatience[i] : 0.0);
        if (urgency >= 1 && urgency > most) {
            most = urgency;
            best = i;
        }
    }
    if (count == 0 && best) {
        draw(*best);
    }
    return count;
}

}  // namespace engine
