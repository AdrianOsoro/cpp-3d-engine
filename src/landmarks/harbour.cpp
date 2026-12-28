#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <type_traits>

#include "landmarks/landmarks.hpp"
#include "landmarks/shapes.hpp"
#include "landmarks/tower.hpp"

namespace {

void pier(World& w, const CityPlan& plan, int x, int width, int length, Rng& rng) {
    const Mix boards = w.mix({{"spruce_planks", 5}, {"oak_planks", 1}, {"stripped_spruce_wood", 1}});
    const BlockId pile = w.id("spruce_log[axis=y]");
    const int end = 441 + length;
    for (int z = 441; z <= end; ++z) {
        const bool head = z > end - 6;
        for (int a = head ? -2 : 0; a < width + (head ? 2 : 0); ++a) {
            w.set(x + a, quay_y - 1, z, boards.at(x + a, 0, z));
            const bool edge = a == (head ? -2 : 0) || a == width + (head ? 2 : 0) - 1;
            if (edge && (z - 441) % 5 == 0) {
                for (int y = plan.ground(x + a, z); y <= quay_y; ++y) {
                    w.set(x + a, y, z, pile);
                }
                if ((z - 441) % 10 == 0) {
                    w.set(x + a, quay_y + 1, z, w.id("spruce_fence"));
                    w.set(x + a, quay_y + 2, z, w.id("lantern[hanging=false]"));
                }
            } else if (edge && rng.chance(0.12)) {
                w.set(x + a, quay_y, z, w.id(rng.chance(0.6) ? "barrel[facing=up]" : "composter[level=0]"));
            }
        }
    }
    for (int a = 0; a < width; ++a) {
        w.set(x + a, quay_y, 441, w.id(stairs("spruce", Dir::north)));
        w.set(x + a, quay_y - 1, 441, w.id("spruce_planks"));
    }
}

void crane(World& w, int x, int z, bool to_west) {
    const int y = quay_y;
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            w.set(x + a, y + 1, z + b, w.id("cobblestone"));
            if (a != 0 && b != 0) {
                for (int h = 2; h <= 5; ++h) {
                    w.set(x + a, y + h, z + b, w.id("spruce_fence"));
                }
            }
            w.set(x + a, y + 6, z + b, w.id("spruce_planks"));
        }
    }
    for (int h = 2; h <= 11; ++h) {
        w.set(x, y + h, z, w.id("spruce_log[axis=y]"));
    }
    const int out = to_west ? -1 : 1;
    for (int i = -3; i <= 9; ++i) {
        // The jib reaches out over the water and rises a little.
        const int h = y + 11 + std::max(0, i) / 3;
        w.set(x + (i > 5 ? out : 0), h, z + i, w.id("stripped_spruce_log[axis=z]"));
        if (i > 0 && i % 3 == 0) {
            // Scarf the pieces together where it steps up or aside.
            w.set(x, h - 1, z + i, w.id("stripped_spruce_log[axis=z]"));
            w.set(x + (i > 5 ? out : 0), h - 1, z + i, w.id("stripped_spruce_log[axis=z]"));
        }
    }
    for (int h = 8; h <= 10; ++h) {
        w.set(x, y + h, z - 3, w.id(h == 8 ? "cobblestone" : "iron_chain[axis=y]"));
    }
    for (int h = 4; h <= 13; ++h) {
        w.set(x + out, y + h, z + 9, w.id(h == 4 ? "barrel[facing=up]" : "iron_chain[axis=y]"));
    }
    w.set(x, y + 12, z, w.id("spruce_fence"));
    w.set(x, y + 13, z, w.id("lantern[hanging=false]"));
}

