#include "country/vessels.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>

#include "country/airsea_kit.hpp"

namespace {

std::string concrete(std::string_view colour) { return std::format("{}_concrete", colour); }

struct ShipPaint {
    std::string_view hull, line, house, accent;
};

// The outline of a hull: a raked bow that flares outwards higher up, full sides, and a stern that is cut away below.
struct ShipLines {
    VesselSize size;
    double bow, stern;  // how long the shaped parts are

    double half(double x, double y) const {
        const double up = (y + size.draught) / (size.deck + size.draught);  // 0 at the keel, 1 at the deck
        const double full = size.half_beam + 0.5;
        const double rake = (1 - up) * bow * 0.3 - std::max(0.0, up - 1) * 1.5;
        if (x < rake) {
            return 0;
        }
        double half = full;
        if (x < bow) {
            const double t = clamp01((x - rake + 0.35) / (bow - rake));
            half = full * std::pow(1 - (1 - t) * (1 - t), lerp(0.95, 0.62, clamp01(up)));
        }
        const double left = size.length - x;
        const double cut = std::max(0.0, 0.62 - up) * stern * 0.9;
        if (left < cut) {
            return 0;
        }
        if (left < stern) {
            const double t = clamp01((left - cut) / (stern - cut));
            half = std::min(half, full * lerp(up < 0.5 ? 0.25 : 0.74, 1, std::sqrt(t)));
        }
        // The bilge is rounded.
        if (up < 0.16) {
            half -= size.half_beam > 4 ? 1 : 0.6;
        }
        return half;
    }
    bool inside(int x, int y, int z) const { return y >= -size.draught && x >= 0 && x < size.length && std::abs(z) + 0.5 <= half(x + 0.5, y); }
};

class ShipBuilder {
public:
    ShipBuilder(const Draft& draft, Vessel kind, std::uint64_t seed, bool longer) : d_(draft), kind_(kind), seed_(seed), s_(size_of(kind, longer)) {
        static constexpr std::array kPaints{ShipPaint{"blue", "white", "white", "orange"}, ShipPaint{"black", "white", "white", "red"},
                                            ShipPaint{"green", "white", "white", "yellow"}, ShipPaint{"red", "white", "white", "black"},
                                            ShipPaint{"light_gray", "blue", "white", "blue"}};
        paint_ = kPaints[static_cast<std::size_t>(seed % kPaints.size())];
        if (kind == Vessel::ferry) {
            paint_ = seed % 2 == 0 ? ShipPaint{"white", "blue", "white", "blue"} : ShipPaint{"white", "red", "white", "orange"};
        }
        const double share = kind == Vessel::ferry ? 0.3 : kind == Vessel::tug ? 0.42 : kind == Vessel::trawler ? 0.5 : 0.22;
        lines_ = {s_, s_.length * share, s_.length * (kind == Vessel::ferry ? 0.1 : 0.2)};
    }

    void build() {
        switch (kind_) {
            case Vessel::container_ship:
            case Vessel::bulk_carrier: cargo_ship(); break;
            case Vessel::ferry: ferry(); break;
            case Vessel::tug: tug(); break;
            case Vessel::trawler: trawler(); break;
        }
    }

private:
    // The hull up to `rim(x)`, hollow, with a floor just above the keel.
    template <typename Rim>
    void hull(Rim rim, std::string_view lowest_floor) {
        const BlockId red = d_.id("red_terracotta"), side = d_.id(concrete(paint_.hull)), line = d_.id(concrete(paint_.line)), black = d_.id("black_concrete");
        for (int x = 0; x < s_.length; ++x) {
            const int top = rim(x);
            for (int y = -s_.draught; y <= top; ++y) {
                for (int z = -s_.half_beam - 1; z <= s_.half_beam + 1; ++z) {
                    if (!lines_.inside(x, y, z)) {
                        continue;
                    }
                    const bool shell = !lines_.inside(x - 1, y, z) || !lines_.inside(x + 1, y, z) || !lines_.inside(x, y, z - 1) || !lines_.inside(x, y, z + 1) ||
                                       !lines_.inside(x, y - 1, z);
                    if (shell) {
                        d_.put(x, y, z, y < 0 ? red : y == 0 ? (paint_.hull == "black" ? line : black) : y == top ? line : side);
                    } else if (y == -s_.draught + 1) {
                        d_.put(x, y, z, lowest_floor);
                    } else {
                        d_.put(x, y, z, air);
                    }
                }
            }
        }
    }

