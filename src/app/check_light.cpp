// How dark do the pavements get at night? Works out the light of the lamps outdoors only, as if every window were dark,
// and lists the dark patches:
//   REGION=2,0 check_light [LEAST]   below LEAST (default 4) of the game's 15 steps of light a place counts as dark
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <print>
#include <string>
#include <vector>

#include "city/capital.hpp"
#include "core/world.hpp"
#include "country/region.hpp"
#include "detail/street_light.hpp"
#include "life/places.hpp"

namespace {

struct Tally {
    long cells = 0, dark = 0, black = 0;
    double sum = 0;
    void add(int light, int least) {
        ++cells;
        dark += light < least ? 1 : 0;
        black += light == 0 ? 1 : 0;
        sum += light;
    }
    void print(const char* name) const {
        const double n = static_cast<double>(std::max(1L, cells));
        std::println("{}: {} places, light {:.1f} on average; {:.1f}% dark, {:.1f}% without any light", name, cells, sum / n, 100.0 * static_cast<double>(dark) / n, 100.0 * static_cast<double>(black) / n);
    }
};

}  // namespace

int main(int argc, char** argv) {
    const int least = argc > 1 ? std::atoi(argv[1]) : 4;
    int rx = 2, rz = 0;
    if (const char* region = std::getenv("REGION"); region != nullptr && std::sscanf(region, "%d,%d", &rx, &rz) != 2) {
        std::println(stderr, "REGION must look like 2,0");
        return 2;
    }
    const char* seed_text = std::getenv("SEED");
    const std::uint64_t seed = seed_text == nullptr ? 1 : std::stoull(seed_text);
    const Atlas atlas(seed);
    const auto site = atlas.city(rx, rz);
    if (!site) {
        std::println(stderr, "no city there");
        return 2;
    }
    World world(rx, rz);
    CityPlan plan;
    const bool capital = rx == 0 && rz == 0;
    if (capital) {
        plan = generate_capital(world, seed);
    } else {
        generate_region(world, atlas, seed);
    }
    const NightLight night(world);
    Tally pavements, roads;
    // Patches of dark pavement, found by flooding.
    std::vector<char> dark(static_cast<std::size_t>(region_size) * region_size, 0);
    const auto cell = [](int x, int z) { return static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x); };
    using namespace streets;
    const auto kind_at = [&](int x, int z) {  // 0 neither, 1 pavement, 2 road
        if (capital) {
            const Use use = plan.use(x, z);
            return is_road(use) && plan.deck(x, z) == 0 ? 1 : 0;
        }
        int kind = 0;
        for (const int v : {x, z}) {
            const int middle_at = line(std::clamp(static_cast<int>(std::lround((v - first) / static_cast<double>(spacing))), 0, count - 1));
            const int off = std::abs(v - middle_at);
            const int along = v == x ? z : x;
            if (along < first - spacing / 2 || along > last + spacing / 2) {
                continue;
            }
            kind = std::max(kind, off <= static_cast<int>(half_road(is_boulevard(middle_at))) ? 2 : off <= (is_boulevard(middle_at) ? 15 : 6) ? 1 : 0);
        }
        return kind;
    };
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int kind = kind_at(x, z), feet = (capital ? plan.ground(x, z) : site->ground) + 1;
            const int wx = world.x0() + x, wz = world.z0() + z;
            if (kind == 0 || !night.is_open(wx, feet, wz)) {
                continue;
            }
            const int light = std::max(night.at(wx, feet, wz), night.at(wx, feet + 1, wz));
            (kind == 2 ? roads : pavements).add(light, least);
            dark[cell(x, z)] = kind == 1 && light < least ? 1 : 0;
        }
    }
    std::println("region {},{} seed {}: {} lamps outdoors", rx, rz, seed, night.lamps());
    pavements.print("pavements");
    roads.print("roads");
    std::vector<std::pair<int, std::pair<int, int>>> patches;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (dark[cell(x, z)] == 0) {
                continue;
            }
            std::vector<std::pair<int, int>> open{{x, z}};
            dark[cell(x, z)] = 0;
            for (std::size_t i = 0; i < open.size(); ++i) {
                for (const Dir d : all_dirs) {
                    const int nx = open[i].first + dx(d), nz = open[i].second + dz(d);
                    if (nx >= 0 && nz >= 0 && nx < region_size && nz < region_size && dark[cell(nx, nz)] != 0) {
                        dark[cell(nx, nz)] = 0;
                        open.emplace_back(nx, nz);
                    }
                }
            }
            patches.push_back({static_cast<int>(open.size()), open[open.size() / 2]});
        }
    }
    std::ranges::sort(patches, std::greater{});
    std::println("{} dark patches; the largest, counted from the region's corner:", patches.size());
    for (std::size_t i = 0; i < std::min<std::size_t>(8, patches.size()); ++i) {
        const auto [x, z] = patches[i].second;
        const int ground = capital ? plan.ground(x, z) : site->ground;
        std::println("  {} blocks near {},{}, on {}", patches[i].first, x, z, world.palette().states()[world.get(world.x0() + x, ground, world.z0() + z)]);
    }
}
