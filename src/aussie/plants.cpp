#include "aussie/plants.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aussie {

namespace {

constexpr double kTurn = 2 * std::numbers::pi;

struct Point {
    double x, y, z;
};

int near(double v) { return static_cast<int>(std::lround(v)); }

// Bark that changes from the ground up: rough grey at the foot, smooth and pale above.
struct Bark {
    Mix foot, trunk;
    double foot_until;  // height, uneven
    BlockId at(int x, int y, int z, int ground) const {
        const double ragged = foot_until + 3.0 * (unit_at(0xba, x, 0, z) - 0.5) + 2.2 * (noise3(0xbb, x * 0.6, y * 0.3, z * 0.6) - 0.5);
        return (y - ground < ragged ? foot : trunk).at(x, y, z);
    }
};

// A line of blocks that always touch face to face, so no branch hangs by a corner.
void limb(World& w, const Point& from, const Point& to, const Bark& bark, int ground) {
    const double length = std::max({std::abs(to.x - from.x), std::abs(to.y - from.y), std::abs(to.z - from.z), 1.0});
    const int steps = static_cast<int>(std::ceil(length * 2));
    int x = near(from.x), y = near(from.y), z = near(from.z);
    const auto put = [&] { w.set(x, y, z, bark.at(x, y, z, ground)); };
    put();
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        const int nx = near(lerp(from.x, to.x, t)), ny = near(lerp(from.y, to.y, t)), nz = near(lerp(from.z, to.z, t));
        while (y != ny) {
            y += ny > y ? 1 : -1;
            put();
        }
        while (x != nx) {
            x += nx > x ? 1 : -1;
            put();
        }
        while (z != nz) {
            z += nz > z ? 1 : -1;
            put();
        }
    }
}

// A flat, ragged cushion of leaves, with holes that show the sky.
void cushion(World& w, const Point& at, double r, double thick, const Mix& leaves, std::uint64_t seed, double holes) {
    const int out = static_cast<int>(r) + 1, up = static_cast<int>(thick) + 1;
    for (int oy = -up; oy <= up; ++oy) {
        for (int oz = -out; oz <= out; ++oz) {
            for (int ox = -out; ox <= out; ++ox) {
                const double d = (ox * ox + oz * oz) / (r * r) + oy * oy / (thick * thick);
                const int x = near(at.x) + ox, y = near(at.y) + oy, z = near(at.z) + oz;
                if (d < 0.7 + 0.5 * unit_at(seed, x, y, z) && !(d > 0.35 && unit_at(seed ^ 9, x, y, z) < holes)) {
                    w.set_if_air(x, y, z, leaves.at(x, y, z));
                }
            }
        }
    }
}

struct Gum {
    double height;        // to the topmost leaves
    double fork;          // where the first limbs leave, as a share of the height
    int limbs;
    double spread;        // how far the limbs reach
    double cushion_size;
    double lean;
    int thick;            // 1 or 2 blocks
    double holes;
};