    void deck(int y, std::string_view block, int from = 0, int to = 1000) const {
        const Mix floor(d_.id(block));
        for (int x = from; x < std::min(to, s_.length); ++x) {
            for (int z = -s_.half_beam; z <= s_.half_beam; ++z) {
                if (lines_.inside(x, y, z) && lines_.inside(x - 1, y, z) && lines_.inside(x + 1, y, z) && lines_.inside(x, y, z - 1) && lines_.inside(x, y, z + 1)) {
                    d_.put(x, y, z, floor);
                }
            }
        }
    }

    // One flight in a stairwell five blocks long and three wide. Storeys are four high; every second flight runs back.
    void flight(int x, int floor, int z, int storey) const {
        if (storey % 2 == 0) {
            d_.stairs_up(x, floor, z, Dir::east, 4, 1, "smooth_quartz", "smooth_quartz");
        } else {
            d_.stairs_up(x + 3, floor, z + 2, Dir::west, 4, 1, "smooth_quartz", "smooth_quartz");
        }
    }

    // The white house in which the crew lives, with the bridge on top.
    void crew_house(int x0, int x1, int base, int levels) {
        const int half = s_.half_beam - 1, wing = s_.half_beam;
        const BlockId white = d_.id(concrete(paint_.house)), glass = d_.id("gray_stained_glass");
        for (int level = 0; level <= levels; ++level) {
            const int floor = base + 4 * level;
            const bool bridge = level == levels;
            d_.box(x0, floor, -half, x1, floor, half, bridge ? "light_gray_concrete" : "smooth_quartz");
            d_.clear(x0, floor + 1, -half, x1, floor + 3, half);
            d_.walls(x0, floor + 1, -half, x1, floor + 3, half, Mix(white));
            // Rows of windows; the bridge has glass all round.
            for (int z = -half + 1; z < half; ++z) {
                if (bridge ? z % 4 != 0 : z % 2 == 0) {
                    d_.put(x0, floor + 2, z, glass);
                    d_.put(x1, floor + 2, z, glass);
                    if (bridge) {
                        d_.put(x0, floor + 3, z, glass);
                    }
                }
            }
            for (int x = x0 + 1; x < x1; ++x) {
                if (bridge ? x % 4 != 0 : x % 2 == 0) {
                    d_.put(x, floor + 2, -half, glass);
                    d_.put(x, floor + 2, half, glass);
                }
            }
            if (level > 0) {
                // A narrow gallery in front of every storey.
                for (int z = -wing; z <= wing; ++z) {
                    d_.put_if_air(x0 - 1, floor, z, "light_gray_concrete_slab[type=top]");
                    d_.put_if_air(x0 - 1, floor + 1, z, "iron_bars");
                }
            }
        }
        const int roof = base + 4 * (levels + 1), stairs = x1 - 6;
        d_.box(x0 - 1, roof, -half - 1, x1 + 1, roof, half + 1, Mix(white));
        d_.box(x0 - 1, roof, -half - 1, x0 - 1, roof, half + 1, concrete(paint_.accent));
        for (int level = 0; level < levels; ++level) {
            flight(stairs, base + 4 * level, 0, level);
        }
        for (int level = 1; level <= levels + 1; ++level) {
            d_.put(x0 + 2, base + 4 * level, 0, "sea_lantern");
        }
        // Wings of the bridge reach out over the sides, open to the air.
        const int bridge = base + 4 * levels;
        for (const int side : {-1, 1}) {
            d_.box(x0 + 1, bridge, side * (half + 1), x0 + 4, bridge, side * (wing + 1), "light_gray_concrete");
            d_.box(x0 + 1, bridge + 1, side * (wing + 1), x0 + 4, bridge + 1, side * (wing + 1), "iron_bars");
            d_.put(x0 + 1, bridge + 1, side * (half + 1), "iron_bars");
            d_.put(x0 + 4, bridge + 1, side * (half + 1), "iron_bars");
            d_.clear(x0 + 2, bridge + 1, side * half, x0 + 2, bridge + 2, side * half);
        }
        // The wheel, charts and screens.
        d_.box(x0 + 1, bridge + 1, -2, x0 + 1, bridge + 1, 2, "polished_deepslate");
        d_.put(x0 + 1, bridge + 2, -1, "black_concrete_slab[type=bottom]");
        d_.put(x0 + 1, bridge + 2, 1, "black_concrete_slab[type=bottom]");
        d_.put(x0 + 2, bridge + 1, 0, "black_wool_stairs[facing=east,half=bottom]");
        d_.put(x0 + 4, bridge + 1, -half + 1, "cartography_table");
        // Cabins on one side, mess room, galley and a room to rest on the other.
        for (int level = 0; level < levels; ++level) {
            const int y = base + 4 * level + 1;
            d_.box(x0 + 1, y, 3, x1 - 1, y + 2, 3, "white_terracotta");
            d_.box(x0 + 1, y, -2, x1 - 1, y + 2, -2, "white_terracotta");
            d_.clear(x0 + 2, y, 3, x0 + 2, y + 1, 3);
            d_.clear(x0 + 2, y, -2, x0 + 2, y + 1, -2);
            for (int cabin = x0 + 4; cabin + 1 < x1; cabin += 4) {
                d_.put(cabin, y, half - 1, "blue_bed[facing=east,occupied=false,part=foot]");
                d_.put(cabin + 1, y, half - 1, "blue_bed[facing=east,occupied=false,part=head]");
                if (half > 6) {
                    d_.put(cabin, y, 4, "barrel[facing=up,open=false]");
                }
            }
            if (level % 2 == 0) {
                d_.box(x0 + 4, y, -half + 1, x1 - 2, y, -half + 1, "smooth_quartz");
                d_.put(x0 + 5, y, -half + 1, "smoker[facing=south,lit=false]");
                d_.put(x0 + 6, y, -3, "spruce_slab[type=top]");
                d_.put(x0 + 5, y, -3, "spruce_stairs[facing=west,half=bottom]");
                d_.put(x0 + 7, y, -3, "spruce_stairs[facing=east,half=bottom]");
            } else {
                d_.put(x1 - 1, y, -half + 1, "bookshelf");
                d_.box(x0 + 4, y, -half + 1, x1 - 4, y, -half + 1, "red_wool_stairs[facing=north,half=bottom]");
            }
        }
        // Doors to the main deck, on both sides, forward and aft.
        for (const int side : {-1, 1}) {
            d_.clear(x0 + 2, base + 1, side * half, x0 + 2, base + 2, side * half);
        }
        d_.clear(x0, base + 1, 1, x0, base + 2, 1);
        d_.clear(x1, base + 1, 1, x1, base + 2, 1);
        // Radar mast.
        for (int y = 1; y <= 7; ++y) {
            d_.put(x0 + 3, roof + y, 0, y < 4 ? "smooth_quartz" : "iron_bars");
        }
        d_.box(x0 + 3, roof + 4, -2, x0 + 3, roof + 4, 2, "smooth_stone_slab[type=bottom]");
        d_.put(x0 + 3, roof + 8, 0, "redstone_block");
    }

