#include "country/props.hpp"

#include <array>

namespace {

void slab(const Plot& plot, int u, int h, int v, std::string_view name, bool top = false) {
    plot.put(u, h, v, std::format("{}_slab[type={}]", name, top ? "top" : "bottom"));
}
void chair(const Plot& plot, int u, int h, int v, std::string_view wood, Way looks) {
    // Stairs face their back, away from the sitter's view.
    plot.put(u, h, v, plot.facing(std::format("{}_stairs", wood), static_cast<Way>((static_cast<int>(looks) + 2) & 3), "half=bottom"));
}

}  // namespace

std::string_view car_colour(Rng& rng) {
    static constexpr std::array kColours{"white", "light_gray", "black", "red", "blue", "gray", "cyan", "green", "orange", "yellow", "white", "blue"};
    return rng.of(kColours);
}

void parked_car(const Plot& plot, std::string_view colour) {
    const std::string body = std::format("{}_concrete", colour);
    for (int v = 0; v < 3; ++v) {
        for (int u = 0; u < 5; ++u) {
            const bool wheel = v != 1 && (u == 1 || u == 3);
            plot.put(u, 1, v, wheel ? std::string("black_concrete") : body);
        }
        plot.put(0, 2, v, plot.facing(std::format("{}_stairs", body), Way::ahead, "half=bottom"));
        for (int u = 1; u <= 3; ++u) {
            plot.put(u, 2, v, "black_stained_glass");
            slab(plot, u, 3, v, body);
        }
        slab(plot, 4, 2, v, body);
    }
    for (const int v : {0, 2}) {
        plot.put(4, 1, v, "sea_lantern");
        plot.put(0, 1, v, "red_terracotta");
    }
}

void parked_truck(const Plot& plot, std::string_view colour) {
    const std::string body = std::format("{}_concrete", colour);
    for (int v = 0; v < 3; ++v) {
        for (int u = 0; u < 12; ++u) {
            const bool wheel = v != 1 && (u == 1 || u == 3 || u == 9);
            plot.put(u, 1, v, wheel ? "black_concrete" : "gray_concrete");
            for (int h = 2; h <= 4; ++h) {
                plot.put(u, h, v, h == 3 && u > 1 && u < 10 ? body : std::string("white_concrete"));
            }
            slab(plot, u, 5, v, "white_concrete");
        }
        plot.put(12, 1, v, "gray_concrete");
        for (int u = 13; u < 16; ++u) {
            plot.put(u, 1, v, v != 1 && u == 14 ? std::string("black_concrete") : body);
            plot.put(u, 2, v, body);
            plot.put(u, 3, v, u == 15 || (v != 1 && u == 14) ? std::string("black_stained_glass") : body);
            slab(plot, u, 4, v, body);
        }
    }
    plot.put(15, 1, 0, "sea_lantern");
    plot.put(15, 1, 2, "sea_lantern");
}

void parked_coach(const Plot& plot, std::string_view colour) {
    const std::string body = std::format("{}_concrete", colour);
    for (int v = 0; v < 3; ++v) {
        for (int u = 0; u < 12; ++u) {
            const bool rim = v != 1 || u == 0 || u == 11;
            plot.put(u, 1, v, v != 1 && (u == 2 || u == 9) ? std::string("black_concrete") : body);
            plot.put(u, 2, v, rim ? body : std::string("air"));
            plot.put(u, 3, v, rim ? (v != 1 && u % 4 == 0 ? body : std::string("black_stained_glass")) : std::string("air"));
            plot.put(u, 4, v, "white_concrete");
        }
        plot.put(11, 2, v, "black_stained_glass");
    }
    for (int u = 2; u < 10; u += 2) {
        chair(plot, u, 2, 1, "crimson", Way::ahead);
    }
    plot.put(11, 1, 0, "sea_lantern");
    plot.put(11, 1, 2, "sea_lantern");
}