// A ship lying along x with its bow to the east when `bow` is 1. Its middle is at x, z.
void ship(World& w, int x, int z, int length, int bow, int masts, std::string_view stripe) {
    const double beam = length / 7.5 + 1;
    const int depth = 3 + length / 12;       // below the waterline
    const int side = 3 + length / 14;        // above it
    const Mix hull = w.mix({{"dark_oak_planks", 5}, {"spruce_planks", 1}, {"stripped_dark_oak_wood", 1}});
    const BlockId trim = w.id(std::string(stripe) + "_terracotta");
    const Mix deck = w.mix({{"spruce_planks", 3}, {"oak_planks", 2}});
    const int keel = sea_level - depth;
    const auto half_width = [&](int i, int h) {
        const double t = 2.0 * i / length;  // -1 stern, 1 bow
        const double plan = t > 0 ? std::sqrt(std::max(0.0, 1 - std::pow(t, 2.4))) : 1 - 0.28 * t * t;
        const double rise = std::sqrt(static_cast<double>(h + 1) / (depth + side));
        // The bow rakes forward: low down it starts further back.
        const double rake = t > 0.55 ? std::max(0.0, 1 - (t - 0.55) * 2.2 * (1 - rise)) : 1;
        return beam * plan * (0.35 + 0.65 * rise) * rake;
    };
    const auto put = [&](int i, int y, int b, const auto& what) {
        if constexpr (std::is_convertible_v<decltype(what), std::string_view>) {
            w.set(x + i * bow, y, z + b, w.id(what));
        } else {
            w.set(x + i * bow, y, z + b, what);
        }
    };
    const Dir forward = bow > 0 ? Dir::east : Dir::west;
    const int half = length / 2;
    const int deck_h = depth + side - 1;
    for (int i = -half; i <= half; ++i) {
        const double t = 2.0 * i / length;
        const int sheer = static_cast<int>(1.8 * t * t + 0.3);  // the sides sweep up at both ends
        for (int h = 0; h <= deck_h + 1 + sheer; ++h) {
            const double r = half_width(i, std::min(h, deck_h));
            const double inside = h == 0 ? -1 : std::min(half_width(i, std::min(h, deck_h) - 1), half_width(i, h > deck_h ? deck_h : h)) - 0.9;
            for (int b = -static_cast<int>(beam) - 1; b <= static_cast<int>(beam) + 1; ++b) {
                if (std::abs(b) > r) {
                    continue;
                }
                const int y = keel + h;
                const bool shell = std::abs(b) > inside || h == 0 || i == -half || half_width(i + 1, std::min(h, deck_h)) < std::abs(b) + 0.5;
                if (h == deck_h) {
                    put(i, y, b, deck.at(x + i, y, z + b));
                } else if (shell) {
                    put(i, y, b, h == deck_h - 1 ? trim : hull.at(x + i, y, z + b));
                } else {
                    put(i, y, b, h > deck_h ? air : air);
                }
            }
        }
        // Rail.
        const double r = half_width(i, deck_h);
        const int edge = static_cast<int>(r);
        if (r > 0.8) {
            for (const int s : {-1, 1}) {
                put(i, keel + deck_h + 2 + sheer, s * edge, i % 3 == 0 ? "dark_oak_fence" : "spruce_slab[type=bottom]");
            }
        }
        // Gun ports or oar holes along the stripe.
        if (i % 4 == 0 && std::abs(i) < half - 5) {
            for (const int s : {-1, 1}) {
                put(i, keel + deck_h - 2, s * static_cast<int>(half_width(i, deck_h - 2)), "black_terracotta");
            }
        }
    }
    const int deck_y = keel + deck_h;
    // The cabin in the stern, with windows aft and a deck above it.
    const int cabin = length / 5;
    for (int i = -half; i <= -half + cabin; ++i) {
        const int b1 = static_cast<int>(half_width(i, deck_h));
        for (int b = -b1; b <= b1; ++b) {
            for (int h = 1; h <= 5; ++h) {
                const bool wall = std::abs(b) == b1 || i == -half || i == -half + cabin;
                if (h == 5) {
                    put(i, deck_y + h, b, deck.at(x + i, h, z + b));
                } else if (wall) {
                    const bool window = (h == 2 || h == 3) && ((i == -half && std::abs(b) % 2 == 1) || (std::abs(b) == b1 && i % 2 == 0));
                    put(i, deck_y + h, b, window ? w.id("yellow_stained_glass") : h == 4 ? trim : hull.at(x + i, deck_y + h, z + b));
                } else {
                    put(i, deck_y + h, b, air);
                }
            }
            if (std::abs(b) == b1 || i == -half) {
                put(i, deck_y + 6, b, "dark_oak_fence");
            }
        }
    }
    const int front = -half + cabin;
    for (int h = 1; h <= 2; ++h) {
        put(front, deck_y + h, 0, std::string("spruce_door[facing=") + std::string(name_of(opposite(forward))) + ",half=" + (h == 1 ? "lower" : "upper") + ",hinge=left,open=false,powered=false]");
    }
    for (int i = 0; i < 5; ++i) {
        // Steps from the main deck to the stern deck.
        put(front + 5 - i, deck_y + 1 + i, static_cast<int>(beam) - 2, w.id(stairs("spruce", opposite(forward))));
        for (int k = 1; k <= i; ++k) {
            put(front + 5 - i, deck_y + k, static_cast<int>(beam) - 2, "spruce_planks");
        }
    }
    put(front, deck_y + 6, static_cast<int>(beam) - 2, air);
    put(-half + 1, deck_y + 7, 0, "lantern[hanging=false]");
    put(-half + 1, deck_y + 6, 0, "dark_oak_fence");
    put(-half + 3, deck_y + 1, 1, "red_bed[facing=" + std::string(name_of(forward)) + ",part=head]");
    put(-half + 2, deck_y + 1, 1, "red_bed[facing=" + std::string(name_of(forward)) + ",part=foot]");
    put(-half + 3, deck_y + 1, -1, "cartography_table");
    put(-half + 3, deck_y + 4, 0, "lantern[hanging=true]");
    // Down to the hold.
    const int hatch = 5;
    for (int h = deck_y; h > keel + 1; --h) {
        put(hatch, h, 0, w.id("ladder[facing=" + std::string(name_of(forward)) + "]"));
        put(hatch - 1, h, 0, "spruce_planks");
    }
    for (int i = -half / 2; i < half / 2; i += 2) {
        for (const int b : {-2, 2}) {
            if (std::abs(b) < half_width(i, 1) - 1.5) {
                put(i, keel + 1, b, i % 4 == 0 ? "barrel[facing=up]" : "hay_block[axis=x]");
            }
        }
    }
    put(-3, deck_y - 1, 0, "lantern[hanging=true]");
    // A jetty from the quay and a gangway onto the main deck.
    const int landing = 4;
    const int rim = static_cast<int>(half_width(landing, deck_h));
    const int gate = z - rim;
    const int foot = gate - (deck_y - (quay_y - 1));  // one stair for each block up to the deck
    const BlockId pile = w.id("spruce_log[axis=y]"), boards = w.id("spruce_planks");
    for (int jz = 441; jz <= foot; ++jz) {
        for (int a = -1; a <= 1; ++a) {
            w.set(x + landing * bow + a, quay_y - 1, jz, boards);
            if (a != 0 && (jz % 6 == 0 || jz == foot)) {
                for (int y = sea_level - 14; y < quay_y - 1; ++y) {
                    if (w.get(x + landing * bow + a, y, jz) == air || w.state(w.get(x + landing * bow + a, y, jz)).starts_with("minecraft:water")) {
                        w.set(x + landing * bow + a, y, jz, pile);
                    }
                }
                w.set(x + landing * bow + a, quay_y, jz, w.id("spruce_fence"));
            }
        }
    }
    for (int k = 1; k <= gate - foot; ++k) {
        const int y = quay_y - 1 + k;
        for (int a = 0; a <= 1; ++a) {
            w.set(x + landing * bow + a, y, foot + k, k == gate - foot ? boards : w.id(stairs("spruce", Dir::south)));
            w.set(x + landing * bow + a, y - 1, foot + k, boards);
            for (int h = 1; h <= 3; ++h) {
                w.set(x + landing * bow + a, y + h, foot + k, air);
            }
        }
    }

    // Masts, each with two or three billowing sails.
    for (int m = 0; m < masts; ++m) {
        const int at = masts == 1 ? 1 : -half + cabin + 4 + m * (length - cabin - 10) / std::max(1, masts - 1);
        const int tall = length * 3 / 4 - (m == 0 && masts > 1 ? 5 : 0) + 2;
        for (int h = 1; h <= tall; ++h) {
            put(at, deck_y + h, 0, h > tall - 4 ? "spruce_fence" : "spruce_log[axis=y]");
        }
        const int sails = tall > 22 ? 3 : 2;
        int y = deck_y + 6;
        for (int s = 0; s < sails; ++s) {
            const int tall_sail = (tall - 8) / sails - 1;
            const int spread = static_cast<int>(beam * (1.7 - 0.35 * s)) + 1;
            for (int h = 0; h <= tall_sail; ++h) {
                const double v = static_cast<double>(h) / tall_sail;
                const int belly = static_cast<int>(std::lround(2.3 * std::sin(v * std::numbers::pi)));
                const int across = spread - static_cast<int>(v * 1.5);
                for (int b = -across; b <= across; ++b) {
                    if (h == tall_sail) {
                        put(at, y + h, b, b == 0 ? w.id("spruce_log[axis=y]") : w.id("stripped_spruce_log[axis=z]"));
                    } else {
                        const int bend = std::max(0, belly - (std::abs(b) == across ? 1 : 0));
                        const bool stripe_here = s == 0 && std::abs(b) <= 1 && h > 1;
                        put(at + 1 + bend, y + h, b, w.id(stripe_here ? std::string(stripe) + "_wool" : "white_wool"));
                    }
                }
            }
            y += tall_sail + 1;
        }
        // The crow's nest and its flag.
        for (const Dir d : all_dirs) {
            put(at + dx(d), deck_y + tall - 5, dz(d), "spruce_trapdoor[half=top,open=false,facing=north]");
        }
        put(at - 1, deck_y + tall, 0, std::string(stripe) + "_wool");
        put(at - 2, deck_y + tall, 0, std::string(stripe) + "_wool");
        // Rigging from the rail to the top.
        for (const int s : {-1, 1}) {
            const int rail = static_cast<int>(half_width(at, deck_h));
            for (int k = 1; k <= rail; ++k) {
                const int up = 2 + (k - 1) * (tall - 9) / std::max(1, rail);
                const int next = 2 + k * (tall - 9) / std::max(1, rail);
                for (int h = up; h <= next; ++h) {
                    const int cx = x + (at - 1) * bow;
                    w.set_if_air(cx, deck_y + h, z + s * (rail - k + 1), w.id("iron_chain[axis=y]"));
                }
            }
        }
    }
    // The bowsprit.
    for (int i = 0; i < length / 6; ++i) {
        put(half + i, deck_y + 2 + i / 3, 0, w.id("stripped_spruce_log[axis=x]"));
        if (i % 3 == 0) {
            put(half + i, deck_y + 1 + i / 3, 0, w.id("stripped_spruce_log[axis=x]"));
        }
    }
}

