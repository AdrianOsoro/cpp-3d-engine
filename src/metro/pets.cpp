#include "metro/pets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace metro::pets {

namespace {

constexpr int kParkWidth = 17, kParkDepth = 15;
constexpr int kLot = 6;            // the front wall of the shop and the vet; a car parks before it
constexpr int kStoreyHeight = 5;
constexpr int kBowlU = 4, kBowlV = 4;  // in a dog park

// The same numbers as Kit's, for those who only want to know.
struct Lot {
    Plot plot;
    bool mirrored;
    double y;

    int x(int u, int v) const { return plot.x(mirrored ? plot.width() - 1 - u : u, v); }
    int z(int u, int v) const { return plot.z(mirrored ? plot.width() - 1 - u : u, v); }
    float yaw(Side side) const {
        if (mirrored && (side == Side::left || side == Side::right)) {
            side = across(side);
        }
        switch (turn(plot.front, static_cast<int>(side) - 2)) {
            case Dir::south: return 0;
            case Dir::west: return 90;
            case Dir::north: return 180;
            case Dir::east: return -90;
        }
        return 0;
    }
    Stand stand(int u, int v, double up, Side facing) const { return {x(u, v) + 0.5, y + up, z(u, v) + 0.5, yaw(facing)}; }
    Place place(Kind kind, int u0, int v0, int u1, int v1, const Stand& bed, const Stand& door, std::uint64_t seed) const {
        const int ax = x(u0, v0), bx = x(u1, v1), az = z(u0, v0), bz = z(u1, v1);
        return {kind, std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), y, bed, door, seed};
    }
};

// As in houses.cpp: where the garden begins, and its door.
int garden_begins(int depth) { return std::min(16, depth - 5) + 1; }
constexpr int kGardenDoor = 8, kSill = 10;

// Where the pens stand, so that builder and animals agree. In coordinates of the lot, inside the walls.
struct Pen {
    Kind kind;
    int u0, v0, u1, v1;
};
int back_wall(int depth) { return std::min(depth - 3, kLot + 13); }
std::array<Pen, 4> shop_pens(int width) {
    const int right = width - 3;
    return {Pen{Kind::puppies, 2, kLot + 2, 3, kLot + 4}, Pen{Kind::kittens, right - 1, kLot + 2, right, kLot + 4}, Pen{Kind::shop_rabbits, 2, kLot + 6, 3, kLot + 7},
            Pen{Kind::shop_fish, right, kLot + 6, right, kLot + 8}};
}
// The shelter's runs lie side by side behind the consulting rooms.
std::array<Pen, 3> shelter_runs(int width, int depth) {
    const int v1 = back_wall(depth) - 1, third = (width - 4) / 3;
    return {Pen{Kind::shelter_dogs, 2, v1 - 2, 1 + third - 1, v1}, Pen{Kind::shelter_cats, 2 + third, v1 - 2, 1 + 2 * third - 1, v1}, Pen{Kind::shelter_dogs, 2 + 2 * third, v1 - 2, width - 3, v1}};
}

}  // namespace

Kind home_pet(const CityBlock& block, const HousePlot& house) {
    if (block.use != BlockUse::houses && block.use != BlockUse::cottages) {
        return Kind::none;
    }
    const double roll = unit_at(house.seed, 5, 0, 7);
    return roll < 0.2 ? Kind::dog : roll < 0.38 ? Kind::cat : roll < 0.44 ? Kind::rabbits : roll < 0.48 ? Kind::tortoise : roll < 0.52 ? Kind::parrot : roll < 0.57 ? Kind::fish : Kind::none;
}

Trades trades(const std::vector<CityBlock>& blocks) {
    Trades found;
    for (std::size_t n = 0; n < blocks.size(); ++n) {
        if (blocks[n].use != BlockUse::houses) {
            continue;
        }
        if (found.shop_block < 0) {
            found.shop_block = static_cast<int>(n);
        } else {
            found.vet_block = static_cast<int>(n);
            break;
        }
    }
    return found;
}

Trade trade_of(const Trades& all, const CityBlock& block, int house, const std::vector<CityBlock>& blocks) {
    const auto is = [&](int index) { return index >= 0 && house == 0 && blocks[static_cast<std::size_t>(index)].i == block.i && blocks[static_cast<std::size_t>(index)].k == block.k; };
    return is(all.shop_block) ? Trade::shop : is(all.vet_block) ? Trade::vet : Trade::none;
}

