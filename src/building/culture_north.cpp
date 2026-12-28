// Log houses of the snow country, brick houses of the canals, stone houses of the hills, and farm towns of the prairie.
#include <algorithm>
#include <cmath>

#include "building/culture_kit.hpp"

namespace culture {

namespace {

RoofSet roof_of(World& w, std::string_view full, const std::string& name) { return {Mix(w.id(full)), name + "_stairs", name + "_slab"}; }

bool is_grand(Role role) { return role == Role::rich_house || role == Role::inn || role == Role::hall; }

// Low plants scattered over the open yard.
template <typename List>
void scatter(Builder& b, const List& plants, double share) {
    for (int v = 1; v < b.depth(); ++v) {
        for (int u = 1; u < b.width() - 1; ++u) {
            if (b.rng().chance(share)) {
                b.plant(u, v, b.rng().of(plants));
            }
        }
    }
}

}  // namespace

// ---- Snow country ----

Built build_log(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "log look"));
    Look look;
    look.storey = 5;
    look.base = w.mix({{"cobblestone", 4}, {"stone", 2}, {"andesite", 2}});
    look.base_stairs = "cobblestone_stairs";
    look.base_slab = "cobblestone_slab";
    look.log = rng.of(std::array{"spruce_log", "stripped_spruce_log", "dark_oak_log", "stripped_mangrove_log"});
    look.low = look.high = Mix(w.id("spruce_planks"));
    look.post = look.log;
    look.corner = Corner::crossed_logs;
    look.wood = "spruce";
    look.door = rng.of(std::array{"spruce", "mangrove", "dark_oak"});
    look.shutter = rng.of(std::array{"mangrove", "warped", "birch", ""});
    look.floor = "spruce_planks";
    look.roof = rng.chance(0.6) ? roof_of(w, "dark_oak_planks", "dark_oak") : roof_of(w, "deepslate_tiles", "deepslate_tile");
    // Carved and painted boards along the gables.
    look.trim = rng.of(std::array{0, 1, 2}) == 0 ? roof_of(w, "mangrove_planks", "mangrove") : rng.chance(0.5) ? roof_of(w, "birch_planks", "birch") : roof_of(w, "spruce_planks", "spruce");
    look.pane = Pane::pair;
    look.sill = "spruce_slab";
    look.flowers = 0.25;
    look.chimney = "cobblestone";
    look.chimney_top = "cobblestone_wall";
    look.ground = w.mix({{"snow_block", 8}, {"podzol[snowy=false]", 1}, {"coarse_dirt", 1}});
    look.path = w.mix({{"gravel", 2}, {"cobblestone", 2}, {"coarse_dirt", 1}});
    look.cloth = rng.of(std::array{"red", "blue", "green", "white"});
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2;
    const int front = std::clamp(D - 8, 1, 3);
    const int middle = W / 2;
    switch (role) {
        case Role::hut:
            b.masses = {{1, front, right, back, 1, RoofForm::steep, false}};
            b.look.shutter.clear();
            break;
        case Role::workshop:
            b.masses = {{1, front, right, back, 1, RoofForm::gable, true}};
            b.raised = D >= 12 ? 1 : 0;
            break;
        case Role::cottage:
            b.masses = {{1, front + 1, right, back, 1, RoofForm::steep, true}};
            b.porch = 1, b.porch_u0 = 1, b.porch_u1 = right, b.porch_roof = true;
            break;
        case Role::house:
        case Role::shop:
            b.masses = {{1, front, right, back, 2, RoofForm::steep, false}};
            break;
        case Role::large_house:
            b.masses = {{1, front + 2, right, back, 2, RoofForm::steep, true}, {1, front, std::max(6, middle - 1), back, 2, RoofForm::steep, false}};
            break;
        case Role::rich_house:
        case Role::inn:
            b.masses = {{1, front + 2, right, back, 2, RoofForm::steep, true}, {middle - 3, front, middle + 3, back, 3, RoofForm::steep, false}};
            b.door_u = middle;
            break;
        case Role::hall:  // a tall roof out of a wide one
            b.masses = {{1, front, right, back, 1, RoofForm::gable, false}, {middle - 4, front + 3, middle + 4, back - 2, 3, RoofForm::steep, false}};
            b.look.chimney.clear();
            b.divide = false;
            break;
    }
    b.raise();
    for (const Mass& m : b.masses) {
        b.finial(m, "spruce_fence", 2);
    }
    // A gallery under the front gable.
    if ((role == Role::house || role == Role::shop || role == Role::inn || role == Role::rich_house) && front >= 2) {
        const Mass& m = role == Role::inn || role == Role::rich_house ? b.masses[1] : b.masses[0];
        for (int s = 1; s < m.floors; ++s) {
            b.balcony(s, m.u0 + 1, m.u1 - 1, m.v0, b.trapdoor(b.look.shutter.empty() ? "birch" : b.look.shutter, Side::front, true, false));
        }
    }
    b.furnish(role);
    if (role == Role::workshop || role == Role::cottage || role == Role::large_house) {
        b.woodpile(1, 1, 3, 2, "spruce_log");
    }
    b.conifer(W - 2, 1, b.rng().pick(4, 6));
    b.lamp(0, 0, "spruce_fence", 3);
    if (role == Role::shop) {
        b.stall(1, right, front - 1);
    }
    if (is_grand(role)) {
        b.conifer(1, 1, 5);
        b.fence("spruce_fence", front);
    }
    return b.finish();
}

