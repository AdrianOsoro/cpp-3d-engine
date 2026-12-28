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
    }

private:
    Block at(int column, int row) const {
        const auto& [x0, x1] = kColumns[static_cast<std::size_t>(column)];
        const Row& r = kRows[static_cast<std::size_t>(row)];
        return {x0, r.z0, x1, r.z1};
    }

    void block(int column, int row) {
        // The well-known places have builders of their own.
        if ((column == kSwanston && (row == kLaTrobe || row == kLonsdaleNorth || row == kFlinders)) || (column == kElizabeth && row == kFlinders)) {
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
            old_shops(b, front, own);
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
    void old_shops(const Block& b, Dir front, std::uint64_t own) {
        const int lane = 3, half = (b.width() - lane) / 2;
        const Block west{b.x0, b.z0, b.x0 + half - 1, b.z1}, east{b.x1 - half + 1, b.z0, b.x1, b.z1};
        int n = 0;
        for (const Block& each : {west, east}) {
            const std::uint64_t mine = hash_at(own, 7, 0, n++);
            const auto look = shop_look(t_, mine);
            build_shophouse(t_.kit(each, front), {static_cast<int>(3 + mine / 16 % 4), 1, metro::kShops[mine / 64 % std::size(metro::kShops)], mine / 1024 % 4 != 0, mine / 4096 % 3 == 0}, look, mine);
        }
        lane_between({west.x1 + 1, b.z0, east.x0 - 1, b.z1}, own);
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
                t_.set(280, 2, z, "brown_carpet");
            } else {
                t_.set(280, 1, z, stair("birch", z % 3 == 1 ? Dir::south : Dir::north));
            }
        }
        // The names over both ends, on a sign that hangs across the lane.
        const Kit south = t_.kit({x0, b.z1, x1, b.z1}, Dir::south);
        south.box(0, 8, 0, 4, 8, 0, "dark_oak_planks");
        t_.spot("Degraves Street", 279, 0, 337);
    }

    const Town& t_;
    std::vector<metro::TowerLook> looks_;
    std::size_t next_ = 0;
};

}  // namespace

void build_centre(const Town& t) { Centre(t).build(); }

}  // namespace melbourne
