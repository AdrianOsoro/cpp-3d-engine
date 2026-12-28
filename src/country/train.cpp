#include "country/train.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr int kGap = 1;  // between two coaches

// A wheel under a body: the rail's slab becomes a full block, so the wheel seems to stand on it.
void small_wheels(const Plot& p, std::initializer_list<int> at) {
    for (const int u : at) {
        for (const int v : {-1, 1}) {
            p.put(u, 1, v, "polished_blackstone");
        }
        p.put(u, 1, 0, p.axis("polished_basalt", Way::right));  // the axle
    }
}

// Two wheels and the frame that joins them.
void bogie(const Plot& p, int u) {
    small_wheels(p, {u, u + 2});
    for (const int v : {-1, 1}) {
        p.put(u + 1, 1, v, "polished_deepslate");
    }
}

// Seen from outside, the panel of the door is flush with the wall.
void car_door(const Plot& p, int u, int side, std::string_view wood, bool left) {
    const Way in = side > 0 ? Way::left : Way::right;
    for (int h = 0; h < 2; ++h) {
        p.put(u, 3 + h, side * 2, p.facing(std::string(wood) + "_door", in, std::string("half=") + (h == 0 ? "lower" : "upper") + ",hinge=" + (left ? "left" : "right") + ",open=false,powered=false"));
    }
}

// The bellows between two coaches, behind the one at u = 0. Open in the middle, so people can walk through the train.
void gangway(const Plot& p) {
    p.box(-kGap, 2, -1, -1, 5, 1, "black_wool");
    p.box(-kGap, 3, 0, -1, 4, 0, air);
    p.put(-1, 1, 0, "polished_blackstone");  // coupling
}

// The one block here whose slab is not simply named after it is slate.
std::string roof_slab(const std::string& roof) { return (roof == "deepslate_tiles" ? "deepslate_tile" : roof) + "_slab[type=bottom]"; }

// A low curved roof over the columns -2 to 2.
void round_roof(const Plot& p, int u, const std::string& roof) {
    p.box(u, 6, -1, u, 6, 1, roof);
    for (const int v : {-2, 2}) {
        p.put(u, 6, v, roof_slab(roof));
    }
}

std::string concrete(std::string_view colour, std::string_view part = "") { return std::string(colour) + "_concrete" + std::string(part); }

}  // namespace

void lay_track(const Plot& plot, int u0, int u1, int v, const Mix& ballast, std::string_view sleeper) {
    const BlockId wood = plot.world().id(sleeper), rail = plot.world().id("polished_deepslate_slab[type=bottom]");
    for (int u = u0; u <= u1; ++u) {
        for (int side = -2; side <= 2; ++side) {
            const int across = plot.x(u, 0) + plot.z(u, 0);  // the same row of sleepers from both sides of a border
            if ((across & 1) == 0) {
                plot.put(u, 0, v + side, wood);
            } else {
                plot.put(u, 0, v + side, ballast);
            }
        }
        plot.put(u, 1, v - 1, rail);
        plot.put(u, 1, v + 1, rail);
        plot.put(u, 1, v, air);
    }
}

void buffer_stop(const Plot& plot, int u, int v) {
    plot.box(u - 1, 1, v - 2, u - 1, 1, v + 2, "polished_deepslate");
    plot.box(u - 1, 2, v - 2, u - 1, 2, v + 2, "red_concrete");
    plot.put(u - 1, 2, v, "white_concrete");
    for (const int side : {-1, 1}) {
        plot.put(u - 1, 3, v + 2 * side, "redstone_lamp[lit=false]");
        plot.put(u, 2, v + side, plot.facing("polished_blackstone_button", Way::ahead, "face=wall,powered=false"));
        plot.put(u, 1, v + side, plot.facing("polished_deepslate_stairs", Way::back, "half=bottom"));
    }
}

