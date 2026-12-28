// Rivers agree across regions and run downhill, water cannot run out, and caves are safe and can be walked.
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "country/country.hpp"
#include "country/nature.hpp"
#include "validate/validate.hpp"

using namespace nature;

namespace {

constexpr std::uint64_t kSeed = 1;

// Two maps asked in opposite orders give the same water and land.
void rivers_agree() {
    const Atlas one(kSeed), other(kSeed);
    struct Asked {
        double x, z, height, out;
        int level;
    };
    std::vector<Asked> asked;
    const auto ask = [](const Atlas& atlas, double x, double z) {
        const auto water = atlas.rivers().near(x, z);
        return Asked{x, z, atlas.ground(x, z), water ? water->out : 1e9, water ? water->level : 0};
    };
    for (int rz = -3; rz <= 3; ++rz) {
        for (int rx = -3; rx <= 3; ++rx) {
            for (int i = 0; i < region_size; i += 5) {
                asked.push_back(ask(one, rx * region_size + 0.5, rz * region_size + i + 0.5));
                asked.push_back(ask(one, rx * region_size + i + 0.5, rz * region_size - 0.5));
            }
        }
    }
    int near_water = 0;
    for (std::size_t i = asked.size(); i-- > 0;) {
        const Asked again = ask(other, asked[i].x, asked[i].z);
        CHECK(again.height == asked[i].height && again.out == asked[i].out && again.level == asked[i].level);
        near_water += again.out < 0 ? 1 : 0;
    }
    std::println("{} places on borders agree, {} of them in water", asked.size(), near_water);
    CHECK(near_water > 50);
}

void rivers_run_down() {
    const Atlas atlas(kSeed);
    int reaches = 0, falls = 0;
    for (int rz = -4; rz <= 4; ++rz) {
        for (int rx = -4; rx <= 4; ++rx) {
            for (const Reach& reach : atlas.rivers().reaches(rx * region_size, rz * region_size, (rx + 1) * region_size, (rz + 1) * region_size)) {
                const int fall = reach.level - reach.next_level;
                ++reaches;
                falls += fall > 0 ? 1 : 0;
                CHECK(fall == 0 || fall >= 2);
                CHECK(reach.next_level >= sea_level);
            }
        }
    }
    std::println("{} reaches, {} falls", reaches, falls);
    CHECK(reaches > 200 && falls > 40);
}

// Roads cross rivers on bridges clear of the water or in tunnels well under the bed. Where neither fits between a
// road's fixed heights it cuts through, and walls hold the water back; that has to stay rare.
void roads_cross_dry() {
    const Atlas atlas(kSeed);
    int over = 0, under = 0, through = 0, wrong = 0;
    constexpr int kFar = 4;
    for (int region_z = -kFar; region_z <= kFar; ++region_z) {
        for (int region_x = -kFar; region_x <= kFar; ++region_x) {
            for (const auto& road : atlas.roads(region_x, region_z)) {
                bool told = false;
                for (const RoadPoint& p : road->points) {
                    const auto river = atlas.rivers().near(p.x, p.z);
                    if (!river || river->out > 0) {
                        continue;
                    }
                    if (p.carried == Carried::ground) {
                        ++through;
                        if (!told) {
                            told = true;
                            std::println("  kind {} cuts through at {:.1f}, water at {}, at {:.0f} {:.0f}", static_cast<int>(road->kind), p.height, river->level, p.x, p.z);
                        }
                    } else if (p.carried == Carried::bridge) {
                        ++over;
                        wrong += p.height < river->level ? 1 : 0;
                    } else {
                        ++under;
                        wrong += p.height > atlas.ground(p.x, p.z) - 8.9 ? 1 : 0;
                    }
                }
            }
        }
    }
    std::println("over rivers {} blocks of road, under them {}, cut through {}, wrong {}", over, under, through, wrong);
    CHECK(over > 500 && wrong == 0 && through * 12 < over + under);
}

struct Kinds {
    std::vector<unsigned char> source, moving, holds, loose, lava;
    explicit Kinds(const World& world) {
        for (const std::string& text : world.palette().states()) {
            const BlockState state(text);
            const std::string& name = state.name;
            const bool water = name == "water" || name == "seagrass" || name == "tall_seagrass" || name == "kelp" || name == "kelp_plant" || name == "bubble_column";
            source.push_back(water && state.get("level", "0") == "0");
            moving.push_back(name == "water" && state.get("level") != "0");
            lava.push_back(name == "lava");
            loose.push_back(name == "sand" || name == "red_sand" || name == "gravel" || state.ends_with("_powder"));
            // What water would wash away or flow through does not hold it.
            static constexpr std::array<std::string_view, 17> kWeak{"air", "short_grass", "tall_grass", "fern", "large_fern", "sugar_cane", "moss_carpet", "bush", "vine", "rail",
                                                                    "glow_lichen", "lily_pad", "snow", "leaf_litter", "pointed_dripstone", "firefly_bush", "blue_orchid"};
            holds.push_back(!std::ranges::contains(kWeak, std::string_view(name)) && !water && name != "lava");
        }
        source[air] = moving[air] = holds[air] = loose[air] = lava[air] = 0;
    }
};

int open_water(const World& world, const Kinds& kinds) {
    int open = 0;
    const auto report = [&](std::string_view what, int x, int y, int z) {
        if (++open <= 5) {
            std::println("  {} at {} {} {} (in region: {} {})", what, x, y, z, x - world.x0(), z - world.z0());
        }
    };
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = bottom_y + 1; y < top_y; ++y) {
                const BlockId id = world.get(x, y, z);
                if (kinds.loose[id] && world.get(x, y - 1, z) == air) {
                    report("loose block over nothing", x, y, z);
                }
                if (!kinds.source[id] && !kinds.moving[id] && !kinds.lava[id]) {
                    continue;
                }
                const BlockId below = world.get(x, y - 1, z);
                if (!kinds.holds[below] && !kinds.source[below] && !kinds.moving[below] && !kinds.lava[below]) {
                    report("water over nothing", x, y, z);
                }
                if (kinds.moving[id]) {
                    continue;
                }
                for (const Dir d : all_dirs) {
                    const int nx = x + dx(d), nz = z + dz(d);
                    const BlockId beside = world.get(nx, y, nz);
                    if (world.inside(nx, y, nz) && !kinds.holds[beside] && !kinds.source[beside] && !kinds.moving[beside] && !kinds.lava[beside]) {
                        report("open edge", x, y, z);
                        break;
                    }
                }
            }
        }
    }
    return open;
}

