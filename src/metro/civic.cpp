// Public buildings: school, hospital, fire and police stations, library with museum, and places of worship.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "metro/places.hpp"
#include "metro/rooms.hpp"

namespace metro {

namespace {

// A room fitted out by kind, whichever side of its corridor it lies on.
void fit(const Kit& kit, const Room& room, RoomKind kind, std::uint64_t seed) {
    const Kit inside = kit.raised(room.h).part(room.u0, room.v0, room.u1, room.v1, room.at_front ? 2 : 0);
    fit_room(inside, kind, room.at_front ? room.u1 - room.door_u : room.door_u - room.u0, hash_at(seed, room.u0, room.floor, room.v0));
}

// Letters standing on a roof's front parapet, held by the rail behind them.
void roof_sign(const Kit& kit, int middle, int h, int v, std::string_view words, std::string_view paint) {
    const int u = middle - Kit::text_width(words) / 2;
    kit.text(u, h, v, words, paint);
    for (int i = 0; i < Kit::text_width(words); ++i) {
        kit.put(u + i, h - 1, v, "smooth_stone");
        if (i % 4 == 1) {
            kit.box(u + i, h, v + 1, u + i, h + 4, v + 1, "iron_bars");
        }
    }
}

}  // namespace

void build_school(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.lawn);
    // The bus bay runs along the street, with a way in and out at its ends.
    kit.box(4, 0, 0, width - 5, 0, 3, looks.asphalt);
    drive_in(kit, looks, 4, 7);
    drive_in(kit, looks, width - 8, width - 5);
    for (int u = 8; u < width - 8; ++u) {
        kit.put(u, 0, 3, u % 2 == 0 ? "yellow_concrete" : "white_concrete");
    }
    kit.box(0, 0, 4, width - 1, 0, 4, looks.pavement);
    kit.box(middle - 2, 0, 4, middle + 2, 0, 8, looks.pavement);
    for (int u = 0; u < width; ++u) {
        if (std::abs(u - middle) > 2) {
            kit.put(u, 1, 5, u % 6 == 0 ? "stone_brick_wall" : "iron_bars");
        }
    }
    for (const int side : {-3, 3}) {
        kit.box(middle + side, 1, 5, middle + side, 3, 5, "bricks");
        kit.put(middle + side, 4, 5, "sea_lantern");
    }
    const Shell& shell = looks.civic[seed % looks.civic.size()];
    const Wing wing{2, 9, width - 3, 28, {5, 5}, 9, 7};
    const int top = corridor_building(kit, wing, shell, "school", [&](const Room& room) {
        RoomKind kind = RoomKind::classroom;
        if (room.floor == 0 && !room.at_front) {
            kind = room.index % 2 == 0 ? RoomKind::canteen : RoomKind::gym;
        } else if (room.index % 4 == 1) {
            kind = room.floor == 0 ? RoomKind::office : RoomKind::science;
        } else if (room.floor == 1 && room.index == 3) {
            kind = RoomKind::bookcases;
        }
        fit(kit, room, kind, seed);
    });
    roof_sign(kit, middle, top + 3, 9, "SCHOOL", "yellow_concrete");
    // A little clock tower beside the sign.
    const int cu = 5;
    kit.box(cu - 2, top + 1, 14, cu + 2, top + 8, 18, shell.wall);
    kit.clear(cu - 1, top + 6, 15, cu + 1, top + 8, 17);
    for (const int u : {cu - 1, cu, cu + 1}) {
        kit.clear(u, top + 7, 14, u, top + 8, 14);
        kit.clear(u, top + 7, 18, u, top + 8, 18);
    }
    kit.put(cu, top + 5, 13, "white_glazed_terracotta[facing=north]");
    kit.box(cu - 2, top + 9, 14, cu + 2, top + 9, 18, "smooth_stone");
    kit.put(cu, top + 8, 16, kit.facing("bell", Side::front, "attachment=ceiling,powered=false"));
    for (int i = 0; i < 3; ++i) {
        kit.ring(cu - 2 + i, top + 10 + i, 14 + i, cu + 2 - i, top + 10 + i, 18 - i, i == 2 ? "waxed_oxidized_copper" : "waxed_oxidized_cut_copper");
    }

    roof_plant(kit, wing.u0, wing.v0 + 1, wing.u1, wing.v1, top, seed);

    // Behind: a sports court and a playground, reached round the side and through the garden gate.
    const int back = 31;
    sports_court(kit, 2, back, middle - 3, depth - 3, Sport::basketball);
    playground(kit, middle + 2, back, width - 3, depth - 3);
    for (int v = 6; v < depth; ++v) {
        kit.put(0, 1, v, v % 6 == 0 ? "stone_brick_wall" : "iron_bars");
        kit.put(width - 1, 1, v, v % 6 == 0 ? "stone_brick_wall" : "iron_bars");
    }
    for (int u = 0; u < width; ++u) {
        kit.put(u, 1, depth - 1, std::abs(u - middle) < 2 ? "air" : u % 6 == 0 ? "stone_brick_wall" : "iron_bars");
    }
    kit.box(middle - 1, 0, back - 1, middle, 0, depth - 1, looks.pavement);
    kit.tree(8, 7, Tree::cherry, seed);
    kit.tree(width - 9, 7, Tree::oak, seed + 1);
    kit.spot("school playground", middle + 2, 0, back + 1);
    kit.spot("school bus bay", middle, 0, 4);
}