    void funnel(int x, int y, int height, int half) const {
        d_.box(x, y, -half, x + 3, y + height, half, concrete(paint_.hull));
        d_.box(x, y + height - 3, -half, x + 3, y + height - 2, half, concrete(paint_.accent));
        d_.box(x, y + height, -half, x + 3, y + height, half, "black_concrete");
        d_.put(x + 1, y + height + 1, 0, "polished_blackstone_wall");
        d_.put(x + 2, y + height + 1, 0, "polished_blackstone_wall");
    }

    void cargo_ship() {
        const int length = s_.length, half = s_.half_beam, deck_y = s_.deck;
        const int forward = static_cast<int>(lines_.bow * 0.62), house = length - static_cast<int>(length * 0.27), house_end = house + (half > 7 ? 11 : 9);
        hull([&](int x) { return x <= forward ? deck_y + 3 : deck_y + 1; }, "gray_concrete");
        deck(deck_y, "red_terracotta");
        deck(deck_y + 2, "red_terracotta", 0, forward);
        for (int z = -half + 1; z < half; ++z) {
            if (lines_.inside(forward, deck_y + 1, z - 1) && lines_.inside(forward, deck_y + 1, z + 1)) {
                d_.box(forward, deck_y + 1, z, forward, deck_y + 2, z, concrete(paint_.house));
            }
        }
        // Steps up to the forecastle, where the anchors' winches stand.
        for (const int side : {-1, 1}) {
            d_.stairs_up(forward + 1, deck_y, side * (half - 4), Dir::west, 2, 1, "stone_brick", "stone_bricks");
            d_.put(forward - 4, deck_y + 3, side * 2, "polished_blackstone");
            d_.put(forward - 5, deck_y + 3, side * 2, "iron_chain[axis=x]");
            // An anchor in each side of the bow.
            int reach = 0;
            while (lines_.inside(6, 3, reach)) {
                ++reach;
            }
            d_.put(6, 3, side * reach, "polished_blackstone");
            d_.put(6, 2, side * reach, "polished_blackstone_wall");
        }
        for (int y = 3; y <= 9; ++y) {
            d_.put(5, deck_y + y, 0, y < 6 ? "white_concrete" : "iron_bars");
        }
        d_.put(5, deck_y + 10, 0, "sea_lantern");
        crew_house(house, house_end, deck_y, half > 7 ? 5 : 4);
        d_.box(house_end + 2, deck_y + 1, -4, house_end + 7, deck_y + 5, 4, concrete(paint_.house));
        funnel(house_end + 3, deck_y + 1, half > 7 ? 17 : 14, 2);
        lifeboat(house_end + 9, deck_y);
        engine_room(house, house_end + 4);
        if (kind_ == Vessel::container_ship) {
            containers(forward + 5, house - 2);
        } else {
            hatches(forward + 4, house - 4);
        }
    }