void gum(World& w, int x, int y, int z, const Gum& g, const Bark& bark, const Mix& leaves, Rng& rng) {
    const std::uint64_t seed = rng.bits();
    const double lean_to = rng.range(0, kTurn), bow = rng.range(-1, 1) * g.lean;
    const auto trunk_at = [&](double t) {
        // Leans one way and straightens, with a slight bow.
        const double out = g.lean * t * t + bow * std::sin(t * std::numbers::pi) * 0.5;
        return Point{x + std::cos(lean_to) * out, y + t * g.height * 0.86, z + std::sin(lean_to) * out};
    };
    constexpr int kPieces = 8;
    for (int i = 0; i < kPieces; ++i) {
        const Point a = trunk_at(static_cast<double>(i) / kPieces), b = trunk_at(static_cast<double>(i + 1) / kPieces);
        limb(w, a, b, bark, y);
        // Thick trunks taper to a single stem where the crown begins.
        if (g.thick > 1 && static_cast<double>(i) / kPieces < g.fork + 0.05) {
            for (const auto& [ox, oz] : {std::pair{1, 0}, {0, 1}, {1, 1}}) {
                limb(w, {a.x + ox, a.y, a.z + oz}, {b.x + ox, b.y, b.z + oz}, bark, y);
            }
        }
    }
    // Limbs climb steeply, each splits in two or three, and every end carries one cushion.
    const double start = rng.range(0, kTurn);
    for (int i = 0; i < g.limbs; ++i) {
        const double share = g.limbs == 1 ? 0.5 : static_cast<double>(i) / (g.limbs - 1);
        const Point from = trunk_at(lerp(g.fork, 0.92, share * 0.85));
        const double angle = start + i * 2.4 + rng.range(-0.4, 0.4);  // the golden angle keeps limbs off each other
        const double reach = g.spread * lerp(1.0, 0.55, share) * rng.range(0.8, 1.15);
        const double top = y + g.height * lerp(rng.range(0.66, 0.8), 0.97, share);
        const Point elbow{from.x + std::cos(angle) * reach * 0.55, lerp(from.y, top, 0.55), from.z + std::sin(angle) * reach * 0.55};
        limb(w, from, elbow, bark, y);
        const int twigs = rng.chance(0.35) ? 3 : 2;
        for (int k = 0; k < twigs; ++k) {
            const double turn = angle + (k - (twigs - 1) / 2.0) * rng.range(0.7, 1.1);
            const double far = reach * rng.range(0.4, 0.62);
            const Point tip{elbow.x + std::cos(turn) * far, std::max(elbow.y + 1, top - rng.range(0, 2.2)), elbow.z + std::sin(turn) * far};
            limb(w, elbow, tip, bark, y);
            cushion(w, {tip.x, tip.y + 0.7, tip.z}, g.cushion_size * rng.range(0.8, 1.15), g.cushion_size * 0.42 + 0.35, leaves, seed + static_cast<std::uint64_t>(i * 8 + k), g.holes);
        }
    }
    const Point top = trunk_at(1);
    cushion(w, {top.x, top.y + 1, top.z}, g.cushion_size, g.cushion_size * 0.5 + 0.4, leaves, seed ^ 0x55, g.holes);
}

std::string leaf(std::string_view wood) { return std::string(wood) + "_leaves[persistent=true]"; }

}  // namespace

int reach_of(Plant plant) {
    switch (plant) {
        case Plant::red_gum: return 11;
        case Plant::mountain_ash: return 9;
        case Plant::blue_gum:
        case Plant::ghost_gum:
        case Plant::ironbark:
        case Plant::burnt_gum: return 8;
        case Plant::snow_gum:
        case Plant::dead_gum: return 6;
        case Plant::mallee: return 5;
        case Plant::norfolk_pine:
        case Plant::she_oak:
        case Plant::wattle:
        case Plant::street_tree:
        case Plant::banksia:
        case Plant::tree_fern: return 4;
        case Plant::bottlebrush:
        case Plant::lemon_tree: return 2;
        case Plant::grass_tree: return 1;
    }
    return 8;
}

