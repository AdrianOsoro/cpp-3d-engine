// Houses on posts by the water, paper-and-wood houses among gardens, and the new villages that live from sun and rain.
#include <algorithm>
#include <cmath>

#include "building/culture_kit.hpp"

namespace culture {

namespace {

// A column of stone with a light in its head, for gardens.
void stone_lantern(Builder& b, int u, int v) {
    if (!b.is_yard(u, v) || !b.is_air(u, 1, v)) {
        return;
    }
    b.put(u, 1, v, "andesite_wall");
    b.put(u, 2, v, "polished_andesite");
    b.put(u, 3, v, "lantern[hanging=false]");
    b.put(u, 4, v, "stone_brick_slab[type=bottom]");
}

}  // namespace

// ---- On posts ----

Built build_stilt(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "stilt look"));
    Look look;
    look.storey = 4;
    look.base = w.mix({{"mud", 1}, {"packed_mud", 3}, {"coarse_dirt", 1}});
    look.base_stairs = "jungle_stairs";
    look.base_slab = "jungle_slab";
    switch (rng.pick(0, 2)) {
        case 0: look.low = w.mix({{"bamboo_planks", 3}, {"bamboo_mosaic", 1}}); break;
        case 1: look.low = Mix(w.id("jungle_planks")); break;
        default: look.low = w.mix({{"stripped_bamboo_block[axis=y]", 1}}); break;
    }
    look.high = look.low;
    look.post = rng.of(std::array{"jungle_log", "mangrove_log", "stripped_jungle_log"});
    look.corner = Corner::post;
    look.framed = true;
    look.wood = "jungle";
    look.door = rng.of(std::array{"bamboo", "jungle", "mangrove"});
    look.floor = "bamboo_mosaic";
    // Thatch in two ages: fresh and golden, or weathered and brown.
    look.roof = rng.chance(0.55) ? RoofSet{w.mix({{"bamboo_mosaic", 2}, {"hay_block[axis=y]", 1}}), "bamboo_mosaic_stairs", "bamboo_mosaic_slab"} : RoofSet{w.mix({{"mud_bricks", 2}, {"packed_mud", 1}}), "mud_brick_stairs", "mud_brick_slab"};
    look.trim = {Mix(w.id("jungle_planks")), "jungle_stairs", "jungle_slab"};
    look.pane = Pane::lattice;
    look.glass = "bamboo_fence";
    look.ground = w.mix({{"grass_block[snowy=false]", 5}, {"mud", 2}, {"moss_block", 2}});
    look.path = w.mix({{"packed_mud", 2}, {"coarse_dirt", 1}, {"mud", 1}});
    look.cloth = rng.of(std::array{"lime", "orange", "cyan", "yellow"});
    look.low_seats = true;
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 3, back = D - 2, middle = W / 2;
    const int deck = D >= 12 ? 2 : 1;
    b.raised = D >= 13 ? 3 : 2;
    b.open_below = true;
    const int front = std::min(D - 5, b.raised + deck + 1);
    b.porch = deck, b.porch_u0 = 1, b.porch_u1 = W - 2, b.porch_roof = true;
    const auto thatched = [](int u0, int v0, int u1, int v1, int floors, RoofForm form, bool ridge_u) { return Mass{u0, v0, u1, v1, floors, form, ridge_u, -1, 1}; };
    switch (role) {
        case Role::hut: b.masses = {thatched(2, front, right, back, 1, RoofForm::hip, true)}; break;
        case Role::cottage: b.masses = {thatched(2, front, right, back, 1, RoofForm::steep, true)}; break;
        case Role::house: b.masses = {thatched(2, front, right, back, 2, RoofForm::steep, false)}; break;
        case Role::shop: b.masses = {thatched(2, front, right, back, 1, RoofForm::curved, true)}; break;
        case Role::workshop: b.masses = {thatched(2, front, right, back, 1, RoofForm::shed, true)}; break;
        case Role::large_house: b.masses = {thatched(2, front, right, back, 1, RoofForm::steep, true), thatched(2, front, 8, back, 2, RoofForm::steep, false)}; break;
        case Role::rich_house: b.masses = {thatched(2, front + 2, right, back, 2, RoofForm::curved, true), thatched(right - 6, front, right, back, 2, RoofForm::steep, false), thatched(2, front, 8, back, 1, RoofForm::steep, false)}; break;
        case Role::inn: b.masses = {thatched(2, front, right, back, 2, RoofForm::curved, true)}; break;
        case Role::hall:  // a long house whose ridge sweeps up over the entrance
            b.masses = {thatched(2, front, right, back, 1, RoofForm::steep, false), thatched(middle - 4, front, middle + 4, front + 6, 2, RoofForm::steep, false)};
            b.divide = false;
            b.door_u = middle;
            break;
    }
    b.raise();
    for (const Mass& m : b.masses) {
        b.finial(m, "bamboo_fence", 2);
    }
    b.furnish(role);
    // Under the house: a boat, crates, nets hung to dry, and reeds at the edge.
    for (int u = middle - 1; u <= middle + 2; ++u) {
        if (u % 4 != 2) {
            b.put_if_air(u, 1, back - 1, u == middle - 1 ? b.facing("spruce_stairs", Side::left, "half=bottom") : u == middle + 2 ? b.facing("spruce_stairs", Side::right, "half=bottom") : "spruce_slab[type=bottom]");
        }
    }
    b.put_if_air(4, 1, back - 1, "barrel[facing=up,open=false]");
    b.put_if_air(3, 1, back - 1, "composter[level=3]");
    for (int v = 1; v < front - deck; ++v) {
        for (const int u : {0, 1, W - 2, W - 1}) {
            if (b.rng().chance(0.45)) {
                b.plant(u, v, b.rng().of(std::array{"fern", "short_grass", "blue_orchid", "bamboo_sapling"}));
            }
        }
    }
    b.palm(1, 1, 7);
    if (b.is_yard(W - 2, 1)) {
        // A drying rack.
        for (int h = 1; h <= 2; ++h) {
            b.put_if_air(W - 2, h, 1, "bamboo_fence");
            b.put_if_air(W - 5, h, 1, "bamboo_fence");
        }
        for (int u = W - 5; u <= W - 2; ++u) {
            if (b.is_yard(u, 1)) {
                b.put_if_air(u, 3, 1, u % 2 == 0 ? "bamboo_slab[type=bottom]" : b.look.cloth + "_wool_slab[type=bottom]");
            }
        }
    }
    if (role == Role::shop) {
        b.stall(2, right, b.door_v() - 1);
    }
    b.lamp(0, 0, "bamboo_fence", 3);
    return b.finish();
}

