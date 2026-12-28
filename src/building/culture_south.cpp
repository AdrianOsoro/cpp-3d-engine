// White towns by the sea, mud-brick towns of the desert, and bright terraced towns on hillsides.
#include <algorithm>
#include <cmath>

#include "building/culture_kit.hpp"

namespace culture {

namespace {

// Pots, seats, washing and a leafy shade on a flat roof that people use.
void live_on_roof(Builder& b, const Mass& m, const std::string& leaves) {
    const int h = b.floor_at(m.floors) + 1;
    std::vector<std::pair<int, int>> open;
    for (int v = m.v0 + 1; v < m.v1; ++v) {
        for (int u = m.u0 + 1; u < m.u1; ++u) {
            if (b.on_roof(u, v, m.floors)) {
                open.emplace_back(u, v);
            }
        }
    }
    if (open.size() < 6) {
        return;
    }
    static constexpr std::array kPots{"potted_red_tulip", "potted_cactus", "potted_azalea_bush", "potted_pink_tulip", "decorated_pot[cracked=false,facing=north,waterlogged=false]"};
    int put = 0;
    for (const auto& [u, v] : open) {
        const bool edge = !b.on_roof(u - 1, v, m.floors) || !b.on_roof(u + 1, v, m.floors);
        if (edge && b.is_air(u, h, v) && b.rng().chance(0.22) && put < 5) {
            b.put(u, h, v, b.rng().of(kPots));
            ++put;
        }
    }
    if (m.u1 - m.u0 >= 6 && m.v1 - m.v0 >= 5) {
        const int u0 = m.u0 + 1, v0 = m.v1 - 3;
        if (b.on_roof(u0, v0, m.floors) && b.on_roof(u0 + 3, v0, m.floors) && b.on_roof(u0 + 3, v0 + 2, m.floors)) {
            b.pergola(u0, v0, u0 + 3, v0 + 2, h, leaves);
            b.put(u0 + 1, h, v0 + 2, b.facing(b.look.wood + "_stairs", Side::back, "half=bottom"));
            b.put(u0 + 2, h, v0 + 2, b.facing(b.look.wood + "_stairs", Side::back, "half=bottom"));
        }
    }
}

}  // namespace

// ---- White coast ----

Built build_coast(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "coast look"));
    const std::string blue = rng.of(std::array{"blue", "light_blue", "cyan"});
    Look look;
    look.storey = 4;
    look.base = w.mix({{"calcite", 2}, {"smooth_quartz", 1}, {"diorite", 1}});
    look.base_stairs = "smooth_quartz_stairs";
    look.base_slab = "smooth_quartz_slab";
    look.low = look.high = w.mix({{"white_concrete", 7}, {"calcite", 1}, {"smooth_quartz", 1}});
    look.post = "smooth_quartz";
    look.corner = Corner::plain;
    look.wood = "warped";
    look.door = "warped";
    look.shutter = "warped";
    look.floor = "smooth_sandstone";
    look.roof = {Mix(w.id(blue + "_concrete")), blue + "_concrete_stairs", blue + "_concrete_slab"};
    look.trim = {w.mix({{"smooth_quartz", 2}, {"calcite", 1}}), "smooth_quartz_stairs", "smooth_quartz_slab"};
    look.pane = Pane::pair;
    look.sill = "smooth_quartz_slab";
    look.flowers = 0.5;
    look.chimney = "calcite";
    look.chimney_top = "diorite_wall";
    look.ground = w.mix({{"smooth_sandstone", 3}, {"calcite", 2}, {"sandstone", 1}});
    look.path = w.mix({{"calcite", 2}, {"smooth_quartz", 1}, {"polished_diorite", 1}});
    look.cloth = blue;
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const int front = std::clamp(D - 8, 1, 3);
    const auto flat = [](int u0, int v0, int u1, int v1, int floors) { return Mass{u0, v0, u1, v1, floors, RoofForm::flat, true, -1, 0}; };
    switch (role) {
        case Role::hut: b.masses = {{1, front, right, back, 1, RoofForm::vault, false, -1, 0}}; break;
        case Role::cottage: b.masses = {flat(1, front, right, back, 1)}; break;
        case Role::house:
            b.masses = {flat(1, front, right, back, 1), flat(right - 6, front + 2, right, back, 2)};
            break;
        case Role::shop: b.masses = {flat(1, front, right, back, 1), {1, front + 3, 7, back, 2, RoofForm::vault, true, -1, 0}}; break;
        case Role::workshop: b.masses = {flat(1, front, right, back, 1), {1, front, 7, back, 1, RoofForm::vault, false, -1, 0}}; break;
        case Role::large_house:
            b.masses = {flat(1, front, right, back, 1), flat(1, front + 3, right - 4, back, 2), {right - 6, front, right, front + 6, 1, RoofForm::dome, true, -1, 0}};
            break;
        case Role::rich_house:
            b.masses = {flat(1, front, right, back, 1), flat(1, front + 4, right, back, 2), {middle - 3, back - 6, middle + 3, back, 3, RoofForm::dome, true, -1, 0}};
            break;
        case Role::inn:
            b.masses = {flat(1, front, right, back, 1), flat(1, front + 3, right, back, 2), flat(1, front + 5, 8, back, 3)};
            break;
        case Role::hall:  // a chapel-like meeting house: one great dome between low vaults, and a bell wall
            b.masses = {flat(1, front, right, back, 1), {middle - 5, back - 10, middle + 5, back, 2, RoofForm::dome, true, -1, 0}};
            b.look.pane = Pane::arch;
            b.divide = false;
            break;
    }
    b.raise();
    // Every flat roof is a terrace, with a way up from outside or a door from the floor above.
    for (const Mass& m : b.masses) {
        if (m.roof != RoofForm::flat) {
            continue;
        }
        bool way = false;
        for (const Mass& upper : b.masses) {
            if (upper.floors > m.floors && upper.v0 > m.v0 + 1) {
                b.upper_door(m.floors, (std::max(upper.u0, m.u0) + std::min(upper.u1, m.u1)) / 2, upper.v0);
                way = true;
            }
        }
        way = way || b.roof_ladder(m);
        live_on_roof(b, m, "flowering_azalea_leaves");
    }
    if (role == Role::hall) {
        const int y = b.floor_at(1) + 1;
        for (int u = middle - 2; u <= middle + 2; ++u) {
            for (int h = 0; h <= 5 - std::abs(u - middle) / 2; ++h) {
                b.put(u, y + h, front, u == middle && h >= 2 && h <= 3 ? Mix(air) : b.look.low);
            }
        }
        b.put(middle, y + 3, front, "bell[attachment=ceiling,facing=north,powered=false]");
    }
    b.furnish(role);
    // Bougainvillea climbing beside the door, jars, and a low white wall.
    const int stem = b.door_u - 2;
    if (b.is_yard(stem, front - 1) && b.is_air(stem, 1, front - 1)) {
        const int top = b.floor_at(1) + 1;
        for (int h = 1; h <= top; ++h) {
            for (int side = -2; side <= 2; ++side) {
                const double reach = h < 3 ? 0.5 : h == 3 ? 1.2 : 2.4;
                if (std::abs(side) <= reach && (side == 0 || b.rng().chance(0.75))) {
                    b.put_if_air(stem + side, h, front - 1, h < 3 ? "mangrove_fence" : b.rng().chance(0.7) ? "cherry_leaves[persistent=true]" : "flowering_azalea_leaves[persistent=true]");
                }
            }
        }
    }
    if (b.is_yard(right, front - 1)) {
        b.put_if_air(right, 1, front - 1, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
    }
    if (role == Role::shop || role == Role::inn) {
        b.awning(b.door_u + 2, right, 4, front, blue);
        b.stall(1, right, front - 1);
    }
    if (front >= 3) {
        b.fence("diorite_wall", front - 2);
    }
    b.lamp(W - 1, 0, "diorite_wall", 3);
    return b.finish();
}