    // Ready to slide off the stern.
    void lifeboat(int x0, int deck_y) const {
        for (int i = 0; i < 6 && x0 + i < s_.length - 2; ++i) {
            const int y = deck_y + 4 - i / 2;
            d_.box(x0 + i, y, 0, x0 + i, y, 1, "orange_concrete");
            d_.box(x0 + i, y + 1, 0, x0 + i, y + 1, 1, "orange_concrete_slab[type=bottom]");
            d_.box(x0 + i, deck_y + 1, 0, x0 + i, y - 1, 0, "light_gray_concrete");
        }
    }

    void containers(int from, int to) const {
        const int across = (2 * (s_.half_beam - 2) + 1) / 3, first_z = -(across * 3) / 2;
        for (int x = from, bay = 0; x + 12 <= to; x += 13, ++bay) {
            for (int row = 0; row < across; ++row) {
                const int middle = first_z + row * 3 + 1;
                if (std::abs(middle) + 3 > lines_.half(x, s_.deck)) {
                    continue;
                }
                const int high = 2 + static_cast<int>(hash_at(seed_, bay, row, 1) % 3);
                for (int k = 0; k < high; ++k) {
                    const std::uint64_t paint = hash_at(seed_, bay * 8 + row, k, 2);
                    const bool two_short = paint / 32 % 3 == 0;
                    airsea::container(d_.part(x, s_.deck + k * 3, middle - 1), two_short ? 6 : 12, paint);
                    if (two_short) {
                        airsea::container(d_.part(x + 6, s_.deck + k * 3, middle - 1), 6, paint / 64);
                    }
                }
            }
        }
    }