void lighthouse(World& w, const CityPlan& plan) {
    // At the end of a rough stone mole west of the harbour.
    const Mix rubble = w.mix({{"cobblestone", 4}, {"mossy_cobblestone", 2}, {"stone", 2}, {"andesite", 2}, {"tuff", 1}});
    const int cx = 62, cz = 482;
    for (int z = 436; z <= cz + 12; ++z) {
        for (int x = cx - 14; x <= cx + 14; ++x) {
            const double line = z < cz ? std::abs(x - cx) - 2.0 * noise2(3, z / 5.0, 1) : std::hypot(x - cx, z - cz) - 5;
            const double isle = std::hypot(x - cx, z - cz) - 9 - 2 * noise2(4, x / 3.0, z / 3.0);
            const double out = std::min(z < 441 ? 99.0 : line - 3, isle);
            const int top = sea_level + 2 - static_cast<int>(std::max(0.0, out) * 1.4);
            if (out > 12 || plan.use(x, z) == Use::quay) {
                continue;
            }
            for (int y = plan.ground(x, z) - 1; y <= top; ++y) {
                w.set(x, y, z, rubble.at(x, y, z));
            }
        }
    }
    TowerStyle style = stone_tower(w);
    style.wall = w.mix({{"white_concrete", 3}, {"calcite", 3}, {"diorite", 1}});
    style.trim_stairs = "quartz_stairs";
    style.banner = "";
    const int y = sea_level + 2;
    round_tower(w, cx, cz, y - 3, y, y + 38, 5, style, false, Dir::north);
    for (int h = 4; h <= 34; ++h) {
        if (h / 7 % 2 == 0) {
            continue;
        }
        for (int x = cx - 6; x <= cx + 6; ++x) {
            for (int z = cz - 6; z <= cz + 6; ++z) {
                const double d = std::hypot(x - cx, z - cz);
                if (d <= 5.4 && d > 4.3 && w.state(w.get(x, y + h, z)) != "minecraft:iron_bars" && w.get(x, y + h, z) != air) {
                    w.set(x, y + h, z, w.id("red_concrete"));
                }
            }
        }
    }
    // The lamp room.
    const int top = y + 38;
    for (int h = 1; h <= 6; ++h) {
        for (int a = -3; a <= 3; ++a) {
            for (int b = -3; b <= 3; ++b) {
                const double d = std::hypot(a, b);
                if (h <= 5 && d <= 3.4 && d > 2.4) {
                    w.set(cx + a, top + h, cz + b, w.id((a * b != 0) ? "polished_deepslate_wall" : "glass_pane"));
                } else if (h <= 5 && d < 1.5) {
                    w.set(cx + a, top + h, cz + b, w.id(h == 1 ? "polished_deepslate" : h == 5 ? "polished_deepslate_slab[type=bottom]" : "sea_lantern"));
                } else if (h == 6 && d <= 3.6) {
                    w.set(cx + a, top + h, cz + b, w.id("red_nether_bricks"));
                }
            }
        }
    }
    for (int h = 0; h < 3; ++h) {
        for (int a = -2 + h; a <= 2 - h; ++a) {
            for (int b = -2 + h; b <= 2 - h; ++b) {
                w.set(cx + a, top + 7 + h, cz + b, w.id("red_nether_bricks"));
            }
        }
    }
    w.set(cx, top + 10, cz, w.id("waxed_lightning_rod[facing=up]"));
}

}  // namespace