Livery livery_of(TrainKind kind, std::uint64_t seed) {
    static const std::array<Livery, 3> kSteam{Livery{"red_terracotta", "white_terracotta", "deepslate_tiles", "brown", "dark_oak"},
                                              Livery{"green_terracotta", "white_terracotta", "deepslate_tiles", "red", "spruce"},
                                              Livery{"blue_terracotta", "white_terracotta", "deepslate_tiles", "green", "dark_oak"}};
    static const std::array<Livery, 3> kExpress{Livery{"white_concrete", "blue_concrete", "light_gray_concrete", "blue", "pale_oak"},
                                                Livery{"white_concrete", "red_concrete", "light_gray_concrete", "red", "pale_oak"},
                                                Livery{"light_gray_concrete", "cyan_concrete", "gray_concrete", "cyan", "pale_oak"}};
    static const std::array<Livery, 3> kLocal{Livery{"yellow_concrete", "blue_concrete", "light_gray_concrete", "blue", "birch"},
                                              Livery{"lime_concrete", "white_concrete", "light_gray_concrete", "green", "birch"},
                                              Livery{"orange_concrete", "white_concrete", "gray_concrete", "orange", "birch"}};
    static const std::array<Livery, 3> kMetro{Livery{"white_concrete", "red_concrete", "light_gray_concrete", "red", "pale_oak"},
                                              Livery{"white_concrete", "green_concrete", "light_gray_concrete", "green", "pale_oak"},
                                              Livery{"light_gray_concrete", "orange_concrete", "gray_concrete", "orange", "pale_oak"}};
    const auto& all = kind == TrainKind::steam ? kSteam : kind == TrainKind::express ? kExpress : kind == TrainKind::metro ? kMetro : kLocal;
    return all[static_cast<std::size_t>(seed % all.size())];
}

