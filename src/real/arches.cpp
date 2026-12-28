#include "real/arches.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace real {

namespace {

// Spans and forms as the Victorian Heritage Database and the engineers' papers describe them; colours and the exact widths of
// piers are judged by eye. Princes Bridge: three arches of iron girders on bluestone piers with half columns of Harcourt
// granite, and lamps on the piers. Queens Bridge: five very flat spans of plate girders. Spencer Street: three low arches.
// Swan Street, which the map calls Olympic Boulevard here: five arches of concrete.
constexpr std::array kStyles{
    BridgeStyle{"Princes Bridge", 3, BridgeStyle::iron_arches, 4, true, true, "sandstone_wall", "cut_sandstone"},
    BridgeStyle{"Queens Bridge Street", 5, BridgeStyle::girders, 2, false, false, "iron_bars", "polished_deepslate"},
    BridgeStyle{"Spencer Street", 3, BridgeStyle::iron_arches, 3, false, false, "iron_bars", "stone_bricks"},
    BridgeStyle{"Olympic Boulevard", 5, BridgeStyle::concrete_arches, 3, false, false, "andesite_wall", "smooth_stone"},
};
constexpr double kNearCity = 1600;  // streets elsewhere may have the same names

bool inside(const Line& ring, Metres p) {
    bool in = false;
    for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        if ((ring[i].z > p.z) != (ring[j].z > p.z) && p.x < (ring[j].x - ring[i].x) * (p.z - ring[i].z) / (ring[j].z - ring[i].z) + ring[i].x) {
            in = !in;
        }
    }
    return in;
}

// From the map's outlines, which reach past this tile, so that the neighbour finds the same banks.
bool over_river(const Tile& tile, Metres p) {
    return std::ranges::any_of(tile.areas, [&](const Area& a) {
        return a.kind == AreaKind::river && inside(a.outline.outer, p) && std::ranges::none_of(a.outline.holes, [&](const Line& hole) { return inside(hole, p); });
    });
}

}  // namespace

float RiverBridge::to_pier(float t) const {
    const float span = length / static_cast<float>(style->spans);
    const float nearest = std::clamp(std::round(t / span), 1.f, static_cast<float>(style->spans - 1)) * span;
    return std::abs(t - nearest);
}

std::vector<RiverBridge> river_bridges(const Survey& s) {
    std::vector<RiverBridge> all;
    for (const BridgeStyle& style : kStyles) {
        const Course* axis = nullptr;
        for (const Course& c : s.courses) {
            const bool here = c.storey > 0 && c.way->name == style.street && std::hypot(c.way->points.front().x, c.way->points.front().z) < kNearCity;
            // The longest piece of its street: one deck can be cut into several where its lanes change.
            if (here && (axis == nullptr || c.length() > axis->length() + 0.01f || (c.length() > axis->length() - 0.01f && c.way->id < axis->way->id))) {
                axis = &c;
            }
        }
        if (axis == nullptr) {
            continue;
        }
        RiverBridge b;
        b.style = &style;
        const Metres middle = axis->at(axis->length() / 2).at;
        b.ahead = axis->ahead(axis->length() / 2);
        // From the middle to each bank, a pace at a time.
        constexpr int kFarthest = 140;
        const auto bank = [&](int way) {
            int k = 0;
            while (k < kFarthest && over_river(*s.tile, {middle.x + b.ahead.x * way * k, middle.z + b.ahead.z * way * k})) {
                ++k;
            }
            return k;
        };
        const int back = bank(-1), on = bank(1);
        if (back + on < 12 * style.spans || back == kFarthest || on == kFarthest) {
            continue;
        }
        b.from = {middle.x - b.ahead.x * back, middle.z - b.ahead.z * back};
        b.length = static_cast<float>(back + on);
        for (const Course& c : s.courses) {
            const Metres at = c.at(c.length() / 2).at, ahead = c.ahead(c.length() / 2);
            const double side = (at.z - b.from.z) * b.ahead.x - (at.x - b.from.x) * b.ahead.z, t = (at.x - b.from.x) * b.ahead.x + (at.z - b.from.z) * b.ahead.z;
            constexpr double kParallel = 0.985, kWidest = 24;
            if (c.storey != axis->storey || sort_of(*c.way) == Sort::train || std::abs(ahead.x * b.ahead.x + ahead.z * b.ahead.z) < kParallel || std::abs(side) > kWidest || t < 0 || t > b.length) {
                continue;
            }
            b.low = std::min(b.low, static_cast<float>(side) - c.half);
            b.high = std::max(b.high, static_cast<float>(side) + c.half);
        }
        b.water = kSea;
        all.push_back(b);
    }
    return all;
}

const RiverBridge* bridge_at(const std::vector<RiverBridge>& bridges, int x, int z, float beyond) {
    for (const RiverBridge& b : bridges) {
        const float t = b.t_at(x, z), side = b.side_at(x, z);
        if (t >= -4 && t <= b.length + 4 && side >= b.low - beyond && side <= b.high + beyond) {
            return &b;
        }
    }
    return nullptr;
}