std::optional<Plot> dog_park_in(const CityBlock& park) {
    // The lowest bit tells the two parks of a city apart: one of them, always, has room for dogs.
    const Plot& all = park.plot;
    if (park.use != BlockUse::park || park.seed % 2 == 0 || all.width() < 2 * kParkWidth + 6 || all.depth() < 2 * kParkDepth) {
        return std::nullopt;
    }
    return all.part(1, all.depth() - 1 - kParkDepth, kParkWidth, all.depth() - 2);
}

std::vector<Place> places(const CitySite& site, std::uint64_t seed) {
    std::vector<Place> found;
    const auto blocks = city_blocks(site, seed);
    const Trades shops = trades(blocks);
    const double y = site.ground + 1.0;
    for (const CityBlock& block : blocks) {
        if (const auto park = dog_park_in(block)) {
            const Lot lot{*park, false, y};
            const int w = park->width(), d = park->depth();
            found.push_back(lot.place(Kind::dog_park, 1, 3, w - 2, d - 2, lot.stand(kBowlU, kBowlV, 0, Side::front), lot.stand(w / 2, 3, 0, Side::back), block.seed));
            continue;
        }
        if (block.use != BlockUse::houses && block.use != BlockUse::cottages) {
            continue;
        }
        const auto houses = house_plots(block);
        for (std::size_t n = 0; n < houses.size(); ++n) {
            const HousePlot& house = houses[n];
            const Lot lot{house.plot, house.mirrored, y};
            const int w = house.plot.width(), d = house.plot.depth();
            const Trade trade = trade_of(shops, block, static_cast<int>(n), blocks);
            const auto add_pen = [&](const Pen& pen) {
                const Stand middle = lot.stand((pen.u0 + pen.u1) / 2, (pen.v0 + pen.v1) / 2, 0, Side::front);
                found.push_back(lot.place(pen.kind, pen.u0, pen.v0, pen.u1, pen.v1, middle, middle, hash_at(house.seed, pen.u0, 0, pen.v0)));
            };
            if (trade == Trade::shop) {
                for (const Pen& pen : shop_pens(w)) {
                    add_pen(pen);
                }
                for (const int side : {-1, 1}) {
                    const Stand perch = lot.stand(w / 2 + side * 2, back_wall(d) - 1, 2, Side::front);
                    found.push_back(lot.place(Kind::shop_parrots, w / 2 + side * 2, back_wall(d) - 1, w / 2 + side * 2, back_wall(d) - 1, perch, perch, hash_at(house.seed, side, 1, 0)));
                }
                continue;
            }
            if (trade == Trade::vet) {
                for (const Pen& pen : shelter_runs(w, d)) {
                    add_pen(pen);
                }
                continue;
            }
            const Kind kind = home_pet(block, house);
            const int first = garden_begins(d), last = d - 2;
            const Stand door = lot.stand(kGardenDoor, first, 0, Side::back);
            const auto garden = [&](const Stand& bed) { found.push_back(lot.place(kind, 1, first, w - 2, last, bed, door, house.seed)); };
            switch (kind) {
                case Kind::dog: garden(lot.stand(2, first + 1, 0, Side::right)); break;
                case Kind::cat: garden(lot.stand(kSill, first, 1, Side::back)); break;
                case Kind::tortoise: garden(door); break;
                case Kind::parrot: {
                    const Stand perch = lot.stand(2, first + 1, 2, Side::right);
                    found.push_back(lot.place(kind, 2, first + 1, 2, first + 1, perch, perch, house.seed));
                    break;
                }
                case Kind::rabbits: found.push_back(lot.place(kind, 2, first, 3, first + 1, lot.stand(2, first, 0, Side::right), door, house.seed)); break;
                case Kind::fish: found.push_back(lot.place(kind, 2, first + 1, 4, first + 2, lot.stand(3, first + 1, -1, Side::right), door, house.seed)); break;
                default: break;
            }
        }
    }
    return found;
}

// ---- Building ----

void water_bowl(const Kit& kit, int u, int v) { kit.furnish(u, 1, v, "flower_pot"); }