void grow(World& w, int x, int y, int z, Plant plant, Rng rng) {
    const auto wood = [&](std::string_view name) { return w.id(std::string(name) + "[axis=y]"); };
    const auto green = [&](std::string_view name) { return w.id(leaf(name)); };
    using Parts = std::vector<std::pair<BlockId, double>>;
    const std::uint64_t seed = rng.bits();
    const Point root{x + 0.0, y + 0.0, z + 0.0};
    switch (plant) {
        case Plant::blue_gum: {
            const Bark bark{Mix(Parts{{wood("stripped_poplar_wood"), 3}, {wood("pale_oak_wood"), 2}}),
                            Mix(Parts{{wood("birch_wood"), 3}, {wood("stripped_pale_oak_wood"), 2}, {wood("stripped_poplar_wood"), 1}}), rng.range(2, 6)};
            const double tall = rng.range(15, 25);
            gum(w, x, y, z, {tall, rng.range(0.42, 0.58), tall > 20 ? 6 : 5, rng.range(4, 5.4), rng.range(2.4, 3.0), rng.range(0, 2.6), tall > 21 ? 2 : 1, 0.24}, bark,
                Mix(Parts{{green("acacia"), 4}, {green("pale_oak"), 2}, {green("azalea"), 3}}), rng);
            break;
        }
        case Plant::ghost_gum: {
            const Mix white(wood("stripped_pale_oak_wood"));
            gum(w, x, y, z, {rng.range(12, 18), rng.range(0.38, 0.5), 5, rng.range(4, 5.2), rng.range(2.2, 2.8), rng.range(0.5, 3.4), 1, 0.3}, {white, white, 0},
                Mix(Parts{{green("azalea"), 3}, {green("acacia"), 3}, {green("pale_oak"), 1}}), rng);
            break;
        }
        case Plant::red_gum: {
            const Bark bark{Mix(Parts{{wood("stripped_poplar_wood"), 2}, {wood("poplar_wood"), 2}}),
                            Mix(Parts{{wood("stripped_poplar_wood"), 5}, {wood("birch_wood"), 2}, {wood("stripped_birch_wood"), 1}}), rng.range(3, 5)};
            gum(w, x, y, z, {rng.range(15, 21), rng.range(0.26, 0.36), 7, rng.range(6.2, 7.8), rng.range(2.7, 3.4), rng.range(0.5, 3), 2, 0.22}, bark,
                Mix(Parts{{green("acacia"), 4}, {green("pale_oak"), 2}, {green("azalea"), 2}}), rng);
            // Roots grip the bank.
            for (const Dir d : all_dirs) {
                if (rng.chance(0.75)) {
                    const int rx = x + dx(d) * (d == Dir::east ? 2 : 1), rz = z + dz(d) * (d == Dir::south ? 2 : 1);
                    if (w.get(rx, y - 1, rz) != air) {
                        w.set_if_air(rx, y, rz, wood("poplar_wood"));
                    }
                }
            }
            break;
        }
        case Plant::ironbark: {
            const Mix black(Parts{{wood("dark_oak_wood"), 3}, {wood("spruce_wood"), 2}});
            gum(w, x, y, z, {rng.range(12, 18), rng.range(0.45, 0.58), 5, rng.range(3, 4.2), rng.range(2.1, 2.7), rng.range(0, 1.4), 1, 0.2}, {black, black, 0},
                Mix(Parts{{green("pale_oak"), 4}, {green("acacia"), 2}, {green("birch"), 1}}), rng);
            break;
        }
        case Plant::snow_gum: {
            const Bark bark{Mix(wood("stripped_poplar_wood")), Mix(Parts{{wood("birch_wood"), 2}, {wood("stripped_poplar_wood"), 2}, {wood("stripped_birch_wood"), 1}}), 1};
            gum(w, x, y, z, {rng.range(6, 9), rng.range(0.2, 0.32), 5, rng.range(3, 4.4), rng.range(1.5, 2), rng.range(2, 3.5), 1, 0.25}, bark,
                Mix(Parts{{green("pale_oak"), 3}, {green("acacia"), 2}, {green("birch"), 1}}), rng);
            break;
        }
        case Plant::mountain_ash: {
            const Bark bark{Mix(Parts{{wood("spruce_wood"), 2}, {wood("poplar_wood"), 3}}),
                            Mix(Parts{{wood("stripped_pale_oak_wood"), 3}, {wood("birch_wood"), 3}, {wood("stripped_poplar_wood"), 1}}), rng.range(9, 14)};
            gum(w, x, y, z, {rng.range(30, 43), rng.range(0.6, 0.68), 7, rng.range(4, 5.2), rng.range(2.5, 3.1), rng.range(0, 1.6), 2, 0.22}, bark,
                Mix(Parts{{green("acacia"), 3}, {green("azalea"), 1}, {green("birch"), 3}}), rng);
            // The foot flares.
            for (const auto& [ox, oz] : {std::pair{-1, 0}, {-1, 1}, {2, 0}, {2, 1}, {0, -1}, {1, -1}, {0, 2}, {1, 2}}) {
                const int up = rng.pick(0, 3);
                for (int h = 0; h < up && w.get(x + ox, y - 1, z + oz) != air; ++h) {
                    w.set(x + ox, y + h, z + oz, bark.foot.at(x + ox, y + h, z + oz));
                }
            }
            break;
        }
        case Plant::burnt_gum: {
            const Bark bark{Mix(Parts{{w.id("coal_block"), 1}, {wood("dark_oak_wood"), 2}}), Mix(Parts{{wood("dark_oak_wood"), 3}, {wood("stripped_poplar_wood"), 1}}), rng.range(7, 11)};
            const double tall = rng.range(12, 19);
            gum(w, x, y, z, {tall, rng.range(0.5, 0.6), 4, rng.range(2.6, 3.8), 1.1, rng.range(0, 1.6), 1, 0.45}, bark, Mix(Parts{{green("azalea"), 3}, {green("acacia"), 1}}), rng);
            // New shoots break straight out of the trunk.
            for (int h = 3; h < static_cast<int>(tall * 0.7); ++h) {
                for (const Dir d : all_dirs) {
                    if (unit_at(seed, h, static_cast<int>(d), 3) < 0.3 && w.get(x, y + h, z) != air) {
                        w.set_if_air(x + dx(d), y + h, z + dz(d), green("azalea"));
                    }
                }
            }
            break;
        }
        case Plant::dead_gum: {
            const Mix silver(Parts{{wood("stripped_poplar_wood"), 3}, {wood("stripped_pale_oak_wood"), 1}});
            const double tall = rng.range(8, 15), start = rng.range(0, kTurn);
            limb(w, root, {x + 0.0, y + tall, z + 0.0}, {silver, silver, 0}, y);
            for (int i = 0; i < 4; ++i) {
                const double a = start + i * 2.4, out = rng.range(2, 4.4), from = tall * rng.range(0.45, 0.85);
                limb(w, {x + 0.0, y + from, z + 0.0}, {x + std::cos(a) * out, y + from + out * 0.9, z + std::sin(a) * out}, {silver, silver, 0}, y);
            }
            break;
        }
        case Plant::mallee: {
            const Mix stem(Parts{{wood("stripped_poplar_wood"), 2}, {wood("birch_wood"), 1}, {wood("stripped_jungle_wood"), 1}});
            const Mix leaves(Parts{{green("acacia"), 3}, {green("pale_oak"), 3}, {green("azalea"), 1}});
            const int stems = rng.pick(3, 5);
            const double start = rng.range(0, kTurn);
            for (int i = 0; i < stems; ++i) {
                const double a = start + i * kTurn / stems, out = rng.range(1.6, 3.2), up = rng.range(3.6, 6.2);
                const Point elbow{x + std::cos(a) * out * 0.7, y + up * 0.45, z + std::sin(a) * out * 0.7};
                const Point tip{x + std::cos(a) * out, y + up, z + std::sin(a) * out};
                limb(w, root, elbow, {stem, stem, 0}, y);
                limb(w, elbow, tip, {stem, stem, 0}, y);
                cushion(w, {tip.x, tip.y + 0.6, tip.z}, rng.range(1.5, 2.1), 0.9, leaves, seed + static_cast<std::uint64_t>(i), 0.25);
            }
            break;
        }
        case Plant::wattle: {
            const Mix trunk(wood("spruce_wood"));
            const Mix flowers(Parts{{w.id("yellow_wool"), 4}, {green("azalea"), 3}});
            const double tall = rng.range(3, 5.5);
            limb(w, root, {x + 0.0, y + tall, z + 0.0}, {trunk, trunk, 0}, y);
            for (int i = 0; i < 4; ++i) {
                const double a = i * 1.7 + rng.range(0, 1);
                cushion(w, {x + std::cos(a) * 1.5, y + tall * rng.range(0.6, 1.05), z + std::sin(a) * 1.5}, rng.range(1.5, 2.1), 1.4, flowers, seed + static_cast<std::uint64_t>(i), 0.12);
            }
            break;
        }
        case Plant::bottlebrush: {
            const Mix trunk(wood("poplar_wood"));
            const Mix flowers(Parts{{green("azalea"), 5}, {green("red_poplar"), 3}});
            limb(w, root, {x + 0.0, y + 2.0, z + 0.0}, {trunk, trunk, 0}, y);
            cushion(w, {x + 0.0, y + 2.4, z + 0.0}, rng.range(1.4, 2), 1.5, flowers, seed, 0.1);
            break;
        }
        case Plant::banksia: {
            const Mix trunk(Parts{{wood("stripped_poplar_wood"), 1}, {wood("pale_oak_wood"), 1}});
            const Mix leaves(Parts{{green("birch"), 6}, {green("pale_oak"), 1}, {green("yellow_poplar"), 1}});
            const double tall = rng.range(3, 5), a = rng.range(0, kTurn);
            for (const double way : {0.0, 2.3, 4.2}) {
                const Point tip{x + std::cos(a + way) * 1.7, y + tall - way * 0.2, z + std::sin(a + way) * 1.7};
                limb(w, root, tip, {trunk, trunk, 0}, y);
                cushion(w, {tip.x, tip.y + 0.5, tip.z}, rng.range(1.5, 2), 1.1, leaves, seed + static_cast<std::uint64_t>(way), 0.12);
            }
            break;
        }
        case Plant::she_oak: {
            // Drooping grey-green needles, feathery and see-through.
            const Mix trunk(wood("poplar_wood"));
            const Mix leaves(Parts{{green("spruce"), 2}, {green("pale_oak"), 3}});
            const int tall = rng.pick(7, 11), low = tall / 3;
            limb(w, root, {x + 0.0, y + tall - 1.0, z + 0.0}, {trunk, trunk, 0}, y);
            for (int h = low; h <= tall + 1; ++h) {
                const double t = static_cast<double>(h - low) / (tall + 1 - low), r = 0.7 + 2.4 * std::sin(std::min(1.0, t * 0.85 + 0.15) * std::numbers::pi);
                for (int oz = -3; oz <= 3; ++oz) {
                    for (int ox = -3; ox <= 3; ++ox) {
                        // Whole strands hang together: the holes run up and down.
                        if (std::hypot(ox, oz) < r && (std::abs(ox) + std::abs(oz) < 2 || unit_at(seed, ox, h / 3, oz) < 0.66)) {
                            w.set_if_air(x + ox, y + h, z + oz, leaves.at(x + ox, y + h, z + oz));
                        }
                    }
                }
            }
            break;
        }
        case Plant::tree_fern: {
            const int tall = rng.pick(2, 5);
            const BlockId fronds = green("jungle");
            for (int h = 0; h < tall; ++h) {
                w.set(x, y + h, z, wood(h % 2 == 0 ? "spruce_wood" : "dark_oak_wood"));
            }
            w.set_if_air(x, y + tall, z, green("azalea"));
            for (int oz = -1; oz <= 1; ++oz) {
                for (int ox = -1; ox <= 1; ++ox) {
                    if (ox == 0 && oz == 0) {
                        continue;
                    }
                    const bool slanting = ox != 0 && oz != 0;
                    const int reach = slanting ? 2 : 3;
                    for (int s = 1; s <= reach; ++s) {
                        w.set_if_air(x + ox * s, y + tall - (s == reach && !slanting ? 1 : 0), z + oz * s, fronds);
                    }
                }
            }
            break;
        }
        case Plant::norfolk_pine: {
            // Tiers of level branches, each a perfect star, smaller towards the top.
            const int tall = rng.pick(15, 22);
            const BlockId needles = green("spruce"), trunk = wood("spruce_wood");
            for (int h = 3; h < tall; h += 2) {
                const int r = static_cast<int>(std::lround(lerp(4.2, 0.6, static_cast<double>(h - 3) / (tall - 3))));
                for (int s = 1; s <= r; ++s) {
                    for (const Dir d : all_dirs) {
                        const Dir side = turn(d, 1);
                        w.set_if_air(x + dx(d) * s, y + h, z + dz(d) * s, needles);
                        if (s < r) {
                            w.set_if_air(x + dx(d) * s + dx(side), y + h, z + dz(d) * s + dz(side), needles);
                        }
                    }
                }
            }
            for (int h = 0; h < tall; ++h) {
                w.set(x, y + h, z, trunk);
            }
            w.set_if_air(x, y + tall, z, needles);
            w.set_if_air(x, y + tall + 1, z, needles);
            break;
        }
        case Plant::grass_tree: {
            // A black stump, a skirt of long leaves, and one tall flower spike.
            const int tall = rng.pick(1, 2), spike = rng.chance(0.65) ? rng.pick(2, 3) : 0;
            const BlockId skirt = green("jungle");
            for (int h = 0; h < tall; ++h) {
                w.set(x, y + h, z, wood("dark_oak_wood"));
            }
            w.set(x, y + tall, z, skirt);
            for (const Dir d : all_dirs) {
                w.set_if_air(x + dx(d), y + tall - (rng.chance(0.3) ? 1 : 0), z + dz(d), skirt);
            }
            for (int h = 1; h <= spike; ++h) {
                w.set_if_air(x, y + tall + h, z, w.id("dark_oak_fence"));
            }
            break;
        }
        case Plant::lemon_tree: {
            const Mix trunk(wood("oak_wood"));
            const Mix fruit(Parts{{green("oak"), 8}, {w.id("honeycomb_block"), 1}});
            limb(w, root, {x + 0.0, y + 1.0, z + 0.0}, {trunk, trunk, 0}, y);
            cushion(w, {x + 0.0, y + 2.4, z + 0.0}, 1.6, 1.4, fruit, seed, 0);
            break;
        }
        case Plant::street_tree: {
            const Mix trunk(Parts{{wood("stripped_poplar_wood"), 2}, {wood("pale_oak_wood"), 1}});
            const Mix leaves = rng.chance(0.5) ? Mix(Parts{{green("oak"), 3}, {green("azalea"), 2}}) : Mix(Parts{{green("birch"), 3}, {green("oak"), 2}});
            const double tall = rng.range(4, 6);
            limb(w, root, {x + 0.0, y + tall, z + 0.0}, {trunk, trunk, 0}, y);
            cushion(w, {x + 0.0, y + tall + 0.8, z + 0.0}, rng.range(2.3, 3.1), 2.1, leaves, seed, 0.06);
            break;
        }
    }
}

}  // namespace aussie