// ---- Paper and wood ----

Built build_garden(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "garden look"));
    Look look;
    look.storey = 4;
    look.base = w.mix({{"stone", 2}, {"andesite", 2}, {"stone_bricks", 1}});
    look.base_stairs = "stone_brick_stairs";
    look.base_slab = "stone_brick_slab";
    look.low = look.high = rng.chance(0.65) ? w.mix({{"white_terracotta", 1}}) : w.mix({{"calcite", 1}});
    look.post = rng.of(std::array{"dark_oak_log", "stripped_dark_oak_log", "stripped_spruce_log", "stripped_mangrove_log"});
    look.beam = look.post;
    look.corner = Corner::post;
    look.framed = true;
    look.wood = "dark_oak";
    look.door = rng.of(std::array{"cherry", "birch", "dark_oak"});
    look.floor = rng.chance(0.5) ? "bamboo_planks" : "stripped_birch_wood[axis=x]";
    switch (rng.pick(0, 2)) {
        case 0: look.roof = {Mix(w.id("deepslate_tiles")), "deepslate_tile_stairs", "deepslate_tile_slab"}; break;
        case 1: look.roof = {Mix(w.id("dark_prismarine")), "dark_prismarine_stairs", "dark_prismarine_slab"}; break;
        default: look.roof = {Mix(w.id("polished_blackstone")), "polished_blackstone_stairs", "polished_blackstone_slab"}; break;
    }
    look.trim = {Mix(w.id("dark_oak_planks")), "dark_oak_stairs", "dark_oak_slab"};
    look.pane = Pane::screen;
    look.glass = "white_stained_glass_pane";
    look.ground = w.mix({{"moss_block", 3}, {"grass_block[snowy=false]", 4}});
    look.path = w.mix({{"stone", 2}, {"polished_andesite", 1}, {"gravel", 1}});
    look.cloth = rng.of(std::array{"red", "purple", "green", "light_gray"});
    look.low_seats = true;
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    b.raised = 1;
    b.porch = 1;
    const int front = std::clamp(D - 8, 3, 6);
    b.porch_u0 = 1, b.porch_u1 = right;
    b.porch_roof = false;
    const auto curved = [](int u0, int v0, int u1, int v1, int floors, bool ridge_u) { return Mass{u0, v0, u1, v1, floors, RoofForm::curved, ridge_u, -1, 1}; };
    switch (role) {
        case Role::hut: b.masses = {curved(1, front, right, back, 1, true)}; break;
        case Role::cottage: b.masses = {{1, front, right, back, 1, RoofForm::gable, true, -1, 1}}; break;
        case Role::house: b.masses = {curved(1, front, right, back, 1, true), curved(1, front, 8, back, 2, true)}; break;
        case Role::shop: b.masses = {curved(1, front, right, back, 1, true), curved(2, front + 1, right - 1, back, 2, true)}; break;
        case Role::workshop: b.masses = {{1, front, right, back, 1, RoofForm::shallow, true, -1, 1}}; break;
        case Role::large_house: b.masses = {curved(1, front + 1, right, back, 1, true), curved(right - 7, 3, right, back, 1, false), curved(2, front + 1, 9, back, 2, true)}; break;
        case Role::rich_house: b.masses = {curved(1, front + 1, right, back, 1, true), curved(middle - 5, front + 2, middle + 5, back - 1, 2, true), curved(middle - 3, front + 3, middle + 3, back - 2, 3, true)}; break;
        case Role::inn: b.masses = {curved(1, front, right, back, 2, true)}; break;
        case Role::hall:  // roofs one above the other, each smaller than the last
            b.masses = {curved(2, front, right - 1, back, 1, true), curved(4, front + 2, right - 3, back - 2, 2, true), curved(middle - 3, (front + back) / 2 - 3, middle + 3, (front + back) / 2 + 3, 4, true)};
            b.divide = false;
            break;
    }
    b.raise();
    if (role == Role::hall || role == Role::rich_house) {
        const Mass& top = b.masses.back();
        const int cu = (top.u0 + top.u1) / 2, cv = (top.v0 + top.v1) / 2, h = b.highest(cu, cv);
        for (int k = 1; k <= 3; ++k) {
            b.put(cu, h + k, cv, k < 3 ? "waxed_cut_copper" : "lightning_rod[facing=up,powered=false,waterlogged=false]");
        }
    }
    b.furnish(role);
    // The garden: raked white ground with rocks on one side, a small pond and a red tree on the other.
    const int left_end = b.door_u - 2, right_start = b.door_u + 2;
    for (int v = 1; v < b.door_v() - 1; ++v) {
        for (int u = 1; u < W - 1; ++u) {
            if (!b.is_yard(u, v)) {
                continue;
            }
            if (u < left_end && role != Role::shop) {
                b.put(u, 0, v, v % 2 == 0 ? "smooth_quartz" : "calcite");
            }
        }
    }
    if (role == Role::shop || role == Role::inn) {
        b.awning(b.door_u + 2, right - 1, b.floor_at(0) + 4, b.door_v(), b.look.cloth);
        b.stall(b.door_u + 2, right, 2);
    } else {
        b.put(2, 1, 2, "andesite");
        b.put(3, 1, 2, "stone_slab[type=bottom]");
        if (b.door_v() >= 6) {
            b.put(3, 1, 4, "mossy_cobblestone");
        }
        for (int v = 2; v < b.door_v() - 2; ++v) {
            for (int u = right_start + 1; u < W - 2; ++u) {
                if (b.is_yard(u, v) && b.is_yard(u + 1, v) && b.is_air(u, 1, v)) {
                    b.put(u, 0, v, "water[level=0]");
                    b.put(u, -1, v, "clay");
                    if ((u + v) % 3 == 0) {
                        b.put(u, 1, v, "lily_pad");
                    }
                }
            }
        }
    }
    b.tree(W - 2, 1, "dark_oak_log", b.rng().chance(0.5) ? "red_poplar_leaves" : "cherry_leaves", 4, 2.0);
    stone_lantern(b, 1, 1);
    b.fence("bamboo_fence", b.door_v() - 1);
    return b.finish();
}

