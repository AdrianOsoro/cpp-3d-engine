#include "engine/view/sun_view.hpp"

#include <algorithm>
#include <cmath>

namespace engine {

namespace {

// How many frames a map may wait if only its casters have changed, or the sun has moved on. The wider a map, the coarser it is and
// the further away is what it shows: there nobody notices a shadow that comes a third of a second late.
constexpr std::array<int, kMostSunMaps> kPatience{1, 3, 8, 20};

double dot(Place a, Place b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

}  // namespace

SunRules sun_rules(ShadowQuality quality) {
    switch (quality) {  // texels of 1/64, 1/16, 1/4 and 1 metre in both
        case ShadowQuality::normal: return {4, 3072, {24, 96, 384, 1536}};
        case ShadowQuality::fine: return {4, 4096, {32, 128, 512, 2048}};
        case ShadowQuality::off: break;
    }
    return {};
}

SunRules moving_sun_rules(ShadowQuality quality) {
    SunRules rules = sun_rules(quality);
    if (rules.maps > 0) {
        rules.maps = kMovingMaps;
        rules.radius = {rules.radius[0] / 4, rules.radius[0], rules.radius[1]};
    }
    rules.texels = std::max(rules.texels / 2, 1);  // half as fine as the land's
    return rules;
}

SunAxes::SunAxes(Vec3 towards) : to_sun(towards) {
    const std::array<double, 3> sun{static_cast<double>(to_sun.x), static_cast<double>(to_sun.y), static_cast<double>(to_sun.z)};
    const auto length = [&](std::size_t i) { return std::abs(sun[i]); };
    // The map lies on the plane that the sun looks at most directly: on the ground if it stands high.
    const std::size_t flat = length(1) >= length(0) && length(1) >= length(2) ? 1 : length(0) >= length(2) ? 0 : 2;
    const std::size_t across = flat == 0 ? 2 : 0, along = flat == 1 ? 2 : 1;
    std::array<double, 3> r{}, u{}, a{};
    r[across] = u[along] = 1;
    r[flat] = -sun[across] / sun[flat];  // one metre higher, and the shadow falls so much further to the side
    u[flat] = -sun[along] / sun[flat];
    a[flat] = sun[flat] > 0 ? -1 : 1;
    right = {r[0], r[1], r[2]};
    up = {u[0], u[1], u[2]};
    away = {a[0], a[1], a[2]};
    // A face nearly along the rays gets hardly any light, so its steepness need not be exact, only finite.
    const auto steep = [&](std::size_t axis) { return static_cast<float>(length(flat) / std::copysign(std::max(length(axis), 0.01), sun[axis])); };
    steep_right = steep(across);
    steep_up = steep(along);
}

Place SunAxes::seen(Place from, Place to) const {
    const Place way{to.x - from.x, to.y - from.y, to.z - from.z};
    return {dot(way, right), dot(way, up), dot(way, away)};
}

Place SunAxes::place(Place seen) const {
    const Place height{away.x * seen.z, away.y * seen.z, away.z * seen.z};
    const double r = seen.x - dot(height, right), u = seen.y - dot(height, up);  // slid back to where it was
    return away.y != 0 ? Place{r, height.y, u} : away.x != 0 ? Place{height.x, u, r} : Place{r, u, height.z};
}

double SunAxes::stretch() const { return std::sqrt(std::max(dot(right, right), dot(up, up))); }

Place sun_map_middle(const SunAxes& axes, const SunRules& rules, std::size_t map, Place eye) {
    const Place at = axes.seen({}, eye);
    const auto whole = [](double value, double step) { return std::round(value / step) * step; };
    // The height need not be so fine, but it has steps as well, so that the numbers in the map stay the same too.
    return axes.place({whole(at.x, rules.texel(map)), whole(at.y, rules.texel(map)), whole(at.z, rules.radius[map] / 16)});
}

double sun_map_left(const SunAxes& axes, const SunRules& rules, std::size_t map, Place middle, Place eye) {
    const Place way = axes.seen(middle, eye);
    return std::max({std::abs(way.x), std::abs(way.y), std::abs(way.z) / kDeep}) / (rules.radius[map] * kMayMove[map]);
}

bool sun_map_sees(const SunAxes& axes, const SunRules& rules, std::size_t map, Place middle, Place low, double edge) {
    const double half = edge / 2;
    const Place at = axes.seen(middle, {low.x + half, low.y + half, low.z + half});
    const auto reach = [&](Place axis) { return half * (std::abs(axis.x) + std::abs(axis.y) + std::abs(axis.z)); };
    const double radius = rules.radius[map];
    return std::abs(at.x) < radius + reach(axes.right) && std::abs(at.y) < radius + reach(axes.up) && at.z < radius * kDeep + reach(axes.away);
}

void add_to_area(SunArea& area, const SunAxes& axes, Place eye, Place low, double edge, double margin) {
    const double half = edge / 2;
    const Place at = axes.seen(eye, {low.x + half, low.y + half, low.z + half});
    const auto reach = [&](Place axis) { return half * (std::abs(axis.x) + std::abs(axis.y) + std::abs(axis.z)) + margin; };
    const std::array<double, 2> middle{at.x, at.y}, far{reach(axes.right), reach(axes.up)};
    const bool first = area.empty();
    for (std::size_t i = 0; i < 2; ++i) {
        const auto from = static_cast<float>(middle[i] - far[i]), to = static_cast<float>(middle[i] + far[i]);
        area.low[i] = first ? from : std::min(area.low[i], from);
        area.high[i] = first ? to : std::max(area.high[i], to);
    }
}

void SunTurns::casters_changed() {
    for (Map& map : maps_) {
        map.changed = true;
    }
}

std::size_t SunTurns::next(const SunAxes& axes, const SunRules& rules, Place eye, std::array<SunTurn, kMostSunMaps>& out, bool busy) {
    std::size_t count = 0;
    std::optional<std::size_t> best;
    double most = 0;
    const auto moved = [&](std::size_t i) { return sun_map_left(maps_[i].axes, rules, i, *maps_[i].middle, eye); };
    const auto turned = [&](std::size_t i) { return !(maps_[i].axes.to_sun == axes.to_sun); };
    const auto draw = [&](std::size_t i, bool at_once) {
        // From half the way on it moves, as soon as no other map needs its turn more, so that seldom two fall into one frame.
        const bool moves = !maps_[i].middle || turned(i) || moved(i) > 0.5;
        const Place middle = moves ? sun_map_middle(axes, rules, i, eye) : *maps_[i].middle;
        out[count++] = {i, axes, middle, at_once, moves};
        maps_[i] = {middle, axes, false, 0};
    };
    for (std::size_t i = 0; i < rules.maps; ++i) {
        Map& map = maps_[i];
        ++map.waited;
        if (!map.middle || moved(i) > 1) {
            draw(i, true);
            continue;
        }
        const double urgency = std::max(moved(i) > 0.5 ? 2 * moved(i) : 0.0, map.changed || turned(i) ? static_cast<double>(map.waited) / kPatience[i] : 0.0);
        if (urgency >= 1 && urgency > most) {
            most = urgency;
            best = i;
        }
    }
    if (count == 0 && best && !busy) {
        draw(*best, false);
    }
    return count;
}

}  // namespace engine