// Everything hollow that belongs to the caves, going out from their rooms, stays under enough rock.
int thin_roofs(const World& world, const std::vector<Cavern>& caverns) {
    int thin = 0;
    for (const Cavern& cavern : caverns) {
        std::vector<bool> seen(static_cast<std::size_t>(region_size) * region_size * (top_y - bottom_y));
        const auto index = [&](const Vec3& p) {
            return (static_cast<std::size_t>(p.z - world.z0()) * region_size + static_cast<std::size_t>(p.x - world.x0())) * (top_y - bottom_y) + static_cast<std::size_t>(p.y - bottom_y);
        };
        const auto open = [&](const Vec3& p) {
            return world.inside(p.x, p.y, p.z) && world.get(p.x, p.y, p.z) == air && std::hypot(p.x - cavern.mouth.x, p.z - cavern.mouth.z) > kCaveMouth;
        };
        std::vector<Vec3> edge;
        for (const Vec3& room : cavern.rooms) {
            for (int y = room.y; y < room.y + 3; ++y) {
                if (const Vec3 p{room.x, y, room.z}; open(p) && !seen[index(p)]) {
                    seen[index(p)] = true;
                    edge.push_back(p);
                }
            }
        }
        std::vector<Vec3> all;
        while (!edge.empty()) {
            const Vec3 at = edge.back();
            edge.pop_back();
            all.push_back(at);
            for (const Vec3& side : {Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
                const Vec3 next{at.x + side.x, at.y + side.y, at.z + side.z};
                if (open(next) && !seen[index(next)]) {
                    seen[index(next)] = true;
                    edge.push_back(next);
                }
            }
            CHECK(all.size() < 400000);  // otherwise it is open to the sky
        }
        for (const Vec3& at : all) {
            int rock = 0;
            while (at.y + 1 + rock < top_y && world.get(at.x, at.y + 1 + rock, at.z) != air) {
                ++rock;
            }
            const Vec3 beyond{at.x, at.y + 1 + rock, at.z};
            if (rock > 0 && rock < kCaveCover && world.inside(beyond.x, beyond.y, beyond.z) && !seen[index(beyond)] && ++thin <= 5) {
                std::println("  only {} blocks above {} {} {}", rock, at.x, at.y, at.z);
            }
        }
    }
    return thin;
}

int out_of_reach(const World& world, const std::vector<Cavern>& caverns) {
    int missed = 0;
    for (const Cavern& cavern : caverns) {
        Walker walker(world);
        walker.explore_from(cavern.mouth.x, cavern.mouth.y, cavern.mouth.z);
        for (const Vec3& room : cavern.rooms) {
            bool reached = false;
            for (int oz = -1; oz <= 1; ++oz) {
                for (int ox = -1; ox <= 1; ++ox) {
                    for (int oy = -2; oy <= 2; ++oy) {
                        reached |= walker.reached(room.x + ox, room.y + oy, room.z + oz);
                    }
                }
            }
            if (!reached) {
                ++missed;
                std::println("  cannot walk from {} {} {} to {} {} {}", cavern.mouth.x, cavern.mouth.y, cavern.mouth.z, room.x, room.y, room.z);
            }
        }
    }
    return missed;
}

bool region_is_sound(const Atlas& atlas, int region_x, int region_z, int& caves, int& mines, std::map<std::string_view, int>& finds) {
    const auto world = std::make_unique<World>(region_x, region_z);
    Discoveries found;
    const std::vector<Cavern>& caverns = found.caverns;
    const auto start = std::chrono::steady_clock::now();
    generate_country(*world, atlas, &found);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    for (const Cavern& cavern : caverns) {
        ++(cavern.is_mine ? mines : caves);
    }
    for (const Find& find : found.finds) {
        ++finds[find.kind];
    }
    const int open = open_water(*world, Kinds(*world)), thin = thin_roofs(*world, caverns), missed = out_of_reach(*world, caverns);
    std::println("region {},{} in {:.1f} s: {} caves and mines; {} open edges, {} thin roofs, {} rooms out of reach", region_x, region_z, seconds, caverns.size(), open, thin, missed);
    return open == 0 && thin == 0 && missed == 0;
}

}  // namespace

// Without arguments the usual regions; otherwise those named, as X,Z.
int main(int argc, char** argv) {
    const Atlas atlas(kSeed);
    int caves = 0, mines = 0;
    std::map<std::string_view, int> finds;
    bool sound = true;
    if (argc > 1) {
        for (int i = 1; i < argc; ++i) {
            int x = 0, z = 0;
            CHECK(std::sscanf(argv[i], "%d,%d", &x, &z) == 2);
            sound &= region_is_sound(atlas, x, z, caves, mines, finds);
        }
        return sound ? 0 : 1;
    }
    rivers_agree();
    rivers_run_down();
    roads_cross_dry();
    for (const auto& [x, z] : {std::pair{1, -1}, {0, -1}, {1, 3}, {-3, -1}}) {
        sound &= region_is_sound(atlas, x, z, caves, mines, finds);
    }
    std::println("{} caves, {} mines", caves, mines, finds);
    for (const auto& [kind, count] : finds) {
        std::println("{} x {}", count, kind);
    }
    CHECK(finds.size() >= 6);
    CHECK(sound && caves >= 4 && mines >= 1);
}