// ---- Desert ----

Built build_desert(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "desert look"));
    Look look;
    look.storey = 4;
    look.base = w.mix({{"mud_bricks", 3}, {"packed_mud", 2}, {"smooth_sandstone", 1}});
    look.base_stairs = "mud_brick_stairs";
    look.base_slab = "mud_brick_slab";
    switch (rng.pick(0, 2)) {
        case 0: look.low = w.mix({{"packed_mud", 5}, {"mud_bricks", 3}, {"terracotta", 1}}); break;
        case 1: look.low = w.mix({{"smooth_sandstone", 5}, {"sandstone", 2}, {"cut_sandstone", 1}}); break;
        default: look.low = w.mix({{"white_terracotta", 6}, {"calcite", 1}}); break;
    }
    look.high = look.low;
    look.post = "cut_sandstone";
    look.corner = Corner::plain;
    look.wood = "acacia";
    look.door = rng.of(std::array{"acacia", "jungle", "warped"});
    look.floor = "smooth_sandstone";
    look.roof = {Mix(w.id("smooth_sandstone")), "smooth_sandstone_stairs", "smooth_sandstone_slab"};
    look.trim = {w.mix({{"packed_mud", 3}, {"mud_bricks", 2}}), "mud_brick_stairs", "mud_brick_slab"};
    look.pane = Pane::lattice;
    look.glass = "dark_oak_fence";
    look.ground = w.mix({{"smooth_sandstone", 2}, {"sandstone", 2}, {"packed_mud", 2}, {"coarse_dirt", 1}});
    look.path = w.mix({{"cut_sandstone", 2}, {"smooth_sandstone", 2}, {"packed_mud", 1}});
    look.cloth = rng.of(std::array{"orange", "red", "cyan", "purple"});
    look.low_seats = true;
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const auto flat = [](int u0, int v0, int u1, int v1, int floors) { return Mass{u0, v0, u1, v1, floors, RoofForm::flat, true, -1, 0}; };
    // The house lies round a walled court that opens on to the lane.
    const bool court = D >= 13 && role != Role::hut && role != Role::shop && role != Role::hall;
    const int front = court ? std::min(6, D - 8) : std::clamp(D - 8, 1, 3);
    switch (role) {
        case Role::hut: b.masses = {{1, front, right, back, 1, RoofForm::dome, true, -1, 0}}; break;
        case Role::cottage: b.masses = {flat(1, front, right, back, 1)}; break;
        case Role::house: b.masses = {flat(1, front, right, back, 1), flat(1, front, 7, back, 2)}; break;
        case Role::shop: b.masses = {flat(1, front, right, back, 1)}; break;
        case Role::workshop: b.masses = {flat(1, front, right, back, 1), {right - 5, front, right, front + 5, 1, RoofForm::dome, true, -1, 0}}; break;
        case Role::large_house: b.masses = {flat(1, front, right, back, 2), flat(1, 1, 5, back, 1)}; break;
        case Role::rich_house:
            b.masses = {flat(1, front, right, back, 2), flat(1, 1, 5, back, 2), flat(right - 4, 1, right, back, 1)};
            break;
        case Role::inn: b.masses = {flat(1, front, right, back, 2), flat(right - 5, 1, right, back, 2)}; break;
        case Role::hall:  // a gathering house: dome over a square hall, with a slim tower
            b.masses = {flat(1, front, right, back, 1), {middle - 5, back - 10, middle + 5, back, 2, RoofForm::dome, true, -1, 0}};
            b.divide = false;
            break;
    }
    if (court) {
        const int left_wing = role == Role::large_house || role == Role::rich_house ? 5 : 1, right_wing = role == Role::rich_house ? right - 4 : role == Role::inn ? right - 5 : right;
        b.door_u = (left_wing + right_wing) / 2;
    }
    b.raise();
    // The ends of the roof beams show in a row under every parapet.
    for (int s = 0; s < b.tallest(); ++s) {
        const int h = b.floor_at(s) + 3;
        for (int v = 0; v < D; ++v) {
            for (int u = 0; u < W; ++u) {
                for (const Side side : {Side::front, Side::left, Side::right}) {
                    const int iu = u - du(side), iv = v - dv(side);
                    if (!b.in_plan(u, v, s) && b.is_wall(iu, iv, s) && !b.in_plan(iu, iv, s + 1) && (u + v) % 2 == 0 && b.is_air(u, h, v) && !(s == 0 && b.keeps_clear(u, v)) &&
                        !w.state(b.get(iu, h, iv)).contains("fence")) {
                        b.put(u, h, v, b.lying("stripped_jungle_log", side));
                    }
                }
            }
        }
    }
    for (const Mass& m : b.masses) {
        if (m.roof == RoofForm::flat) {
            b.roof_ladder(m);
            live_on_roof(b, m, "acacia_leaves");
            // Merlons on the corners.
            for (const int u : {m.u0, m.u1}) {
                for (const int v : {m.v0, m.v1}) {
                    if (!b.in_plan(u, v, m.floors) && b.is_wall(u, v, m.floors - 1) && !b.is_air(u, b.floor_at(m.floors) + 1, v)) {
                        b.put_if_air(u, b.floor_at(m.floors) + 2, v, "mud_brick_wall");
                    }
                }
            }
        }
    }
    if (role != Role::hut && role != Role::cottage && role != Role::shop) {
        // A wind tower: slots on each side catch the breeze high above the roofs.
        const bool prayerless_tower = role == Role::hall;
        const int size = 3, u0 = right - size + 1, v0 = back - size + 1, bottom = b.floor_at(role == Role::hall || role == Role::house || role == Role::workshop ? 1 : b.masses[0].floors), rise = prayerless_tower ? 12 : 8;
        for (int h = bottom; h <= bottom + rise; ++h) {
            for (int v = v0; v < v0 + size; ++v) {
                for (int u = u0; u < u0 + size; ++u) {
                    const bool corner = (u == u0 || u == u0 + size - 1) && (v == v0 || v == v0 + size - 1);
                    const bool slot = !corner && h > bottom + rise - 5 && h < bottom + rise - 1;
                    const bool core = u == u0 + 1 && v == v0 + 1;
                    b.put(u, h, v, slot && !core ? Mix(w.id("dark_oak_fence")) : core && slot ? Mix(w.id("black_terracotta")) : b.look.low);
                }
            }
        }
        for (int v = v0; v < v0 + size; ++v) {
            for (int u = u0; u < u0 + size; ++u) {
                b.put(u, bottom + rise + 1, v, "smooth_sandstone_slab[type=bottom]");
            }
        }
    }
    b.furnish(role);
    if (court) {
        for (int u = 1; u <= right; ++u) {
            for (int h = 1; h <= 3; ++h) {
                if (!b.in_plan(u, 1, 0) && std::abs(u - b.door_u) > 1) {
                    b.put_if_air(u, h, 1, h == 3 && u % 2 == 0 ? "mud_brick_wall" : "mud_bricks");
                }
            }
        }
        for (int v = 1; v < front; ++v) {
            for (const int u : {1, right}) {
                for (int h = 1; h <= 2; ++h) {
                    if (!b.in_plan(u, v, 0)) {
                        b.put_if_air(u, h, v, "mud_bricks");
                    }
                }
            }
        }
        // An arch over the way in, shade cloths, a palm and a water jar.
        for (int k = -2; k <= 2; ++k) {
            b.put(b.door_u + k, 4, 1, std::abs(k) == 2 ? "cut_sandstone" : "smooth_sandstone");
            b.put(b.door_u + k, 5, 1, "smooth_sandstone_slab[type=bottom]");
            if (std::abs(k) == 2) {
                b.put(b.door_u + k, 3, 1, "cut_sandstone");
            }
        }
        b.awning(b.door_u + 2, right - (role == Role::rich_house ? 5 : role == Role::inn ? 6 : 1), 4, front, b.look.cloth);
        b.palm(b.door_u - 3, 3, 6);
        for (int u = 2; u < right; ++u) {
            if (b.is_yard(u, front - 1) && b.is_air(u, 1, front - 1) && u % 3 == 0) {
                b.put(u, 1, front - 1, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
            }
        }
    } else {
        b.palm(1, 0, 6);
        if (role == Role::shop) {
            b.awning(1, right, 4, front, b.look.cloth);
            b.stall(1, right, front - 1);
        }
    }
    b.lamp(W - 1, 0, "mud_brick_wall", 3);
    return b.finish();
}

