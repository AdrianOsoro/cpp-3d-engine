// The ground and everything on it that belongs to the streets: paving, markings, tracks, wires, stops, signals, trees.
#include <algorithm>
#include <array>

#include "core/noise.hpp"
#include "melbourne/town.hpp"

namespace melbourne {

namespace {

constexpr int kBed = -11;  // of the river, under the street
constexpr int kDepth = street_level - bottom_y;

struct Along {
    const Street& s;
    int x(int across, int at) const { return s.north_south ? s.line + across : at; }
    int z(int across, int at) const { return s.north_south ? at : s.line + across; }
};

// Blocks to the nearest crossing's edge; negative within one. `half` is the roadway that is crossed.
int beyond_crossing(const Street& s, int at) {
    int best = 1000;
    for (const Crossing& c : crossings()) {
        if ((s.north_south ? c.x : c.z) != s.line) {
            continue;
        }
        const int middle = s.north_south ? c.z : c.x, half = is_roundabout(c) ? static_cast<int>(kHaymarket.road) : s.north_south ? c.half_z() : c.half_x();
        if (middle >= s.from && middle <= s.to) {
            best = std::min(best, std::abs(at - middle) - half);
        }
    }
    return best;
}

// Do lights guard the crossing that is nearest? The little streets give way without any, and nothing is marked across the main one.
bool has_lights(const Crossing& c) { return c.half_x() != 2 && c.half_z() != 2 && !is_roundabout(c); }
bool lights_near(const Street& s, int at) {
    const Crossing* nearest = nullptr;
    int best = 1000;
    for (const Crossing& c : crossings()) {
        const int away = std::abs(at - (s.north_south ? c.z : c.x));
        if ((s.north_south ? c.x : c.z) == s.line && away < best) {
            best = away, nearest = &c;
        }
    }
    return nearest != nullptr && has_lights(*nearest);
}

// Does a car in this half of the road drive towards the crossing that is nearest?
bool approaching(const Street& s, int across, int at) {
    int best = 1000, side = 0;
    for (const Crossing& c : crossings()) {
        const int middle = s.north_south ? c.z : c.x;
        if ((s.north_south ? c.x : c.z) == s.line && std::abs(at - middle) < best) {
            best = std::abs(at - middle), side = middle > at ? 1 : -1;
        }
    }
    // On the left: going south one keeps to the east, going east to the north.
    const int forward = s.north_south ? (across > 0 ? 1 : -1) : (across < 0 ? 1 : -1);
    return s.way != 0 ? s.way == side : forward == side;
}

void paint(const Town& t, const Street& s) {
    const Along a{s};
    const int road = half_road(s.kind);
    const BlockId white = t.id("white_concrete"), hedge = t.id("grass_block[snowy=false]");
    const Mix rail(t.id("polished_deepslate")), between = t.world().mix({{"light_gray_concrete", 5}, {"andesite", 1}});
    const Mix mall = t.world().mix({{"smooth_stone", 4}, {"light_gray_concrete", 2}, {"polished_diorite", 1}});
    for (int at = s.from; at <= s.to; ++at) {
        const int beyond = beyond_crossing(s, at);
        const bool lights = lights_near(s, at);
        for (int across = -road; across <= road; ++across) {
            const int off = std::abs(across), x = a.x(across, at), z = a.z(across, at);
            Mix what = t.asphalt;
            if (s.kind == StreetKind::mall) {
                what = off == road - 1 && beyond > 4 ? Mix(t.id("light_gray_concrete")) : mall;
            }
            const bool on_track = has_tracks(s.kind) && off <= 3;
            if (beyond <= 0) {
                // The crossing itself: only the tracks go on over it.
                if (on_track && (off == 1 || off == 3)) {
                    t.set(x, 0, z, rail);
                }
                continue;
            }
            if (on_track) {
                what = off == 1 || off == 3 ? rail : between;
            } else if (lights && (beyond == 1 || beyond == 4)) {
                what = Mix(white);  // people cross between these lines
            } else if (lights && beyond == 6 && s.kind != StreetKind::mall && approaching(s, across, at)) {
                what = Mix(white);  // and cars wait before this one
            } else if (!lights && beyond == 1 && s.kind == StreetKind::little && approaching(s, across, at)) {
                what = off % 2 == 0 ? Mix(white) : what;  // give way
            } else if (beyond > 4 || !lights) {
                switch (s.kind) {
                    case StreetKind::tram: what = off == 4 && at % 6 < 4 ? Mix(white) : what; break;
                    case StreetKind::car: what = off == 0 && at % 6 < 3 ? Mix(white) : what; break;
                    case StreetKind::grand: what = off == 4 ? Mix(white) : off == 8 && at % 8 < 4 ? Mix(white) : what; break;
                    case StreetKind::boulevard:
                        what = off == 0 ? Mix(hedge) : off == 1 ? Mix(t.kerb) : off == 6 && at % 9 < 4 ? Mix(white) : off == 10 ? Mix(white) : off > 10 ? Mix(t.id("green_concrete")) : what;
                        if (off == 0 && beyond > 6) {
                            t.set(x, 1, z, at % 5 == 2 ? "flowering_azalea_leaves[persistent=true]" : "azalea_leaves[persistent=true]");
                        }
                        break;
                    default: break;
                }
            }
            t.set(x, 0, z, what);
        }
    }
}

void footpath(const Town& t, const Street& s) {
    const Along a{s};
    const int road = half_road(s.kind), edge = half_street(s.kind);
    for (int at = std::max(0, s.from - (s.from > 0 ? edge : 0)); at <= std::min(region_size - 1, s.to + (s.to < region_size - 1 ? edge : 0)); ++at) {
        for (int across = -edge; across <= edge; ++across) {
            if (std::abs(across) > road || at < s.from || at > s.to) {
                t.set(a.x(across, at), 0, a.z(across, at), t.bluestone);
            }
        }
    }
}

void kerbs(const Town& t) {
    // The edge of the footpath, wherever it meets a road.
    std::vector<bool> road(static_cast<std::size_t>(region_size * region_size));
    const auto index = [](int x, int z) { return static_cast<std::size_t>(z * region_size + x); };
    for (const Street& s : streets()) {
        const Along a{s};
        const int half = half_road(s.kind);
        for (int at = s.from; at <= s.to; ++at) {
            for (int across = -half; across <= half; ++across) {
                road[index(a.x(across, at), a.z(across, at))] = true;
            }
        }
    }
    for (int z = 1; z < region_size - 1; ++z) {
        for (int x = 1; x < region_size - 1; ++x) {
            if (!road[index(x, z)] && (road[index(x + 1, z)] || road[index(x - 1, z)] || road[index(x, z + 1)] || road[index(x, z - 1)])) {
                t.set(x, 0, z, t.kerb);
            }
        }
    }
}

// The circle at the Haymarket. Traffic goes round it with the island on its inner side, so the arrows of the lanes bend.
void roundabout(const Town& t) {
    const auto [cx, cz, island, road, path] = kHaymarket;
    const BlockId white = t.id("white_concrete"), rail = t.id("polished_deepslate"), between = t.id("light_gray_concrete");
    for (int z = cz - 22; z <= cz + 22; ++z) {
        for (int x = cx - 22; x <= cx + 22; ++x) {
            const double r = std::hypot(x - cx, z - cz);
            const int ax = std::abs(x - cx), az = std::abs(z - cz);
            // The tram tracks: Victoria Street runs through, Elizabeth Street joins from the south.
            const bool east_west = az <= 3, southward = ax <= 3 && z > cz;
            const bool tracks = (east_west && (az == 1 || az == 3)) || (southward && (ax == 1 || ax == 3));
            if (r > path) {
                continue;
            }
            const bool arm = ax <= 12 && z < cz ? r > road && ax <= half_road(StreetKind::boulevard) : r > road && (ax <= 7 || az <= 7);
            if (r > road && arm) {
                continue;
            }
            t.clear(x, 1, z, x, 3, z);
            if (r > road) {
                t.set(x, 0, z, r > road + 1 ? t.bluestone : t.kerb);
            } else if (r > island) {
                const double angle = std::atan2(z - cz, x - cx) * 13;
                const bool dash = std::abs(r - (island + road) / 2) < 0.5 && std::fmod(angle + 100, 2.4) < 1.2;
                t.set(x, 0, z, tracks ? Mix(rail) : east_west || southward ? Mix(between) : dash ? Mix(white) : t.asphalt);
            } else if (tracks || east_west || southward) {
                t.set(x, 0, z, tracks ? rail : between);
            } else if (r > island - 1) {
                t.set(x, 0, z, t.kerb);
            } else {
                t.set(x, 0, z, t.lawn);
                if (r > island - 2.2) {
                    t.set(x, 1, z, "azalea_leaves[persistent=true]");
                }
            }
        }
    }
    for (const auto& [x, z] : {std::pair{cx - 4, cz - 5}, std::pair{cx + 4, cz - 5}}) {
        t.plant(x, z, Plant::elm);
    }
}

// A pole on each side of the street carries the wires, and a lamp.
void overhead(const Town& t, const Street& s) {
    const Along a{s};
    const int pole = half_road(s.kind) + 1;
    constexpr int kWire = 6;
    const std::string lengthwise = along("iron_chain", !s.north_south), crosswise = along("iron_chain", s.north_south);
    for (int at = s.from; at <= s.to; ++at) {
        for (const int track : {-kTrack, kTrack}) {
            t.fill(a.x(track, at), kWire, a.z(track, at), lengthwise);
        }
    }
    const int length = s.to - s.from, spans = std::max(1, length / 21);
    for (int n = 0; n <= spans; ++n) {
        int at = s.from + 6 + n * (length - 12) / spans;
        while (beyond_crossing(s, at) < 6 && at < s.to - 1) {
            ++at;
        }
        if (beyond_crossing(s, at) < 6) {
            continue;
        }
        for (int across = -pole + 1; across < pole; ++across) {
            t.fill(a.x(across, at), kWire + 1, a.z(across, at), crosswise);
        }
        for (const int side : {-pole, pole}) {
            const int x = a.x(side, at), z = a.z(side, at);
            t.set(x, 1, z, "polished_blackstone_wall");
            t.box(x, 2, z, x, kWire + 1, z, "iron_bars");
            t.set(x, kWire + 2, z, "sea_lantern");
            t.set(x, kWire + 3, z, slab("polished_blackstone"));
        }
    }
}

// Lights at each corner, on the posts where src/life lays its changing lamps over blocks 4 to 6.
void signals(const Town& t, const Crossing& c) {
    if (!has_lights(c)) {
        return;  // here one gives way
    }
    for (const int sx : {-1, 1}) {
        for (const int sz : {-1, 1}) {
            const int x = c.x + sx * (c.half_x() + 1), z = c.z + sz * (c.half_z() + 1);
            const bool go = sx == sz;
            t.clear(x, 1, z, x, 8, z);
            t.set(x, 1, z, "polished_blackstone_wall");
            t.box(x, 2, z, x, 3, z, "iron_bars");
            t.set(x, 4, z, go ? "lime_concrete" : "black_concrete");
            t.set(x, 5, z, "black_concrete");
            t.set(x, 6, z, go ? "black_concrete" : "red_concrete");
            t.set(x, 7, z, slab("polished_blackstone"));
        }
    }
}

void street_trees(const Town& t, const Street& s) {
    Plant kind = Plant::plane;
    int from = s.from, to = s.to, every = 15;
    if (s.kind == StreetKind::grand) {
        kind = Plant::elm, every = 13;
    } else if (s.name == "Collins St") {
        from = 340;  // the Paris end
    } else if (s.name == "Bourke St" || s.kind == StreetKind::little || s.name == "Elizabeth St" || s.name == "Flinders St" || s.name == "King St") {
        return;
    } else if (s.kind == StreetKind::boulevard) {
        kind = Plant::elm;
    }
    const Along a{s};
    const int row = half_road(s.kind) + 1;
    for (int at = from + 8; at <= to; at += every) {
        if (beyond_crossing(s, at) < 9) {
            continue;
        }
        for (const int side : {-row, row}) {
            const int x = a.x(side, at), z = a.z(side, at);
            const bool by_station = x > kStationLand.x0 - 7 && z > kStationLand.z0 - 7 && z < kStationLand.z1 + 7;
            if (!by_station && from_water(x, z) > 7 && t.empty(x, 1, z) && t.empty(x, 5, z)) {
                t.plant(x, z, kind);
            }
        }
    }
}

// Cuts branches back from the roadways, so that a bus passes under them, and from the wires.
void trim(const Town& t) {
    std::vector<bool> leafy;
    for (const Street& s : streets()) {
        const Along a{s};
        const int half = half_road(s.kind);
        for (int at = s.from; at <= s.to; ++at) {
            for (int across = -half; across <= half; ++across) {
                if (s.kind == StreetKind::boulevard && across == 0) {
                    continue;
                }
                const int x = a.x(across, at), z = a.z(across, at);
                for (int h = 1; h <= 5; ++h) {
                    if (const std::string& state = t.world().state(t.get(x, h, z)); state.contains("_leaves") || state.contains("_log") || state.contains("_wood[")) {
                        t.set(x, h, z, air);
                    }
                }
            }
        }
    }
}

// The small things that stand on Melbourne's footpaths.
void small_things(const Town& t, const Street& s) {
    if (s.kind == StreetKind::little) {
        return;
    }
    const Along a{s};
    const int row = half_road(s.kind) + 1;
    for (int at = s.from + 12; at < s.to; at += 9) {
        if (beyond_crossing(s, at) < 7) {
            continue;
        }
        for (const int side : {-row, row}) {
            const int x = a.x(side, at), z = a.z(side, at);
            if (!t.empty(x, 1, z) || !t.empty(x, 2, z) || from_water(x, z) < 3) {
                continue;
            }
            const Dir road = s.north_south ? (side > 0 ? Dir::west : Dir::east) : (side > 0 ? Dir::north : Dir::south);
            switch (hash_at(t.seed() ^ 0x511, x, 0, z) % 9) {
                case 0:
                case 1:  // the city's green bins
                    t.set(x, 1, z, "green_concrete");
                    t.set(x, 2, z, slab("dark_oak"));
                    break;
                case 2: t.set(x, 1, z, stair("dark_oak", road)); break;  // a bench with its back to the traffic
                case 3:  // a red post box
                    t.set(x, 1, z, "red_concrete");
                    t.set(x, 2, z, "red_concrete");
                    t.set(x, 3, z, slab("red_concrete"));
                    break;
                case 4:  // bicycle hoops
                    t.set(x, 1, z, "iron_bars");
                    break;
                case 5:
                    t.set(x, 1, z, "polished_blackstone_bricks");
                    t.set(x, 2, z, "flowering_azalea");
                    break;
                default:
                    if (s.kind == StreetKind::car) {
                        t.lamp(x, z);
                    }
            }
        }
    }
}

void stop(const Town& t, const TramStop& stop, bool north_south) {
    const Street* street = nullptr;
    for (const Street& s : streets()) {
        const int across = north_south ? stop.x : stop.z, at = north_south ? stop.z : stop.x;
        if (s.north_south == north_south && s.line == across && at >= s.from && at <= s.to) {
            street = &s;
        }
    }
    if (street == nullptr) {
        return;
    }
    const Along a{*street};
    const int middle = north_south ? stop.z : stop.x;
    const bool level = street->kind == StreetKind::mall;
    for (const int side : {-1, 1}) {
        const Dir away = north_south ? (side > 0 ? Dir::east : Dir::west) : (side > 0 ? Dir::south : Dir::north);
        if (level) {
            // A raised platform beside the track, with a yellow edge that can be felt underfoot.
            for (int at = middle - kStopHalf; at <= middle + kStopHalf; ++at) {
                for (int off = 4; off <= 6; ++off) {
                    t.set(a.x(side * off, at), 1, a.z(side * off, at), slab(off == 4 ? "yellow_concrete" : "smooth_stone"));
                }
            }
        }
        // A shelter of glass with a seat, and the sign with the route's green and yellow.
        const int back = level ? 6 : half_road(street->kind) + 1, h = level ? 1 : 0;
        const int from = middle - (side > 0 ? 6 : 1), to = from + 6;
        bool free = true;
        for (int at = from; at <= to && !level; ++at) {
            free = free && t.empty(a.x(side * back, at), 1, a.z(side * back, at)) && t.empty(a.x(side * back, at), 4, a.z(side * back, at));
        }
        if (free) {
            for (int at = from; at <= to; ++at) {
                const int x = a.x(side * back, at), z = a.z(side * back, at);
                const bool end = at == from || at == to;
                if (level) {
                    t.set(x, 1, z, "smooth_stone");
                }
                // Where there is no platform the shelter opens to the kerb, with its glass behind the people who wait.
                t.set(x, h + 1, z, end ? "iron_bars" : level ? "black_stained_glass_pane" : at == from + 1 || at == to - 1 ? "air" : stair("spruce", away));
                t.set(x, h + 2, z, end ? "iron_bars" : level ? "glass_pane" : "air");
                t.set(x, h + 3, z, slab("light_gray_concrete", true));
                t.set(a.x(side * (back - (level ? 1 : -1)), at), h + 3, a.z(side * (back - (level ? 1 : -1)), at), slab("light_gray_concrete", true));
            }
        }
        const int at = side > 0 ? middle + 3 : middle - 4;
        const int x = a.x(side * back, at), z = a.z(side * back, at);
        if (t.empty(x, h + 1, z) || level) {
            t.set(x, h + 1, z, "iron_bars");
            t.set(x, h + 2, z, "iron_bars");
            t.set(x, h + 3, z, "white_concrete");
            t.set(x, h + 4, z, "lime_concrete");
            t.set(x, h + 5, z, slab("yellow_concrete"));
        }
    }
}

}  // namespace

void lay_ground(const Town& t) {
    const BlockId bedrock = t.id("bedrock"), stone = t.id("stone"), dirt = t.id("dirt"), water = t.id("water[level=0]");
    const Mix quay = t.world().mix({{"deepslate_bricks", 5}, {"polished_deepslate", 2}, {"deepslate_tiles", 1}}), mud = t.world().mix({{"mud", 2}, {"clay", 1}, {"dirt", 2}});
    constexpr int kSurface = sea_level - street_level;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const double bank = from_water(x + 0.5, z + 0.5);
            // Quays in the city; grassy banks in the parks upstream.
            const bool natural = x > 378 || z > 486 || (x > 345 && z > 430);
            int top = 0;
            if (bank < 0) {
                top = std::max(kBed, kSurface - 2 + static_cast<int>(std::floor(bank * 0.8)));
            } else if (natural) {
                top = std::min(0, kSurface + static_cast<int>(std::floor(bank * 0.75 + 0.6)));
            }
            t.set(x, -kDepth, z, bedrock);
            for (int h = 1 - kDepth; h <= top; ++h) {
                t.set(x, h, z, bank < 0 && h > top - 2 ? mud.at(x, h, z) : h > top - 4 ? dirt : stone);
            }
            for (int h = top + 1; h <= kSurface; ++h) {
                t.set(x, h, z, water);
            }
            if (bank >= 0) {
                const bool town = x >= 76 && x <= 432 && z >= 50 && z <= 366;
                if (!natural && bank < 1.5) {
                    t.box(x, kBed, z, x, -1, z, quay);
                    t.set(x, 0, z, t.kerb);
                } else {
                    t.set(x, top, z, town ? t.bluestone : t.lawn);
                }
            }
        }
    }
}