void steam_engine(const Plot& plot, std::string_view colour) {
    // The tender, with coal heaped on it.
    constexpr int kTender = 9;
    small_wheels(plot, {1, 3, 5, 7});
    plot.box(0, 2, -2, kTender - 1, 2, 2, "black_concrete");
    plot.box(0, 3, -2, kTender - 1, 4, 2, concrete(colour));
    for (int u = 0; u < kTender; ++u) {
        for (const int side : {-1, 1}) {
            plot.put(u, 4, 2 * side, u == 0 || u == kTender - 1 ? "gold_block" : concrete(colour));
            plot.put(u, 5, 2 * side, concrete(colour, "_slab[type=bottom]"));
        }
        for (int v = -1; v <= 1; ++v) {
            const bool heap = u > 1 && u < 7 && (v == 0 || u == 4);
            plot.put(u, 5, v, u > 0 && u < 8 ? "coal_block" : concrete(colour));
            if (heap) {
                plot.put(u, 6, v, v == 0 && u > 2 && u < 6 ? "coal_block" : "black_concrete_slab[type=bottom]");
            }
        }
    }

    const Plot e = plot.at(kTender, 0, 0);
    // The cab: open at the back, with the firebox glowing in front of the driver.
    constexpr int kCab = 5;
    small_wheels(e, {1, 3});
    e.box(-1, 2, -1, kCab - 1, 2, 1, "spruce_planks");
    for (int u = 0; u < kCab; ++u) {
        for (const int side : {-1, 1}) {
            e.put(u, 2, 2 * side, "black_concrete");
            e.put(u, 3, 2 * side, concrete(colour));
            e.put(u, 4, 2 * side, concrete(colour));
            e.put(u, 5, 2 * side, u == 0 || u == kCab - 1 ? Mix(e.world().id(concrete(colour))) : Mix(air));
            e.put(u, 7, 2 * side, "black_concrete_slab[type=bottom]");
        }
        e.box(u, 3, -1, u, 6, 1, air);
        for (const int side : {-1, 1}) {
            e.put(u, 6, 2 * side, concrete(colour));
        }
        e.box(u, 7, -1, u, 7, 1, "black_concrete");
    }
    for (const int side : {-1, 1}) {
        e.box(0, 3, 2 * side, 0, 4, 2 * side, air);  // steps up on both sides
        e.put(0, 1, 2 * side, "polished_deepslate_slab[type=top]");
    }
    e.box(kCab - 1, 3, -1, kCab - 1, 6, 1, "polished_blackstone");
    e.put(kCab - 1, 3, 0, e.facing("blast_furnace", Way::back, "lit=true"));
    e.put(kCab - 1, 5, -1, "glass");
    e.put(kCab - 1, 5, 1, "glass");
    e.put(kCab - 2, 4, 1, e.facing("lever", Way::back, "face=wall,powered=false"));
    e.put(1, 3, -1, e.facing("dark_oak_stairs", Way::back, "half=bottom"));

    // The boiler: a drum 3 across with its corners rounded off, held by gold bands.
    constexpr int kFront = 16;
    for (int u = kCab; u <= kFront; ++u) {
        const bool smokebox = u >= kFront - 2;
        const bool band = (u - kCab) % 4 == 2 && !smokebox;
        const std::string skin = smokebox ? "black_concrete" : band ? "gold_block" : concrete(colour);
        e.put(u, 2, 0, "polished_deepslate");
        e.box(u, 3, -1, u, 5, 1, skin);
        e.put(u, 6, 0, smokebox ? "black_concrete_slab[type=bottom]" : concrete(colour, "_slab[type=bottom]"));
        for (const int side : {-1, 1}) {
            e.put(u, 3, 2 * side, u == kFront ? "red_concrete_slab[type=top]" : "black_concrete_slab[type=bottom]");  // running board
            e.put(u, 4, 2 * side, smokebox ? "black_concrete_slab[type=bottom]" : "air");
        }
    }
    // Driving wheels, three pairs, with a rod along them.
    for (const int u : {5, 8, 11}) {
        for (const int side : {-1, 1}) {
            for (int h = 1; h <= 2; ++h) {
                const std::string_view half = h == 2 ? "half=bottom" : "half=top";
                e.put(u, h, side, e.facing("red_concrete_stairs", Way::ahead, half));
                e.put(u + 1, h, side, "red_concrete");
                e.put(u + 2, h, side, e.facing("red_concrete_stairs", Way::back, half));
            }
        }
    }
    for (int u = 6; u <= 13; ++u) {
        for (const int side : {-1, 1}) {
            e.put(u, 1, 2 * side, e.axis("iron_chain", Way::ahead));
        }
    }
    for (const int side : {-1, 1}) {
        e.box(14, 1, 2 * side, 15, 2, 2 * side, "polished_deepslate");  // cylinders
        e.put(16, 2, 2 * side, "red_concrete");
        e.put(16, 1, side, "polished_blackstone");
        e.put(14, 1, side, "polished_blackstone");
        e.put(17, 2, side, e.facing("polished_blackstone_button", Way::ahead, "face=wall,powered=false"));
    }
    // Front: smokebox door, buffer beam, lamps and a guard that clears the track.
    e.box(16, 2, -1, 16, 2, 1, "red_concrete");
    e.put(16, 4, 0, "polished_blackstone");
    e.put(17, 4, 0, e.facing("polished_blackstone_button", Way::ahead, "face=wall,powered=false"));
    e.put(16, 6, 0, "lantern[hanging=false]");
    e.box(16, 1, -1, 16, 1, 1, e.facing("polished_deepslate_stairs", Way::back, "half=bottom"));
    // Chimney, steam dome, safety valve and bell.
    e.box(15, 6, 0, 15, 7, 0, "polished_blackstone_wall");
    e.put(15, 8, 0, "black_concrete_slab[type=bottom]");
    e.put(11, 6, 0, "gold_block");
    e.put(11, 7, 0, "polished_blackstone_slab[type=bottom]");
    e.put(8, 6, 0, concrete(colour));
    e.put(13, 6, 0, e.facing("bell", Way::ahead, "attachment=floor,powered=false"));
}