void build_hospital(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.lawn);
    kit.box(1, 0, 0, width - 2, 0, 11, looks.asphalt);
    kit.box(1, 0, 11, width - 2, 0, 13, looks.pavement);
    kit.box(middle - 1, 0, 0, middle + 1, 0, 13, looks.pavement);
    drive_in(kit, looks, 4, 13);
    drive_in(kit, looks, width - 12, width - 5);
    Shell shell = looks.civic[0];
    shell.wall = kit.world().mix({{"white_concrete", 6}, {"smooth_quartz", 1}});
    shell.base = "light_gray_concrete";
    shell.glass = "light_blue_stained_glass";
    shell.pier = shell.band = "white_concrete";
    shell.trim = "smooth_quartz";
    shell.bay = 4;
    const Wing wing{3, 14, width - 4, 33, {5, 4, 4, 4, 4}, 8, 7};
    const int top = corridor_building(kit, wing, shell, "hospital", [&](const Room& room) {
        static constexpr std::array kGround{RoomKind::waiting, RoomKind::surgery, RoomKind::office, RoomKind::canteen, RoomKind::pharmacy, RoomKind::waiting};
        const RoomKind kind = room.floor == 0 ? kGround[static_cast<std::size_t>(room.index + (room.at_front ? 0 : 3)) % kGround.size()]
                              : room.floor == 1 && !room.at_front ? RoomKind::surgery
                              : room.index % 5 == 4               ? RoomKind::lounge
                                                                  : RoomKind::ward;
        fit(kit, room, kind, seed);
    });
    // Ambulances wait under a canopy beside the entrance.
    kit.box(3, 5, 4, 14, 5, 13, "white_concrete");
    kit.box(3, 6, 4, 14, 6, 4, "red_concrete");
    kit.ring(3, 5, 4, 14, 5, 13, "red_concrete");
    for (const int u : {3, 14}) {
        kit.box(u, 1, 4, u, 4, 4, "iron_block");
        kit.box(u, 1, 11, u, 4, 11, "iron_block");
    }
    for (const int u : {6, 11}) {
        kit.put(u, 5, 8, "sea_lantern");
        kit.box(u - 2, 0, 11, u + 1, 0, 11, "red_concrete");
    }
    for (int v = 4; v <= 10; ++v) {
        kit.put(8, 0, v, "white_concrete");
    }
    // A red cross that can be seen from across the town.
    const int cu = middle, cross = top - 7;
    kit.box(cu - 4, cross - 1, 12, cu + 4, cross + 7, 12, "white_concrete");
    kit.box(cu - 1, cross, 11, cu + 1, cross + 6, 11, "red_concrete");
    kit.box(cu - 3, cross + 2, 11, cu + 3, cross + 4, 11, "red_concrete");
    kit.box(cu - 4, cross - 1, 13, cu + 4, cross + 7, 13, "white_concrete");
    roof_sign(kit, middle, top + 3, 14, "HOSPITAL", "red_concrete");
    // The landing pad.
    const int pu = 10, pv = 25;
    for (int v = -6; v <= 6; ++v) {
        for (int u = -6; u <= 6; ++u) {
            const double far = std::hypot(u, v);
            if (far < 6.5 && pu + u > 3) {
                const bool letter = (std::abs(u) == 2 && std::abs(v) <= 3) || (v == 0 && std::abs(u) < 2);
                kit.put(pu + u, top, pv + v, far > 5.5 ? "yellow_concrete" : letter ? "white_concrete" : "red_concrete");
                kit.clear(pu + u, top + 1, pv + v, pu + u, top + 2, pv + v);
            }
        }
    }
    kit.spot("hospital helipad", pu, top, pv);
    air_conditioning(kit, width - 9, top, 28);
    air_conditioning(kit, width - 14, top, 30);
    // A quiet garden for the patients.
    kit.box(middle - 1, 0, 35, middle + 1, 0, depth - 2, "dirt_path");
    kit.box(4, 0, 37, width - 5, 0, 38, "dirt_path");
    for (int u = 5; u < width - 4; u += 8) {
        kit.tree(u, depth - 3, u % 16 == 5 ? Tree::cherry : Tree::birch, hash_at(seed, u, 0, 0));
        kit.bench(u + 3, 1, 36, Side::front);
    }
    for (int u = 2; u < width - 2; ++u) {
        kit.furnish(u, 1, depth - 1, "azalea_leaves[persistent=true]");
    }
    kit.spot("hospital garden", middle, 0, 37);
}