    // Five hatches with ridged covers, and cranes between them.
    void hatches(int from, int to) const {
        const int hatch = (to - from) / 5, half = s_.half_beam, y = s_.deck;
        for (int i = 0; i < 5; ++i) {
            const int x = from + i * hatch;
            d_.box(x, y + 1, -half + 4, x + hatch - 5, y + 1, half - 4, "light_gray_concrete");
            for (int k = x; k <= x + hatch - 5; ++k) {
                d_.box(k, y + 2, -half + 4, k, y + 2, half - 4, k % 2 == 0 ? "cyan_concrete_slab[type=bottom]" : "cyan_concrete");
            }
            if (i > 0) {
                const int c = x - 3;
                d_.box(c, y + 1, 0, c + 1, y + 12, 1, concrete(paint_.accent));
                d_.box(c - 1, y + 9, -1, c + 2, y + 11, 2, concrete(paint_.house));
                for (int reach = 2; reach < 11; ++reach) {
                    d_.put(c + reach, y + 11 + reach / 3, 0, concrete(paint_.accent));
                }
                d_.box(c + 10, y + 12, 0, c + 10, y + 13, 0, "iron_chain[axis=y]");
                d_.put(c + 10, y + 11, 0, "polished_blackstone");
            }
        }
    }

    // Below the crew's house, down a ladder: two engines between bulkheads.
    void engine_room(int x0, int x1) const {
        const int floor = -s_.draught + 1, deck_y = s_.deck;
        for (int y = floor + 1; y < deck_y; ++y) {
            for (int z = -s_.half_beam; z <= s_.half_beam; ++z) {
                for (const int x : {x0, x1}) {
                    if (lines_.inside(x, y, z - 1) && lines_.inside(x, y, z + 1) && lines_.inside(x, y, z)) {
                        d_.put(x, y, z, "light_gray_concrete");
                    }
                }
            }
        }
        for (const int z : {-4, 2}) {
            d_.box(x0 + 4, floor + 1, z, x0 + 9, floor + 3, z + 1, "gray_concrete");
            d_.box(x0 + 4, floor + 4, z, x0 + 9, floor + 4, z + 1, "waxed_copper_block");
            for (int k = x0 + 4; k <= x0 + 9; k += 2) {
                d_.put(k, floor + 2, z, "blast_furnace[facing=north,lit=false]");
            }
        }
        for (int x = x0 + 3; x < x1; x += 5) {
            d_.put(x, deck_y - 1, 0, "sea_lantern");
        }
        for (int y = floor + 1; y <= deck_y; ++y) {
            d_.put(x0 + 1, y, -1, "ladder[facing=east,waterlogged=false]");
        }
    }