void coach(const Plot& p, const Livery& look) {
    constexpr int kEnd = kCoach - 1;
    bogie(p, 2);
    bogie(p, kEnd - 4);
    for (int u = 0; u <= kEnd; ++u) {
        const bool end = u == 0 || u == kEnd, door = u == 1 || u == kEnd - 1, pier = u % 3 == 2;
        p.box(u, 2, -1, u, 2, 1, "dark_oak_planks");
        for (const int side : {-1, 1}) {
            const int v = 2 * side;
            p.put(u, 2, v, "black_concrete");
            p.put(u, 3, v, look.body);
            p.put(u, 4, v, end || pier ? look.band : "glass");
            p.put(u, 5, v, look.band);
            if (door) {
                car_door(p, u, side, look.door, (u == 1) == (side > 0));
            }
        }
        p.box(u, 3, -1, u, 5, 1, air);
        if (end) {
            p.box(u, 3, -1, u, 5, 1, look.body);
            p.box(u, 3, 0, u, 4, 0, air);
        }
        round_roof(p, u, "deepslate_tiles");
        if (u % 5 == 2) {
            p.put(u, 7, 0, "deepslate_tile_slab[type=bottom]");  // vents
        }
    }
    p.box(0, 6, -1, kEnd, 6, 1, "deepslate_tiles");
    // Compartments of facing seats, a table between them, and a lamp over every other one.
    for (int u = 3; u + 2 < kEnd - 1; u += 4) {
        for (const int v : {-1, 1}) {
            p.put(u, 3, v, p.facing("dark_oak_stairs", Way::back, "half=bottom"));
            p.put(u + 1, 3, v, "dark_oak_slab[type=top]");
            p.put(u + 2, 3, v, p.facing("dark_oak_stairs", Way::ahead, "half=bottom"));
        }
        p.put(u + 1, 5, 0, "lantern[hanging=true]");
    }
}

namespace {

// The body all modern coaches share: a dark window band, a coloured line under it, and doors at both ends.
void modern_body(const Plot& p, int u0, int u1, const Livery& look, std::initializer_list<int> doors) {
    for (int u = u0; u <= u1; ++u) {
        const bool door = std::ranges::find(doors, u) != doors.end();
        p.box(u, 2, -1, u, 2, 1, "gray_wool");
        p.box(u, 3, -1, u, 5, 1, air);
        p.box(u, 6, -1, u, 6, 1, look.roof);
        for (const int side : {-1, 1}) {
            const int v = 2 * side;
            p.put(u, 2, v, look.band);
            p.put(u, 3, v, look.body);
            p.put(u, 4, v, (u - u0) % 6 == 5 ? "black_concrete" : "black_stained_glass");
            p.put(u, 5, v, look.body);
            p.put(u, 6, v, roof_slab(look.roof));
            if (door) {
                car_door(p, u, side, look.door, side > 0);
            }
        }
        if ((u - u0) % 4 == 1) {
            p.put(u, 6, 0, "sea_lantern");
        }
    }
}

void modern_seats(const Plot& p, int u0, int u1, std::string_view colour) {
    for (int u = u0; u <= u1; u += 2) {
        for (const int v : {-1, 1}) {
            p.put(u, 3, v, p.facing(std::string(colour) + "_concrete_stairs", Way::back, "half=bottom"));
        }
    }
}

// A pantograph that reaches the wire.
void pantograph(const Plot& p, int u) {
    p.put(u, 7, 0, "iron_bars");
    p.box(u, 8, -1, u, 8, 1, "iron_bars");
}

}  // namespace

void express_car(const Plot& p, const Livery& look) {
    constexpr int kEnd = kExpressCar - 1;
    bogie(p, 2);
    bogie(p, kEnd - 4);
    modern_body(p, 0, kEnd, look, {2, kEnd - 2});
    for (const int u : {0, kEnd}) {
        p.box(u, 3, -1, u, 5, 1, look.body);
        p.box(u, 3, 0, u, 4, 0, air);
    }
    modern_seats(p, 4, kEnd - 4, look.seat);
}

