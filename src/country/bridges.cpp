#include "country/bridges.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace {

constexpr std::size_t kShortSpan = 40;    // below this, pillars will do
constexpr std::size_t kLongSpan = 150;    // from here on, towers with cables
constexpr double kDeepValley = 22;
constexpr double kStoneAbove = 6;         // small roads higher than this over the ground get stone arches
constexpr double kEdge = 14.5;            // arches and towers stand this far from a freeway's middle, just outside the deck

struct Span {
    std::size_t first, last;  // both on the bridge
    BridgeStyle style;
};

std::vector<Span> spans_of(const Atlas& atlas, const Highway& road) {
    std::vector<Span> spans;
    const auto& points = road.points;
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (points[i].carried != Carried::bridge) {
            continue;
        }
        const std::size_t first = i;
        double highest = 0;
        std::size_t wet = 0;
        while (i < points.size() && points[i].carried == Carried::bridge) {
            const double land = atlas.ground(points[i].x, points[i].z);
            highest = std::max(highest, points[i].height - std::max<double>(sea_level, land));
            wet += land < sea_level ? 1 : 0;
            ++i;
        }
        const std::size_t last = i - 1, length = last - first;
        BridgeStyle style = BridgeStyle::beam;
        if (road.kind == RoadKind::freeway) {
            // Over dry land there is always room for pillars, so only water and deep valleys need more.
            const bool wide = wet > length / 3 || highest > kDeepValley;
            style = !wide || length < kShortSpan ? BridgeStyle::beam : length >= kLongSpan ? BridgeStyle::cables : BridgeStyle::arch;
        } else if (road.kind == RoadKind::rail || (road.kind == RoadKind::paved && highest > kStoneAbove && length > 24)) {
            style = BridgeStyle::viaduct;
        }
        spans.push_back({first, last, style});
    }
    return spans;
}

class Builder {
public:
    Builder(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) : w_(world), atlas_(atlas), height_(height), layers_(layers) {
        steel_ = w_.mix({{"white_concrete", 5}, {"smooth_quartz", 1}});
        pier_ = w_.mix({{"smooth_stone", 3}, {"light_gray_concrete", 3}, {"andesite", 1}});
    }

    void run() {
        for (const auto& road : layers_.roads) {
            for (const Span& span : spans_of(atlas_, *road)) {
                if (span.style == BridgeStyle::arch) {
                    arches(*road, span);
                } else if (span.style == BridgeStyle::cables) {
                    cables(*road, span);
                }
            }
        }
    }

private:
    struct Place {
        int x, y, z;
    };
    // `side` blocks to the right of the road's middle, `up` above its surface.
    static Place place(const RoadPoint& p, double side, double up) {
        return {static_cast<int>(std::floor(p.x - p.along_z * side)), static_cast<int>(std::floor(p.height + up)), static_cast<int>(std::floor(p.z + p.along_x * side))};
    }
    void set(const Place& at, BlockId block) { w_.set(at.x, at.y, at.z, block); }
    void set(const Place& at, const Mix& mix) { w_.set(at.x, at.y, at.z, mix.at(at.x, at.y, at.z)); }

    int land(const Place& at) const {
        const int x = at.x - w_.x0(), z = at.z - w_.z0();
        return Map<int>::inside(x, z) ? static_cast<int>(height_(x, z)) : bottom_y;
    }

    // A column from the ground up to just under the deck, square and a little wider at its foot.
    void leg(const RoadPoint& p, double side, double top, int half) {
        const int base = land(place(p, side, 0));
        for (double u = -half; u <= half; u += 0.5) {
            for (double v = -half; v <= half; v += 0.5) {
                const RoadPoint q{p.x + p.along_x * u, p.z + p.along_z * u, p.height, p.along_x, p.along_z, 0, p.carried};
                Place at = place(q, side + v, top);
                const int highest = at.y;
                for (at.y = std::min(base, land(at)); at.y <= highest; ++at.y) {
                    set(at, pier_);
                }
            }
        }
    }

    // The whole width of the road at one place along it.
    void beam(const RoadPoint& p, double half, double up, int thick, const Mix& mix) {
        for (double side = -half; side <= half; side += 0.5) {
            for (int k = 0; k < thick; ++k) {
                for (double u = -0.5; u <= 0.5; u += 0.5) {
                    const RoadPoint q{p.x + p.along_x * u, p.z + p.along_z * u, p.height, p.along_x, p.along_z, 0, p.carried};
                    set(place(q, side, up - k), mix);
                }
            }
        }
    }

    // Two white arches above the edges of the deck, which hangs from them.
    void arches(const Highway& road, const Span& span) {
        constexpr double kLongest = 96;
        const auto length = static_cast<double>(span.last - span.first);
        const int count = static_cast<int>(std::ceil(length / kLongest));
        const double each = length / count, rise = std::clamp(each / 4.6, 9.0, 20.0);
        for (std::size_t i = span.first; i <= span.last; ++i) {
            const RoadPoint& p = road.points[i];
            const double t = std::fmod(static_cast<double>(i - span.first), each) / each;
            const double up = rise * 4 * t * (1 - t);
            const double next = rise * 4 * (t + 1 / each) * (1 - t - 1 / each);
            for (const double side : {-kEdge, kEdge}) {
                const double low = std::min(up, next), high = std::max(up, next);
                for (double k = low; k <= high + 1.5; k += 0.5) {
                    set(place(p, side, k), steel_);
                    set(place(p, side - std::copysign(0.5, side), k), steel_);
                }
                if (i % 5 == 0 && up > 3) {
                    for (double k = 1; k < low; ++k) {
                        set(place(p, side, k), w_.id("iron_chain[axis=y]"));
                    }
                }
                // The deck reaches out to the arch.
                for (int k = 0; k <= kDeck; ++k) {
                    set(place(p, side, -k), pier_);
                }
            }
            // Struts tie the two together where traffic fits under them.
            if (i % 12 == 0 && up > 9) {
                beam(p, kEdge, up, 1, steel_);
            }
        }
        for (int i = 0; i <= count; ++i) {
            const RoadPoint& p = road.points[std::min(span.last, span.first + static_cast<std::size_t>(i * each))];
            if (!on_road_below(p)) {
                for (const double side : {-kEdge + 1, kEdge - 1}) {
                    leg(p, side, -kDeck - 1, 2);
                }
                beam(p, kEdge, -kDeck - 1, 2, pier_);
            }
        }
    }