void build_home(const Kit& kit, Kind kind, int first) {
    switch (kind) {
        case Kind::dog:
            // A kennel with a pitched roof, open to the lawn.
            kit.clear(1, 1, first, 3, 3, first + 2);
            for (int u = 1; u <= 2; ++u) {
                kit.put(u, 1, first, "spruce_planks");
                kit.put(u, 1, first + 2, "spruce_planks");
                kit.put(u, 2, first, kit.stairs("dark_oak", Side::back));
                kit.put(u, 2, first + 1, "dark_oak_slab[type=top]");
                kit.put(u, 2, first + 2, kit.stairs("dark_oak", Side::front));
            }
            kit.put(1, 1, first + 1, "spruce_planks");
            kit.put(2, 0, first + 1, "hay_block[axis=y]");
            water_bowl(kit, 3, first + 2);
            break;
        case Kind::rabbits:
            // A hutch against the fence, with a run of grass before it.
            kit.clear(1, 1, first, 4, 3, first + 2);
            for (int v = first; v <= first + 1; ++v) {
                kit.put(1, 1, v, "stripped_spruce_wood[axis=y]");
                kit.put(1, 2, v, "dark_oak_slab[type=bottom]");
                kit.put(4, 1, v, "birch_fence");
            }
            for (int u = 1; u <= 4; ++u) {
                kit.put(u, 1, first + 2, "birch_fence");
            }
            break;
        case Kind::parrot:
            kit.clear(1, 1, first, 3, 4, first + 2);
            kit.put(2, 1, first + 1, "stripped_oak_log[axis=y]");
            kit.put(2, 2, first + 1, kit.axis("stripped_oak_log", Side::right));
            water_bowl(kit, 1, first + 1);
            break;
        case Kind::fish:
            kit.clear(1, 1, first, 5, 1, first + 3);
            for (int v = first; v <= first + 3; ++v) {
                for (int u = 1; u <= 5; ++u) {
                    const bool rim = u == 1 || u == 5 || v == first || v == first + 3;
                    kit.put(u, 0, v, rim ? (hash_at(7, u, 0, v) % 3 == 0 ? "mossy_cobblestone" : "stone") : "water[level=0]");
                    if (!rim) {
                        kit.put(u, -1, v, "water[level=0]");
                        kit.put(u, -2, v, "clay");
                    }
                }
            }
            kit.put(2, 1, first + 2, "lily_pad");
            break;
        default: break;  // cats and tortoises need nothing
    }
}

void build_dog_park(const Kit& kit, std::uint64_t seed) {
    const int w = kit.width(), d = kit.depth(), gate = w / 2;
    // Grass that many paws have worn, most of all by the gate.
    for (int v = 0; v < d; ++v) {
        for (int u = 0; u < w; ++u) {
            const double worn = noise2(seed ^ 11, u / 3.5, v / 3.5) + 0.35 * std::max(0.0, 1 - std::hypot(u - gate, v - 2) / 5);
            kit.clear(u, 1, v, u, 3, v);
            kit.put(u, 0, v, worn > 0.86 ? "coarse_dirt" : worn > 0.74 ? "rooted_dirt" : "moss_block");
        }
    }
    kit.ring(0, 1, 0, w - 1, 1, d - 1, "dark_oak_fence");
    // Two gates with a little yard between them, so that nobody slips out.
    for (int u = gate - 1; u <= gate + 1; ++u) {
        kit.put(u, 1, 2, "dark_oak_fence");
        kit.box(u, 0, 0, u, 0, 2, "smooth_stone");
    }
    kit.box(gate - 2, 1, 0, gate - 2, 1, 2, "dark_oak_fence");
    kit.box(gate + 2, 1, 0, gate + 2, 1, 2, "dark_oak_fence");
    for (const int v : {0, 2}) {
        kit.put(gate, 1, v, kit.facing("dark_oak_fence_gate", Side::front, "open=false"));
    }
    // Water, with a tap over it, and a bin.
    kit.put(kBowlU, 1, 1, "stone_brick_wall");
    kit.put(kBowlU, 1, 2, "water_cauldron[level=3]");
    kit.box(kBowlU - 1, 0, 1, kBowlU + 1, 0, 3, "smooth_stone");
    kit.put(kBowlU, 1, 3, "flower_pot");
    kit.put(gate + 3, 1, 1, "green_concrete");
    kit.put(gate + 3, 2, 1, "green_concrete_slab[type=bottom]");
    // Benches for those who wait, along the sides.
    kit.bench(1, 1, 6, Side::left);
    kit.bench(1, 1, 9, Side::left);
    kit.bench(w - 2, 1, 6, Side::right);
    kit.lamp(w - 2, 2, 4);
    // Things to climb over, through and round.
    const int back = d - 2;
    const std::string_view paint = seed / 2 % 2 == 0 ? "yellow_concrete" : "light_blue_concrete";
    for (int u = 2; u <= 4; ++u) {  // a tunnel
        kit.put(u, 1, back - 2, paint);
        kit.put(u, 1, back, paint);
        kit.put(u, 2, back - 1, std::string(paint) + "_slab[type=bottom]");
        kit.put(u, 2, back - 2, std::string(paint) + "_slab[type=bottom]");
        kit.put(u, 2, back, std::string(paint) + "_slab[type=bottom]");
    }
    const int ramp = gate - 1;
    kit.put(ramp, 1, back - 1, "oak_slab[type=bottom]");
    kit.put(ramp + 1, 1, back - 1, "oak_planks");
    kit.put(ramp + 2, 1, back - 1, "oak_slab[type=bottom]");
    for (int n = 0; n < 3; ++n) {  // a slalom
        kit.put(w - 3 - n * 2, 1, back - 1, n % 2 == 0 ? "red_candle[candles=1,lit=false,waterlogged=false]" : "white_candle[candles=1,lit=false,waterlogged=false]");
    }
    for (int u = w - 6; u <= w - 4; ++u) {  // a jump
        kit.put(u, 1, 7, u == w - 5 ? "white_concrete_slab[type=bottom]" : "red_concrete_slab[type=bottom]");
    }
}

