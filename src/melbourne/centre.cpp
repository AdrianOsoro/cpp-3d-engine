// The blocks of the central grid. Each is cut by a little street into two rows; what is not one of the well-known places
// becomes a tower or a few old shops, taller towards the west and along Collins Street, lower round Swanston Street.
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "core/noise.hpp"
#include "melbourne/houses.hpp"
#include "melbourne/town.hpp"
#include "metro/tower.hpp"

namespace melbourne {

namespace {

using metro::Kit;
using metro::RoomKind;

// Between the north-south streets, from Spencer to Spring; and rows, with the side their main street lies on.
constexpr std::array<std::pair<int, int>, 8> kColumns{{{97, 121}, {135, 159}, {181, 205}, {219, 245}, {267, 293}, {315, 339}, {353, 377}, {391, 419}}};
enum Column { kSpencer, kKing, kWilliam, kQueen, kElizabeth, kSwanston, kRussell, kExhibition };
struct Row {
    int z0, z1;
    Dir front;
};
constexpr std::array<Row, 9> kRows{{{71, 89, Dir::south}, {111, 127, Dir::north}, {137, 157, Dir::south}, {171, 191, Dir::north}, {201, 217, Dir::south},
                                    {239, 255, Dir::north}, {265, 281, Dir::south}, {303, 319, Dir::north}, {329, 345, Dir::south}}};
enum RowName { kNorthLaTrobe, kLaTrobe, kLonsdaleNorth, kLonsdaleSouth, kBourkeNorth, kBourkeSouth, kCollinsNorth, kCollinsSouth, kFlinders };

std::vector<metro::TowerLook> tower_looks(World& w) {
    using enum metro::Facade;
    using enum metro::Crown;
    const Mix pale(w.id("light_gray_concrete")), dark(w.id("gray_concrete")), white(w.id("white_concrete")), black(w.id("black_concrete")), quartz(w.id("smooth_quartz")),
        granite = w.mix({{"polished_granite", 5}, {"granite", 1}}), sand = w.mix({{"smooth_sandstone", 5}, {"cut_sandstone", 1}}), concrete = w.mix({{"stone", 3}, {"andesite", 2}});
    return {
        {black, "black_concrete", "gray_stained_glass", "polished_deepslate", "black_stained_glass", "polished_deepslate", "polished_deepslate", "polished_deepslate", "glass_pane", "dark_oak_planks", curtain, 4, {screen, helipad}},
        {pale, "white_concrete", "light_blue_stained_glass", "white_concrete", "blue_stained_glass", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", curtain, 5, {spire, screen}},
        {granite, "polished_granite", "brown_stained_glass", "polished_granite", "brown_terracotta", "polished_granite", "polished_granite", "polished_granite", "glass_pane", "spruce_planks", frame, 5, {pyramid, tiers}},
        {concrete, "smooth_stone", "light_gray_stained_glass", "stone", "gray_concrete", "stone", "andesite", "andesite", "iron_bars", "birch_planks", punched, 4, {parapet, tank}},
        {quartz, "smooth_quartz", "blue_stained_glass", "smooth_quartz", "light_blue_stained_glass", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", ribbon, 6, {helipad, screen}},
        {sand, "cut_sandstone", "light_gray_stained_glass", "smooth_sandstone", "sandstone", "smooth_sandstone", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "sandstone_wall", "spruce_planks", deco, 5, {tiers, spire}},
        {dark, "light_gray_concrete", "cyan_stained_glass", "iron_block", "cyan_terracotta", "andesite", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "glass_pane", "spruce_planks", curtain, 5, {screen, garden}},
        {white, "white_concrete", "green_stained_glass", "white_concrete", "light_gray_concrete", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", frame, 6, {screen, parapet}},
    };
}

class Centre {
public:
    explicit Centre(const Town& t) : t_(t), looks_(tower_looks(t.world())) {}

    void build() {
        for (int column = 0; column < 8; ++column) {
            for (int row = 0; row < 9; ++row) {
                block(column, row);
            }
        }
        degraves();
        royal_arcade();
        chinatown();
    }

private:
    Block at(int column, int row) const {
        const auto& [x0, x1] = kColumns[static_cast<std::size_t>(column)];
        const Row& r = kRows[static_cast<std::size_t>(row)];
        return {x0, r.z0, x1, r.z1};
    }

    void block(int column, int row) {
        // The well-known places have builders of their own.
        if ((column == kSwanston && (row == kLaTrobe || row == kLonsdaleNorth || row == kFlinders)) || (column == kElizabeth && (row == kFlinders || row == kBourkeSouth))) {
            return;
        }
        const Block b = at(column, row);
        const Dir front = kRows[static_cast<std::size_t>(row)].front;
        const std::uint64_t own = hash_at(t_.seed() ^ 0xce, column, 0, row);
        t_.box(b.x0, 0, b.z0, b.x1, 0, b.z1, t_.bluestone);
        // Low and old in the middle and in the east, high in the west.
        const bool collins = row == kCollinsNorth || row == kCollinsSouth;
        const double high = (column <= kQueen ? 0.7 : column >= kRussell ? 0.5 : 0.18) + (collins ? 0.2 : 0) - (row == kFlinders ? 0.3 : 0);
        if (unit_at(own, 1, 0, 0) < high) {
            Rng rng(own);
            const int floors = std::min(44, static_cast<int>(rng.range(10, 24) + (collins ? rng.range(6, 18) : 0) + (column <= kWilliam ? 5 : 0)));
            tower(b, front, floors, rng);
        } else {
            old_shops(column, b, front, own);
        }
    }

    void tower(const Block& b, Dir front, int floors, Rng& rng) {
        const metro::TowerLook& look = looks_[next_ % looks_.size()];
        static constexpr std::array kOutlines{metro::Outline::box, metro::Outline::podium, metro::Outline::chamfered, metro::Outline::stepped, metro::Outline::notched};
        const metro::TowerPlan plan{floors, kOutlines[next_ * 2 % kOutlines.size()], next_ % 3 == 2 ? metro::Inside::flats : metro::Inside::offices, true, next_ % 3 == 2, look.crowns[next_ % look.crowns.size()]};
        ++next_;
        // One block in from the footpath for the piers that stand proud.
        metro::build_tower(t_.kit({b.x0 + 1, b.z0 + 1, b.x1 - 1, b.z1 - 1}, front), plan, look, Rng(rng.bits()));
    }

    // Two old buildings with a lane between them.
    void old_shops(int column, const Block& b, Dir front, std::uint64_t own) {
        const int lane = 3, half = (b.width() - lane) / 2;
        const Block west{b.x0, b.z0, b.x0 + half - 1, b.z1}, east{b.x1 - half + 1, b.z0, b.x1, b.z1};
        int n = 0;
        for (const Block& each : {west, east}) {
            const std::uint64_t mine = hash_at(own, 7, 0, n++);
            const auto look = shop_look(t_, mine);
            build_shophouse(t_.kit(each, front), {static_cast<int>(3 + mine / 16 % 4), 1, metro::kShops[mine / 64 % std::size(metro::kShops)], mine / 1024 % 4 != 0, mine / 4096 % 3 == 0}, look, mine);
        }
        const Block lane_here{west.x1 + 1, b.z0, east.x0 - 1, b.z1};
        lane_between(lane_here, own);
        // Hosier Lane beside the square, and a few more that are painted from end to end.
        if ((column == kRussell && (b.z0 == 329 || b.z0 == 303)) || (column == kExhibition && b.z0 == 201)) {
            street_art(lane_here, own);
        }
    }

    // Spray paint: great soft blots of colour, outlined, with faces and letters over them. Windows stay clear.
    void street_art(const Block& l, std::uint64_t own) const {
        static constexpr std::array<std::string_view, 10> kPaint{"magenta", "cyan", "lime", "orange", "purple", "yellow", "light_blue", "pink", "red", "blue"};
        for (const int side : {-1, 1}) {
            const int x = side < 0 ? l.x0 - 1 : l.x1 + 1;
            for (int z = l.z0 + 1; z < l.z1; ++z) {
                for (int h = 1; h <= 6; ++h) {
                    const std::string& wall = t_.world().state(t_.get(x, h, z));
                    if (t_.empty(x, h, z) || wall.contains("glass") || wall.contains("door") || (h > 4 && unit_at(own, x, h, z / 2) < 0.4)) {
                        continue;
                    }
                    // Every blot has a middle; the nearest one gives the colour, and between two runs a dark line.
                    double first = 1e9, second = 1e9;
                    std::uint64_t which = 0;
                    for (int c = (z - l.z0) / 4 - 1; c <= (z - l.z0) / 4 + 1; ++c) {
                        for (int r = 0; r < 2; ++r) {
                            const double mz = l.z0 + c * 4 + 4 * unit_at(own, c, r, side), mh = 1 + r * 3 + 3 * unit_at(own ^ 7, c, r, side), away = std::hypot(z - mz, (h - mh) * 1.2);
                            if (away < first) {
                                second = first, first = away, which = hash_at(own ^ 9, c, r, side);
                            } else {
                                second = std::min(second, away);
                            }
                        }
                    }
                    const std::string colour(kPaint[which % kPaint.size()]), other(kPaint[which / 16 % kPaint.size()]);
                    t_.set(x, h, z, second - first < 0.35 ? "black_concrete" : first < 0.8 ? std::string("white_concrete") : first < 1.4 ? other + "_concrete" : colour + "_concrete");
                }
            }
        }
        t_.spot("street-art lane", (l.x0 + l.x1) / 2, 0, (l.z0 + l.z1) / 2);
    }

    // The Royal Arcade: shops on both sides of a chequered floor under a vault of glass.
    void royal_arcade() const {
        const Block b = at(kElizabeth, kBourkeSouth);
        const int x0 = 278, x1 = 282;
        t_.box(b.x0, 0, b.z0, b.x1, 0, b.z1, t_.bluestone);
        build_shophouse(t_.kit({b.x0, b.z0, x0 - 1, b.z1}, Dir::east), {3, 3, RoomKind::toys, false, false}, shop_look(t_, 0), 0xa11);
        build_shophouse(t_.kit({x1 + 1, b.z0, b.x1, b.z1}, Dir::west), {3, 3, RoomKind::books, false, false}, shop_look(t_, 0), 0xa12);
        for (int z = b.z0; z <= b.z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                t_.set(x, 0, z, (x + z) % 2 == 0 ? "smooth_quartz" : "polished_blackstone");
                const int h = 13 + (x == 280 ? 2 : x == 279 || x == 281 ? 1 : 0);
                const bool rib = (z - b.z0) % 4 == 0;
                t_.set(x, h, z, rib ? "smooth_quartz" : "glass");
                if (rib && x != 280) {
                    t_.fill(x, h - 1, z, stair("smooth_quartz", x < 280 ? Dir::west : Dir::east, true));
                }
            }
            if ((z - b.z0) % 4 == 2) {
                t_.box(280, 9, z, 280, 14, z, "iron_chain[axis=y]");
                t_.set(280, 8, z, "lantern[hanging=true]");
            }
        }
        // Over each entrance an arch; over the southern one two carved giants strike the hours beside a clock.
        for (const int z : {b.z0, b.z1}) {
            for (int x = x0; x <= x1; ++x) {
                for (int h = 6; h <= 14; ++h) {
                    t_.set(x, h, z, h == 6 && (x == x0 || x == x1) ? stair("smooth_quartz", x == x0 ? Dir::west : Dir::east, true) : std::string(h == 6 ? "air" : h == 7 ? "gold_block" : "white_terracotta"));
                }
            }
        }
        const int in = b.z1 - 1;
        t_.box(x0, 7, in, x1, 7, in, "dark_oak_planks");
        t_.box(279, 9, in, 281, 11, in, "white_concrete");
        t_.set(280, 10, in, "gold_block");
        t_.set(280, 11, in, "black_concrete");
        t_.set(281, 10, in, "black_concrete");
        for (const int x : {x0, x1}) {
            t_.set(x, 8, in, "brown_terracotta");
            t_.set(x, 9, in, "red_wool");
            t_.set(x, 10, in, "terracotta");
            t_.set(x, 11, in, "gold_block");
        }
        t_.spot("Royal Arcade", 280, 0, 247);
    }

    // Little Bourke Street east of Swanston: gates with curved roofs of green tiles, and red lanterns from side to side.
    void chinatown() const {
        for (const int x : {317, 343}) {
            for (const int z : {192, 193, 199, 200}) {
                t_.clear(x - 1, 1, z, x + 1, 5, z);
                t_.set(x, 1, z, "polished_andesite");
                t_.box(x, 2, z, x, 8, z, "red_concrete");
            }
            t_.box(x, 6, 192, x, 6, 200, "red_concrete");
            t_.box(x, 7, 194, x, 7, 198, "blue_concrete");
            t_.box(x, 8, 192, x, 8, 200, "gold_block");
            t_.set(x, 7, 196, "gold_block");
            for (int z = 190; z <= 202; ++z) {
                const int off = std::abs(z - 196), up = off == 6 ? 10 : 9;  // the ends turn up
                t_.set(x, up, z, "waxed_oxidized_cut_copper");
                t_.set(x - 1, up, z, stair("waxed_oxidized_cut_copper", Dir::east));
                t_.set(x + 1, up, z, stair("waxed_oxidized_cut_copper", Dir::west));
                if (off <= 3) {
                    t_.set(x, 10, z, off == 3 ? "gold_block" : "red_concrete");
                    t_.set(x, 11, z, off == 3 ? "gold_block" : "waxed_oxidized_cut_copper");
                    t_.set(x - 1, 11, z, stair("waxed_oxidized_cut_copper", Dir::east));
                    t_.set(x + 1, 11, z, stair("waxed_oxidized_cut_copper", Dir::west));
                }
            }
        }
        for (int x = 321; x <= 416; x += 4) {
            if ((x > 338 && x < 354) || (x > 376 && x < 392)) {
                continue;  // over the main streets hangs nothing
            }
            t_.box(x, 8, 193, x, 8, 199, "iron_chain[axis=z]");
            for (const int z : {194, 198}) {
                t_.set(x, 7, z, "red_wool");
                t_.set(x, 6, z, "shroomlight");
            }
        }
        t_.spot("Chinatown", 330, 0, 193);
    }

    // Bluestone underfoot with a gutter down the middle, bins, crates, and lights strung across.
    void lane_between(const Block& l, std::uint64_t own) const {
        for (int z = l.z0; z <= l.z1; ++z) {
            for (int x = l.x0; x <= l.x1; ++x) {
                t_.set(x, 0, z, x == (l.x0 + l.x1) / 2 ? Mix(t_.id("polished_deepslate")) : t_.cobbles);
            }
            if (z % 5 == 2) {
                t_.box(l.x0, 6, z, l.x1, 6, z, "iron_chain[axis=x]");
                t_.set((l.x0 + l.x1) / 2, 5, z, "lantern[hanging=true]");
            }
            const std::uint64_t thing = hash_at(own, 9, 0, z) % 9;
            const int x = z % 2 == 0 ? l.x0 : l.x1;
            if (thing == 0) {
                t_.set(x, 1, z, "green_concrete");
                t_.set(x, 2, z, slab("dark_oak"));
            } else if (thing == 1) {
                t_.set(x, 1, z, "blue_shulker_box[facing=up]");  // milk crates
                t_.set(x, 2, z, "red_shulker_box[facing=up]");
            } else if (thing == 2) {
                t_.set(x, 1, z, "potted_fern");
            }
        }
    }

    // Degraves Street: cafes shoulder to shoulder, tables down the middle under awnings and umbrellas.
    void degraves() const {
        const Block b = at(kElizabeth, kFlinders);
        const int x0 = 278, x1 = 282;  // the lane
        t_.box(b.x0, 0, b.z0, b.x1, 0, b.z1, t_.bluestone);
        build_shophouse(t_.kit({b.x0, b.z0, x0 - 1, b.z1}, Dir::east), {5, 2, RoomKind::cafe, false, true}, shop_look(t_, 1), 0xde1);
        build_shophouse(t_.kit({x1 + 1, b.z0, b.x1, b.z1}, Dir::west), {6, 2, RoomKind::bakery, false, false}, shop_look(t_, 0), 0xde2);
        static constexpr std::array kAwnings{"red", "green", "white", "orange", "black"};
        for (int z = b.z0 - 1; z <= b.z1 + 1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                t_.set(x, 0, z, t_.cobbles);
            }
            if (z < b.z0 || z > b.z1) {
                continue;
            }
            const auto colour = std::string(kAwnings[static_cast<std::size_t>((z - b.z0) / 4) % kAwnings.size()]);
            for (const int x : {x0, x1}) {
                t_.fill(x, 4, z, slab(z % 2 == 0 ? colour + "_wool" : "white_wool", true));
            }
            if (z % 4 == 1) {
                t_.box(x0, 7, z, x1, 7, z, "iron_chain[axis=x]");
                t_.fill(280, 6, z, "lantern[hanging=true]");
                t_.fill(279, 6, z, "iron_chain[axis=y]");
            }
            // Small tables with a chair on either side; the way past them stays free on both sides.
            if (z % 3 == 0) {
                t_.set(280, 1, z, "spruce_fence");
                if (z % 2 == 0) {
                    // An umbrella over every other table.
                    t_.box(280, 2, z, 280, 3, z, "spruce_fence");
                    for (int x = 279; x <= 281; ++x) {
                        t_.fill(x, 4, z, slab(colour + "_wool"));
                        t_.fill(x, 4, z + 1, slab("white_wool"));
                        t_.fill(x, 4, z - 1, slab("white_wool"));
                    }
                } else {
                    t_.set(280, 2, z, "brown_carpet");
                }
            } else if (z % 5 == 0) {
                t_.set(280, 1, z, "red_shulker_box[facing=up]");  // milk crates to sit on
            } else {
                t_.set(280, 1, z, stair("birch", z % 3 == 1 ? Dir::south : Dir::north));
            }
            // Boards with today's soup, ferns by the doors, names on brackets.
            const std::uint64_t thing = hash_at(0xde6, z, 0, 0) % 5;
            for (const int x : {x0, x1}) {
                if (thing == 0 && (z + x) % 2 == 0 && t_.empty(x, 1, z)) {
                    t_.set(x, 1, z, "potted_fern");
                } else if (thing == 1 && z % 2 == 0) {
                    t_.fill(x, 5, z, colour + "_concrete");
                }
            }
        }
        // The names over both ends, on a sign that hangs across the lane.
        const Kit south = t_.kit({x0, b.z1, x1, b.z1}, Dir::south);
        south.box(0, 8, 0, 4, 10, 0, "dark_oak_planks");
        south.box(1, 9, 0, 3, 9, 0, "yellow_concrete");
        t_.spot("Degraves Street", 279, 0, 337);
    }

    const Town& t_;
    std::vector<metro::TowerLook> looks_;
    std::size_t next_ = 0;
};

}  // namespace

void build_centre(const Town& t) { Centre(t).build(); }

}  // namespace melbourne