    bool on_road_below(const RoadPoint& p) const {
        for (double side = -kEdge; side <= kEdge; side += 2) {
            const Place at = place(p, side, 0);
            const int x = at.x - w_.x0(), z = at.z - w_.z0();
            if (Map<int>::inside(x, z) && layers_.minor(x, z).point != nullptr && layers_.minor(x, z).out < 3) {
                return true;
            }
        }
        return false;
    }

    void cables(const Highway& road, const Span& span) {
        constexpr double kWidest = 170;  // from tower to tower
        const auto length = static_cast<double>(span.last - span.first);
        const int towers = std::max(1, static_cast<int>(std::lround(length / kWidest)));
        const double each = length / towers;
        // Never higher than the world allows.
        const double tall = std::clamp(each * 0.3, 26.0, 48.0);
        for (int i = 0; i < towers; ++i) {
            std::size_t at = span.first + static_cast<std::size_t>((i + 0.5) * each);
            for (int nudge = 0; nudge < 12 && on_road_below(road.points[at]); ++nudge) {
                at += 2;
            }
            const RoadPoint& p = road.points[at];
            const double top = std::min(tall, top_y - 6 - p.height);
            for (const double side : {-kEdge - 1, kEdge + 1}) {
                leg(p, side, top, 1);
                set(place(p, side, top + 1), w_.id("smooth_stone_slab[type=bottom]"));
                set(place(p, side, top + 2), w_.id("redstone_block"));  // warns aircraft
            }
            beam(p, kEdge + 2, -kDeck - 1, 3, pier_);
            beam(p, kEdge + 2, 11, 2, pier_);
            beam(p, kEdge + 1, top - 3, 2, pier_);
            // Stays fan out from the tower to both edges of the deck.
            constexpr int kEvery = 12;
            const int reach = static_cast<int>(each / 2) - 3;
            for (int out = kEvery; out <= reach; out += kEvery) {
                const double from = top - 2 - (1 - static_cast<double>(out) / reach) * (top - 14) * 0.75;
                for (const int way : {-1, 1}) {
                    const auto end = static_cast<std::ptrdiff_t>(at) + way * out;
                    if (end >= 0 && end < static_cast<std::ptrdiff_t>(road.points.size())) {
                        for (const int side : {-1, 1}) {
                            stay(p, side * (kEdge + 1), from, road.points[static_cast<std::size_t>(end)], side * (kEdge - 0.6));
                        }
                    }
                }
            }
        }
        // The deck is a little wider here, to hold the ends of the cables.
        for (std::size_t i = span.first; i <= span.last; ++i) {
            for (const double side : {-kEdge + 0.5, kEdge - 0.5}) {
                for (int k = 0; k <= kDeck; ++k) {
                    set(place(road.points[i], side, -k), pier_);
                }
            }
        }
        // Plain piers where the bridge begins and ends, and between the towers.
        for (int i = 0; i <= towers; ++i) {
            const RoadPoint& p = road.points[std::min(span.last, span.first + static_cast<std::size_t>(i * each))];
            if (!on_road_below(p)) {
                for (const double side : {-8.0, 8.0}) {
                    leg(p, side, -kDeck - 1, 1);
                }
                beam(p, 12, -kDeck - 1, 2, pier_);
            }
        }
    }

    void stay(const RoadPoint& from, double side_from, double up_from, const RoadPoint& to, double side_to) {
        const double ax = from.x - from.along_z * side_from, ay = std::floor(from.height) + up_from, az = from.z + from.along_x * side_from;
        const double bx = to.x - to.along_z * side_to, by = std::floor(to.height) + 1, bz = to.z + to.along_x * side_to;
        const double run = std::max(std::abs(bx - ax), std::abs(bz - az)), drop = ay - by;
        const int steps = static_cast<int>(std::ceil(std::max(run, drop)));
        const BlockId cable = w_.id("diorite_wall");
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int x = static_cast<int>(std::floor(lerp(ax, bx, t))), y = static_cast<int>(std::floor(lerp(ay, by, t))), z = static_cast<int>(std::floor(lerp(az, bz, t)));
            w_.set_if_air(x, y, z, cable);
        }
    }

    World& w_;
    const Atlas& atlas_;
    const Map<float>& height_;
    const RoadLayers& layers_;
    Mix steel_, pier_;
};

}  // namespace

std::vector<BridgeStyle> bridge_styles(const Atlas& atlas, const Highway& road) {
    std::vector<BridgeStyle> styles(road.points.size(), BridgeStyle::beam);
    for (const Span& span : spans_of(atlas, road)) {
        std::fill(styles.begin() + static_cast<std::ptrdiff_t>(span.first), styles.begin() + static_cast<std::ptrdiff_t>(span.last) + 1, span.style);
    }
    return styles;
}

void build_bridges(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) { Builder(world, atlas, height, layers).run(); }