void lay_streets(const Town& t) {
    for (const Street& s : streets()) {
        footpath(t, s);
    }
    // The wider street keeps the crossing.
    for (const Street& s : streets()) {
        const Along a{s};
        const int half = half_road(s.kind);
        for (int at = s.from; at <= s.to; ++at) {
            for (int across = -half; across <= half; ++across) {
                t.set(a.x(across, at), 0, a.z(across, at), t.asphalt);
            }
        }
    }
    kerbs(t);
    for (const Street& s : streets()) {
        paint(t, s);
    }
    roundabout(t);
}

void furnish_streets(const Town& t) {
    for (const TramLine& line : tram_lines()) {
        for (const TramStop& s : line.stops) {
            const bool north_south = std::ranges::any_of(line.points, [&](const auto& p) { return p[0] == s.x; }) &&
                                     std::ranges::none_of(line.points, [&](const auto& p) { return p[1] == s.z; });
            stop(t, s, north_south);
        }
    }
    for (const Crossing& c : crossings()) {
        signals(t, c);
    }
    for (const Street& s : streets()) {
        if (has_tracks(s.kind)) {
            overhead(t, s);
        }
    }
    for (const Street& s : streets()) {
        street_trees(t, s);
        small_things(t, s);
    }
    trim(t);
}

}  // namespace melbourne