    void ferry() {
        const int length = s_.length, half = s_.half_beam, cars = s_.deck, lounge = cars + 5, sun = lounge + 4;
        const int bow = static_cast<int>(lines_.bow), front = static_cast<int>(lines_.bow * 0.55), back = length - 6;
        hull([&](int) { return lounge; }, "gray_concrete");
        deck(cars, "gray_concrete");
        deck(lounge, "smooth_quartz");
        // The stern is one wide gate.
        d_.clear(length - 3, cars + 1, -half + 2, length - 1, lounge - 1, half - 2);
        d_.box(length - 3, cars, -half + 2, length - 1, cars, half - 2, "gray_concrete");
        d_.box(length - 1, lounge - 1, -half + 1, length - 1, lounge, half - 1, concrete(paint_.line));
        for (int x = bow - 2; x < length - 1; ++x) {
            for (const int z : {-2, 2}) {
                if (x % 4 < 2) {
                    d_.put(x, cars, z, "white_concrete");
                }
            }
            if (x % 6 == 0) {
                d_.put(x, lounge, -3, "sea_lantern");
                d_.put(x, lounge, 3, "sea_lantern");
            }
        }
        for (int i = 0; i < 9; ++i) {
            const int lane = i % 3, x = bow - 1 + i / 3 * 8 + (lane == 1 ? -2 : 0);
            if (x + 5 < length - 6 && hash_at(seed_, i, 0, 0) % 4 != 0 && !(lane == 2 && x > length - 26)) {
                airsea::car(d_.part(x, cars, -5 + lane * 4), hash_at(seed_, i, 1, 0));
            }
        }
        // The lounge fills the width of the ship, behind a long row of windows.
        for (int x = front; x <= back; ++x) {
            const int reach = std::min(half - 1, static_cast<int>(lines_.half(x + 0.5, lounge) - 1.4));
            const bool end = x == front || x == back;
            for (int z = -reach; z <= reach; ++z) {
                const bool side = end || std::abs(z) == reach;
                for (int y = lounge + 1; y < sun; ++y) {
                    d_.put(x, y, z, !side ? "air" : y == lounge + 2 && x % 4 != 0 ? "gray_stained_glass" : y == lounge + 3 ? concrete(paint_.line) : "white_concrete");
                }
                d_.put(x, sun, z, x % 6 == 3 && z == 0 ? "sea_lantern" : side ? "white_concrete" : "smooth_quartz");
                if (side) {
                    d_.put(x, sun + 1, z, "iron_bars");
                }
            }
        }
        for (int x = front + 9; x < back - 14; x += 4) {
            for (const int z : {-5, -4, 3, 4, 5}) {
                d_.put(x, lounge + 1, z, std::format("{}_wool_stairs[facing=west,half=bottom]", paint_.accent));
                d_.put(x + 1, lounge + 1, z, "spruce_slab[type=top]");
                d_.put(x + 2, lounge + 1, z, std::format("{}_wool_stairs[facing=east,half=bottom]", paint_.accent));
            }
        }
        // A bar at the back.
        d_.box(back - 6, lounge + 1, -3, back - 2, lounge + 1, -3, "stripped_spruce_wood[axis=x]");
        d_.put(back - 5, lounge + 2, -3, "potted_fern");
        d_.box(back - 6, lounge + 1, -5, back - 2, lounge + 2, -5, "barrel[facing=south,open=false]");
        // Stairs from the cars up to the lounge.
        d_.box(length - 20, cars + 1, half - 3, length - 13, lounge - 1, half - 3, "white_concrete");
        d_.stairs_up(length - 14, cars, half - 2, Dir::west, 5, 1, "smooth_quartz", "smooth_quartz");
        d_.clear(back, lounge + 1, 0, back, lounge + 2, 0);  // out to the small deck over the gate
        // Two engines below, down a ladder in front of the cars.
        const int low = -s_.draught + 1;
        for (const int z : {-3, 2}) {
            d_.box(bow + 4, low + 1, z, bow + 11, low + 2, z + 1, "gray_concrete");
            d_.box(bow + 4, low + 3, z, bow + 11, low + 3, z + 1, "waxed_copper_block");
        }
        d_.box(bow - 5, low + 1, 0, bow - 5, cars - 1, 0, "light_gray_concrete");
        for (int y = low + 1; y <= cars; ++y) {
            d_.put(bow - 4, y, 0, "ladder[facing=east,waterlogged=false]");
        }
        d_.put(bow + 2, cars - 1, 0, "sea_lantern");
        // The open deck: benches back to back, the bridge in front and funnels behind.
        for (int x = front + 13; x < back - 8; x += 3) {
            for (const int z : {-3, 3}) {
                d_.box(x, sun + 1, z, x + 1, sun + 1, z, std::format("spruce_stairs[facing={},half=bottom]", z < 0 ? "south" : "north"));
            }
        }
        const int bridge_end = front + 6;
        for (int x = front - 1; x <= bridge_end; ++x) {
            for (int z = -half + 1; z < half; ++z) {
                const bool side = x == front - 1 || x == bridge_end || std::abs(z) == half - 1;
                d_.put(x, sun, z, "smooth_quartz");
                for (int y = sun + 1; y <= sun + 3; ++y) {
                    d_.put(x, y, z, !side ? "air" : y == sun + 2 && z % 4 != 0 ? "gray_stained_glass" : "white_concrete");
                }
                d_.put(x, sun + 4, z, x == front - 1 ? concrete(paint_.line) : "white_concrete");
            }
        }
        d_.put(front + 2, sun + 4, 0, "sea_lantern");
        d_.box(front, sun + 1, -3, front, sun + 1, 3, "polished_deepslate");
        d_.put(front + 1, sun + 1, 1, "black_wool_stairs[facing=east,half=bottom]");
        d_.clear(bridge_end, sun + 1, -2, bridge_end, sun + 2, -2);
        // From the lounge up into the bridge's back room, and out on deck.
        d_.stairs_up(front + 2, lounge, 0, Dir::east, 4, 1, "smooth_quartz", "smooth_quartz");
        for (int y = 5; y <= 9; ++y) {
            d_.put(front + 3, sun + y, 0, "iron_bars");
        }
        d_.box(front + 3, sun + 7, -2, front + 3, sun + 7, 2, "smooth_stone_slab[type=bottom]");
        for (const int z : {-4, 2}) {
            d_.box(back - 6, sun + 1, z, back - 3, sun + 5, z + 2, concrete(paint_.accent));
            d_.box(back - 6, sun + 4, z, back - 3, sun + 4, z + 2, "white_concrete");
            d_.box(back - 6, sun + 6, z, back - 3, sun + 6, z + 2, "black_concrete_slab[type=bottom]");
        }
        // Lifeboats along the sides.
        for (const int side : {-1, 1}) {
            for (int x = front + 14; x + 5 < back - 6; x += 9) {
                d_.box(x, sun + 1, side * (half - 1), x + 4, sun + 1, side * (half - 1), "orange_concrete");
                d_.box(x, sun + 2, side * (half - 1), x + 4, sun + 2, side * (half - 1), "orange_concrete_slab[type=bottom]");
            }
        }
        // A stripe along the hull.
        for (int x = 0; x < length - 3; ++x) {
            for (int z = -half; z <= half; ++z) {
                if (lines_.inside(x, cars + 2, z) && (!lines_.inside(x, cars + 2, z - 1) || !lines_.inside(x, cars + 2, z + 1))) {
                    d_.put(x, cars + 2, z, concrete(paint_.line));
                }
            }
        }
    }

