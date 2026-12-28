// Leisure sites are built on level ground of each climate: they must stay within their borders, be open to walkers, keep
// animals in, and differ from one another.
#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <fstream>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "country/leisure.hpp"
#include "country/sites.hpp"
#include "validate/validate.hpp"

namespace {

// Counted rather than fatal, so that one run shows everything that is wrong.
int failures = 0;
#define EXPECT(condition)                                                  \
    do {                                                                   \
        if (!(condition)) {                                                \
            ++failures;                                                    \
            std::println("  {}: failed: {}", __LINE__, #condition);        \
        }                                                                  \
    } while (false)

constexpr int kGround = 80, kRoadAway = 9;

struct Size {
    SiteKind kind;
    std::string_view name;
    int wide, deep;
    double least_reached;  // of the columns that can be stood on
};
constexpr std::array kSizes{
    Size{SiteKind::castle_ruin, "castle_ruin", 60, 60, 0.6},   Size{SiteKind::camp_site, "camp_site", 60, 60, 0.8},     Size{SiteKind::theme_park, "theme_park", 180, 120, 0.6},
    Size{SiteKind::zoo, "zoo", 180, 120, 0.6},                 Size{SiteKind::golf_course, "golf_course", 300, 130, 0.9}, Size{SiteKind::race_track, "race_track", 300, 130, 0.5},
    Size{SiteKind::ski_resort, "ski_resort", 110, 90, 0.5},    Size{SiteKind::festival, "festival", 110, 90, 0.7},      Size{SiteKind::monastery, "monastery", 110, 90, 0.7},
};

struct Ground {
    std::unique_ptr<World> world;
    Site site;
};

// A region of one climate, with a level field and a site in the middle of it.
Ground level_ground(const Atlas& atlas, const Size& size, Climate climate, std::uint64_t seed, Dir front) {
    int rx = 0, rz = 0;
    for (int r = 1; r < 30 && rx == 0 && rz == 0; ++r) {
        for (int z = -r; z <= r && rx == 0 && rz == 0; ++z) {
            for (int x = -r; x <= r; ++x) {
                if ((x != 0 || z != 0) && !atlas.city(x, z) && atlas.climate(x * region_size + 256, z * region_size + 256) == climate && sites_in(atlas, x, z).empty()) {  // drives keep clear of other sites
                    rx = x;
                    rz = z;
                    break;
                }
            }
        }
    }
    Ground made{std::make_unique<World>(rx, rz), {}};
    World& w = *made.world;
    w.box(w.x0(), 60, w.z0(), w.x0() + region_size - 1, kGround - 1, w.z0() + region_size - 1, Mix(w.id("stone")));
    w.box(w.x0(), kGround, w.z0(), w.x0() + region_size - 1, kGround, w.z0() + region_size - 1, Mix(w.id(climate == Climate::dry ? "sandstone" : "grass_block[snowy=false]")));
    Site& s = made.site;
    s.kind = size.kind;
    s.seed = seed;
    s.front = front;
    const bool level = front == Dir::north || front == Dir::south;
    const int across_x = level ? size.wide : size.deep, across_z = level ? size.deep : size.wide;
    s.x0 = w.x0() + 256 - across_x / 2;
    s.z0 = w.z0() + 256 - across_z / 2;
    s.x1 = s.x0 + across_x - 1;
    s.z1 = s.z0 + across_z - 1;
    s.ground = kGround;
    s.road_height = kGround;
    s.road_x = (s.x0 + s.x1) / 2 + dx(front) * (across_x / 2 + kRoadAway);
    s.road_z = (s.z0 + s.z1) / 2 + dz(front) * (across_z / 2 + kRoadAway);
    return made;
}

std::string_view name_of(const World& w, BlockId id) {
    std::string_view state = w.palette().states()[id];
    state = state.substr(0, state.find('['));
    return state.starts_with("minecraft:") ? state.substr(10) : state;
}

// Nothing outside the site changes, except on its front side, where the drive follows the land to the road.
void stays_inside(const Ground& g, const World& before) {
    const Site& s = g.site;
    const World& w = *g.world;
    constexpr int kShoulder = 12;  // the drive's banks may reach a little back along the sides
    int outside = 0;
    for (int z = s.z0 - 20; z <= s.z1 + 20; ++z) {
        for (int x = s.x0 - 20; x <= s.x1 + 20; ++x) {
            const int ahead = dx(s.front) != 0 ? (dx(s.front) > 0 ? x - s.x1 : s.x0 - x) : (dz(s.front) > 0 ? z - s.z1 : s.z0 - z);
            if ((x >= s.x0 && x <= s.x1 && z >= s.z0 && z <= s.z1) || ahead > -kShoulder) {
                continue;
            }
            for (int y = bottom_y; y < top_y; ++y) {
                if (before.palette().states()[before.get(x, y, z)] != w.palette().states()[w.get(x, y, z)]) {
                    if (++outside <= 3) {
                        std::println("  outside at {},{},{}: {} was {}, under {}", x - s.x0, y - kGround, z - s.z0, w.palette().states()[w.get(x, y, z)],
                                     before.palette().states()[before.get(x, y, z)], w.palette().states()[w.get(x, y + 1, z)]);
                    }
                }
            }
        }
    }
    if (outside > 0) {
        std::println("  {} blocks outside", outside);
    }
    EXPECT(outside == 0);
}

struct Doors {
    int all = 0, open = 0;
};

// Every door can be walked to from the road, and so can most of the ground.
void open_to_walkers(const Ground& g, const Size& size) {
    const Site& s = g.site;
    const World& w = *g.world;
    Walker walker(w);
    walker.explore_from(static_cast<int>(s.road_x), kGround + 1, static_cast<int>(s.road_z));
    Doors doors;
    std::string shut;
    int ground = 0, reached = 0, below = 0;
    for (int z = s.z0; z <= s.z1; ++z) {
        for (int x = s.x0; x <= s.x1; ++x) {
            bool stands = false, comes = false;
            int lowest = top_y;
            for (int y = kGround - 12; y < kGround + 60; ++y) {
                const std::string& state = w.palette().states()[w.get(x, y, z)];
                if (state.contains("_door[") && state.contains("half=lower")) {
                    ++doors.all;
                    if (walker.reached(x, y, z)) {
                        ++doors.open;
                    } else {
                        shut += std::format(" {},{},{}", x - s.x0, y - kGround, z - s.z0);
                    }
                }
                if (y <= kGround + 40) {
                    stands |= walker.can_stand(x, (y - bottom_y) * 2, z) && y >= kGround - 3 && y <= kGround + 2;
                    comes |= walker.reached(x, y, z);
                    // A cellar is a place to stand with another one well above it.
                    if (walker.reached(x, y, z)) {
                        below += y == lowest + 5 || (y > lowest + 5 && !walker.reached(x, y - 1, z)) ? 1 : 0;
                        lowest = std::min(lowest, y);
                    }
                }
            }
            ground += stands ? 1 : 0;
            reached += stands && comes ? 1 : 0;
        }
    }
    const double share = static_cast<double>(reached) / std::max(1, ground);
    std::println("  {}: {}/{} doors, {:.2f} of the ground, {} places above one another{}{}", size.name, doors.open, doors.all, share, below, shut.empty() ? "" : "; shut:", shut);
    EXPECT(doors.open == doors.all);
    EXPECT(share >= size.least_reached);
    if (size.kind == SiteKind::castle_ruin) {
        EXPECT(below > 10);  // the cellar
    }
}

// What an animal cannot step into: anything but air, plants and water. Fences and walls count as too high to jump.
void animals_stay(const Ground& g) {
    const World& w = *g.world;
    static const std::set<std::string_view> kSoft{"air", "water", "short_grass", "fern", "torchflower", "brown_mushroom", "red_mushroom", "short_dry_grass", "tall_dry_grass", "dead_bush", "poppy", "dandelion", "azure_bluet",
                                                  "oxeye_daisy", "cornflower", "blue_orchid", "lily_pad", "vine", "snow", "ladder", "allium", "tall_grass", "large_fern", "seagrass"};
    const auto soft = [&](int x, int y, int z) {
        const std::string_view name = name_of(w, w.get(x, y, z));
        return kSoft.contains(name) || name.ends_with("_carpet") || name.ends_with("_tulip");
    };
    const auto high = [&](int x, int y, int z) {
        const std::string_view name = name_of(w, w.get(x, y, z));
        return name.ends_with("_fence") || name.ends_with("_wall") || name.ends_with("_fence_gate");
    };
    for (const Enclosure& e : zoo_enclosures(g.site)) {
        EXPECT(e.x0 <= e.x1 && e.z0 <= e.z1 && e.count > 0);
        EXPECT(e.x0 >= g.site.x0 && e.x1 <= g.site.x1 && e.z0 >= g.site.z0 && e.z1 <= g.site.z1);
        int places = 0;
        std::set<std::array<int, 3>> seen;
        std::vector<std::array<int, 3>> open;
        for (int z = e.z0; z <= e.z1; ++z) {
            for (int x = e.x0; x <= e.x1; ++x) {
                const bool wet = name_of(w, w.get(x, e.feet_y, z)) == "water";
                const bool fits = e.in_water ? wet : soft(x, e.feet_y, z) && !wet && soft(x, e.feet_y + 1, z) && !soft(x, e.feet_y - 1, z);
                if (fits) {
                    ++places;
                    open.push_back({x, e.feet_y, z});
                    seen.insert({x, e.feet_y, z});
                }
            }
        }
        if (places < e.count * 3) {
            std::println("  only {} places for {}", places, e.animal);
        }
        EXPECT(places >= e.count * 3);
        if (e.in_water || e.animal == "parrot") {
            continue;
        }
        bool out = false;
        while (!open.empty() && !out) {
            const auto [x, y, z] = open.back();
            open.pop_back();
            for (const auto& [ax, az] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                for (int up = 1; up >= -4; --up) {
                    const int nx = x + ax, ny = y + up, nz = z + az;
                    if (!soft(nx, ny, nz)) {
                        break;  // no way through at this height or below
                    }
                    if (up == 1 && (!soft(x, y + 1, z))) {
                        continue;
                    }
                    if (soft(nx, ny - 1, nz)) {
                        continue;  // falls further
                    }
                    if (high(nx, ny - 1, nz) && up > 0) {
                        break;
                    }
                    if (seen.insert({nx, ny, nz}).second) {
                        open.push_back({nx, ny, nz});
                        out |= nx < g.site.x0 || nx > g.site.x1 || nz < g.site.z0 || nz > g.site.z1 || std::max({e.x0 - nx, nx - e.x1, e.z0 - nz, nz - e.z1}) > 6 + (e.x1 - e.x0);
                    }
                    break;
                }
            }
        }
        if (out) {
            std::println("  {} can get out", e.animal);
        }
        EXPECT(!out);
    }
}

// Sand and gravel lie on something, farmland near water, and every block is one the game has.
void nothing_falls(const Ground& g, const std::set<std::string>& known) {
    const World& w = *g.world;
    const Site& s = g.site;
    int falling = 0, dry = 0;
    for (int z = s.z0; z <= s.z1; ++z) {
        for (int x = s.x0; x <= s.x1; ++x) {
            for (int y = kGround - 20; y < kGround + 60; ++y) {
                const std::string_view name = name_of(w, w.get(x, y, z));
                if (name == "sand" || name == "red_sand" || name == "gravel" || name == "anvil" || name.ends_with("concrete_powder")) {
                    const std::string_view under = name_of(w, w.get(x, y - 1, z));
                    falling += under == "air" || under == "water" ? 1 : 0;
                } else if (name == "farmland") {
                    bool wet = false;
                    for (int az = -4; az <= 4; ++az) {
                        for (int ax = -4; ax <= 4; ++ax) {
                            wet |= name_of(w, w.get(x + ax, y, z + az)) == "water";
                        }
                    }
                    dry += wet ? 0 : 1;
                }
            }
        }
    }
    EXPECT(falling == 0);
    EXPECT(dry == 0);
    for (const std::string& state : w.palette().states()) {
        std::string name = state.substr(0, state.find('['));
        name = name.starts_with("minecraft:") ? name.substr(10) : name;
        if (name != "air" && !known.contains(name)) {
            std::println("  unknown block {}", state);
            EXPECT(false);
        }
    }
}

// How many blocks differ between two builds on the same ground, as a share of those that either changed.
double difference(const Ground& a, const Ground& b, const World& before) {
    int changed = 0, unlike = 0;
    const Site& s = a.site;
    for (int z = s.z0; z <= s.z1; ++z) {
        for (int x = s.x0; x <= s.x1; ++x) {
            for (int y = kGround - 10; y < kGround + 40; ++y) {
                const auto state = [&](const World& w) -> const std::string& { return w.palette().states()[w.get(x, y, z)]; };
                const std::string &one = state(*a.world), &two = state(*b.world), &old = state(before);
                if (one != old || two != old) {
                    ++changed;
                    unlike += one != two ? 1 : 0;
                }
            }
        }
    }
    return static_cast<double>(unlike) / std::max(1, changed);
}

}  // namespace

// Without arguments all kinds are tested, otherwise those whose names are given.
int main(int count, char** arguments) {
    const std::set<std::string_view> wanted(arguments + 1, arguments + count);
    std::set<std::string> known;
    std::ifstream names(SOURCE_DIR "/config/block_colours.txt");
    for (std::string line; std::getline(names, line);) {
        known.insert(line.substr(0, line.find(' ')));
    }
    CHECK(known.size() > 500);
    const Atlas atlas(1);
    for (const Size& size : kSizes) {
        if (!wanted.empty() && !wanted.contains(size.name)) {
            continue;
        }
        std::println("{}", size.name);
        std::fflush(stdout);
        const bool small = size.wide <= 60;
        const Climate home = size.kind == SiteKind::ski_resort ? Climate::cold : Climate::mild;
        // Most of these need warm weather, one needs snow, and some are found everywhere.
        const bool anywhere = size.kind == SiteKind::castle_ruin || size.kind == SiteKind::monastery || size.kind == SiteKind::theme_park;
        const std::array climates{home, anywhere ? Climate::cold : home == Climate::cold ? home : Climate::dry, anywhere ? Climate::dry : home};
        for (int i = 0; i < (small ? 14 : 3); ++i) {
            Size turned = size;
            if (i % 3 == 2) {
                std::swap(turned.wide, turned.deep);
            }
            const Climate climate = climates[static_cast<std::size_t>(i % 3)];
            const auto seed = static_cast<std::uint64_t>(i) * 7919 + 13;
            const auto front = static_cast<Dir>((i * 3 + 2) % 4);
            const Ground before = level_ground(atlas, turned, climate, seed, front);
            Ground now = level_ground(atlas, turned, climate, seed, front);
            build_site(*now.world, atlas, now.site);
            settle_plants(*now.world);
            connect_blocks(*now.world);
            stays_inside(now, *before.world);
            open_to_walkers(now, turned);
            nothing_falls(now, known);
            if (size.kind == SiteKind::zoo) {
                animals_stay(now);
            }
        }
        // The same ground and front, another seed.
        const Ground before = level_ground(atlas, size, home, 0, Dir::south);
        std::array<Ground, 2> two{level_ground(atlas, size, home, 101, Dir::south), level_ground(atlas, size, home, 202, Dir::south)};
        for (Ground& g : two) {
            build_site(*g.world, atlas, g.site);
        }
        const double unlike = difference(two[0], two[1], *before.world);
        std::println("  {:.2f} of the blocks differ between two seeds", unlike);
        EXPECT(unlike > 0.25);
    }
    CHECK(failures == 0);
}