// ---- Canals ----

Built build_canal(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "canal look"));
    Look look;
    look.storey = 5;
    look.base = w.mix({{"polished_andesite", 3}, {"stone_bricks", 2}});
    look.base_stairs = "stone_brick_stairs";
    look.base_slab = "stone_brick_slab";
    look.paints = {w.mix({{"bricks", 5}, {"granite", 1}}), w.mix({{"bricks", 4}, {"terracotta", 1}}), w.mix({{"mud_bricks", 4}, {"packed_mud", 1}}),
                   w.mix({{"polished_granite", 2}, {"granite", 3}, {"bricks", 2}}), w.mix({{"deepslate_bricks", 5}, {"deepslate_tiles", 1}})};
    const int paint = rng.pick(0, 4), other = (paint + rng.pick(1, 4)) % 5;
    look.low = look.high = look.paints[static_cast<std::size_t>(paint)];
    look.post = "smooth_quartz";
    look.corner = Corner::quoins;
    look.wood = "dark_oak";
    look.door = rng.of(std::array{"dark_oak", "warped", "mangrove", "crimson"});
    look.shutter = rng.chance(0.4) ? rng.of(std::array{"warped", "crimson", "dark_oak"}) : "";
    look.floor = "dark_oak_planks";
    look.roof = rng.chance(0.5) ? roof_of(w, "bricks", "brick") : roof_of(w, "deepslate_tiles", "deepslate_tile");
    look.trim = roof_of(w, "smooth_quartz", "smooth_quartz");
    look.pane = Pane::arch;
    look.base_stairs = "smooth_quartz_stairs";
    look.sill = "smooth_quartz_slab";
    look.flowers = 0.5;
    look.ground = w.mix({{"bricks", 4}, {"granite", 1}, {"stone_bricks", 1}});
    look.path = look.base;
    look.cloth = rng.of(std::array{"blue", "green", "orange", "white"});
    look.chimney = "bricks";
    look.chimney_top = "brick_wall";
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const int front = std::clamp(D - 7, 2, 3);
    b.raised = 1;
    const auto house = [&](int u0, int u1, int v0, int floors, int colour) { b.masses.push_back({u0, v0, u1, back, floors, RoofForm::gable, false, colour, 0}); };
    switch (role) {
        case Role::hut: house(1, std::min(right, 8), front, 1, paint); break;
        case Role::cottage: house(1, std::min(right, 8), front, 2, paint); break;
        case Role::house: house(1, right, front, 3, paint); break;
        case Role::large_house: house(1, right, front, 3, paint); break;
        case Role::shop: house(1, right, front, 2, paint); break;
        case Role::workshop:
            house(1, right, front, 2, paint);
            b.look.shutter = "dark_oak";
            break;
        case Role::rich_house:
            house(1, middle, front, 3, paint);
            house(middle, right, front, 4, other);
            break;
        case Role::inn:
            house(1, middle, front, 3, paint);
            house(middle, right, front, 2, other);
            break;
        case Role::hall:
            b.masses = {{1, front, right, back, 2, RoofForm::hip, true, paint, 1}, {middle - 3, front, middle + 3, front + 7, 4, RoofForm::hip, true, paint, 0}};
            b.door_u = middle;
            break;
    }
    b.raise();
    if (role != Role::hall) {
        for (const Mass& m : b.masses) {
            // The gable wall stands above the roof, in steps, a curve, or a neck with shoulders.
            const int shape = b.rng().pick(0, 2), y = b.floor_at(m.floors);
            const double half = (m.u1 - m.u0) / 2.0;
            for (const int v : {m.v0, m.v1}) {
                for (int u = m.u0; u <= m.u1; ++u) {
                    const int in = std::min(u - m.u0, m.u1 - u);
                    const bool neck = in >= half - 1.6;
                    int top = 0;
                    switch (shape) {
                        case 0: top = 3 + in / 2 * 2 + (in % 2 == 0 ? 0 : 0) + 1; break;
                        case 1: top = 2 + static_cast<int>(std::lround((half + 2) * std::sin(std::min(1.0, (in + 0.6) / (half + 0.6)) * 1.5708))); break;
                        default: top = neck ? static_cast<int>(half) + 4 : 3 + in; break;
                    }
                    top = std::max(top, in + 2);
                    for (int h = 1; h <= top; ++h) {
                        b.put(u, y + h, v, b.look.paints[static_cast<std::size_t>(m.paint)]);
                    }
                    b.put(u, y + top + 1, v, "smooth_quartz_slab[type=bottom]");
                    if (in == 0) {
                        b.put(u, y + top + 1, v, "smooth_quartz");
                    }
                }
                const int crown = b.highest((m.u0 + m.u1) / 2, v);
                b.put((m.u0 + m.u1) / 2, crown, v, "chiseled_quartz_block");
                b.put((m.u0 + m.u1) / 2, crown + 1, v, "stone_brick_wall");
            }
            // The attic window, and the beam that hoists goods up to it.
            const int u = (m.u0 + m.u1) / 2;
            for (int h = 2; h <= 3; ++h) {
                b.put(u, y + h, m.v0, b.trapdoor("dark_oak", Side::front, false, false));
                b.put(u, y + h, m.v0, "gray_stained_glass");
            }
            b.put(u, y + 4, m.v0, "dark_oak_planks");
            b.put(u, y + 4, m.v0 - 1, b.lying("stripped_dark_oak_log", Side::back));
            b.put(u, y + 3, m.v0 - 1, "iron_chain[axis=y]");
            if (role == Role::workshop || b.rng().chance(0.4)) {
                b.put(u, y + 2, m.v0 - 1, "barrel[facing=up,open=false]");
            }
        }
    } else {
        // A clock and a lantern room on the tower.
        const int y = b.floor_at(3), v = front - 1;
        b.box(middle - 1, y + 1, v, middle + 1, y + 3, v, "smooth_quartz");
        b.put(middle, y + 2, v, "black_concrete");
    }
    b.furnish(role);
    for (const int u : {1, W - 2}) {
        b.plant(u, front - 1, "rose_bush[half=lower]");
        if (b.is_yard(u, front - 1) && b.get(u, 1, front - 1) != air) {
            b.put(u, 2, front - 1, "rose_bush[half=upper]");
        }
    }
    b.lamp(0, 0, "polished_deepslate_wall", 4);
    if (role == Role::shop || role == Role::inn) {
        b.awning(2, right - 1, b.floor_at(0) + 4, front, b.look.cloth);
        b.stall(1, right, front - 1);
    }
    return b.finish();
}