    void tug() {
        const int deck_y = s_.deck, length = s_.length, half = s_.half_beam, x = length / 3;
        hull([&](int k) { return deck_y + (k < length / 3 ? 2 : 1); }, "gray_concrete");
        deck(deck_y, "red_terracotta");
        d_.box(x, deck_y + 1, -half + 1, x + 6, deck_y + 3, half - 1, "white_concrete");
        d_.clear(x + 1, deck_y + 1, -half + 2, x + 5, deck_y + 3, half - 2);
        d_.box(x, deck_y + 4, -half + 1, x + 6, deck_y + 4, half - 1, concrete(paint_.accent));
        d_.walls(x + 1, deck_y + 5, -half + 1, x + 5, deck_y + 5, half - 1, "white_concrete");
        d_.walls(x + 1, deck_y + 6, -half + 1, x + 5, deck_y + 6, half - 1, "gray_stained_glass");
        d_.box(x, deck_y + 7, -half + 1, x + 6, deck_y + 7, half - 1, "white_concrete_slab[type=bottom]");
        d_.clear(x + 6, deck_y + 1, 0, x + 6, deck_y + 2, 0);
        d_.put(x + 4, deck_y + 1, 1, "blue_bed[facing=west,occupied=false,part=foot]");
        d_.put(x + 3, deck_y + 1, 1, "blue_bed[facing=west,occupied=false,part=head]");
        d_.put(x + 3, deck_y + 5, 0, "black_wool_stairs[facing=east,half=bottom]");
        // A ladder inside leads to the wheelhouse.
        for (int y = deck_y + 1; y <= deck_y + 4; ++y) {
            d_.put(x + 1, y, 0, "ladder[facing=east,waterlogged=false]");
        }
        for (const int z : {-1, 1}) {
            d_.box(x + 7, deck_y + 1, z, x + 7, deck_y + 6, z, concrete(paint_.accent));
            d_.put(x + 7, deck_y + 7, z, "black_concrete_slab[type=bottom]");
        }
        for (int y = 8; y <= 11; ++y) {
            d_.put(x + 2, deck_y + y, 0, "iron_bars");
        }
        d_.put(x + 2, deck_y + 12, 0, "sea_lantern");
        d_.put(length - 4, deck_y + 1, 0, "polished_blackstone");
        // Old tyres round the bow and along the sides.
        for (int k = 0; k < length - 1; k += 2) {
            int reach = 0;
            while (lines_.inside(k, 1, reach)) {
                ++reach;
            }
            if (reach > 0) {
                d_.put(k, 1, -reach, "black_wool");
                d_.put(k, 1, reach, "black_wool");
            }
        }
    }