namespace {

// Walls, roof and door that shop and vet share. The middle of the front is the way in.
void small_shop(const Kit& kit, const CityLooks& looks, const Shell& shell, std::string_view words, std::string_view paint, std::string_view ground) {
    const int w = kit.width(), d = kit.depth(), v1 = back_wall(d), middle = w / 2;
    kit.box(0, 0, 0, w - 1, 0, kLot - 1, looks.pavement);
    kit.box(1, 0, 0, 4, 0, kLot - 1, "light_gray_concrete");  // where a customer parks
    kit.box(0, 0, kLot, w - 1, 0, d - 1, looks.lawn);
    storey(kit, 1, kLot, w - 2, v1, 0, kStoreyHeight, shell);
    flat_roof(kit, 1, kLot, w - 2, v1, kStoreyHeight, shell);
    grand_entrance(kit, middle, kLot, 0, shell, 1);
    const int half = Kit::text_width(words) / 2 + 1;
    kit.box(middle - half, kStoreyHeight + 1, kLot, middle + half, kStoreyHeight + 7, kLot, ground);
    kit.text(middle - Kit::text_width(words) / 2, kStoreyHeight + 2, kLot - 1, words, paint);
    kit.put(middle, 0, kLot + 1, "brown_wool");
}

void low_glass(const Kit& kit, int u0, int v0, int u1, int v1) { kit.box(u0, 1, v0, u1, 1, v1, "glass_pane"); }

}  // namespace