// ---- Hills ----

Built build_slate(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "slate look"));
    Look look;
    look.storey = 4;
    look.base = w.mix({{"cobblestone", 3}, {"andesite", 2}, {"stone", 1}});
    look.base_stairs = "stone_brick_stairs";
    look.base_slab = "stone_brick_slab";
    switch (rng.pick(0, 2)) {
        case 0: look.low = w.mix({{"stone_bricks", 3}, {"cobblestone", 3}, {"andesite", 3}, {"mossy_cobblestone", 1}}); break;
        case 1: look.low = w.mix({{"tuff_bricks", 4}, {"tuff", 2}, {"cobblestone", 1}, {"mossy_stone_bricks", 1}}); break;
        default: look.low = w.mix({{"smooth_sandstone", 4}, {"sandstone", 3}, {"cut_sandstone", 2}}); break;
    }
    look.high = look.low;
    look.post = "polished_andesite";
    look.corner = Corner::quoins;
    look.wood = "oak";
    look.door = rng.of(std::array{"oak", "spruce", "warped", "dark_oak"});
    look.floor = "oak_planks";
    look.roof = {w.mix({{"deepslate_tiles", 1}}), "deepslate_tile_stairs", "deepslate_tile_slab"};
    look.trim = roof_of(w, "cobbled_deepslate", "cobbled_deepslate");
    look.pane = Pane::pair;
    look.sill = "stone_brick_slab";
    look.flowers = 0.45;
    look.chimney = "stone_bricks";
    look.chimney_top = "stone_brick_wall";
    look.ground = w.mix({{"grass_block[snowy=false]", 9}, {"moss_block", 2}});
    look.path = w.mix({{"cobblestone", 2}, {"andesite", 2}, {"gravel", 1}, {"mossy_cobblestone", 1}});
    look.cloth = rng.of(std::array{"green", "red", "brown", "light_blue"});
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const int front = std::clamp(D - 8, 1, 4);
    const auto porch_at = [&](int u, int main_front) {
        // A little gabled porch room before the door.
        if (main_front >= 4) {
            b.masses.push_back({u - 2, main_front - 3, u + 2, main_front + 2, 1, RoofForm::gable, false, -1, main_front >= 5 ? 1 : 0});
            b.door_u = u;
        }
    };
    switch (role) {
        case Role::hut: b.masses = {{1, front, right, back, 1, RoofForm::gable, true}}; break;
        case Role::cottage:
            b.masses = {{1, front, right, back, 1, RoofForm::gable, true}};
            porch_at(middle, front);
            break;
        case Role::shop: b.masses = {{1, std::min(front, 3), right, back, 2, RoofForm::gable, false}}; break;
        case Role::house:
            b.masses = {{1, front, right, back, 2, RoofForm::gable, true}};
            porch_at(middle, front);
            break;
        case Role::workshop:
            b.masses = {{1, front + 1, right, back, 1, RoofForm::gable, true}};
            b.porch = 2, b.porch_u0 = 1, b.porch_u1 = right, b.porch_roof = true;
            break;
        case Role::large_house:
            b.masses = {{1, front + 1, right, back, 2, RoofForm::gable, true}, {right - 6, 1 + front / 2, right, back, 2, RoofForm::gable, false}};
            break;
        case Role::rich_house:
            b.masses = {{1, front + 2, right, back, 2, RoofForm::gable, true}, {1, 2, 7, back, 2, RoofForm::gable, false}, {right - 6, 2, right, back, 3, RoofForm::gable, false}};
            break;
        case Role::inn:
            b.masses = {{1, front, right, back, 2, RoofForm::gable, true}, {1, 2, 7, front + 5, 2, RoofForm::gable, false}};
            break;
        case Role::hall:
            b.masses = {{1, front + 1, right, back, 1, RoofForm::steep, false}, {middle - 3, 1, middle + 3, 7, 3, RoofForm::hip, false}};
            b.door_u = middle;
            b.look.pane = Pane::arch;
            b.divide = false;
            break;
    }
    b.raise();
    if (role == Role::hall) {
        // Battlements round the tower's foot of roof.
        b.finial(b.masses[1], "stone_brick_wall", 1);
    }
    b.furnish(role);
    // Drystone walls and a cottage garden.
    b.fence(b.rng().chance(0.5) ? "cobblestone_wall" : "mossy_cobblestone_wall", front - 1);
    static constexpr std::array kGarden{"oxeye_daisy", "allium", "fern", "short_grass", "lily_of_the_valley", "cornflower", "pink_tulip"};
    scatter(b, kGarden, 0.4);
    if (role != Role::shop && role != Role::workshop) {
        b.tree(right, 1, "oak_log", "oak_leaves", 3, 1.6);
    } else {
        b.stall(1, right, role == Role::shop ? b.door_v() - 1 : b.door_v() - 1);
    }
    b.lamp(0, 0, "cobblestone_wall", 3);
    return b.finish();
}

