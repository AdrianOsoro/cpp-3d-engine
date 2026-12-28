// Every kind of building of every culture, on flat and on sloping land, facing all four ways: can one walk in from the
// street and into every room, is every room lit and closed, does it stand on the ground, and is it the same every time?
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "building/culture.hpp"
#include "check.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "country/atlas.hpp"
#include "validate/validate.hpp"

namespace {

using namespace culture;

constexpr int kStreet = 100;          // height of the streets' surface
constexpr int kSlot = 32;             // one building on each square of this size, streets between
constexpr int kSlots = region_size / kSlot;
constexpr int kHighest = kStreet + 60;

enum class Slope { flat, up_behind, down_behind, sideways, above_street, below_street };
constexpr int kSlopes = 6;

struct Site {
    Lot lot;
    Culture kind;
    Role role;
    Slope slope;
    std::uint64_t seed;
    Built built{};
    std::string text() const { return std::format("{} {} ({}x{}, facing {}, slope {}, seed {})", name_of(kind), name_of(role), lot.width(), lot.depth(), name_of(lot.front), static_cast<int>(slope), seed); }
};

int failures = 0;
void fail(const Site& site, std::string_view what, int x, int y, int z) {
    if (++failures <= 40) {
        std::println(stderr, "{}: {} at u {} h {} v {} (world {} {} {})", site.text(), what,
                     site.lot.front == Dir::south ? x - site.lot.x0 : site.lot.front == Dir::north ? site.lot.x1 - x : site.lot.front == Dir::east ? site.lot.z1 - z : z - site.lot.z0,
                     y - site.lot.y,
                     site.lot.front == Dir::south ? site.lot.z1 - z : site.lot.front == Dir::north ? z - site.lot.z0 : site.lot.front == Dir::east ? site.lot.x1 - x : x - site.lot.x0, x, y, z);
    }
}

// Height of the untouched land.
int land(const Site& s, int x, int z) {
    const Lot& l = s.lot;
    constexpr int kApron = 2, kMost = 4;
    if (x < l.x0 - kApron || x > l.x1 + kApron || z < l.z0 - kApron || z > l.z1 + kApron) {
        return kStreet;
    }
    const int v = l.front == Dir::south ? l.z1 - z : l.front == Dir::north ? z - l.z0 : l.front == Dir::east ? l.x1 - x : x - l.x0;
    const int u = l.front == Dir::south || l.front == Dir::north ? x - l.x0 : z - l.z0;
    const int back = std::clamp(v * (kMost + 1) / l.depth(), 0, kMost), side = std::clamp(u * (kMost + 1) / l.width(), 0, kMost) - kMost / 2;
    switch (s.slope) {
        case Slope::up_behind: return kStreet + back;
        case Slope::down_behind: return kStreet - back;
        case Slope::sideways: return kStreet + side;
        case Slope::above_street: return kStreet + 3;
        case Slope::below_street: return kStreet - 3;
        case Slope::flat: break;
    }
    return kStreet;
}

std::vector<Site> plan_sites(Culture kind) {
    std::vector<Site> sites;
    for (int n = 0; n < kSlots * kSlots; ++n) {
        const int cx = n % kSlots * kSlot + kSlot / 2, cz = n / kSlots * kSlot + kSlot / 2;
        Site s{};
        s.kind = kind;
        s.role = kRoles[static_cast<std::size_t>(n) % kRoles.size()];
        s.seed = hash_at(7, n, static_cast<int>(kind), 0);
        s.slope = static_cast<Slope>(n / 9 % kSlopes);
        Rng rng(s.seed);
        Size size = lot_size(kind, s.role, rng);
        if (n % 7 == 6) {
            size = {rng.pick(9, 14), rng.pick(9, 13)};  // whatever lot a generator happens to have
        }
        const Dir front = static_cast<Dir>(n / 3 % 4);
        const bool turned = front == Dir::east || front == Dir::west;
        const int w = turned ? size.depth : size.width, d = turned ? size.width : size.depth;
        const int y = s.slope == Slope::above_street ? kStreet + 3 : s.slope == Slope::below_street ? kStreet - 3 : kStreet;
        s.lot = {cx - w / 2, cz - d / 2, cx - w / 2 + w - 1, cz - d / 2 + d - 1, y, front, District::crafts};
        sites.push_back(s);
    }
    return sites;
}

std::unique_ptr<World> build_all(std::vector<Site>& sites) {
    auto world = std::make_unique<World>();
    const BlockId dirt = world->id("dirt");
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const Site& s = sites[static_cast<std::size_t>(z / kSlot * kSlots + x / kSlot)];
            const int top = land(s, x, z);
            for (int y = kStreet - 20; y <= top; ++y) {
                world->set(x, y, z, dirt);
            }
        }
    }
    for (Site& s : sites) {
        s.built = build(*world, s.lot, s.kind, s.role, s.seed);
    }
    settle_plants(*world);
    connect_blocks(*world);
    return world;
}