void express_head(const Plot& p, const Livery& look) {
    constexpr int kBody = 13;  // from here on the nose slopes down
    bogie(p, 2);
    bogie(p, kBody - 3);
    modern_body(p, 0, kBody - 1, look, {2});
    p.box(0, 3, -1, 0, 5, 1, look.body);
    p.box(0, 3, 0, 0, 4, 0, air);
    modern_seats(p, 4, kBody - 5, look.seat);
    // The cab's wall, with a door in it.
    p.box(kBody - 3, 3, -1, kBody - 3, 5, 1, look.body);
    p.box(kBody - 3, 3, 0, kBody - 3, 4, 0, air);
    p.put(kBody - 1, 3, 0, p.facing("black_concrete_stairs", Way::back, "half=bottom"));
    pantograph(p, 4);
    // The nose, one course at a time: each ends further back than the one below, and the edges draw in.
    const auto course = [&](int h, int end, const std::string& block, int half) {
        for (int u = kBody; u <= end; ++u) {
            for (int v = -half; v <= half; ++v) {
                p.put(u, h, v, block);
            }
        }
    };
    course(2, kExpressHead - 2, look.band, 2);
    course(3, kExpressHead - 3, look.body, 2);
    course(4, kExpressHead - 5, look.body, 2);
    course(5, kExpressHead - 7, "black_stained_glass", 1);
    const std::string nose = look.body + "_stairs";
    for (int v = -1; v <= 1; ++v) {
        p.put(kExpressHead - 1, 2, v, p.facing(look.band + "_stairs", Way::back, "half=bottom"));
        p.put(kExpressHead - 2, 3, v, p.facing(nose, Way::back, "half=bottom"));
        p.put(kExpressHead - 4, 4, v, p.facing("black_concrete_stairs", Way::back, "half=bottom"));
        p.put(kExpressHead - 5, 4, v, "black_stained_glass");
        p.put(kExpressHead - 6, 5, v, p.facing("black_concrete_stairs", Way::back, "half=bottom"));
        p.put(kBody, 6, v, roof_slab(look.roof));
    }
    p.box(kBody, 3, -1, kBody, 4, 1, "black_concrete");  // the desk
    for (const int side : {-1, 1}) {
        p.put(kExpressHead - 2, 2, 2 * side, p.facing(look.band + "_stairs", Way::back, "half=bottom"));
        p.put(kExpressHead - 3, 3, 2 * side, p.facing(nose, Way::back, "half=bottom"));
        p.put(kExpressHead - 5, 4, 2 * side, p.facing(nose, Way::back, "half=bottom"));
        p.put(kBody, 5, 2 * side, p.facing(nose, Way::back, "half=bottom"));
        p.put(kExpressHead - 3, 3, side, "sea_lantern");
    }
    p.box(kExpressHead - 4, 1, -1, kExpressHead - 3, 1, 1, "polished_deepslate");
}