void build_harbour(World& world, const CityPlan& plan, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "harbour"));
    for (const auto& [x, width, length] : {std::array{100, 4, 24}, std::array{158, 5, 40}, std::array{236, 5, 34}, std::array{286, 4, 22}, std::array{362, 5, 36}, std::array{424, 4, 24}}) {
        pier(world, plan, x, width, length, rng);
    }
    ship(world, 134, 468, 38, -1, 3, "red");
    ship(world, 200, 462, 30, 1, 2, "blue");
    ship(world, 393, 462, 22, 1, 1, "green");
    crane(world, 146, 437, true);
    crane(world, 218, 437, true);
    crane(world, 376, 437, false);
    lighthouse(world, plan);

    // Goods, bollards and lamps along the quay.
    for (int x = 74; x <= 440; ++x) {
        if (plan.use(x, 440) != Use::quay || world.get(x, quay_y + 1, 440) != air) {
            continue;
        }
        if (x % 7 == 0) {
            world.set(x, quay_y + 1, 440, world.id("polished_blackstone_wall"));
        }
        if (x % 18 == 4) {
            world.set(x, quay_y + 1, 430, world.id("cobblestone_wall"));
            for (int h = 2; h <= 4; ++h) {
                world.set(x, quay_y + h, 430, world.id("spruce_fence"));
            }
            world.set(x, quay_y + 5, 430, world.id("lantern[hanging=false]"));
        }
        if (rng.chance(0.11)) {
            const int z = rng.pick(431, 437);
            const int tall = rng.pick(1, 2);
            for (int a = 0; a < 2; ++a) {
                for (int b = 0; b < 2; ++b) {
                    for (int h = 1; h <= tall - (a & b); ++h) {
                        world.set_if_air(x + a, quay_y + h, z + b, world.id(rng.chance(0.6) ? "barrel[facing=up]" : rng.chance(0.5) ? "hay_block[axis=y]" : "stripped_spruce_log[axis=x]"));
                    }
                }
            }
        }
    }
}