// Cells of one slot, for the searches that stay near one building.
struct Slot {
    int x0, z0;
    static constexpr int kLow = kStreet - 20, kRows = kHighest - kLow;
    std::vector<int> value = std::vector<int>(static_cast<std::size_t>(kSlot * kSlot * kRows), 0);
    bool inside(int x, int y, int z) const { return x >= x0 && z >= z0 && x < x0 + kSlot && z < z0 + kSlot && y >= kLow && y < kLow + kRows; }
    int& at(int x, int y, int z) { return value[static_cast<std::size_t>(((y - kLow) * kSlot + z - z0) * kSlot + x - x0)]; }
};
struct Cell {
    int x, y, z;
};
constexpr std::array<Cell, 6> kSides{Cell{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

void examine(const World& world, const Walker& walker, const Site& s) {
    const auto& states = world.palette().states();
    const auto name = [&](int x, int y, int z) -> const std::string& { return states[world.get(x, y, z)]; };
    const int sx = s.lot.x0 / kSlot * kSlot, sz = s.lot.z0 / kSlot * kSlot;
    if (!walker.reached(s.built.door_x, s.built.door_y, s.built.door_z)) {
        fail(s, "front door not reached", s.built.door_x, s.built.door_y, s.built.door_z);
    }
    if (!name(s.built.door_x, s.built.door_y, s.built.door_z).contains("_door[")) {
        fail(s, "no front door", s.built.door_x, s.built.door_y, s.built.door_z);
    }

    // Light spreads from every lamp through whatever is not a full block.
    Slot light{sx, sz};
    std::vector<Cell> queue;
    const auto clear = [&](int x, int y, int z) {
        const std::string& state = name(x, y, z);
        for (const char* thin : {"air", "carpet", "potted", "candle", "fence", "stairs", "slab", "lantern", "campfire", "bed[", "ladder", "chain", "decorated_pot", "chest[", "torch"}) {
            if (state.contains(thin)) {
                return true;
            }
        }
        return false;
    };
    for (int y = Slot::kLow; y < kHighest; ++y) {
        for (int z = sz; z < sz + kSlot; ++z) {
            for (int x = sx; x < sx + kSlot; ++x) {
                const std::string& state = name(x, y, z);
                if (state.contains("lantern") || (state.contains("campfire") && state.contains("lit=true"))) {
                    light.at(x, y, z) = 15;
                    queue.push_back({x, y, z});
                }
            }
        }
    }
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const Cell c = queue[i];
        for (const Cell& d : kSides) {
            const int x = c.x + d.x, y = c.y + d.y, z = c.z + d.z;
            if (light.inside(x, y, z) && clear(x, y, z) && light.at(x, y, z) < light.at(c.x, c.y, c.z) - 1) {
                light.at(x, y, z) = light.at(c.x, c.y, c.z) - 1;
                queue.push_back({x, y, z});
            }
        }
    }

    CHECK(!s.built.rooms.empty());
    Slot seen{sx, sz};
    for (const Room& room : s.built.rooms) {
        int reached = 0;
        for (const auto& [x, z] : room.cells) {
            if (walker.can_stand(x, 2 * (room.y - bottom_y), z)) {
                if (!walker.reached(x, room.y, z)) {
                    fail(s, "part of a room not reached", x, room.y, z);
                    break;
                }
                ++reached;
                constexpr int kDarkest = 7;
                if (light.at(x, room.y, z) < kDarkest) {
                    fail(s, std::format("light level only {}", light.at(x, room.y, z)), x, room.y, z);
                    break;
                }
            }
        }
        if (reached == 0) {
            fail(s, "room with nowhere to stand", room.cells.front().first, room.y, room.cells.front().second);
        }
        // Air inside must not lead outside.
        std::vector<Cell> open;
        for (const auto& [x, z] : room.cells) {
            if (world.get(x, room.y, z) == air && seen.at(x, room.y, z) == 0) {
                seen.at(x, room.y, z) = 1;
                open.push_back({x, room.y, z});
            }
        }
        bool leaks = false;
        for (std::size_t i = 0; i < open.size() && !leaks; ++i) {
            for (const Cell& d : kSides) {
                const int x = open[i].x + d.x, y = open[i].y + d.y, z = open[i].z + d.z;
                if (x < s.lot.x0 || x > s.lot.x1 || z < s.lot.z0 || z > s.lot.z1 || y > s.lot.y + 45) {
                    fail(s, "open to the sky or street", open[i].x, open[i].y, open[i].z);
                    leaks = true;
                    break;
                }
                if (world.get(x, y, z) == air && seen.at(x, y, z) == 0) {
                    seen.at(x, y, z) = 1;
                    open.push_back({x, y, z});
                }
            }
        }
    }

    // Everything hangs together with the ground.
    Slot held{sx, sz};
    queue.clear();
    for (int z = sz; z < sz + kSlot; ++z) {
        for (int x = sx; x < sx + kSlot; ++x) {
            held.at(x, Slot::kLow, z) = 1;
            queue.push_back({x, Slot::kLow, z});
        }
    }
    for (std::size_t i = 0; i < queue.size(); ++i) {
        for (const Cell& d : kSides) {
            const int x = queue[i].x + d.x, y = queue[i].y + d.y, z = queue[i].z + d.z;
            if (held.inside(x, y, z) && world.get(x, y, z) != air && held.at(x, y, z) == 0) {
                held.at(x, y, z) = 1;
                queue.push_back({x, y, z});
            }
        }
    }
    int floating = 0;
    for (int y = Slot::kLow; y < kHighest; ++y) {
        for (int z = sz; z < sz + kSlot; ++z) {
            for (int x = sx; x < sx + kSlot; ++x) {
                const std::string& state = name(x, y, z);
                if (state == "minecraft:air") {
                    continue;
                }
                if (held.at(x, y, z) == 0 && floating++ == 0) {
                    fail(s, "floating " + state, x, y, z);
                }
                const bool on_floor = state.contains("potted") || state.contains("_carpet") || state.contains("candle") || state.contains("half=lower") || state.contains("hanging=false") ||
                                      state.contains("_bed[") || state.contains("lily_pad") || state.contains("flower_pot");
                if (on_floor && world.get(x, y - 1, z) == air) {
                    fail(s, "nothing under " + state, x, y, z);
                }
                if (state.contains("hanging=true") && world.get(x, y + 1, z) == air) {
                    fail(s, "nothing holds " + state, x, y, z);
                }
                const bool plant = state.contains("short_grass") || state.contains("fern") || state.contains("poppy") || state.contains("tulip") || state.contains("daisy") || state.contains("allium") || state.contains("bluet");
                if (plant && !state.contains("potted")) {
                    const std::string& under = name(x, y - 1, z);
                    if (!under.contains("grass_block") && !under.contains("dirt") && !under.contains("moss") && !under.contains("podzol") && !under.contains("mud")) {
                        fail(s, state + " cannot grow on " + under, x, y, z);
                    }
                }
                if ((state.contains(":sand") || state.contains("gravel")) && world.get(x, y - 1, z) == air) {
                    fail(s, "will fall: " + state, x, y, z);
                }
            }
        }
    }
    // Neighbours are left alone: only the way to the street leaves the lot.
    int strayed = 0;
    for (int z = sz; z < sz + kSlot; ++z) {
        for (int x = sx; x < sx + kSlot; ++x) {
            const Lot& l = s.lot;
            const bool on_lot = x >= l.x0 && x <= l.x1 && z >= l.z0 && z <= l.z1;
            const bool ahead = dx(l.front) != 0 ? z >= l.z0 && z <= l.z1 && (dx(l.front) > 0 ? x > l.x1 : x < l.x0) : x >= l.x0 && x <= l.x1 && (dz(l.front) > 0 ? z > l.z1 : z < l.z0);
            for (int y = land(s, x, z) + 1; y < kHighest && !on_lot && !ahead; ++y) {
                if (world.get(x, y, z) != air && strayed++ == 0) {
                    fail(s, "outside its lot: " + name(x, y, z), x, y, z);
                }
            }
        }
    }
}

std::set<std::string> known_blocks() {
    std::set<std::string> names;
    std::ifstream file(std::string(PROJECT_DIR) + "/config/block_colours.txt");
    for (std::string line; std::getline(file, line);) {
        names.insert(line.substr(0, line.find(' ')));
    }
    return names;
}

void buildings(Culture kind) {
    std::vector<Site> sites = plan_sites(kind), again = sites;
    const auto world = build_all(sites);
    static const std::set<std::string> known = known_blocks();
    for (const std::string& state : world->palette().states()) {
        const std::string block = state.substr(10, state.find('[') == std::string::npos ? std::string::npos : state.find('[') - 10);
        if (!known.contains(block) && block != "air") {
            std::println(stderr, "{}: unknown block {}", name_of(kind), block);
            ++failures;
        }
        const bool ages = block.contains("copper") && !block.starts_with("waxed_") && !block.contains("oxidized");
        CHECK(!ages && !block.contains("concrete_powder") && !block.contains("daylight"));
    }
    Walker walker(*world);
    walker.explore_from(1, kStreet + 1, 1);
    std::size_t rooms = 0;
    for (const Site& s : sites) {
        examine(*world, walker, s);
        rooms += s.built.rooms.size();
    }
    const auto twice = build_all(again);
    int differ = 0;
    for (int y = kStreet - 20; y < kHighest; ++y) {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                differ += world->get(x, y, z) != twice->get(x, y, z) ? 1 : 0;
            }
        }
    }
    CHECK(differ == 0);
    std::println("{}: {} buildings, {} rooms, {} failures so far", name_of(kind), sites.size(), rooms, failures);
}