namespace {

void fire_station(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width();
    kit.box(0, 0, 0, width - 1, 0, 7, looks.asphalt);
    drive_in(kit, looks, 3, 23);
    Shell shell = looks.civic[1];
    shell.wall = kit.world().mix({{"red_concrete", 5}, {"red_terracotta", 1}});
    shell.pier = "white_concrete";
    shell.band = "white_concrete";
    shell.bay = 7;
    shell.sill = 4;
    shell.floor = "polished_andesite";
    constexpr int kFront = 8, kBack = 19, kHall = 8;
    storey(kit, 2, kFront, 24, kBack, 0, kHall, shell);
    flat_roof(kit, 2, kFront, 24, kBack, kHall, shell);
    for (int n = 0; n < 3; ++n) {
        const int u = 4 + n * 7;
        kit.clear(u, 1, kFront - 1, u + 4, 5, kFront);
        kit.box(u, 6, kFront, u + 4, 6, kFront, "light_gray_concrete");  // the door, rolled up
        kit.box(u - 1, 1, kFront - 1, u - 1, 6, kFront - 1, "white_concrete");
        kit.box(u + 5, 1, kFront - 1, u + 5, 6, kFront - 1, "white_concrete");
        for (int v = 0; v < kFront; ++v) {
            kit.put(u - 1, 0, v, "yellow_concrete");
            kit.put(u + 5, 0, v, "yellow_concrete");
        }
        kit.box(u, 0, kFront, u + 4, 0, kFront, "polished_andesite");
    }
    // Coats and hoses along the back wall.
    for (int u = 3; u < 24; ++u) {
        if (u % 7 == 3) {
            kit.box(u, 1, kBack - 1, u, 2, kBack - 1, "red_wool");
        }
    }
    roof_sign(kit, 13, kHall + 3, kFront, "FIRE", "white_concrete");
    kit.spot("fire engine hall", 13, 0, 17);

    // Crew quarters: watch room and kitchen below, beds above.
    shell.bay = 4;
    shell.sill = 1;
    const int u0 = 25, u1 = width - 2;
    const std::array rises{5, 4};
    storey(kit, u0, kFront, u1, kBack, 0, rises[0], shell);
    storey(kit, u0, kFront, u1, kBack, rises[0], rises[1], shell);
    flat_roof(kit, u0, kFront, u1, kBack, rises[0] + rises[1], shell);
    kit.stairwell(u1 - 9, 0, kBack - 5, rises, kit.id("white_concrete"), "polished_andesite", true);
    kit.door(u0 + 3, 1, kFront, Side::back, "spruce");
    kit.clear(u0 + 2, 1, kFront - 1, u0 + 4, 3, kFront - 1);
    kit.door(u0, 1, kFront + 3, Side::right, "spruce");
    fit_room(kit.part(u0 + 1, kFront + 1, u1 - 1, kBack - 6), RoomKind::office, 2, seed);
    fit_room(kit.raised(rises[0]).part(u0 + 1, kFront + 1, u1 - 1, kBack - 7, 2), RoomKind::dormitory, 6, seed);
    kit.spot("fire station beds", u1 - 8, rises[0], kBack - 6);
    // The drill tower.
    const int tu = width - 7, tv = 1;
    for (int floor = 0; floor < 4; ++floor) {
        const int h = floor * 4;
        kit.ring(tu, h + 1, tv, tu + 4, h + 4, tv + 4, "bricks");
        kit.box(tu, h + 4, tv, tu + 4, h + 4, tv + 4, "smooth_stone");
        kit.clear(tu + 1, h + 1, tv + 1, tu + 3, h + 3, tv + 3);
        kit.clear(tu + 2, h + 2, tv, tu + 2, h + 3, tv);
        kit.clear(tu, h + 2, tv + 2, tu, h + 3, tv + 2);
    }
    for (int h = 1; h <= 16; ++h) {
        kit.put(tu + 3, h, tv + 3, kit.facing("ladder", Side::front));
    }
    kit.clear(tu + 1, 1, tv + 4, tu + 1, 2, tv + 4);
    kit.ring(tu, 17, tv, tu + 4, 17, tv + 4, "iron_bars");
    kit.spot("fire drill tower", tu + 1, 16, tv + 1);
}

void police_station(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), yard = width - 14;
    kit.box(0, 0, 0, yard - 1, 0, 5, looks.pavement);
    kit.box(yard, 0, 0, width - 1, 0, 19, looks.asphalt);
    drive_in(kit, looks, yard + 1, width - 3);
    Shell shell = looks.civic[2 % looks.civic.size()];
    shell.bay = 4;
    const Wing wing{1, 6, yard - 2, 19, {5, 4}, 5, 3};
    const int top = corridor_building(kit, wing, shell, "police", [&](const Room& room) {
        const RoomKind kind = room.floor == 0 ? (room.at_front ? RoomKind::office : RoomKind::cell) : room.at_front ? RoomKind::desks : room.index % 2 == 0 ? RoomKind::meeting : RoomKind::locker;
        fit(kit, room, kind, seed);
    });
    const int middle = (1 + yard - 2) / 2;
    roof_sign(kit, middle, top + 3, 6, "POLICE", "blue_concrete");
    for (int u = 1; u <= yard - 2; ++u) {
        if (std::abs(u - middle) > 3) {
            kit.put(u, 4, 5, u % 2 == 0 ? "blue_concrete" : "white_concrete");
        }
    }
    for (const int side : {-5, 5}) {
        kit.box(middle + side, 1, 3, middle + side, 3, 3, "polished_deepslate_wall");
        kit.put(middle + side, 4, 3, "sea_lantern");
        kit.put(middle + side, 5, 3, "blue_stained_glass");
    }
    // The aerial, and a fence round the yard.
    kit.box(3, top + 1, 17, 3, top + 9, 17, "iron_bars");
    kit.put(3, top + 10, 17, "redstone_block");
    kit.box(1, top + 5, 17, 5, top + 5, 17, "iron_bars");
    kit.box(2, top + 7, 17, 4, top + 7, 17, "iron_bars");
    kit.box(width - 1, 1, 0, width - 1, 2, 19, "iron_bars");
    for (int n = 0; n < 4; ++n) {
        for (int v = 3; v <= 7; ++v) {
            kit.put(width - 2 - 4 * n, 0, v, "white_concrete");
        }
    }
    kit.spot("police yard", yard + 3, 0, 12);
}

}  // namespace

void build_emergency(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    fire_station(kit.part(0, 0, width - 1, 20), looks, seed);
    police_station(kit.part(0, depth - 21, width - 1, depth - 1, 2), looks, seed ^ 5);
    if (depth > 44) {
        // The gap between them is a yard with trees.
        for (int u = 4; u < width - 3; u += 7) {
            kit.tree(u, depth / 2, Tree::birch, hash_at(seed, u, 0, 0));
        }
    }
}

namespace {

// Bones of a long-necked beast on a plinth.
void skeleton(const Kit& kit, int u, int v) {
    const BlockId bone = kit.id("bone_block[axis=y]"), rib = kit.id("bone_block[axis=x]");
    kit.box(u - 1, 1, v - 2, u + 13, 1, v + 2, "polished_blackstone_slab[type=bottom]");
    for (const int leg : {u + 4, u + 8}) {
        for (const int side : {-1, 1}) {
            kit.box(leg, 2, v + side, leg, 4, v + side, bone);
        }
    }
    kit.box(u + 3, 5, v, u + 9, 5, v, rib);
    for (int i = u + 4; i <= u + 8; i += 2) {
        for (const int side : {-1, 1}) {
            kit.put(i, 5, v + side, "bone_block[axis=z]");
        }
    }
    for (int i = 0; i < 4; ++i) {
        kit.put(u + 2 - i, 5 - i, v, rib);                             // the tail
        kit.put(u + 10 + (i + 1) / 2, 5 + i, v, bone);                 // the neck
    }
    kit.put(u + 12, 8, v, "bone_block[axis=x]");
    kit.put(u + 13, 8, v, "chiseled_quartz_block");
}

}  // namespace