    void trawler() {
        const int deck_y = s_.deck, length = s_.length, half = s_.half_beam;
        hull([&](int x) { return deck_y + (x < length / 3 ? 2 : 1); }, "spruce_planks");
        deck(deck_y, "spruce_planks");
        const bool aft = seed_ / 8 % 2 == 0;
        const int x = aft ? length - 6 : 4;
        d_.box(x, deck_y + 1, -half + 1, x + 3, deck_y + 3, half - 1, "white_concrete");
        d_.clear(x + 1, deck_y + 1, 0, x + 3, deck_y + 2, 0);
        d_.box(x, deck_y + 2, -half + 1, x + 2, deck_y + 2, -half + 1, "gray_stained_glass");
        d_.box(x, deck_y + 2, half - 1, x + 2, deck_y + 2, half - 1, "gray_stained_glass");
        d_.put(x, deck_y + 2, 0, "gray_stained_glass");
        d_.box(x, deck_y + 4, -half + 1, x + 3, deck_y + 4, half - 1, std::format("{}_concrete_slab[type=bottom]", paint_.accent));
        // A mast with a boom, and nets with floats.
        const int mast = aft ? x - 3 : x + 5, out = aft ? -1 : 1;
        for (int y = 1; y <= 7; ++y) {
            d_.put(mast, deck_y + y, 0, "stripped_spruce_log[axis=y]");
        }
        for (int i = 1; i <= 3; ++i) {
            d_.put(mast + out * i, deck_y + 4, 0, "spruce_fence");
        }
        d_.put(mast, deck_y + 8, 0, "lantern[hanging=false,waterlogged=false]");
        d_.put(mast + 2 * out, deck_y + 1, -1, "barrel[facing=up,open=false]");
        d_.put(mast + 2 * out, deck_y + 1, 1, "brown_wool");
        d_.put(mast + out, deck_y + 1, -1, "brown_wool_slab[type=bottom]");
        d_.put(mast + out, deck_y + 1, 1, "orange_wool_slab[type=bottom]");
    }

    const Draft& d_;
    Vessel kind_;
    std::uint64_t seed_;
    VesselSize s_;
    ShipPaint paint_{};
    ShipLines lines_{};
};

}  // namespace

VesselSize size_of(Vessel kind, bool longer) {
    switch (kind) {
        case Vessel::container_ship:
        case Vessel::bulk_carrier: return longer ? VesselSize{100, 9, 5, 5} : VesselSize{74, 7, 5, 5};
        case Vessel::ferry: return {48, 7, 2, 4};
        case Vessel::tug: return {17, 3, 2, 3};
        case Vessel::trawler: return {13, 2, 1, 2};
    }
    return {};
}

void build_vessel(const Draft& draft, Vessel kind, std::uint64_t seed, bool longer) { ShipBuilder(draft, kind, seed, longer).build(); }
