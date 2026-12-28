// Prints where the first lift of a region is, for scripts/e2e.sh: the button's x y z, then x y z of its landing on the
// ground floor. find_lift REGION_X REGION_Z
#include <cstdlib>
#include <print>
#include <vector>

#include "country/region.hpp"
#include "play/lifts.hpp"

using namespace play;

int main(int count, char** arguments) {
    if (count != 3) {
        std::println(stderr, "usage: find_lift REGION_X REGION_Z");
        return 2;
    }
    constexpr std::uint64_t seed = 1;  // what `city` uses as well
    const Atlas atlas(seed);
    World world(std::atoi(arguments[1]), std::atoi(arguments[2]));
    generate_region(world, atlas, seed);
    const auto state_at = [&](int x, int y, int z) { return std::string_view(world.state(world.get(x, y, z))).substr(std::string_view("minecraft:").size()); };
    for (int z = world.z0() + 8; z < world.z0() + region_size - 8; ++z) {
        for (int x = world.x0() + 8; x < world.x0() + region_size - 8; ++x) {
            for (int y = bottom_y; y < top_y; ++y) {
                if (world.get(x, y, z) == air || !is_lift_button(state_at(x, y, z))) {
                    continue;
                }
                // What the server would answer.
                const Search s = lift_search(x, y, z);
                std::vector<FoundBlock> found;
                for (int bx = s.x0; bx <= s.x1; ++bx) {
                    for (int by = s.y0; by < s.y1; ++by) {
                        for (int bz = s.z0; bz <= s.z1; ++bz) {
                            const std::string_view state = world.get(bx, by, bz) == air ? "air" : state_at(bx, by, bz);
                            if (state.starts_with("iron_door") || is_lift_button(state)) {
                                found.push_back({bx, by, bz, std::string(state)});
                            }
                        }
                    }
                }
                const auto shaft = read_lift(x, z, state_at(x, y, z), found);
                if (shaft && y == shaft->floors.front() + 1) {
                    const Spot at = shaft->landing(0);
                    std::println("{} {} {} {:.1f} {:.1f} {:.1f}", x, y, z, at.x, at.y, at.z);
                    std::println(stderr, "a lift of {} floors", shaft->floors.size());
                    return 0;
                }
                break;  // the same column has nothing better
            }
        }
    }
    std::println(stderr, "no lift in this region");
    return 1;
}