void lamp_post(const Plot& plot, int height, Way arm) {
    plot.put(0, 1, 0, "polished_deepslate_wall");
    for (int h = 2; h <= height; ++h) {
        plot.put(0, h, 0, "iron_bars");
    }
    const Plot over = plot.at(0, 0, 0, arm);
    for (int u = 0; u <= 2; ++u) {
        slab(over, u, height + 1, 0, "smooth_stone");
    }
    over.put(2, height, 0, "sea_lantern");
}

void bench(const Plot& plot) {
    for (int v = 0; v < 3; ++v) {
        chair(plot, 0, 1, v, "spruce", Way::ahead);
    }
}

void picnic_table(const Plot& plot) {
    for (int u = 0; u < 3; ++u) {
        chair(plot, u, 1, 0, "oak", Way::right);
        slab(plot, u, 1, 1, "spruce", true);
        chair(plot, u, 1, 2, "oak", Way::left);
    }
}

void litter_bin(const Plot& plot) {
    plot.put(0, 1, 0, "composter[level=0]");
}

void parking_row(const Plot& plot, int bays, double filled, Rng& rng) {
    constexpr int kBay = 4, kDeep = 6;
    for (int i = 0; i <= bays; ++i) {
        for (int v = 0; v < kDeep; ++v) {
            plot.put(i * kBay, 0, v, "white_concrete");
        }
    }
    for (int i = 0; i < bays; ++i) {
        if (rng.chance(filled)) {
            // Some drive in backwards.
            const bool backwards = rng.chance(0.3);
            const Plot spot = backwards ? plot.at(i * kBay + 1, 0, 5, Way::left) : plot.at(i * kBay + 3, 0, 0, Way::right);
            parked_car(spot, car_colour(rng));
        }
    }
}

void fuel_canopy(const Plot& plot, std::string_view brand) {
    constexpr int kLong = 26, kWide = 14, kHigh = 6;
    for (int v = 0; v < kWide; ++v) {
        for (int u = 0; u < kLong; ++u) {
            const bool rim = u == 0 || v == 0 || u == kLong - 1 || v == kWide - 1;
            plot.put(u, 0, v, "light_gray_concrete");
            plot.put(u, kHigh, v, u % 5 == 2 && v % 5 == 2 ? "sea_lantern" : "white_concrete");
            if (rim) {
                plot.put(u, kHigh, v, "white_concrete");
                plot.put(u, kHigh + 1, v, brand);
            } else {
                slab(plot, u, kHigh + 1, v, "smooth_stone");
            }
        }
    }
    for (const int v : {3, 10}) {
        for (int u = 3; u <= kLong - 4; ++u) {
            plot.put(u, 1, v, "smooth_stone_slab[type=bottom]");
        }
        for (const int u : {3, kLong - 4}) {
            plot.box(u, 1, v, u, kHigh - 1, v, "smooth_quartz");
        }
        for (const int u : {7, 12, 18}) {
            // A pump: a coloured case, a screen on both sides, hoses.
            plot.put(u, 1, v, "smooth_stone");
            plot.put(u, 2, v, brand);
            plot.put(u, 3, v, "gray_concrete");
            slab(plot, u, 4, v, brand);
            plot.put(u, 2, v - 1, plot.facing("tripwire_hook", Way::left, "attached=false,powered=false"));
            plot.put(u, 2, v + 1, plot.facing("tripwire_hook", Way::right, "attached=false,powered=false"));
            plot.put(u, 3, v - 1, plot.facing("oak_wall_sign", Way::left, "waterlogged=false"));
            plot.put(u, 3, v + 1, plot.facing("oak_wall_sign", Way::right, "waterlogged=false"));
        }
        plot.put(15, 1, v, "cauldron");
    }
}