// ---- Bright hillside ----

Built build_hillside(World& w, const Lot& lot, Role role, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "hillside look"));
    Look look;
    look.storey = 4;
    look.base = w.mix({{"stone_bricks", 2}, {"andesite", 2}, {"cobblestone", 1}});
    look.base_stairs = "stone_brick_stairs";
    look.base_slab = "stone_brick_slab";
    static constexpr std::array kPlaster{"yellow_concrete", "pink_concrete", "light_blue_concrete", "orange_terracotta", "lime_terracotta", "white_concrete", "magenta_terracotta", "cyan_terracotta", "red_terracotta", "yellow_terracotta", "light_blue_terracotta", "pink_terracotta"};
    // Three colours that differ, one for each part.
    const int first = rng.pick(0, 11), step = rng.of(std::array{1, 5, 7});
    for (int i = 0; i < 3; ++i) {
        look.paints.push_back(Mix(w.id(kPlaster[static_cast<std::size_t>((first + i * step) % 12)])));
    }
    look.low = look.high = look.paints[0];
    look.post = "white_concrete";
    look.corner = Corner::post;
    look.wood = rng.of(std::array{"oak", "acacia", "mangrove"});
    look.door = rng.of(std::array{"mangrove", "warped", "oak", "crimson", "cherry"});
    look.shutter = rng.of(std::array{"warped", "mangrove", "cherry", "oak"});
    look.floor = "terracotta";
    look.roof = {Mix(w.id("bricks")), "brick_stairs", "brick_slab"};
    look.trim = {w.mix({{"terracotta", 2}, {"orange_terracotta", 1}}), "brick_stairs", "brick_slab"};
    look.pane = Pane::pair;
    look.sill = "smooth_quartz_slab";
    look.flowers = 0.8;
    look.ground = w.mix({{"stone_bricks", 2}, {"cobblestone", 2}, {"andesite", 1}, {"terracotta", 1}});
    look.path = w.mix({{"terracotta", 2}, {"bricks", 1}, {"granite", 1}});
    look.cloth = rng.of(std::array{"yellow", "pink", "light_blue", "lime"});
    Builder b(w, lot, look, seed);
    const int W = b.width(), D = b.depth(), right = W - 2, back = D - 2, middle = W / 2;
    const int front = std::clamp(D - 9, 1, 2);
    const auto flat = [](int u0, int v0, int u1, int v1, int floors, int paint) { return Mass{u0, v0, u1, v1, floors, RoofForm::flat, true, paint, 0}; };
    const auto tiled = [](int u0, int v0, int u1, int v1, int floors, int paint) { return Mass{u0, v0, u1, v1, floors, RoofForm::shallow, true, paint, 0}; };
    const int mid = front + 3;
    // Upper parts come first, so that they show their own colour above the lower ones.
    switch (role) {
        case Role::hut: b.masses = {tiled(1, front, right, back, 1, 0)}; break;
        case Role::cottage: b.masses = {tiled(1, mid, right, back, 2, 1), flat(1, front, right, back, 1, 0)}; break;
        case Role::house: b.masses = {flat(1, mid, right, back, 2, 1), flat(1, front, right, back, 1, 0)}; break;
        case Role::shop: b.masses = {tiled(1, mid, 7, back, 2, 1), flat(1, front, right, back, 1, 0)}; break;
        case Role::workshop: b.masses = {{1, front, right, back, 1, RoofForm::shed, true, 0, 0}}; break;
        case Role::large_house: b.masses = {tiled(1, mid + 3, right, back, 3, 2), flat(1, mid, right, back, 2, 1), flat(1, front, right, back, 1, 0)}; break;
        case Role::rich_house: b.masses = {tiled(right - 8, mid + 3, right, back, 4, 2), flat(1, mid + 3, right, back, 3, 0), flat(1, mid, right, back, 2, 1), flat(1, front, right, back, 1, 0)}; break;
        case Role::inn: b.masses = {tiled(1, mid, right, back, 3, 1), flat(1, front, right, back, 1, 0)}; break;
        case Role::hall:
            b.masses = {{middle - 4, front, middle + 4, front + 6, 3, RoofForm::hip, true, 1, 0}, {1, front, right, back, 1, RoofForm::gable, false, 0, 0}};
            b.look.pane = Pane::arch;
            b.divide = false;
            b.door_u = middle;
            break;
    }
    b.raise();
    for (const Mass& m : b.masses) {
        if (m.roof != RoofForm::flat) {
            continue;
        }
        for (const Mass& upper : b.masses) {
            if (upper.floors > m.floors && upper.v0 > m.v0 + 1 && upper.v0 <= m.v0 + 4) {
                b.upper_door(m.floors, (std::max(upper.u0, m.u0) + std::min(upper.u1, m.u1)) / 2, upper.v0);
            }
        }
        live_on_roof(b, m, b.rng().chance(0.5) ? "flowering_azalea_leaves" : "oak_leaves");
        // Boxes of flowers along the terrace's edge.
        for (int u = m.u0; u <= m.u1; ++u) {
            if (!b.in_plan(u, m.v0, m.floors)) {
                b.put_if_air(u, b.floor_at(m.floors) + 2, m.v0, u % 2 == 0 ? "potted_pink_tulip" : "potted_fern");
            }
        }
    }
    if (role == Role::inn || role == Role::rich_house) {
        const Mass& top = b.masses[0];
        for (int s = 2; s < top.floors; ++s) {
            b.balcony(s, top.u0 + 2, top.u1 - 2, top.v0, "iron_bars");
        }
    }
    b.furnish(role);
    if (role == Role::shop || role == Role::inn) {
        b.awning(b.door_u + 2, right, 4, front, b.look.cloth);
        b.awning(1, b.door_u - 2, 4, front, b.look.cloth);
        b.stall(1, right, front - 1);
    }
    for (int u = 1; u <= right; ++u) {
        if (b.is_yard(u, front - 1) && b.is_air(u, 1, front - 1) && b.rng().chance(0.3)) {
            b.put(u, 1, front - 1, b.rng().chance(0.5) ? "potted_flowering_azalea_bush" : "decorated_pot[cracked=false,facing=north,waterlogged=false]");
        }
    }
    b.lamp(0, 0, "iron_bars", 4);
    return b.finish();
}

}  // namespace culture
