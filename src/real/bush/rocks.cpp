// Bare rock that stands out of the ground: the pinnacles of Hanging Rock, the tors of Mount Buffalo and Wilsons Promontory, the
// ledges of the Grampians. The map gives the place and the height files its hill, but both are too coarse for single rocks: these
// are of the right kind and size, not surveyed one by one.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <vector>

#include "real/bush/bush.hpp"
#include "real/bush/growth.hpp"

namespace real::bush {

namespace {

constexpr int kGatherReach = 24;  // blocks round a waterfall or a rock face that change

struct Drop {
    Metres at;
    double down_x = 0, down_z = 0;  // the way downhill, one block long
    double high = 0;                // how much the land falls across the whole reach
};
// Which way the land falls round a place. Both regions of a border must be able to feel the same slope, so a place too far
// outside gives none.
std::optional<Drop> drop_at(const Survey& s, const Field<float>& land, Metres at, int feel) {
    const int x = column(at.x), z = column(at.z), known = kMargin - feel - 1;
    if (x < s.x0 - known || z < s.z0 - known || x >= s.x0 + region_size + known || z >= s.z0 + region_size + known) {
        return std::nullopt;
    }
    Drop drop{at};
    for (int step = 0; step < 16; ++step) {
        const double turn = step * std::numbers::pi / 8, ax = std::cos(turn), az = std::sin(turn), high = land.at(column(at.x + ax * feel), column(at.z + az * feel));
        drop.down_x -= ax * high, drop.down_z -= az * high;
    }
    const double length = std::hypot(drop.down_x, drop.down_z);
    if (length < 1e-3) {
        return std::nullopt;
    }
    drop.high = length / 8 * (2.0 * kGatherReach / feel);
    drop.down_x /= length, drop.down_z /= length;
    return drop;
}

// The whole drop is drawn together to one line: above it the ground keeps the height of further up, below it that of further
// down. Ways keep the ground that they were made on.
void gather(Survey& s, const Field<float>& before, const Drop& drop) {
    s.drops.push_back(drop.at);
    constexpr double kGather = 0.25, kFromWay = 5, kFade = 6;  // kGather lower: steeper
    const int mx = column(drop.at.x), mz = column(drop.at.z);
    for (int z = mz - kGatherReach; z <= mz + kGatherReach; ++z) {
        for (int x = mx - kGatherReach; x <= mx + kGatherReach; ++x) {
            const double px = x + 0.5 - drop.at.x, pz = z + 0.5 - drop.at.z, off = std::hypot(px, pz);
            if (off >= kGatherReach || !s.land.has(x, z)) {
                continue;
            }
            double from_way = 1000;
            for (const Way& way : s.tile->ways) {
                for (std::size_t i = 1; i < way.points.size(); ++i) {
                    const Metres a = way.points[i - 1], b = way.points[i];
                    const double ax = x + 0.5 - a.x, az = z + 0.5 - a.z, bx = b.x - a.x, bz = b.z - a.z, t = std::clamp((ax * bx + az * bz) / std::max(1e-6, bx * bx + bz * bz), 0.0, 1.0);
                    from_way = std::min(from_way, std::hypot(ax - t * bx, az - t * bz) - way.width / 2);
                }
            }
            const double part = smooth(std::min(1.0, 2 * (1 - off / kGatherReach))) * std::clamp((from_way - kFromWay) / kFade, 0.0, 1.0);
            const double along = px * drop.down_x + pz * drop.down_z, far = std::copysign(kGatherReach * std::pow(std::abs(along) / kGatherReach, kGather), along), move = (far - along) * part;
            s.land.at(x, z) = before.near(column(x + 0.5 + drop.down_x * move), column(z + 0.5 + drop.down_z * move));
        }
    }
}

// The Organ Pipes stand on the slope above their viewpoint at the creek.
std::optional<Drop> organ_pipes(const Survey& s, const Field<float>& land) {
    constexpr int kFeel = 30, kBehind = 20;
    for (const Spot& spot : s.tile->spots) {
        if (spot.name == "Organ Pipes") {
            if (std::optional<Drop> drop = drop_at(s, land, spot.at, kFeel)) {
                drop->at = {spot.at.x - drop->down_x * kBehind, spot.at.z - drop->down_z * kBehind};
                return drop;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

// The height files smear a waterfall into a slope. Its place is on the map, so there the drop comes back; the river, which takes
// the lowest land near it, then falls by itself.
void sharpen_falls(Survey& s) {
    constexpr int kFeel = 14;
    constexpr double kLeast = 5;  // a smaller drop is a rapid and stays one
    const Field<float> before = s.land;
    for (const Spot& spot : s.tile->spots) {
        if (spot.detail == "waterfall") {
            if (const std::optional<Drop> drop = drop_at(s, before, spot.at, kFeel); drop && drop->high >= kLeast) {
                gather(s, before, *drop);
            }
        }
    }
    if (const std::optional<Drop> pipes = organ_pipes(s, before)) {
        gather(s, before, *pipes);
    }
}

double steep_beside_water(const Survey& s, int x, int z) {
    double steep = steepness(x, z);
    for (const Metres& drop : s.drops) {
        constexpr double kFade = 5;
        steep = std::max(steep, std::clamp((kGatherReach - std::hypot(x + 0.5 - drop.x, z + 0.5 - drop.z)) / kFade, 0.0, 1.0));
    }
    return steep;
}

// Lava that cooled slowly split into upright columns. Each block column is one of them: the same stone from top to bottom, some
// broken off lower than their neighbours.
void Bush::lava_columns(World& world) const {
    const std::array stone{world.id("basalt[axis=y]"), world.id("polished_basalt[axis=y]"), world.id("basalt[axis=y]"), world.id("smooth_basalt")};
    constexpr double kReach = 40;
    constexpr int kFace = 3;
    std::vector<Metres> places;
    for (const Spot& spot : s_.tile->spots) {
        if (spot.name == "Organ Pipes" || spot.name == "Rosette Rock") {
            places.push_back(spot.at);
        }
    }
    const auto height = [&](int x, int z) { return kSea + Ground::floor_half(g_.top.at(x, z)); };
    for (int z = world.z0(); z < world.z0() + region_size && !places.empty(); ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (!wild(x, z) || !std::ranges::any_of(places, [&](const Metres& p) { return std::hypot(x - p.x, z - p.z) < kReach; })) {
                continue;
            }
            const int top = height(x, z);
            int lowest = top;
            for (int oz = -2; oz <= 2; ++oz) {
                for (int ox = -2; ox <= 2; ++ox) {
                    lowest = std::min(lowest, height(x + ox, z + oz));
                }
            }
            if (top - lowest < kFace) {
                continue;
            }
            const std::uint64_t kind = hash_at(0xd10, x, 0, z);
            for (int y = lowest; y <= top; ++y) {
                world.set(x, y, z, stone[kind % stone.size()]);
            }
            const int stub = static_cast<int>(kind >> 8) % 3;
            for (int y = top + 1; y <= top + 2; ++y) {
                world.set(x, y, z, y <= top + stub - 1 ? stone[kind % stone.size()] : air);
            }
        }
    }
}

namespace {

// Rounded rocks strewn over squares of `cell` blocks.
struct Heaps {
    int cell = 20;
    std::uint64_t seed = 0;
    double least = 3, most = 6;     // half their width
    double low = 3, high = 8;       // how far they stand out
    double steep = 2;               // 2: a ball; more: upright sides under a rounded top

    double at(int x, int z, double chance) const {
        const int cx = column(x / static_cast<double>(cell)), cz = column(z / static_cast<double>(cell));
        double best = 0;
        for (int j = cz - 1; j <= cz + 1; ++j) {
            for (int i = cx - 1; i <= cx + 1; ++i) {
                Rng rng(hash_at(seed, i, 0, j));
                const double px = (i + rng.range(0.2, 0.8)) * cell, pz = (j + rng.range(0.2, 0.8)) * cell, wide = rng.range(least, most), longer = wide * rng.range(0.75, 1.3), turn = rng.range(0, 3.14), tall = rng.range(low, high);
                if (rng.unit() >= chance) {
                    continue;
                }
                const double dx = x + 0.5 - px, dz = z + 0.5 - pz, u = dx * std::cos(turn) + dz * std::sin(turn), v = dz * std::cos(turn) - dx * std::sin(turn);
                const double off = std::hypot(u / wide, v / longer) + 0.22 * (noise2(seed ^ 5, x / 2.7, z / 2.7) - 0.5);
                if (off < 1) {
                    best = std::max(best, tall * std::pow(1 - std::pow(std::max(0.0, off), steep), 1 / steep));
                }
            }
        }
        return best;
    }
};

struct Spot {
    Metres at;
    double reach;
};
double nearness(const Spot& spot, int x, int z) { return 1 - std::hypot(x - spot.at.x, z - spot.at.z) / spot.reach; }

}  // namespace

int Bush::stone_at(int x, int z, Rock rock) const {
    if (!wild(x, z)) {
        return 0;
    }
    const Land land = land_at(x, z);
    constexpr float kFromHouse = 9, kFromWater = 3;
    if (land == Land::field || land == Land::sand || land == Land::wet || land == Land::pines || house_.at(x, z) < kFromHouse || s_.to_water.at(x, z) < kFromWater) {
        return 0;
    }
    const double high = s_.land.at(x, z);
    double out = 0;
    static const Spot kHanging{Projection::to_blocks({-37.3303, 144.5953}), 190};
    if (const double in = nearness(kHanging, x, z); in > 0) {
        // Upright pillars close together, with passages that one can walk through.
        static constexpr Heaps kPillars{10, 0xd01, 2.6, 4.8, 6, 17, 5};
        out = kPillars.at(x, z, 0.9 * smooth(std::min(1.0, in * 2.2))) * (0.5 + 0.5 * std::min(1.0, in * 2));
    } else if (rock == Rock::granite) {
        // Tors gather on the heights; low down only a boulder lies here and there.
        static constexpr Heaps kTors{27, 0xd02, 4, 10.5, 3, 12, 2.6}, kBoulders{13, 0xd03, 1.6, 4, 1.5, 4.5, 2.2};
        const double gather = noise2(0xd04, x / 90.0, z / 90.0), up = std::clamp((high - 60) / 900, 0.0, 1.0);
        out = std::max(kTors.at(x, z, (0.08 + 0.45 * up) * (0.3 + 1.4 * gather)), kBoulders.at(x, z, (0.1 + 0.25 * up) * 2 * gather));
    } else if (rock == Rock::sandstone && high > kLedges) {
        // Beds of sandstone, tilted to the west, end in ledges that run along the range.
        const double bed = noise2(0xd05, x / 15.0, z / 48.0) * 0.8 + noise2(0xd06, x / 5.0, z / 9.0) * 0.2;
        constexpr double kFrom = 0.57, kStep = 0.055;
        out = bed > kFrom ? 2 * std::ceil((bed - kFrom) / kStep) : 0;
    }
    if (out < 1) {
        return 0;
    }
    // Paths and roads stay free.
    constexpr int kAside = 2;
    for (int oz = -kAside; oz <= kAside; ++oz) {
        for (int ox = -kAside; ox <= kAside; ++ox) {
            const Cover cover = g_.cover.near(x + ox, z + oz);
            if (cover != Cover::green && cover != Cover::water) {
                return 0;
            }
        }
    }
    constexpr double kTallest = 20;
    return static_cast<int>(std::min(out, kTallest));
}

void Bush::rocks(World& world, const RockFace& face) const {
    const BlockId moss = world.id("moss_carpet"), dry = world.id("short_dry_grass"), earth = world.id("coarse_dirt");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int high = stone_.at(x, z);
            if (high == 0) {
                continue;
            }
            const int y = kSea + Ground::floor_half(g_.top.at(x, z));
            for (int h = -1; h <= high; ++h) {
                world.set(x, y + h, z, face.at(x, y + h, z));
            }
            world.set(x, y + high + 1, z, air);
            world.set(x, y + high + 2, z, air);
            // A little soil gathers where the rock is broad.
            const bool broad = std::ranges::all_of(all_dirs, [&](Dir d) { return stone_.at(x + dx(d), z + dz(d)) >= high; });
            const double c = unit_at(0xd07, x, 0, z);
            if (broad && c < 0.12) {
                world.set(x, y + high, z, earth);
                world.set(x, y + high + 1, z, dry);
            } else if (broad && c < 0.17) {
                world.set(x, y + high + 1, z, moss);
            }
        }
    }
}

}  // namespace real::bush