// Cultures fit the climate, change slowly, and are all found somewhere.
void map_of_cultures() {
    const Atlas atlas(1);
    std::map<Culture, int> met;
    int same = 0, pairs = 0;
    for (int z = -40; z < 40; z += 1) {
        for (int x = -40; x < 40; x += 1) {
            const double px = x * region_size + 100, pz = z * region_size + 100;
            const Culture here = culture_at(atlas, px, pz);
            CHECK(here == culture_at(atlas, px, pz));
            ++met[here];
            const Climate climate = atlas.climate(px, pz);
            if (here == Culture::desert || here == Culture::log || here == Culture::garden || here == Culture::stilt) {
                // Checked where the climate is the same all round.
                bool pure = true;
                for (const int d : {-60, 60}) {
                    pure = pure && atlas.climate(px + d, pz) == climate && atlas.climate(px, pz + d) == climate;
                }
                CHECK(!pure || (here == Culture::desert) == (climate == Climate::dry));
                CHECK(!pure || (here == Culture::log) == (climate == Climate::cold));
            }
            if (atlas.climate(px + region_size, pz) == climate) {
                ++pairs;
                same += here == culture_at(atlas, px + region_size, pz) ? 1 : 0;
            }
        }
    }
    for (const auto& [kind, count] : met) {
        std::println("{}: {} of 6400 regions", name_of(kind), count);
    }
    std::println("{} of {} neighbours in one climate share their culture", same, pairs);
    CHECK(met.size() == kCultures.size() + 1);
    CHECK(same * 10 > pairs * 6);
}

void centres() {
    World world;
    const BlockId dirt = world.id("dirt");
    world.box(0, kStreet - 6, 0, region_size - 1, kStreet, 40, dirt);
    for (std::size_t n = 0; n < kCultures.size(); ++n) {
        const int x = 20 + static_cast<int>(n) * 24, z = 20;
        build_centre(world, x, kStreet, z, static_cast<Dir>(n % 4), kCultures[n], n);
        int blocks = 0;
        for (int dz = -12; dz <= 12; ++dz) {
            for (int dx = -12; dx < 12; ++dx) {
                const bool near = std::max(std::abs(dx), std::abs(dz)) <= kCentreReach;
                for (int y = kStreet + 1; y < kStreet + 30; ++y) {
                    const bool here = world.get(x + dx, y, z + dz) != air;
                    CHECK(near || !here);
                    blocks += here ? 1 : 0;
                }
            }
        }
        CHECK(blocks > 40);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        map_of_cultures();
        centres();
    }
    for (const Culture kind : kCultures) {
        if (argc < 2 || name_of(kind) == argv[1]) {
            buildings(kind);
        }
    }
    CHECK(failures == 0);
}
