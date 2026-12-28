// The Yarra in the city: its bridges and quays, and the promenades on both banks.
#include <algorithm>
#include <array>
#include <cmath>

#include "melbourne/town.hpp"

namespace melbourne {

namespace {

constexpr int kWater = sea_level - street_level;  // the top of the water, below the street

// Every street that crosses water gets a deck, a parapet and piers. Princes Bridge is dressed in bluestone with three low
// arches, a cream balustrade and lamps with three globes.
void bridge(const Town& t, const Street& s) {
    const bool princes = s.kind == StreetKind::grand;
    const int edge = half_street(s.kind);
    const Mix stone = t.world().mix({{"deepslate_bricks", 4}, {"polished_deepslate", 2}, {"polished_andesite", 1}});
    int first = -1, last = -1;
    const auto wet = [&](int at) { return from_water(s.north_south ? s.line + 0.5 : at + 0.5, s.north_south ? at + 0.5 : s.line + 0.5) < 0.8; };
    for (int at = s.from; at <= s.to; ++at) {
        if (!wet(at) || (last >= 0 && at > last + 1)) {
            continue;
        }
        first = first < 0 ? at : first;
        last = at;
    }
    if (first < 0) {
        return;
    }
    const int length = last - first + 1, arches = std::max(1, static_cast<int>(std::lround(length / 12.0)));
    for (int at = std::max(first - 11, 0); at <= std::min(last + 11, region_size - 1); ++at) {
        const double part = std::fmod(static_cast<double>(at - first) * arches / length + 10, 1.0), from_pier = std::min(part, 1 - part) * length / arches;
        const bool pier = from_pier < 1.2 && at > first + 2 && at < last - 2;
        for (int across = -edge; across <= edge; ++across) {
            const int x = s.north_south ? s.line + across : at, z = s.north_south ? at : s.line + across;
            const bool side = std::abs(across) == edge;
            const bool over = from_water(x + 0.5, z + 0.5) < 1.5;
            // Where a grassy bank slopes away below the street, a wall carries it.
            for (int h = -1; !over && h > -8 && t.empty(x, h, z); --h) {
                t.set(x, h, z, stone);
            }
            if (!over && (!side || at < first - 3 || at > last + 3)) {
                continue;
            }
            t.set(x, -1, z, princes && side ? "smooth_sandstone" : "smooth_stone");
            if (pier) {
                t.box(x, -12, z, x, -2, z, stone);
            } else if (princes && from_pier < 3.2) {
                t.set(x, -2, z, side ? "waxed_weathered_copper" : "gray_concrete");  // the iron arches spring from the piers
                if (from_pier < 2.2) {
                    t.set(x, -3, z, side ? "waxed_weathered_copper" : "gray_concrete");
                }
            }
            if (!side) {
                continue;
            }
            t.set(x, 0, z, t.kerb);
            const int ox = s.north_south ? (across > 0 ? 1 : -1) : 0, oz = s.north_south ? 0 : (across > 0 ? 1 : -1);
            if (princes) {
                t.set(x, 1, z, at % 3 == 0 ? "smooth_sandstone" : "sandstone_wall");
                t.set(x, 2, z, slab("smooth_sandstone"));
                if (over) {
                    t.set(x + ox, -1, z + oz, stair("smooth_sandstone", s.north_south ? (across > 0 ? Dir::west : Dir::east) : (across > 0 ? Dir::north : Dir::south), true));
                }
                if (pier && over) {
                    t.box(x + ox, -12, z + oz, x + ox, -1, z + oz, stone);
                    t.set(x + ox, 0, z + oz, "smooth_sandstone");
                }
                if ((at - first) % 11 == 5) {
                    t.set(x, 2, z, "smooth_sandstone");
                    t.set(x, 3, z, "polished_blackstone_wall");
                    t.box(x, 4, z, x, 5, z, "iron_bars");
                    t.set(x, 6, z, "sea_lantern");
                    t.set(x, 7, z, slab("polished_blackstone"));
                    for (const int i : {-1, 1}) {
                        t.set(s.north_south ? x : x + i, 5, s.north_south ? z + i : z, "lantern[hanging=false]");
                        t.set(s.north_south ? x : x + i, 4, s.north_south ? z + i : z, "iron_bars");
                    }
                }
            } else {
                t.set(x, 1, z, at % 6 == 0 ? "polished_deepslate_wall" : "iron_bars");
            }
        }
    }
}

// A slim arch of steel carries the footbridge from the station to Southbank.
void footbridge(const Town& t, int x, int z0, int z1) {
    const double middle = (z0 + z1) / 2.0, half = (z1 - z0) / 2.0;
    for (int z = z0; z <= z1; ++z) {
        const double s = (z - middle) / half;
        const int deck = z - z0 < 1 || z1 - z < 1 ? 0 : 1;
        const int arch = static_cast<int>(std::lround(9 * (1 - s * s))) - 1;
        for (int i = -2; i <= 2; ++i) {
            t.set(x + i, 0, z, deck == 0 ? "polished_andesite" : "spruce_planks");
            t.set(x + i, -1, z, "light_gray_concrete");
            if (std::abs(i) == 2) {
                t.set(x + i, 1, z, "iron_bars");
            } else {
                t.clear(x + i, 1, z, x + i, 3, z);
            }
        }
        for (const int i : {-3, 3}) {
            if (arch >= -2) {
                t.set(x + i, arch, z, "white_concrete");
                t.set(x + i, arch - 1, z, "white_concrete");
                t.set(x + i, 0, z, "white_concrete");
                if (z % 3 == 0) {
                    for (int h = 1; h < arch - 1; ++h) {
                        t.set(x + i, h, z, "iron_chain[axis=y]");
                    }
                }
            }
        }
        if (z % 6 == 0 && arch > 5) {
            for (int i = -2; i <= 2; ++i) {
                t.set(x + i, arch, z, "iron_bars");
            }
            t.set(x, arch - 1, z, "lantern[hanging=true]");
        }
    }
    for (const int z : {z0 + static_cast<int>(half) / 2, z1 - static_cast<int>(half) / 2}) {
        t.box(x - 1, -11, z, x + 1, -2, z, "light_gray_concrete");
    }
}

void quays(const Town& t) {
    const Mix paving = t.world().mix({{"polished_granite", 2}, {"smooth_stone", 3}, {"light_gray_concrete", 3}});
    for (int z = 395; z <= 486; ++z) {
        for (int x = 26; x <= 352; ++x) {
            const double bank = from_water(x + 0.5, z + 0.5);
            if (bank < 0 || bank > 10 || t.get(x, 0, z) == air) {
                continue;
            }
            const bool south = z > 425;
            const bool street = std::ranges::any_of(streets(), [&](const Street& s) {
                const int across = std::abs((s.north_south ? x : z) - s.line), at = s.north_south ? z : x;
                return across <= half_street(s.kind) && at >= s.from && at <= s.to;
            });
            if (street || (!south && (bank > 4.5 || x > 319))) {
                continue;
            }
            if (bank >= 1.5) {
                t.set(x, 0, z, south ? (x % 9 == 0 || (bank > 5 && bank < 6.2) ? Mix(t.id("polished_andesite")) : paving) : t.bluestone);
            } else if (bank < 1) {
                t.set(x, 1, z, (x + z) % 5 == 0 ? "polished_deepslate_wall" : "iron_bars");
            }
            if (south && bank >= 3 && bank < 4) {
                if (x % 14 == 0) {
                    t.plant(x, z, Plant::plane);
                } else if (x % 14 == 7) {
                    t.lamp(x, z);
                } else if (x % 14 == 3 || x % 14 == 4) {
                    t.set(x, 1, z, stair("dark_oak", Dir::south));
                }
            }
        }
    }
}

// Rowing boats, a ferry and a landing stage below the promenade.
void on_the_water(const Town& t) {
    for (int x = 228; x <= 246; ++x) {
        for (int z = 432; z <= 435; ++z) {
            t.set(x, kWater + 1, z, slab("spruce"));
        }
        if (x % 4 == 0) {
            t.box(x, -11, 432, x, kWater + 1, 432, "spruce_log[axis=y]");
        }
    }
    // Steps down from the quay.
    for (int n = 0; n < 5; ++n) {
        t.clear(238 + n, -n + 1, 436, 238 + n, 2, 436);
        t.set(238 + n, -n, 436, stair("deepslate_brick", Dir::west));
    }
    // A long low river boat with a glass roof.
    for (int x = 231; x <= 245; ++x) {
        const int taper = x < 233 ? 233 - x : x > 243 ? x - 243 : 0;
        for (int z = 427 + taper; z <= 431 - taper; ++z) {
            const bool side = z == 427 + taper || z == 431 - taper;
            t.set(x, kWater, z, "white_concrete");
            t.set(x, kWater + 1, z, side ? "blue_concrete" : "spruce_slab[type=bottom]");
            if (x > 233 && x < 243) {
                t.set(x, kWater + 2, z, side ? "glass_pane" : "air");
                t.set(x, kWater + 3, z, slab("white_concrete"));
            }
        }
    }
}

}  // namespace

void build_river(const Town& t) {
    quays(t);
    for (const Street& s : streets()) {
        bridge(t, s);
    }
    footbridge(t, 248, 401, 437);
    on_the_water(t);
    t.spot("Southbank Promenade", 200, 0, 441);
    t.spot("Princes Bridge", 291, 0, 419);
}

}  // namespace melbourne