void build_library(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.lawn);
    kit.box(4, 0, 0, width - 5, 0, 9, looks.pavement);
    Shell shell = looks.civic[(seed + 1) % looks.civic.size()];
    const bool pale = looks.character != Character::brick;
    if (pale) {
        shell.wall = looks.character == Character::sandstone ? kit.world().mix({{"smooth_sandstone", 4}, {"cut_sandstone", 1}}) : kit.world().mix({{"smooth_quartz", 5}, {"quartz_bricks", 1}});
    }
    const std::string column = looks.character == Character::sandstone ? "cut_sandstone" : pale ? "quartz_pillar[axis=y]" : "polished_granite";
    shell.bay = 5;
    shell.sill = 2;
    shell.floor = "polished_diorite";
    const int u0 = 3, u1 = width - 4, v0 = 10, v1 = depth - 4;
    constexpr int kHigh = 11, kGallery = 5;
    storey(kit, u0, v0, u1, v1, 0, kHigh, shell);
    flat_roof(kit, u0, v0, u1, v1, kHigh, shell);
    // The portico: a row of columns under a deep beam that carries the name.
    const int half = std::min(middle - 5, 17);
    kit.box(middle - half, kHigh - 1, 4, middle + half, kHigh, v0 - 1, shell.wall);
    kit.box(middle - half, kHigh + 1, 4, middle + half, kHigh + 7, 5, shell.wall);
    kit.box(middle - half - 1, kHigh + 8, 3, middle + half + 1, kHigh + 8, 6, shell.trim + "_slab[type=bottom]");
    for (int u = middle - half - 1; u <= middle + half + 1; ++u) {
        kit.put(u, kHigh - 1, 3, kit.stairs(shell.trim, Side::back, true));
    }
    for (int u = middle - half; u <= middle + half; u += half / 3) {
        constexpr int kLine = 5;
        kit.box(u, 1, kLine, u, kHigh - 2, kLine, column);
        kit.ring(u - 1, 1, kLine - 1, u + 1, 1, kLine + 1, shell.trim + "_slab[type=bottom]");
        kit.ring(u - 1, kHigh - 2, kLine - 1, u + 1, kHigh - 2, kLine + 1, shell.trim + "_slab[type=top]");
    }
    kit.text(middle - Kit::text_width("LIBRARY") / 2, kHigh + 2, 3, "LIBRARY", pale ? "gray_concrete" : "white_concrete");
    grand_entrance(kit, middle, v0, 0, shell, 0);
    kit.box(middle - 2, 1, 3, middle + 2, 2, 9, air);

    // Reading room on the left with a gallery, museum on the right, the dome between them.
    const int left = middle - 8, right = middle + 8;
    for (const int wall : {left, right}) {
        kit.box(wall, 1, v0 + 1, wall, kHigh - 1, v1 - 1, shell.inner);
        kit.clear(wall, 1, v0 + 6, wall, 4, v0 + 10);
        kit.clear(wall, 1, v1 - 8, wall, 4, v1 - 5);
    }
    const int dome_v = (v0 + v1) / 2, radius = 7;
    for (int v = -radius; v <= radius; ++v) {
        for (int u = -radius; u <= radius; ++u) {
            const double far = std::hypot(u, v);
            if (far < radius - 0.6) {
                kit.put(middle + u, kHigh, dome_v + v, air);
            }
            if (far < radius + 0.4) {
                for (int h = 1; h <= 3; ++h) {
                    if (far >= radius - 0.6) {
                        kit.put(middle + u, kHigh + h, dome_v + v, (u + v) % 3 == 0 ? shell.wall : Mix(kit.id("light_blue_stained_glass")));
                    }
                }
                for (int h = 0; h <= radius; ++h) {
                    const double ball = std::hypot(u, v, h);
                    if (ball < radius + 0.4 && ball >= radius - 0.7) {
                        kit.put(middle + u, kHigh + 4 + h, dome_v + v, ball < radius && h == radius - 1 ? "sea_lantern" : "waxed_oxidized_cut_copper");
                    }
                }
            }
            if (far < 6) {
                kit.put(middle + u, 0, dome_v + v, std::abs(far - 4) < 0.5 || far < 1.2 ? "polished_blackstone" : "polished_diorite");
            }
        }
    }
    kit.box(middle - 1, 1, dome_v - 1, middle + 1, 1, dome_v + 1, "polished_blackstone");
    kit.put(middle, 2, dome_v, "gold_block");
    kit.put(middle, 3, dome_v, "decorated_pot[facing=north]");
    // The lending desk, just inside the doors.
    kit.box(middle + 3, 1, v0 + 3, middle + 6, 1, v0 + 3, "dark_oak_planks");
    kit.put(middle + 6, 2, v0 + 3, "bookshelf");
    kit.spot("work: library desk", middle + 4, 0, v0 + 4);
    kit.spot("queue: library desk", middle + 4, 0, v0 + 2);
    // The reading room: shelves along the walls and tables down the middle.
    const int a0 = u0 + 1, a1 = left - 1;
    kit.box(a0, kGallery, v0 + 1, a1, kGallery, v1 - 1, "dark_oak_planks");
    kit.clear(a0 + 3, kGallery, v0 + 9, a1 - 2, kGallery, v1 - 5);
    for (int v = v0 + 9; v <= v1 - 5; ++v) {
        kit.put(a0 + 2, kGallery + 1, v, "dark_oak_fence");
        kit.put(a1 - 1, kGallery + 1, v, "dark_oak_fence");
    }
    for (int u = a0 + 2; u <= a1 - 1; ++u) {
        kit.put(u, kGallery + 1, v1 - 4, "dark_oak_fence");
        kit.put(u, kGallery + 1, v0 + 8, "dark_oak_fence");
    }
    for (int v = v0 + 2; v <= v1 - 1; ++v) {
        for (const int base : {0, kGallery}) {
            if (v % 5 != 0) {
                for (int h = 1; h <= 3; ++h) {
                    kit.furnish(a0, base + h, v, h == 2 && v % 3 == 0 ? "chiseled_bookshelf" : "bookshelf");
                }
            }
        }
        if (v > v0 + 10 && v < v1 - 6 && v % 4 < 2) {
            kit.furnish((a0 + a1) / 2, 1, v, "dark_oak_slab[type=top]");
            kit.furnish((a0 + a1) / 2 - 1, 1, v, kit.stairs("dark_oak", Side::left));
            kit.furnish((a0 + a1) / 2 + 1, 1, v, kit.stairs("dark_oak", Side::right));
        }
    }
    // Up to the gallery along the inner wall, near the front.
    kit.flight(a1 - 1, 0, v0 + 2, Side::back, kGallery, 1, "dark_oak", true);
    kit.box(a1 - 1, kGallery, v0 + 7, a1 - 1, kGallery, v0 + 8, "dark_oak_planks");
    kit.clear(a1 - 1, kGallery + 1, v0 + 7, a1 - 1, kGallery + 1, v0 + 8);
    for (int v = v0 + 2; v < v0 + 7; ++v) {
        kit.put(a1 - 2, kGallery + 1, v, "dark_oak_fence");
    }
    kit.spot("library gallery", a0 + 1, kGallery, v1 - 2);
    kit.spot("library reading room", a0 + 2, 0, v1 - 3);
    ceiling_lights(kit, a0, v0, a1, v1, kGallery, 4);
    // The museum: a skeleton, and cases round it.
    const int m0 = right + 1, m1 = u1 - 1;
    const Kit turned = kit.part(m0, v0 + 1, m1, v1 - 1, 1);
    if (turned.width() >= 20) {
        skeleton(turned, turned.width() / 2 - 7, turned.depth() / 2);
    }
    static constexpr std::array kExhibits{"amethyst_block", "decorated_pot[facing=north]", "gold_block", "lapis_block", "emerald_block", "raw_copper_block", "skeleton_skull[rotation=4]"};
    for (int v = v0 + 3; v < v1 - 1; v += 3) {
        const auto item = static_cast<std::size_t>(v / 3) % kExhibits.size();
        kit.furnish(m1, 1, v, "polished_blackstone");
        kit.furnish(m1, 2, v, kExhibits[item]);
        kit.put(m1 - 1, 1, v, "glass_pane");
        kit.put(m1 - 1, 2, v, "glass_pane");
    }
    roof_plant(kit, u0, v0, u1, v1, kHigh, seed);
    kit.spot("museum", m0 + 1, 0, v1 - 3);
    for (const int side : {-1, 1}) {
        kit.tree(middle + side * (width / 2 - 4), 4, Tree::oak, hash_at(seed, side, 0, 0));
        kit.bench(middle + side * 5, 1, 1, Side::back);
        kit.lamp(middle + side * 9, 1, 5);
    }
}