// ---- Prairie ----

Built build_prairie(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "prairie look"));
    Look look;
    look.storey = 5;
    look.base = w.mix({{"bricks", 2}, {"cobblestone", 1}});
    look.base_stairs = "oak_stairs";
    look.base_slab = "oak_slab";
    const bool barn = role == Role::workshop;
    if (barn) {
        look.low = w.mix({{"mangrove_planks", 5}, {"red_terracotta", 1}});
        look.post = "white_concrete";
    } else {
        switch (rng.pick(0, 4)) {
            case 0: look.low = w.mix({{"birch_planks", 1}}); break;
            case 1: look.low = w.mix({{"white_concrete", 3}, {"white_terracotta", 0.4}}); break;
            case 2: look.low = Mix(w.id("light_blue_terracotta")); break;
            case 3: look.low = Mix(w.id("yellow_terracotta")); break;
            default: look.low = Mix(w.id("oak_planks")); break;
        }
        look.post = look.low.main() == w.id("birch_planks") || look.low.main() == w.id("white_concrete") ? "stripped_oak_log" : "stripped_birch_log";
    }
    look.high = look.low;
    look.corner = Corner::post;
    look.wood = barn ? "birch" : "oak";
    look.door = rng.of(std::array{"oak", "birch", "mangrove"});
    look.shutter = barn ? "" : rng.of(std::array{"dark_oak", "warped", "mangrove", "spruce"});
    look.floor = "oak_planks";
    look.roof = barn ? roof_of(w, "spruce_planks", "spruce") : rng.chance(0.5) ? roof_of(w, "dark_oak_planks", "dark_oak") : roof_of(w, "gray_concrete", "polished_deepslate");
    if (!barn && look.roof.stairs == "polished_deepslate_stairs") {
        look.roof.full = Mix(w.id("polished_deepslate"));
    }
    look.trim = roof_of(w, "birch_planks", "birch");
    look.pane = Pane::pair;
    look.sill = "birch_slab";
    look.flowers = 0.2;
    look.chimney = barn ? "" : "bricks";
    look.chimney_top = "brick_wall";
    look.ground = w.mix({{"grass_block[snowy=false]", 8}, {"coarse_dirt", 1}});
    look.path = w.mix({{"dirt_path", 3}, {"coarse_dirt", 2}, {"gravel", 1}});
    look.cloth = rng.of(std::array{"red", "light_blue", "yellow", "white"});
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const int deck = D >= 13 ? 2 : 1;
    const int front = 2 + deck;
    const auto veranda = [&] {
        b.raised = 1, b.porch = deck, b.porch_u0 = 1, b.porch_u1 = right, b.porch_roof = true;
    };
    switch (role) {
        case Role::hut: b.masses = {{1, 2, right, back, 1, RoofForm::gable, true}}; break;
        case Role::cottage:
            b.masses = {{1, front, right, back, 1, RoofForm::gable, true}};
            veranda();
            break;
        case Role::house:
            b.masses = {{1, front, right, back, 2, RoofForm::gable, false}};
            veranda();
            break;
        case Role::large_house:
            b.masses = {{1, front, right, back, 2, RoofForm::gambrel, false}};
            veranda();
            break;
        case Role::rich_house:
            b.masses = {{1, front, right, back, 2, RoofForm::hip, true}, {right - 6, front, right, front + 6, 3, RoofForm::hip, true}};
            veranda();
            break;
        case Role::inn:
            b.masses = {{1, front, right, back, 2, RoofForm::shallow, true, -1, 0}};
            veranda();
            break;
        case Role::shop:
            b.masses = {{1, front, right, back, 1, RoofForm::gable, false, -1, 0}};
            veranda();
            break;
        case Role::workshop: b.masses = {{1, 2, right, back, 2, RoofForm::gambrel, false}}; break;
        case Role::hall:
            b.masses = {{1, front + 2, right, back, 1, RoofForm::steep, false}, {middle - 2, 3, middle + 2, 7, 3, RoofForm::steep, false, -1, 1}};
            b.raised = 1;
            b.door_u = middle;
            b.look.pane = Pane::tall;
            b.divide = false;
            break;
    }
    b.raise();
    if (role == Role::shop || role == Role::inn) {
        // The false front makes the shop look a floor taller from the street.
        const Mass& m = b.masses[0];
        const int y = b.floor_at(m.floors), top = role == Role::shop ? (m.u1 - m.u0) / 2 + 3 : 5;
        for (int u = m.u0; u <= m.u1; ++u) {
            const int in = std::min(u - m.u0, m.u1 - u), rise = in >= 2 ? top : top - 2;
            for (int h = 0; h <= rise; ++h) {
                b.put(u, y + h, m.v0, in == 0 ? Mix(w.id(b.pole(b.look.post))) : b.look.low);
            }
            b.put(u, y + rise + 1, m.v0, "birch_slab[type=bottom]");
            b.put_if_air(u, y + rise, m.v0 - 1, b.facing("birch_stairs", Side::back, "half=top"));
        }
        for (int u = m.u0 + 3; u <= m.u1 - 3; ++u) {
            b.put(u, y + 2, m.v0 - 1, b.trapdoor(b.look.shutter, Side::front, true, false));
        }
    }
    if (barn) {
        // White braces on the great doors, and a loft door with its hoist.
        const Mass& m = b.masses[0];
        for (int k = -3; k <= 3; ++k) {
            if (std::abs(k) > 1) {
                for (int h = 1; h <= 3; ++h) {
                    b.put(middle + k, h, m.v0, std::abs(k) == 2 && h == 2 ? "birch_planks" : "white_concrete");
                }
            }
        }
        const int y = b.floor_at(1);
        b.box(middle - 1, y + 1, m.v0, middle + 1, y + 3, m.v0, "white_concrete");
        b.put(middle, y + 1, m.v0, "birch_planks");
        b.put(middle, y + 2, m.v0, "birch_planks");
        b.put(middle, b.floor_at(2) + 3, m.v0 - 1, b.lying("stripped_oak_log", Side::back));
        b.put(middle, b.floor_at(2) + 2, m.v0 - 1, "iron_chain[axis=y]");
        b.put(1, 1, 1, "hay_block[axis=x]");
        b.put(2, 1, 1, "hay_block[axis=x]");
        b.put(1, 2, 1, "hay_block[axis=x]");
    }
    if (role == Role::hall) {
        const int y = b.floor_at(2);
        for (const int u : {middle - 2, middle + 2}) {
            b.put(u, y + 2, 5, "birch_fence");
            b.put(u, y + 3, 5, "birch_fence");
        }
    }
    b.furnish(role);
    if (!barn) {
        b.fence("birch_fence", front - 1);
        static constexpr std::array kGarden{"sunflower[half=lower]", "short_grass", "short_grass", "dandelion", "oxeye_daisy", "poppy"};
        for (int v = 1; v < D - 1; ++v) {
            for (int u = 0; u < W; ++u) {
                if (b.is_yard(u, v) && b.is_air(u, 1, v) && b.rng().chance(0.3)) {
                    const std::string plant = b.rng().of(kGarden);
                    b.plant(u, v, plant);
                    if (plant.starts_with("sunflower")) {
                        b.put_if_air(u, 2, v, "sunflower[half=upper]");
                    }
                }
            }
        }
        b.stall(role == Role::shop ? 1 : W, right, b.door_v() - 1);
    }
    b.lamp(W - 1, 0, "oak_fence", 3);
    return b.finish();
}

}  // namespace culture