void diesel(const Plot& p, std::string_view colour) {
    constexpr int kEnd = kDiesel - 1;
    bogie(p, 1);
    bogie(p, kEnd - 3);
    p.box(5, 1, -1, kEnd - 5, 1, 1, "gray_concrete");  // fuel tank
    p.box(0, 2, -2, kEnd, 2, 2, "black_concrete");
    // A narrow hood with walkways beside it, and the cab near the front.
    constexpr int kCab0 = 10, kCab1 = 13;
    for (int u = 1; u < kEnd; ++u) {
        if (u >= kCab0 && u <= kCab1) {
            continue;
        }
        const int top = u > kCab1 ? 4 : 5;
        p.box(u, 3, -1, u, top, 1, concrete(colour));
        p.box(u, top + 1, -1, u, top + 1, 1, concrete(colour, "_slab[type=bottom]"));
        if (u < kCab0 && u % 2 == 0) {
            p.put(u, 4, -1, "iron_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
            p.put(u, 4, 1, "iron_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
            p.put(u, 4, -1, "gray_concrete");
            p.put(u, 4, 1, "gray_concrete");
        }
        for (const int v : {-2, 2}) {
            p.put(u, 3, v, "iron_bars");
        }
    }
    for (int u = kCab0; u <= kCab1; ++u) {
        for (const int side : {-1, 1}) {
            const int v = 2 * side;
            const bool corner = u == kCab0 || u == kCab1;
            p.put(u, 3, v, "yellow_concrete");
            p.put(u, 4, v, corner ? concrete(colour) : "black_stained_glass");
            p.put(u, 5, v, corner ? concrete(colour) : "black_stained_glass");
            p.put(u, 6, v, "light_gray_concrete_slab[type=bottom]");
        }
        p.box(u, 3, -1, u, 5, 1, air);
        p.box(u, 6, -1, u, 6, 1, "light_gray_concrete");
    }
    for (const int u : {kCab0, kCab1}) {
        p.box(u, 3, -1, u, 3, 1, concrete(colour));
        p.box(u, 4, -1, u, 5, 1, "black_stained_glass");
    }
    for (const int side : {-1, 1}) {
        car_door(p, kCab0 + 1, side, "birch", side > 0);
    }
    p.put(kCab1 - 1, 3, 0, p.facing("black_concrete_stairs", Way::back, "half=bottom"));
    for (const int u : {0, kEnd}) {
        p.box(u, 3, -2, u, 3, 2, "iron_bars");
        p.put(u, 3, 0, "yellow_concrete");
        for (const int v : {-1, 1}) {
            p.put(u, 2, v, "yellow_concrete");
        }
        p.put(u == 0 ? 1 : kEnd - 1, 5 - (u == 0 ? 0 : 1), 0, "sea_lantern");
    }
    p.put(4, 6, 0, "polished_deepslate_wall");  // exhaust
    p.put(7, 6, 0, "iron_block");
}

void wagon(const Plot& p, Wagon kind, std::uint64_t seed) {
    constexpr int kEnd = kWagon - 1;
    static constexpr std::array<std::string_view, 7> kColours{"red", "blue", "green", "orange", "light_gray", "brown", "cyan"};
    const auto colour = [&](std::uint64_t n) { return kColours[static_cast<std::size_t>(hash_at(seed, static_cast<int>(n), 0, 0) % kColours.size())]; };
    bogie(p, 1);
    bogie(p, kEnd - 3);
    p.box(0, 2, -1, kEnd, 2, 1, "gray_concrete");
    for (const int v : {-2, 2}) {
        p.box(0, 2, v, kEnd, 2, v, "gray_concrete_slab[type=top]");
    }
    switch (kind) {
        case Wagon::containers:
            for (int n = 0; n < 2; ++n) {
                const int u0 = n * 7, u1 = u0 + 5;
                const std::string_view tint = colour(static_cast<std::uint64_t>(n));
                for (int u = u0; u <= u1; ++u) {
                    for (int h = 3; h <= 5; ++h) {
                        for (int v = -2; v <= 2; ++v) {
                            const bool side = std::abs(v) == 2, end = u == u0 || u == u1;
                            if (side || end || h == 5) {
                                p.put(u, h, v, (side && (u - u0) % 2 == 1) || (end && std::abs(v) == 1) ? std::string(tint) + "_terracotta" : concrete(tint));
                            } else {
                                p.put(u, h, v, "barrel[facing=up,open=false]");
                            }
                        }
                    }
                }
            }
            break;
        case Wagon::tank:
            for (int u = 0; u <= kEnd; ++u) {
                const bool cap = u == 0 || u == kEnd;
                const std::string skin = u == 6 ? "red_concrete" : u % 4 == 2 ? "gray_concrete" : "light_gray_concrete";
                p.box(u, 3, -1, u, 5, 1, skin);
                if (!cap) {
                    p.put(u, 4, -2, skin);
                    p.put(u, 4, 2, skin);
                    for (const int side : {-1, 1}) {
                        const Way in = side > 0 ? Way::left : Way::right;
                        p.put(u, 5, 2 * side, p.facing("light_gray_concrete_stairs", in, "half=bottom"));
                        p.put(u, 3, 2 * side, p.facing("light_gray_concrete_stairs", in, "half=top"));
                    }
                }
            }
            p.put(6, 6, 0, "iron_block");
            p.box(4, 6, -1, 8, 6, -1, "iron_bars");
            p.box(4, 6, 1, 8, 6, 1, "iron_bars");
            break;
        case Wagon::coal:
            for (int u = 0; u <= kEnd; ++u) {
                const bool end = u == 0 || u == kEnd;
                for (int v = -2; v <= 2; ++v) {
                    const bool rim = end || std::abs(v) == 2;
                    p.put(u, 3, v, rim ? (u % 3 == 0 ? "polished_deepslate" : "brown_terracotta") : "coal_block");
                    p.put(u, 4, v, rim ? (u % 3 == 0 ? "polished_deepslate" : "brown_terracotta") : "coal_block");
                    if (!rim && (v == 0 || hash_at(seed, u, 7, v) % 3 != 0)) {
                        p.put(u, 5, v, v == 0 && u % 4 != 1 ? "coal_block" : "black_concrete_slab[type=bottom]");
                    }
                }
            }
            break;
        case Wagon::timber:
            for (int u = 0; u <= kEnd; ++u) {
                const bool stake = u == 1 || u == 6 || u == kEnd - 1;
                for (int h = 3; h <= 5; ++h) {
                    for (int v = -1; v <= 1; ++v) {
                        if (h < 5 || v == 0) {
                            p.put(u, h, v, p.axis(u == 0 || u == kEnd ? "spruce_log" : (h + v) % 2 == 0 ? "spruce_log" : "oak_log", Way::ahead));
                        }
                    }
                    if (h < 5) {
                        p.put(u, h, -2, stake ? "iron_bars" : "air");
                        p.put(u, h, 2, stake ? "iron_bars" : "air");
                    }
                }
            }
            break;
        case Wagon::van:
            for (int u = 0; u <= kEnd; ++u) {
                const bool end = u == 0 || u == kEnd, door = u >= 5 && u <= 7;
                for (int h = 3; h <= 5; ++h) {
                    for (int v = -2; v <= 2; ++v) {
                        const bool rim = end || std::abs(v) == 2;
                        p.put(u, h, v, !rim ? "air" : door && !end ? (u == 6 && h < 5 ? "air" : "spruce_planks") : u % 4 == 0 ? "dark_oak_planks" : "red_terracotta");
                    }
                }
                round_roof(p, u, "deepslate_tiles");
                p.box(u, 6, -1, u, 6, 1, "deepslate_tiles");
            }
            for (const int u : {1, 2, 10, 11}) {
                p.box(u, 3, -1, u, 3 + u % 2, 1, u % 3 == 1 ? "barrel[facing=up,open=false]" : "hay_block[axis=y]");
            }
            break;
        case Wagon::cars:
            for (int n = 0; n < 2; ++n) {
                parked_car(p.at(n * 7, 2, 0), n == 0 ? "red" : "blue");
            }
            break;
    }
    for (const int u : {0, kEnd}) {
        p.put(u, 1, 0, "polished_blackstone");  // couplings
    }
}

void metro_car(const Plot& p, const Livery& look, bool front, bool rear) {
    constexpr int kEnd = kMetroCar - 1;
    bogie(p, 1);
    bogie(p, kEnd - 3);
    modern_body(p, 0, kEnd, look, {});
    for (const int u : {0, kEnd}) {
        const bool nose = u == 0 ? rear : front;
        p.box(u, 3, -1, u, 5, 1, look.body);
        if (nose) {
            p.box(u, 4, -1, u, 5, 1, "black_stained_glass");
            p.box(u, 2, -1, u, 2, 1, look.band);
            for (const int v : {-1, 1}) {
                p.put(u, 3, v, u == 0 ? "red_concrete" : "sea_lantern");
            }
        } else {
            p.box(u, 3, 0, u, 4, 0, air);
        }
    }
    // Doors stand open at the platform: two pairs on each side. Benches run along the walls between them.
    for (const int side : {-1, 1}) {
        for (const int door : {3, 10}) {
            p.box(door, 3, 2 * side, door + 1, 4, 2 * side, air);
            p.box(door, 2, 2 * side, door + 1, 2, 2 * side, "yellow_concrete");
        }
        for (int u = 6; u <= 8; ++u) {
            p.put(u, 3, side, p.facing(look.seat + "_concrete_stairs", side > 0 ? Way::right : Way::left, "half=bottom"));
        }
    }
    for (const int u : {4, 10}) {
        p.put(u, 5, 0, "iron_chain[axis=y]");  // something to hold on to
    }
}

int train_length(TrainKind kind, int cars) {
    switch (kind) {
        case TrainKind::steam: return cars * (kCoach + kGap) + kSteamEngine;
        case TrainKind::express: return (cars - 1) * (kExpressCar + kGap) + kExpressHead * 2 + kGap;
        case TrainKind::local: return cars * (kCoach + kGap) - kGap;
        case TrainKind::freight: return cars * (kWagon + kGap) + kDiesel;
        case TrainKind::metro: return cars * (kMetroCar + kGap) - kGap;
    }
    return 0;
}

void standing_train(const Plot& plot, TrainKind kind, int cars, std::uint64_t seed) {
    const Livery look = livery_of(kind, seed);
    int u = 0;
    switch (kind) {
        case TrainKind::steam:
            for (int n = 0; n < cars; ++n, u += kCoach + kGap) {
                coach(plot.at(u, 0, 0), look);
                if (n > 0) {
                    gangway(plot.at(u, 0, 0));
                }
            }
            plot.put(u - 1, 2, 0, "polished_blackstone");
            steam_engine(plot.at(u, 0, 0), seed % 3 == 0 ? "green" : seed % 3 == 1 ? "black" : "blue");
            break;
        case TrainKind::express: {
            // One head at each end; the rear one looks backwards.
            express_head(plot.at(kExpressHead - 1, 0, 0, Way::back), look);
            u = kExpressHead + kGap;
            for (int n = 0; n + 1 < cars; ++n, u += kExpressCar + kGap) {
                express_car(plot.at(u, 0, 0), look);
                gangway(plot.at(u, 0, 0));
            }
            express_head(plot.at(u, 0, 0), look);
            gangway(plot.at(u, 0, 0));
            break;
        }
        case TrainKind::local:
        case TrainKind::metro: {
            const int length = kind == TrainKind::metro ? kMetroCar : kCoach;
            for (int n = 0; n < cars; ++n, u += length + kGap) {
                if (kind == TrainKind::metro) {
                    metro_car(plot.at(u, 0, 0), look, n == cars - 1, n == 0);
                } else {
                    coach(plot.at(u, 0, 0), look);
                }
                if (n > 0) {
                    gangway(plot.at(u, 0, 0));
                }
            }
            break;
        }
        case TrainKind::freight:
            for (int n = 0; n < cars; ++n, u += kWagon + kGap) {
                wagon(plot.at(u, 0, 0), static_cast<Wagon>(hash_at(seed, n, 3, 0) % 6), hash_at(seed, n, 4, 0));
                plot.put(u + kWagon, 1, 0, "polished_blackstone");
            }
            diesel(plot.at(u, 0, 0), seed % 2 == 0 ? "orange" : "green");
            break;
    }
}