void build_pet_shop(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int w = kit.width(), d = kit.depth(), v1 = back_wall(d), middle = w / 2, right = w - 3;
    Shell shell = looks.civic[(seed + 1) % looks.civic.size()];
    shell.floor = "birch_planks";
    shell.bay = 5;
    small_shop(kit, looks, shell, w >= 19 ? "PETS" : "PET", "white_concrete", "purple_concrete");
    // Pens behind low glass, so that children can look over it.
    for (const Pen& pen : shop_pens(w)) {
        const bool left = pen.u0 < middle;
        if (pen.kind == Kind::shop_fish) {
            // A tank along the wall: glass on every open side.
            kit.box(right - 1, 1, pen.v0 - 1, right, 3, pen.v1 + 1, "glass");
            kit.box(right, 2, pen.v0, right, 2, pen.v1, "water[level=0]");
            kit.box(right, 1, pen.v0, right, 1, pen.v1, "sea_lantern");
            kit.box(right - 1, 1, pen.v0 - 1, right - 1, 1, pen.v1 + 1, "dark_oak_planks");
            continue;
        }
        kit.box(pen.u0, 0, pen.v0, pen.u1, 0, pen.v1, pen.kind == Kind::kittens ? "white_wool" : "hay_block[axis=y]");
        low_glass(kit, left ? pen.u1 + 1 : pen.u0 - 1, pen.v0, left ? pen.u1 + 1 : pen.u0 - 1, pen.v1);
        for (const int v : {pen.v0 - 1, pen.v1 + 1}) {
            low_glass(kit, left ? pen.u0 : pen.u0 - 1, v, left ? pen.u1 + 1 : pen.u1, v);
        }
    }
    // The counter at the back, with parrots on perches at both ends, and food on the shelves behind the pens.
    kit.box(middle - 2, 1, v1 - 3, middle + 1, 1, v1 - 3, "spruce_planks");
    kit.put(middle + 1, 2, v1 - 3, "lantern[hanging=false]");
    for (const int side : {-1, 1}) {
        kit.put(middle + side * 2, 1, v1 - 1, "stripped_oak_log[axis=y]");
        kit.put(middle + side * 2, 2, v1 - 1, kit.axis("stripped_oak_log", Side::right));
    }
    static constexpr std::array kGoods{"barrel[facing=up]", "hay_block[axis=y]", "red_wool", "yellow_wool", "lime_wool", "honeycomb_block", "bookshelf"};
    for (int v = kLot + 10; v < v1; ++v) {
        for (const int u : {2, right}) {
            for (int h = 1; h <= 3; ++h) {
                if (kit.empty(u, h, v)) {
                    kit.put(u, h, v, kGoods[hash_at(seed, u, h, v) % kGoods.size()]);
                }
            }
        }
    }
    kit.spot("work: pet shop counter", middle, 0, v1 - 2);
    kit.spot("queue: pet shop counter", middle, 0, v1 - 4);
    kit.spot("pet shop", middle, 0, kLot + 2);
    water_bowl(kit, middle + 4, kLot - 1);
}

void build_vet(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int w = kit.width(), d = kit.depth(), middle = w / 2, right = w - 3;
    Shell shell = looks.civic[seed % looks.civic.size()];
    shell.floor = "smooth_quartz";
    shell.bay = 5;
    small_shop(kit, looks, shell, "VET", "white_concrete", "green_concrete");
    // Waiting room in front, a consulting room to the left and the desk to the right, the shelter's runs at the back.
    const auto runs = shelter_runs(w, d);
    const int rooms = kLot + 4, back = runs[0].v0 - 1, walk = back - 1;
    kit.box(2, 1, rooms, middle - 2, kStoreyHeight - 1, rooms, shell.inner);
    kit.box(middle - 2, 1, rooms, middle - 2, kStoreyHeight - 1, walk - 1, shell.inner);
    kit.door(middle - 2, 1, rooms + 1, Side::left, shell.wood);
    kit.furnish(2, 1, rooms + 1, "water_cauldron[level=3]");
    kit.furnish(3, 1, rooms + 2, "smooth_quartz_slab[type=top]");  // the table where patients stand
    kit.furnish(2, 1, walk - 1, "barrel[facing=up]");
    for (int u = 2; u <= middle - 3; u += 1) {
        kit.furnish(u, 1, rooms - 1, kit.stairs("birch", Side::back));
    }
    kit.box(right - 2, 1, rooms, right - 2, 1, rooms + 2, "smooth_quartz");
    kit.put(right - 2, 2, rooms, "lantern[hanging=false]");
    kit.furnish(right, 1, rooms + 1, "bookshelf");
    kit.furnish(right, 2, rooms + 1, "potted_fern");
    kit.furnish(right, 1, kLot + 2, kit.stairs("birch", Side::right));
    for (const Pen& run : runs) {
        kit.box(run.u0, 0, run.v0, run.u1, 0, run.v1, run.kind == Kind::shelter_cats ? "white_wool" : "hay_block[axis=y]");
        kit.box(run.u0, 1, back, run.u1, 1, back, "glass_pane");
        if (run.u1 < right) {
            kit.box(run.u1 + 1, 1, back, run.u1 + 1, 2, run.v1, shell.inner);
        }
    }
    kit.spot("work: vet reception", right - 1, 0, rooms + 1);
    kit.spot("queue: vet reception", right - 3, 0, rooms + 1);
    kit.spot("vet waiting room", middle, 0, kLot + 2);
    kit.spot("animal shelter", middle, 0, walk);
    water_bowl(kit, middle + 4, kLot - 1);
}

}  // namespace metro::pets