void build_under(World& world, const RiverBridge& b, int x, int z, int under, bool face) {
    const BridgeStyle& style = *b.style;
    const float t = b.t_at(x, z), side = b.side_at(x, z), pier = b.to_pier(t);
    const Mix bluestone = world.mix({{"deepslate_bricks", 5}, {"polished_deepslate", 2}});
    const Mix concrete = world.mix({{"light_gray_concrete", 5}, {"andesite", 1}});
    const BlockId iron = world.id("polished_deepslate"), bars = world.id("iron_bars");
    constexpr int kFooting = 12;
    const int spring = b.water + 1;
    // Only water and air give way: a path along the bank keeps its room.
    const auto put = [&](int y, BlockId block) {
        const BlockId there = world.get(x, y, z);
        if (there == air || world.state(there).starts_with("minecraft:water")) {
            world.set(x, y, z, block);
        }
    };
    if (pier <= style.pier / 2 && t > 0 && t < b.length) {
        if (style.form == BridgeStyle::girders) {
            // Rows of round columns under a crosshead.
            constexpr float kApart = 5;
            const float across = std::abs(std::remainder(side - b.low - kApart / 2, kApart));
            put(under, iron);
            for (int y = under - 1; y > b.water - kFooting && across <= 1; --y) {
                put(y, iron);
            }
        } else {
            for (int y = under; y > b.water - kFooting; --y) {
                put(y, style.form == BridgeStyle::concrete_arches ? concrete.at(x, y, z) : bluestone.at(x, y, z));
            }
        }
        return;
    }
    // How far up between two supports, 0 at them and 1 in the middle.
    const float span = b.length / static_cast<float>(style.spans), place = std::clamp(t, 0.f, b.length) / span;
    const float u = std::min(1.f, 2 * std::abs(place - std::floor(place) - 0.5f) * span / (span - style.pier));
    const float rise = 1 - u * u;
    if (style.form == BridgeStyle::girders) {
        // The girders are deeper at the piers, which makes the flat arch.
        const int bottom = under - (rise < 0.5f ? 1 : 0);
        for (int y = under; y >= bottom && (face || std::abs(std::remainder(side, 5.f)) < 0.6f); --y) {
            put(y, iron);
        }
        return;
    }
    const float curve = static_cast<float>(spring) + static_cast<float>(under - spring) * rise;
    const int low = static_cast<int>(std::lround(curve));
    const bool filled = style.form == BridgeStyle::concrete_arches, rib = std::abs(std::remainder(side, 5.f)) < 0.6f;
    for (int y = low; y <= under; ++y) {
        const bool arch = static_cast<float>(y) < curve + 1.4f;
        if (filled) {
            if (arch || face) {
                put(y, concrete.at(x, y, z));
            }
        } else if (face || rib) {
            // Open ironwork between the arch and the deck, with a post every three blocks.
            const bool post = std::abs(std::remainder(t, 3.f)) < 0.5f;
            if (arch || post || y == under) {
                put(y, iron);
            } else if (face) {
                put(y, bars);
            }
        }
    }
}

void build_pier_heads(World& world, const RiverBridge& b, int deck) {
    const BridgeStyle& style = *b.style;
    if (style.form == BridgeStyle::girders) {
        return;
    }
    const Mix bluestone = world.mix({{"deepslate_bricks", 5}, {"polished_deepslate", 2}});
    const Mix granite = world.mix({{"polished_diorite", 3}, {"diorite", 1}});
    const BlockId pedestal = world.id(style.pedestal), post = world.id("polished_blackstone_wall"), bars = world.id("iron_bars"), light = world.id("sea_lantern"), cap = world.id("polished_blackstone_slab[type=bottom,waterlogged=false]");
    const float span = b.length / static_cast<float>(style.spans), radius = style.half_columns ? 2.6f : style.pier / 2;
    constexpr int kFooting = 12;
    for (int n = 1; n < style.spans; ++n) {
        for (const float edge : {b.low - 1, b.high + 1}) {
            const float t = static_cast<float>(n) * span;
            const Metres at{b.from.x + b.ahead.x * t - b.ahead.z * edge, b.from.z + b.ahead.z * t + b.ahead.x * edge};
            const int cx = column(at.x), cz = column(at.z), reach = static_cast<int>(radius) + 1;
            for (int z = cz - reach; z <= cz + reach; ++z) {
                for (int x = cx - reach; x <= cx + reach; ++x) {
                    const double d = distance({x + 0.5, z + 0.5}, at);
                    const float side = b.side_at(x, z);
                    if (d > radius || (side > b.low - 0.6f && side < b.high + 0.6f)) {
                        continue;  // people walk there
                    }
                    const int top = style.half_columns ? deck + 1 : b.water + 2;
                    for (int y = b.water - kFooting; y <= top; ++y) {
                        const bool column_part = style.half_columns && y > b.water + 2;
                        if (column_part && d > radius - 0.5 && y < deck) {
                            continue;  // slimmer than its base and its capital
                        }
                        world.set(x, y, z, y > deck ? pedestal : column_part ? granite.at(x, y, z) : bluestone.at(x, y, z));
                    }
                }
            }
            if (style.lamps) {
                // Double lights since 1926.
                const bool along_x = std::abs(b.ahead.x) > std::abs(b.ahead.z);
                const Metres out{at.x - b.ahead.z * (edge < 0 ? -0.8 : 0.8), at.z + b.ahead.x * (edge < 0 ? -0.8 : 0.8)};
                const int x = column(out.x), z = column(out.z);
                world.set(x, deck + 1, z, pedestal);
                world.set(x, deck + 2, z, post);
                for (int y = deck + 3; y <= deck + 5; ++y) {
                    world.set(x, y, z, bars);
                }
                for (const int k : {-1, 1}) {
                    world.set(x + (along_x ? k : 0), deck + 5, z + (along_x ? 0 : k), light);
                    world.set(x + (along_x ? k : 0), deck + 6, z + (along_x ? 0 : k), cap);
                }
            }
        }
    }
}

}  // namespace real