// ---- New villages ----

Built build_eco(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "eco look"));
    Look look;
    look.storey = 4;
    look.base = w.mix({{"smooth_stone", 3}, {"light_gray_concrete", 1}});
    look.base_stairs = "andesite_stairs";
    look.base_slab = "smooth_stone_slab";
    look.paints = {w.mix({{"stripped_spruce_wood[axis=y]", 1}}), w.mix({{"white_concrete", 1}}), w.mix({{"stripped_oak_wood[axis=y]", 1}}), w.mix({{"packed_mud", 3}, {"mud_bricks", 1}}), w.mix({{"stripped_pale_oak_wood[axis=y]", 1}})};
    const int paint = rng.pick(0, 4), other = (paint + rng.pick(1, 4)) % 5;
    look.low = look.high = look.paints[static_cast<std::size_t>(paint)];
    look.post = rng.of(std::array{"stripped_oak_log", "dark_oak_planks", "gray_concrete"});
    look.corner = Corner::post;
    look.wood = "birch";
    look.door = rng.of(std::array{"birch", "pale_oak", "bamboo"});
    look.floor = "birch_planks";
    // Tilted roofs carry solar panels; flat ones are meadows.
    look.roof = {w.mix({{"blue_concrete", 1}}), "blue_concrete_stairs", "blue_concrete_slab"};
    look.trim = {Mix(w.id("moss_block")), "birch_stairs", "birch_slab"};
    look.pane = Pane::glazed;
    look.glass = "glass";
    look.ground = w.mix({{"grass_block[snowy=false]", 7}, {"moss_block", 2}});
    look.path = w.mix({{"smooth_stone", 2}, {"light_gray_concrete", 1}, {"gravel", 1}});
    look.cloth = rng.of(std::array{"green", "lime", "light_gray", "cyan"});
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const int front = std::clamp(D - 8, 1, 4);
    const auto meadow = [](int u0, int v0, int u1, int v1, int floors, int colour) { return Mass{u0, v0, u1, v1, floors, RoofForm::flat, true, colour, 0}; };
    const auto solar = [](int u0, int v0, int u1, int v1, int floors, int colour) { return Mass{u0, v0, u1, v1, floors, RoofForm::shed, true, colour, 1}; };
    switch (role) {
        case Role::hut: b.masses = {solar(1, front, right, back, 1, paint)}; break;
        case Role::cottage: b.masses = {meadow(1, front, right, back, 1, paint)}; break;
        case Role::house: b.masses = {solar(right - 6, front, right, back, 2, other), meadow(1, front + 1, right, back, 1, paint)}; break;
        case Role::shop: b.masses = {meadow(1, front, right, back, 1, paint), solar(1, front + 3, 7, back, 1, other)}; break;
        case Role::workshop: b.masses = {solar(1, front, right, back, 1, paint)}; break;
        case Role::large_house: b.masses = {solar(1, front + 2, right - 5, back, 2, other), meadow(1, front, right, back, 1, paint)}; break;
        case Role::rich_house: b.masses = {meadow(1, front + 2, middle + 1, back, 3, other), solar(1, front + 2, right, back, 2, paint), meadow(1, front, right, back, 1, paint)}; break;
        case Role::inn: b.masses = {solar(1, front + 3, right, back, 3, other), meadow(1, front, right, back, 1, paint)}; break;
        case Role::hall:  // one large turf dome lit through a glass front
            b.masses = {{1, front, right, back, 1, RoofForm::dome, true, paint, 0}};
            b.look.roof = {Mix(w.id("moss_block")), "mossy_cobblestone_stairs", "mossy_cobblestone_slab"};
            b.divide = false;
            break;
    }
    b.raise();
    static constexpr std::array kMeadow{"short_grass", "short_grass", "fern", "oxeye_daisy", "cornflower", "allium", "azalea"};
    for (const Mass& m : b.masses) {
        if (m.roof != RoofForm::flat) {
            continue;
        }
        for (const Mass& upper : b.masses) {
            if (upper.floors > m.floors && upper.v0 > m.v0 + 1) {
                b.upper_door(m.floors, (std::max(upper.u0, m.u0) + std::min(upper.u1, m.u1)) / 2, upper.v0);
            }
        }
        for (int v = m.v0 + 1; v < m.v1; ++v) {
            for (int u = m.u0 + 1; u < m.u1; ++u) {
                if (b.on_roof(u, v, m.floors) && b.rng().chance(0.4)) {
                    b.put(u, b.floor_at(m.floors) + 1, v, b.rng().of(kMeadow));
                }
            }
        }
    }
    b.furnish(role);
    // Raised beds, a rain barrel, a small glass house, a fruit tree.
    if (front >= 3) {
        for (int u = 1; u <= b.door_u - 3; ++u) {
            if (b.is_yard(u, 1)) {
                b.put_if_air(u, 1, 1, "composter[level=8]");
                b.put_if_air(u, 2, 1, u % 2 == 0 ? "potted_fern" : "potted_oxeye_daisy");
            }
        }
        b.tree(right, 1, "birch_log", "azalea_leaves", 3, 1.5);
    }
    if (b.is_yard(1, front - 1)) {
        b.put_if_air(1, 1, front - 1, "water_cauldron[level=3]");
    }
    static constexpr std::array kGarden{"short_grass", "oxeye_daisy", "fern", "azure_bluet"};
    for (int v = 0; v < front; ++v) {
        for (int u = 0; u < W; ++u) {
            if (b.rng().chance(0.3)) {
                b.plant(u, v, b.rng().of(kGarden));
            }
        }
    }
    if (role == Role::shop || role == Role::inn) {
        b.stall(b.door_u + 2, right, front - 1);
    }
    b.lamp(W - 1, 0, "polished_andesite_slab[type=double]", 2);
    return b.finish();
}

}  // namespace culture