void price_sign(const Plot& plot, std::string_view brand) {
    plot.box(0, 1, 0, 0, 9, 3, "white_concrete");
    plot.box(0, 8, 0, 0, 10, 3, brand);
    for (const int h : {2, 4, 6}) {
        plot.put(0, h, 1, "black_concrete");
        plot.put(0, h, 2, "yellow_concrete");
    }
    for (int v = 0; v <= 3; ++v) {
        slab(plot, 0, 11, v, "smooth_stone");
    }
}

void glass_hall(const Plot& plot, int length, int width, int height, const HallLook& look) {
    plot.note(0, 0, length - 1, width - 1, "hall");
    const int door = length / 2;
    for (int v = 0; v < width; ++v) {
        for (int u = 0; u < length; ++u) {
            const bool end = u == 0 || u == length - 1, back = v == width - 1, front = v == 0;
            const bool post = (end && (front || back)) || (front && (u - door) % 5 == 2) || (end && v % 5 == 0) || (back && u % 6 == 0);
            plot.put(u, 0, v, end || back || front ? look.frame : look.floor);
            for (int h = 1; h <= height; ++h) {
                std::string block = "air";
                if (post) {
                    block = look.frame;
                } else if (front || (end && v < width / 2)) {
                    block = h == 1 ? look.wall : "light_blue_stained_glass";
                } else if (end || back) {
                    block = h == height - 1 && back ? std::string("light_gray_stained_glass") : look.wall;
                }
                plot.put(u, h, v, block);
            }
            plot.put(u, height + 1, v, u % 5 == 2 && v % 4 == 2 && !front && !back && !end ? std::string("sea_lantern") : std::string("smooth_quartz"));
            if (end || front || back) {
                plot.put(u, height + 2, v, look.trim);
            } else {
                slab(plot, u, height + 2, v, "smooth_stone");
            }
        }
        // The roof reaches out over the front.
    }
    for (int u = -1; u <= length; ++u) {
        for (const int v : {-1, -2}) {
            slab(plot, u, height + 1, v, "smooth_quartz", true);
        }
    }
    // Machines on the roof.
    plot.box(length / 3, height + 2, width / 2, length / 3 + 2, height + 3, width / 2 + 1, "light_gray_concrete");
    plot.box(length / 3, height + 4, width / 2, length / 3 + 2, height + 4, width / 2 + 1, "iron_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
    // An open double doorway that nothing has to push.
    for (int u = door - 1; u <= door; ++u) {
        for (int h = 1; h <= 3; ++h) {
            plot.put(u, h, 0, "air");
        }
        plot.put(u, 0, 0, look.floor);
        plot.put(u, 1, 1, "gray_carpet");
    }
}

void furnish_shop(const Plot& plot, int length, int width) {
    static constexpr std::array kGoods{"barrel[facing=up,open=false]", "chiseled_bookshelf[facing=north,slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=true,slot_3_occupied=true,slot_4_occupied=true,slot_5_occupied=true]",
                                       "bookshelf", "melon", "pumpkin", "hay_block[axis=y]", "honeycomb_block", "dried_kelp_block"};
    const int door = length / 2;
    // Shelves in rows, with aisles between them and a clear way in from the door.
    for (int u = 2; u <= length - 3; u += 3) {
        if (u >= door - 2 && u <= door + 1) {
            continue;
        }
        for (int v = 3; v <= width - 5; ++v) {
            const std::size_t kind = static_cast<std::size_t>(hash_at(11, u, v / 2, plot.x(0, 0)) % kGoods.size());
            plot.put(u, 1, v, kGoods[kind]);
            plot.put(u, 2, v, kGoods[(kind + 3) % kGoods.size()]);
            slab(plot, u, 3, v, "birch");
        }
    }
    // Cold drinks along the back.
    for (int u = 2; u <= length - 3; ++u) {
        plot.put(u, 1, width - 2, u % 3 == 0 ? "blue_glazed_terracotta[facing=north]" : u % 3 == 1 ? "lime_concrete" : "orange_concrete");
        plot.put(u, 2, width - 2, u % 3 == 0 ? "red_concrete" : u % 3 == 1 ? "light_blue_concrete" : "white_concrete");
        plot.put(u, 3, width - 2, "sea_lantern");
    }
    // The till by the door.
    for (int v = 2; v <= 4; ++v) {
        plot.put(1 + door + 2, 1, v, "smooth_quartz");
    }
    plot.put(door + 3, 2, 3, plot.facing("lectern", Way::back, "has_book=false,powered=false"));
    plot.put(door + 3, 2, 2, "cake[bites=0]");
}

void furnish_restaurant(const Plot& plot, int length, int width) {
    const int door = length / 2, counter = width - 5;
    for (int v = 2; v + 2 < counter; v += 4) {
        for (int u = 2; u <= length - 5; u += 5) {
            if (u + 2 >= door - 1 && u <= door) {
                continue;
            }
            chair(plot, u, 1, v, "spruce", Way::ahead);
            chair(plot, u, 1, v + 1, "spruce", Way::ahead);
            slab(plot, u + 1, 1, v, "birch", true);
            slab(plot, u + 1, 1, v + 1, "birch", true);
            chair(plot, u + 2, 1, v, "spruce", Way::back);
            chair(plot, u + 2, 1, v + 1, "spruce", Way::back);
            plot.put(u + 1, 2, v, "candle[candles=1,lit=true,waterlogged=false]");
        }
    }
    for (int u = 2; u <= length - 3; ++u) {
        plot.put(u, 1, counter, u == length - 3 ? "air" : "smooth_quartz");
        if (u % 3 == 0 && u < length - 4) {
            plot.put(u, 2, counter, u % 2 == 0 ? "cake[bites=0]" : "decorated_pot[cracked=false,facing=north,waterlogged=false]");
        }
        const std::string stove = plot.facing(u % 4 == 0 ? "blast_furnace" : "smoker", Way::left, "lit=false");
        plot.put(u, 1, width - 2, u % 2 == 0 ? stove : u % 3 == 0 ? std::string("water_cauldron[level=3]") : std::string("smooth_quartz"));
        plot.put(u, 3, width - 2, u % 2 == 0 ? "iron_block" : "barrel[facing=up,open=false]");
    }
}

void furnish_toilets(const Plot& plot, int length, int width) {
    for (int u = 2; u <= length - 3; u += 3) {
        // Cubicles along the back, basins opposite.
        plot.put(u, 1, width - 2, plot.facing("quartz_stairs", Way::right, "half=bottom"));
        plot.put(u - 1, 1, width - 2, "white_concrete");
        plot.put(u - 1, 2, width - 2, "white_concrete");
        plot.put(u - 1, 1, width - 3, "white_concrete");
        plot.put(u - 1, 2, width - 3, "white_concrete");
        plot.put(u, 1, width - 4, plot.facing("birch_door", Way::right, "half=lower,hinge=left,open=false,powered=false"));
        plot.put(u, 2, width - 4, plot.facing("birch_door", Way::right, "half=upper,hinge=left,open=false,powered=false"));
        plot.put(u - 1, 1, width - 4, "white_concrete");
        plot.put(u - 1, 2, width - 4, "white_concrete");
        plot.put(u + 1, 1, width - 2, "white_concrete");
        plot.put(u + 1, 2, width - 2, "white_concrete");
        plot.put(u + 1, 1, width - 3, "white_concrete");
        plot.put(u + 1, 2, width - 3, "white_concrete");
        plot.put(u + 1, 1, width - 4, "white_concrete");
        plot.put(u + 1, 2, width - 4, "white_concrete");
    }
    for (int v = 2; v < width - 5; v += 2) {
        plot.put(1, 1, v, "water_cauldron[level=2]");
        plot.put(1, 2, v, "light_blue_stained_glass_pane");
    }
}