namespace {

void graveyard(const Kit& kit, int u0, int v0, int u1, int v1, std::uint64_t seed) {
    static constexpr std::array kStones{"stone_brick_wall", "cobblestone_wall", "andesite_wall", "mossy_stone_brick_wall", "polished_blackstone_wall", "diorite_wall"};
    for (int v = v0; v + 2 <= v1; v += 4) {
        for (int u = u0; u <= u1; u += 3) {
            const std::uint64_t own = hash_at(seed, u, 0, v);
            if (own % 7 == 0) {
                continue;
            }
            kit.put(u, 1, v + 2, kStones[own % kStones.size()]);
            kit.put(u, 0, v + 1, own % 3 == 0 ? "podzol[snowy=false]" : "coarse_dirt");
            if (own % 5 == 1) {
                kit.put(u, 0, v + 1, "grass_block[snowy=false]");
                kit.put(u, 1, v + 1, own % 2 == 0 ? "poppy" : "lily_of_the_valley");
            }
        }
    }
}

void church(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    const bool modern = looks.character != Character::brick;
    const Mix wall = modern ? kit.world().mix({{"white_concrete", 6}, {"calcite", 1}}) : kit.world().mix({{"stone_bricks", 7}, {"mossy_stone_bricks", 1}, {"andesite", 1}});
    const std::string trim = modern ? "smooth_quartz" : "stone_brick", roof = modern ? "polished_deepslate" : "deepslate_tile", ridge = modern ? "polished_deepslate" : "deepslate_tiles";
    constexpr int kHigh = 9, kHalf = 6;
    const int v0 = 10, v1 = std::min(depth - 6, 39);  // leaves a way past the tower, inside the wall
    kit.box(middle - 1, 0, 0, middle + 1, 0, v0, looks.pavement);
    // The nave.
    kit.box(middle - kHalf, 0, v0, middle + kHalf, 0, v1, "polished_andesite");
    kit.ring(middle - kHalf, 1, v0, middle + kHalf, kHigh, v1, wall);
    static constexpr std::array kPanes{"red_stained_glass", "yellow_stained_glass", "blue_stained_glass", "lime_stained_glass", "purple_stained_glass"};
    for (int v = v0 + 3; v < v1 - 1; v += 4) {
        for (const int side : {-1, 1}) {
            const int u = middle + side * kHalf;
            for (int h = 3; h <= 7; ++h) {
                kit.box(u, h, v, u, h, v + (h < 7 ? 1 : 0), kPanes[hash_at(seed, u, h, v) % kPanes.size()]);
            }
            // Buttresses between the windows.
            kit.box(u + side, 1, v - 1, u + side, 6, v - 1, wall);
            kit.put(u + side, 7, v - 1, kit.stairs(trim, side < 0 ? Side::right : Side::left));
            kit.box(u + 2 * side, 1, v - 1, u + 2 * side, 3, v - 1, wall);
            kit.put(u + 2 * side, 4, v - 1, kit.stairs(trim, side < 0 ? Side::right : Side::left));
        }
    }
    int h = kHigh;
    for (int low = middle - kHalf - 1, high = middle + kHalf + 1; low <= high; ++low, --high) {
        for (int step = 0; step < (modern ? 2 : 1); ++step, ++h) {
            for (int v = v0 - 1; v <= v1 + 1; ++v) {
                if (low == high) {
                    kit.put(low, h, v, ridge);
                    continue;
                }
                kit.put(low, h, v, step == 0 && modern ? ridge : kit.stairs(roof, Side::right));
                kit.put(high, h, v, step == 0 && modern ? ridge : kit.stairs(roof, Side::left));
                if (v == v0 || v == v1) {
                    for (int u = low + 1; u < high; ++u) {
                        kit.put(u, h, v, modern ? Mix(kit.id("light_blue_stained_glass")) : wall);
                    }
                }
            }
        }
    }
    // Pews, altar and a rose window over it.
    for (int v = v0 + 4; v < v1 - 6; v += 2) {
        for (int u = 2; u < kHalf; ++u) {
            kit.furnish(middle + u, 1, v, kit.stairs("dark_oak", Side::front));
            kit.furnish(middle - u, 1, v, kit.stairs("dark_oak", Side::front));
        }
    }
    kit.box(middle - 1, 0, v0 + 1, middle + 1, 0, v1 - 5, modern ? "white_terracotta" : "red_terracotta");
    kit.box(middle - kHalf + 1, 1, v1 - 4, middle + kHalf - 1, 1, v1 - 1, "smooth_stone_slab[type=bottom]");
    kit.box(middle - 1, 1, v1 - 2, middle + 1, 1, v1 - 2, "smooth_quartz");
    for (const int side : {-1, 1}) {
        kit.put(middle + side, 2, v1 - 2, "white_candle[candles=3,lit=true,waterlogged=false]");
    }
    for (int b = -3; b <= 3; ++b) {
        for (int a = -3; a <= 3; ++a) {
            const double far = std::hypot(a, b);
            if (far < 3.4) {
                kit.put(middle + a, 6 + b, v1, far > 2.6 ? kit.id("chiseled_stone_bricks") : kit.id(kPanes[static_cast<std::size_t>(far * 2) % kPanes.size()]));
            }
        }
    }
    for (int v = v0 + 6; v < v1 - 3; v += 6) {
        kit.box(middle, kHigh - 1, v, middle, kHigh + (modern ? 13 : 6), v, "iron_chain[axis=y]");
        kit.put(middle, kHigh - 2, v, "lantern[hanging=true]");
    }
    // The bell tower stands before the nave and is its porch.
    const int t0 = v0 - 6, tall = modern ? 26 : 20, half = 3;
    kit.box(middle - half, 0, t0, middle + half, 0, v0 - 1, "polished_andesite");
    for (int y = 1; y <= tall; ++y) {
        kit.ring(middle - half, y, t0, middle + half, y, v0, wall);
        kit.clear(middle - half + 1, y, t0 + 1, middle + half - 1, y, v0 - 1);
    }
    for (const int u : {middle - half, middle + half}) {
        for (const int v : {t0, v0}) {
            // Corner buttresses.
            kit.box(u + (u < middle ? -1 : 1), 1, v, u + (u < middle ? -1 : 1), tall - 7, v, wall);
            if (v == t0) {
                kit.box(u, 1, v - 1, u, tall - 7, v - 1, wall);
            }
        }
    }
    kit.box(middle - half + 1, tall - 6, t0 + 1, middle + half - 1, tall - 6, v0 - 1, "spruce_planks");
    for (int y = tall - 4; y <= tall - 1; ++y) {
        for (int i = -1; i <= 1; ++i) {
            kit.put(middle + i, y, t0, air);
            kit.put(middle + i, y, v0, air);
            kit.put(middle - half, y, t0 + 3 + i, air);
            kit.put(middle + half, y, t0 + 3 + i, air);
        }
    }
    kit.box(middle - half + 1, tall, t0 + 1, middle + half - 1, tall, v0 - 1, "spruce_planks");
    kit.put(middle, tall - 1, t0 + 3, kit.facing("bell", Side::front, "attachment=ceiling,powered=false"));
    for (int r = half + 1, y = tall + 1; r >= 0; --r) {
        for (int step = 0; step < (r > half ? 1 : 3); ++step, ++y) {
            for (int b = -r; b <= r; ++b) {
                for (int a = -r; a <= r; ++a) {
                    if (std::max(std::abs(a), std::abs(b)) == r) {
                        const bool slope = step == 0 && r > 0;
                        const Side up = std::abs(b) >= std::abs(a) ? (b > 0 ? Side::front : Side::back) : (a > 0 ? Side::left : Side::right);
                        kit.put(middle + a, y, t0 + 3 + b, slope ? kit.id(kit.stairs(roof, up)) : kit.id(ridge));
                    }
                }
            }
        }
        if (r == 0) {
            kit.box(middle, y, t0 + 3, middle, y + 3, t0 + 3, "iron_bars");
            kit.put(middle - 1, y + 2, t0 + 3, "iron_bars");
            kit.put(middle + 1, y + 2, t0 + 3, "iron_bars");
        }
    }
    // Ways through: street to tower, tower to nave.
    kit.clear(middle - 1, 1, v0, middle + 1, 4, v0);
    kit.clear(middle, 1, t0, middle, 3, t0);
    kit.door(middle, 1, t0, Side::back, "dark_oak");
    kit.box(middle - 1, 4, t0 - 1, middle + 1, 4, t0 - 1, kit.stairs(trim, Side::back, true));
    kit.put(middle, 10, t0, "white_glazed_terracotta[facing=north]");
    kit.box(middle - 1, 6, t0, middle + 1, 8, t0, kPanes[2]);
    // The churchyard.
    graveyard(kit, 3, 9, middle - kHalf - 4, depth - 6, seed);
    graveyard(kit, middle + kHalf + 4, 9, width - 4, depth - 6, seed ^ 9);
    for (int u = 1; u < width - 1; ++u) {
        for (const int v : {1, depth - 2}) {
            if (std::abs(u - middle) > 1 || v != 1) {
                kit.put(u, 1, v, modern ? "andesite_wall" : "mossy_cobblestone_wall");
            }
        }
    }
    for (int v = 1; v < depth - 1; ++v) {
        kit.put(1, 1, v, modern ? "andesite_wall" : "mossy_cobblestone_wall");
        kit.put(width - 2, 1, v, modern ? "andesite_wall" : "mossy_cobblestone_wall");
    }
    kit.tree(5, 5, Tree::oak, seed);
    kit.tree(width - 6, 5, Tree::cypress, seed ^ 1);
    kit.tree(4, depth - 5, Tree::cypress, seed ^ 2);
    kit.tree(width - 5, depth - 5, Tree::oak, seed ^ 3);
    kit.spot("church nave", middle, 0, v1 - 6);
    kit.spot("churchyard", 4, 0, 8);
}

void small_dome(const Kit& kit, int cu, int h, int cv, double r, std::string_view skin) {
    const int reach = static_cast<int>(r + 1);
    for (int y = 0; y <= static_cast<int>(r * 1.25); ++y) {
        for (int v = -reach; v <= reach; ++v) {
            for (int u = -reach; u <= reach; ++u) {
                const double ball = std::hypot(u, y / 1.2, v);
                if (ball <= r + 0.3 && ball > r - 0.9) {
                    kit.put(cu + u, h + y, cv + v, skin);
                }
            }
        }
    }
    const int top = h + static_cast<int>(r * 1.25) + 1;
    kit.put(cu, top, cv, "gold_block");
    kit.put(cu, top + 1, cv, "waxed_lightning_rod[facing=up]");
}

void mosque(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    const Mix wall = kit.world().mix({{"smooth_sandstone", 5}, {"white_concrete", 2}});
    const std::string trim = "smooth_sandstone";
    kit.box(1, 0, 1, width - 2, 0, depth - 2, looks.pavement);
    // The courtyard, with a covered walk round it and a fountain for washing.
    const int half = std::min(middle - 3, 19), hall = 20, high = 10, back = depth - 4;
    kit.ring(middle - half, 1, 3, middle + half, 5, hall, wall);
    for (int u = middle - half; u <= middle + half; ++u) {
        for (int v = 3; v < hall; ++v) {
            const int edge = std::min({u - (middle - half), middle + half - u, v - 3});
            if (edge > 0 && edge < 4) {
                kit.put(u, 6, v, edge == 3 ? kit.id(trim + "_slab[type=bottom]") : kit.id("smooth_sandstone"));
                kit.put(u, 5, v, edge == 3 ? kit.id("cut_sandstone") : air);
                const int along = v == 6 ? u - middle + 60 : v;
                if (edge == 3 && along % 4 == 0) {
                    kit.box(u, 1, v, u, 4, v, "cut_sandstone");
                }
            } else if (edge == 0) {
                kit.put(u, 6, v, (u + v) % 2 == 0 ? "smooth_sandstone" : "sandstone_wall");
            } else if (edge >= 4) {
                kit.put(u, 0, v, (u + v) % 4 == 0 ? "light_blue_terracotta" : "smooth_quartz");
            }
        }
    }
    kit.box(middle - 2, 1, 2, middle + 2, 8, 3, wall);
    kit.clear(middle - 1, 1, 2, middle + 1, 4, 3);
    for (const int side : {-1, 1}) {
        kit.put(middle + side, 4, 2, kit.stairs(trim, side < 0 ? Side::left : Side::right, true));
        kit.put(middle + side, 4, 3, kit.stairs(trim, side < 0 ? Side::left : Side::right, true));
    }
    kit.box(middle - 1, 6, 1, middle + 1, 7, 1, "cyan_glazed_terracotta[facing=north]");
    for (int v = -2; v <= 2; ++v) {
        for (int u = -2; u <= 2; ++u) {
            const double far = std::hypot(u, v);
            if (far < 2.6) {
                kit.put(middle + u, 1, 13 + v, far > 1.6 ? "smooth_quartz" : "water[level=0]");
            }
        }
    }
    kit.box(middle, 1, 13, middle, 2, 13, "chiseled_quartz_block");
    // The prayer hall.
    kit.box(middle - half, 0, hall, middle + half, 0, back, "smooth_sandstone");
    kit.ring(middle - half, 1, hall, middle + half, high, back, wall);
    for (int v = hall; v <= back; ++v) {
        for (const int side : {-1, 1}) {
            const int u = middle + side * half;
            if ((v - hall) % 4 == 2 && v + 1 < back) {
                kit.box(u, 3, v, u, 6, v + 1, "cyan_stained_glass");
            } else if ((v - hall) % 4 == 0) {
                kit.box(u + side, 1, v, u + side, high, v, "cut_sandstone");
            }
        }
    }
    for (int u = middle - half; u <= middle + half; ++u) {
        if ((u - middle + 60) % 5 == 0 && std::abs(u - middle) > 3) {
            for (const int i : {-1, 0, 1}) {
                kit.box(u + i, 1, hall, u + i, i == 0 ? 6 : 5, hall, i == 0 && std::abs(u - middle) == 10 ? air : kit.id("light_blue_stained_glass"));
            }
        }
        for (int v = hall; v <= back; ++v) {
            const bool edge = v == hall || v == back || std::abs(u - middle) == half;
            kit.put(u, high + 1, v, "smooth_sandstone");
            if (edge) {
                kit.put(u, high + 2, v, (u + v) % 2 == 0 ? "cut_sandstone" : "sandstone_wall");
            } else {
                kit.put(u, 1, v, (v - hall) % 3 == 0 ? "yellow_carpet" : "red_carpet");
            }
        }
    }
    kit.clear(middle - 2, 1, hall, middle + 2, 6, hall);
    for (const int side : {-2, 2}) {
        kit.put(middle + side, 6, hall, kit.stairs(trim, side < 0 ? Side::left : Side::right, true));
    }
    // The dome, on a ring of windows.
    const int dome_v = (hall + back) / 2, r = std::min(8, (back - hall) / 2 - 2);
    for (int v = -r; v <= r; ++v) {
        for (int u = -r; u <= r; ++u) {
            const double far = std::hypot(u, v);
            if (far < r - 0.6) {
                kit.put(middle + u, high + 1, dome_v + v, air);
            } else if (far < r + 0.4) {
                for (int h = 1; h <= 3; ++h) {
                    kit.put(middle + u, high + 1 + h, dome_v + v, h < 3 && (u + v) % 2 == 0 ? "yellow_stained_glass" : "smooth_sandstone");
                }
            }
        }
    }
    small_dome(kit, middle, high + 5, dome_v, r, "waxed_oxidized_copper");
    for (const int side : {-1, 1}) {
        small_dome(kit, middle + side * (half - 4), high + 2, hall + 4, 2.6, "waxed_oxidized_copper");
        kit.box(middle + side * 5, high - 2, dome_v, middle + side * 5, high, dome_v, "iron_chain[axis=y]");
        kit.put(middle + side * 5, high - 3, dome_v, "lantern[hanging=true]");
        kit.box(middle + side * 5, high - 2, dome_v - 5, middle + side * 5, high, dome_v - 5, "iron_chain[axis=y]");
        kit.put(middle + side * 5, high - 3, dome_v - 5, "lantern[hanging=true]");
        // The minarets: square, then round, with a gallery near the top and a stair inside.
        const int mu = middle + side * (half - 1), mv = 4, tall = 30;
        for (int h = 0; h <= tall; ++h) {
            for (int v = -2; v <= 2; ++v) {
                for (int u = -2; u <= 2; ++u) {
                    const double far = std::hypot(u, v);
                    const bool square = h < 12;
                    const double size = h < 24 ? 2.5 : 1.6;
                    if (square || far < size) {
                        const bool shaft = std::abs(u) + std::abs(v) <= 1 && h < 24;
                        if (!shaft) {
                            kit.put(mu + u, h, mv + v, h % 8 == 7 ? kit.id("cyan_terracotta") : wall.at(u, h, v));
                        } else if (h > 0) {
                            kit.put(mu + u, h, mv + v, air);
                        }
                    }
                    if (h == 24 && far < 3.3) {
                        kit.put(mu + u, h, mv + v, "smooth_sandstone");
                    }
                }
            }
        }
        for (int v = -3; v <= 3; ++v) {
            for (int u = -3; u <= 3; ++u) {
                if (std::max(std::abs(u), std::abs(v)) == 3 && std::abs(u) + std::abs(v) < 6) {
                    kit.put(mu + u, 24, mv + v, "smooth_sandstone_slab[type=top]");
                    kit.put(mu + u, 25, mv + v, "sandstone_wall");
                }
            }
        }
        for (int h = 25; h <= 27; ++h) {
            kit.put(mu, h, mv, air);
            kit.put(mu, h, mv - 1, air);
        }
        for (int h = 1; h <= 24; ++h) {
            kit.put(mu, h, mv + 1, wall);
            kit.put(mu, h, mv, kit.facing("ladder", Side::front));
        }
        kit.put(mu - side * 2, 1, mv, air);
        kit.put(mu - side * 2, 2, mv, air);
        kit.put(mu - side, 1, mv, air);
        kit.put(mu - side, 2, mv, air);
        kit.spot("minaret", mu, 24, mv - 1);
        small_dome(kit, mu, tall + 1, mv, 1.8, "waxed_oxidized_copper");
    }
    kit.box(middle - 1, 1, back - 1, middle + 1, 5, back - 1, "cyan_glazed_terracotta[facing=north]");
    kit.clear(middle, 1, back - 1, middle, 3, back - 1);
    for (const int v : {8, 17}) {
        for (const int side : {-1, 1}) {
            if (kit.empty(middle + side * 9, 1, v)) {
                kit.put(middle + side * 9, 0, v, "grass_block[snowy=false]");
                kit.palm(middle + side * 9, v, hash_at(seed, side, 0, v));
            }
        }
    }
    kit.spot("mosque hall", middle, 0, back - 3);
    kit.spot("mosque courtyard", middle, 0, 9);
}

void pagoda(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2, cv = depth / 2 + 4;
    const Mix wall(kit.id("white_terracotta"));
    kit.box(cu - 1, 0, 0, cu + 1, 0, cv - 9, looks.pavement);
    kit.box(cu - 11, 0, cv - 9, cu + 11, 0, cv + 11, "polished_andesite");
    constexpr int kTiers = 4, kRise = 5;
    for (int tier = 0; tier < kTiers; ++tier) {
        const int r = 9 - tier, h = tier * kRise;
        kit.box(cu - r, h, cv - r, cu + r, h, cv + r, "dark_oak_planks");
        for (int v = -r; v <= r; ++v) {
            for (int u = -r; u <= r; ++u) {
                const int out = std::max(std::abs(u), std::abs(v));
                if (out < r) {
                    kit.clear(cu + u, h + 1, cv + v, cu + u, h + kRise - 1, cv + v);
                    continue;
                }
                const int along = std::abs(u) == r ? v : u;
                const bool post = std::abs(along) == r || (std::abs(along) + 1) % 3 == 0;
                for (int k = 1; k < kRise; ++k) {
                    kit.put(cu + u, h + k, cv + v, post ? "stripped_mangrove_log[axis=y]" : k == 1 ? "white_terracotta" : k == kRise - 1 ? "red_terracotta" : "white_stained_glass");
                }
            }
        }
        // Wide eaves that turn up at the corners.
        for (int ring = 1; ring <= 3; ++ring) {
            const int e = r + ring;
            for (int v = -e; v <= e; ++v) {
                for (int u = -e; u <= e; ++u) {
                    if (std::max(std::abs(u), std::abs(v)) != e) {
                        continue;
                    }
                    const bool corner = std::abs(u) == e && std::abs(v) == e;
                    const int lift = corner && ring == 3 ? 1 : 0;
                    const int y = h + kRise - (ring - 1) / 2 + lift;
                    kit.put(cu + u, y, cv + v, ring == 2 ? "dark_prismarine_slab[type=bottom]" : ring == 1 ? "dark_prismarine" : "dark_prismarine_slab[type=top]");
                }
            }
        }
        for (const int su : {-1, 1}) {
            for (const int sv : {-1, 1}) {
                kit.put(cu + su * (r + 2), h + kRise - 1, cv + sv * (r + 2), "lantern[hanging=true]");
            }
        }
    }
    const int top = kTiers * kRise;
    kit.stairwell(cu - 4, 0, cv - 1, std::array{kRise, kRise, kRise}, wall, "dark_oak", false);
    for (int r = 6, h = top; r >= 0; --r, ++h) {
        for (int v = -r; v <= r; ++v) {
            for (int u = -r; u <= r; ++u) {
                if (std::max(std::abs(u), std::abs(v)) == r || h == top) {
                    kit.put(cu + u, h, cv + v, "dark_prismarine");
                }
            }
        }
    }
    for (int h = top + 7; h < top + 13; ++h) {
        kit.put(cu, h, cv, h % 2 == 0 ? "gold_block" : "iron_bars");
    }
    kit.clear(cu - 1, 1, cv - 9, cu + 1, 3, cv - 9);
    for (int tier = 0; tier < kTiers; ++tier) {
        kit.spot("pagoda", cu - 2, tier * kRise, cv - 3);
        for (const int side : {-1, 1}) {
            kit.furnish(cu + side * 4, tier * kRise + 1, cv - 4, "red_candle[candles=3,lit=true,waterlogged=false]");
            kit.furnish(cu + side * 3, tier * kRise + 1, cv - 4, "red_carpet");
        }
    }
    // A red gate at the street, a winding stream with a bridge, and cherry trees.
    for (const int side : {-3, 3}) {
        kit.box(cu + side, 1, 3, cu + side, 6, 3, "red_concrete");
    }
    kit.box(cu - 5, 7, 3, cu + 5, 7, 3, "red_concrete");
    kit.box(cu - 6, 8, 3, cu + 6, 8, 3, "dark_prismarine_slab[type=bottom]");
    kit.box(cu - 3, 5, 3, cu + 3, 5, 3, "red_concrete");
    for (int u = 1; u < width - 1; ++u) {
        const int v = 9 + static_cast<int>(std::lround(2.4 * std::sin(u / 6.0)));
        for (int i = 0; i < 3; ++i) {
            if (v + i < cv - 9) {
                kit.put(u, 0, v + i, "water[level=0]");
                kit.put(u, -1, v + i, "clay");
            }
        }
    }
    for (int v = 5; v <= std::min(14, cv - 10); ++v) {
        for (int u = cu - 1; u <= cu + 1; ++u) {
            kit.put(u, 1, v, "crimson_slab[type=bottom]");
        }
        for (const int side : {-2, 2}) {
            kit.put(cu + side, 0, v, "stone_bricks");
            kit.put(cu + side, 1, v, "crimson_fence");
        }
    }
    for (int n = 0; n < 9; ++n) {
        const std::uint64_t own = hash_at(seed, n, 0, 0);
        const int u = 4 + static_cast<int>(own % static_cast<std::uint64_t>(width - 8)), v = n < 4 ? 5 : depth - 4 - static_cast<int>(own / 64 % 3);
        if (std::abs(u - cu) > 4) {
            kit.tree(u, v, n % 3 == 2 ? Tree::pine : Tree::cherry, own);
        }
    }
    for (const int side : {-1, 1}) {
        kit.put(cu + side * 5, 1, cv - 11 > 15 ? cv - 10 : 16, "stone_brick_wall");
    }
}

}  // namespace

void build_worship(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    kit.box(0, 0, 0, kit.width() - 1, 0, kit.depth() - 1, looks.lawn);
    switch (looks.character) {
        case Character::sandstone: mosque(kit, looks, seed); break;
        case Character::garden: pagoda(kit, looks, seed); break;
        default: church(kit, looks, seed); break;
    }
}

}  // namespace metro
