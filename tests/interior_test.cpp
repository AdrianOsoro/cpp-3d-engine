// Rooms: everything in them can be reached on foot, they are lit, no furniture stands in a doorway, and beds and doors
// are whole.
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "building/house.hpp"
#include "building/style.hpp"
#include "check.hpp"
#include "core/block_state.hpp"
#include "core/connect.hpp"
#include "interior/plan.hpp"
#include "metro/houses.hpp"
#include "metro/looks.hpp"
#include "metro/tower.hpp"
#include "validate/lamp_light.hpp"
#include "validate/validate.hpp"

using namespace interior;

namespace {

constexpr int kFloor = 80;
constexpr int kBright = 6;  // the least light on any floor people walk on

BlockState state_at(const World& world, int x, int y, int z) { return BlockState(world.state(world.get(x, y, z))); }

Dir dir_of(std::string_view name) {
    for (const Dir d : all_dirs) {
        if (name_of(d) == name) {
            return d;
        }
    }
    return Dir::north;
}

// Beds and doors have both halves, and nothing stands before or behind a door. Returns the number of doors.
int check_beds_and_doors(const World& world, Vec3 low, Vec3 high) {
    int doors = 0;
    const auto fail = [&](std::string_view what, int x, int y, int z) {
        std::println("{} at {} {} {}: {}", what, x, y, z, world.state(world.get(x, y, z)));
        CHECK(false);
    };
    for (int y = low.y; y <= high.y; ++y) {
        for (int z = low.z; z <= high.z; ++z) {
            for (int x = low.x; x <= high.x; ++x) {
                const BlockId id = world.get(x, y, z);
                if (id == air) {
                    continue;
                }
                const std::string& text = world.state(id);
                if (text.contains("_bed[")) {
                    const BlockState bed(text);
                    const Dir facing = dir_of(bed.get("facing"));
                    const int way = bed.get("part") == "foot" ? 1 : -1;
                    const BlockState other = state_at(world, x + dx(facing) * way, y, z + dz(facing) * way);
                    if (other.name != bed.name || other.get("part") == bed.get("part") || other.get("facing") != bed.get("facing")) {
                        fail("half a bed", x, y, z);
                    }
                } else if (text.contains("_door[")) {
                    const BlockState door(text);
                    const bool lower = door.get("half") == "lower";
                    const BlockState other = state_at(world, x, y + (lower ? 1 : -1), z);
                    if (other.name != door.name || other.get("half") == door.get("half")) {
                        fail("half a door", x, y, z);
                    }
                    if (!lower) {
                        continue;
                    }
                    ++doors;
                    const Dir facing = dir_of(door.get("facing"));
                    for (const int side : {-1, 1}) {
                        for (int h = 0; h < 2; ++h) {
                            const Matter m = matter_of(world.state(world.get(x + dx(facing) * side, y + h, z + dz(facing) * side)));
                            if (m != Matter::air && m != Matter::passable) {
                                std::println("in the way: {}", world.state(world.get(x + dx(facing) * side, y + h, z + dz(facing) * side)));
                                fail("blocked by the thing beside it: door", x, y, z);
                            }
                        }
                    }
                }
            }
        }
    }
    return doors;
}

// How many cells that can be walked on under a roof are too dark.
int dark_cells(const World& world, const Walker& walker, Vec3 low, Vec3 high) {
    const LampLight light(world, {low.x - 2, low.y - 2, low.z - 2}, {high.x + 2, high.y + 2, high.z + 2});
    int dark = 0;
    for (int y = low.y; y <= high.y; ++y) {
        for (int z = low.z; z <= high.z; ++z) {
            for (int x = low.x; x <= high.x; ++x) {
                if (matter_of(world.state(world.get(x, y, z))) != Matter::air || !walker.reached(x, y, z) || world.get(x, y - 1, z) == air || light.at(x, y, z) >= kBright) {
                    continue;
                }
                if (++dark <= 5) {
                    std::println("dark at {} {} {}: {}", x, y, z, light.at(x, y, z));
                }
            }
        }
    }
    return dark;
}

void every_kind_of_room_is_usable() {
    // Rooms of many sizes with one door, one window wall and nothing else.
    int rooms = 0, empty = 0;
    for (int kind = 0; kind <= static_cast<int>(Purpose::cellar); ++kind) {
        for (int size = 0; size < 6; ++size) {
            const auto world = std::make_unique<World>();
            const int wide = 3 + size * 2, deep = 4 + (size * 5 + kind) % 9;
            world->box(0, kFloor, 0, wide + 1, kFloor, deep + 1, world->id("oak_planks"));
            world->box(0, kFloor + 1, 0, wide + 1, kFloor + 3, deep + 1, world->id("stone"));
            world->box(0, kFloor + 4, 0, wide + 1, kFloor + 4, deep + 1, world->id("oak_planks"));
            world->box(1, kFloor + 1, 1, wide, kFloor + 3, deep, air);
            world->box(2, kFloor + 2, 0, wide - 1, kFloor + 3, 0, world->id("glass"));
            const int door = 1 + (kind + size) % wide;
            world->set(door, kFloor + 1, deep + 1, world->id("oak_door[facing=north,half=lower,hinge=left,open=false,powered=false]"));
            world->set(door, kFloor + 2, deep + 1, world->id("oak_door[facing=north,half=upper,hinge=left,open=false,powered=false]"));
            Blocks blocks(*world);
            Wording wording(*world);
            const Taste taste = taste_for(static_cast<Manner>((kind + size) % kManners), static_cast<Wealth>(size % 3), static_cast<std::uint64_t>(kind));
            const Furnished done = furnish_room(blocks, wording, {1, 1, wide, deep, kFloor, 4, static_cast<Purpose>(kind)}, taste, 7);
            CHECK(done.open);
            empty += done.pieces == 0 ? 1 : 0;
            ++rooms;
            check_beds_and_doors(*world, {1, kFloor + 1, 1}, {wide, kFloor + 3, deep});
            // The windows stay clear above the sill, except for small things.
            for (int x = 2; x < wide; ++x) {
                const Matter m = matter_of(world->state(world->get(x, kFloor + 3, 1)));
                CHECK(m == Matter::air || m == Matter::passable || m == Matter::other);
            }
            Walker walker(*world);
            walker.explore_from(door, kFloor + 1, deep);
            CHECK(dark_cells(*world, walker, {1, kFloor + 1, 1}, {wide, kFloor + 1, deep}) == 0);
        }
    }
    std::println("{} rooms of every kind, {} of them with nothing in them", rooms, empty);
    CHECK(empty <= rooms / 20);
}

void storeys_are_homes_and_offices() {
    int homes = 0, rooms = 0;
    for (const auto& [wide, deep] : {std::pair{40, 40}, std::pair{38, 20}, std::pair{48, 18}, std::pair{24, 22}}) {
        for (int outline = 0; outline < 7; ++outline) {
            for (const metro::Inside inside : {metro::Inside::offices, metro::Inside::flats}) {
                const auto world = std::make_unique<World>();
                world->box(0, kFloor, 0, 90, kFloor, 90, world->id("stone"));
                const metro::CityLooks looks = metro::looks_of(*world, static_cast<Character>(outline % 4), Climate::mild);
                const auto& all = inside == metro::Inside::offices ? looks.towers : looks.flats;
                std::vector<metro::Spot> spots;
                const metro::Kit kit(*world, {20, 20, 20 + wide - 1, 20 + deep - 1, Dir::south}, kFloor, &spots);
                constexpr int kFloors = 7;
                metro::build_tower(kit, {kFloors, static_cast<metro::Outline>(outline), inside, true, inside == metro::Inside::flats, metro::Crown::parapet}, all[static_cast<std::size_t>(outline) % all.size()],
                                   Rng(static_cast<std::uint64_t>(outline * 31 + wide)));
                connect_blocks(*world);
                const Vec3 low{20, kFloor + 7, 20}, high{20 + wide - 1, kFloor + 6 + 4 * (kFloors - 1) - 1, 20 + deep - 1};
                CHECK(check_beds_and_doors(*world, low, high) > kFloors);
                Walker walker(*world);
                walker.explore_from(5, kFloor + 1, 80);
                int lost = 0;
                for (const metro::Spot& s : spots) {
                    if (!walker.reached(s.x, s.y, s.z)) {
                        ++lost;
                        std::println("{} by {}, outline {}: cannot reach {} at {} {} {}", wide, deep, outline, s.name, s.x, s.y, s.z);
                    }
                    homes += s.name == "flat room" ? 1 : 0;
                    rooms += s.name == "tower room" ? 1 : 0;
                }
                CHECK(lost == 0);
                const int dark = dark_cells(*world, walker, low, high);
                if (dark > 0) {
                    std::println("{} by {}, outline {}: {} dark cells", wide, deep, outline, dark);
                }
                CHECK(dark <= 12);
            }
        }
    }
    std::println("{} rooms in flats, {} in offices and corridors", homes, rooms);
}

void old_houses_can_be_lived_in() {
    int houses = 0, with_bed = 0, attics = 0, cellars = 0, dark = 0;
    for (const District district : {District::market, District::nobles, District::crafts, District::slums, District::docks}) {
        for (int n = 0; n < 24; ++n) {
            const auto world = std::make_unique<World>();
            world->box(0, 60, 0, 60, kFloor, 60, world->id("stone"));
            const int wide = 9 + n % 8, deep = 9 + n * 5 % 8;
            const Lot lot{.x0 = 20, .z0 = 20, .x1 = 20 + wide - 1, .z1 = 20 + deep - 1, .y = kFloor, .front = static_cast<Dir>(n % 4), .district = district};
            const std::vector<Style> styles = styles_for(*world, district, lot.width(), lot.depth());
            Style style = styles[static_cast<std::size_t>(n) % styles.size()];
            style.cellar = n % 2 == 0;
            build_house(*world, lot, style, Rng(static_cast<std::uint64_t>(n + 1)));
            connect_blocks(*world);
            const Vec3 low{lot.x0, kFloor - 4, lot.z0}, high{lot.x1, kFloor + 30, lot.z1};
            check_beds_and_doors(*world, low, high);
            Walker walker(*world);
            walker.explore_from(5, kFloor + 1, 5);
            int beds = 0, beds_reached = 0, lamps = 0, lamps_reached = 0;
            for (int y = low.y; y <= high.y; ++y) {
                for (int z = low.z; z <= high.z; ++z) {
                    for (int x = low.x; x <= high.x; ++x) {
                        const std::string& text = world->state(world->get(x, y, z));
                        const auto near = [&](int down) {
                            for (int dy = -down; dy <= 0; ++dy) {
                                for (int a = -1; a <= 1; ++a) {
                                    for (int b = -1; b <= 1; ++b) {
                                        if (walker.reached(x + a, y + dy, z + b)) {
                                            return true;
                                        }
                                    }
                                }
                            }
                            return false;
                        };
                        if (text.contains("part=head")) {
                            ++beds;
                            beds_reached += near(1) ? 1 : 0;
                        } else if (text.contains("lantern[hanging=true") && x > lot.x0 + 1 && x < lot.x1 - 1 && z > lot.z0 + 1 && z < lot.z1 - 1) {
                            ++lamps;
                            lamps_reached += near(5) ? 1 : 0;
                        }
                        attics += text.contains("_trapdoor[") && text.contains("waterlogged=false") && y > kFloor + 4 ? 1 : 0;
                        cellars += text.starts_with("minecraft:ladder") && y == kFloor ? 1 : 0;
                    }
                }
            }
            ++houses;
            with_bed += beds > 0 ? 1 : 0;
            if (beds != beds_reached || lamps != lamps_reached) {
                std::println("house {} in district {}: {} of {} beds and {} of {} lamps can be reached", n, static_cast<int>(district), beds_reached, beds, lamps_reached, lamps);
            }
            CHECK(beds == beds_reached);
            CHECK(lamps == lamps_reached);
            dark += dark_cells(*world, walker, {lot.x0 + 2, low.y, lot.z0 + 2}, {lot.x1 - 2, kFloor + 12, lot.z1 - 2});
        }
    }
    std::println("{} old houses: {} with beds, {} attics, {} cellars, {} dark cells", houses, with_bed, attics, cellars, dark);
    CHECK(with_bed * 10 > houses * 7);
    CHECK(attics > 10 && cellars > 20);
    CHECK(dark < houses);
}

void the_same_seed_gives_the_same_rooms() {
    std::vector<std::unique_ptr<World>> worlds;
    for (int n = 0; n < 2; ++n) {
        worlds.push_back(std::make_unique<World>());
        World& world = *worlds.back();
        world.box(0, kFloor, 0, 80, kFloor, 80, world.id("stone"));
        const metro::CityLooks looks = metro::looks_of(world, Character::brick, Climate::mild);
        metro::build_tower(metro::Kit(world, {10, 10, 49, 49, Dir::east}, kFloor, nullptr), {8, metro::Outline::stepped, metro::Inside::flats, true, true, metro::Crown::garden}, looks.flats[0], Rng(3));
    }
    CHECK(worlds[0]->palette().states().size() == worlds[1]->palette().states().size());
    for (int y = kFloor; y < kFloor + 50; ++y) {
        for (int z = 0; z < 80; ++z) {
            for (int x = 0; x < 80; ++x) {
                CHECK(worlds[0]->get(x, y, z) == worlds[1]->get(x, y, z));
            }
        }
    }
}

}  // namespace

int main() {
    every_kind_of_room_is_usable();
    storeys_are_homes_and_offices();
    old_houses_can_be_lived_in();
    the_same_seed_gives_the_same_rooms();
}
