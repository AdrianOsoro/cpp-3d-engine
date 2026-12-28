// The quarters round the central grid, and the gardens that ring it.
#include "melbourne/quarters.hpp"

#include <algorithm>
#include <cmath>

namespace melbourne {

namespace {

// Lawn under old trees, crossed by two long paths with lamps and benches. It only touches grass that is still free.
void garden(const Town& t, const Block& b, Plant kind, int apart) {
    const auto free = [&](int x, int z) {
        const std::string& ground = t.world().state(t.get(x, 0, z));
        return t.empty(x, 1, z) && (ground.contains("grass_block") || ground.contains("moss_block"));
    };
    const auto from_path = [&](int x, int z) {
        const double s = static_cast<double>(x - b.x0) / b.width(), u = static_cast<double>(z - b.z0) / b.depth();
        return std::min(std::abs(s - u), std::abs(1 - s - u)) * std::min(b.width(), b.depth());
    };
    for (int z = b.z0; z <= b.z1; ++z) {
        for (int x = b.x0; x <= b.x1; ++x) {
            if (from_path(x, z) < 1.3 && free(x, z)) {
                t.set(x, 0, z, t.bluestone);
            }
        }
    }
    t.trees(b, kind, apart, [&](int x, int z) { return from_path(x, z) > 2.5 && x > b.x0 + 1 && x < b.x1 - 1 && z > b.z0 + 1 && z < b.z1 - 1 && free(x, z); });
    for (int z = b.z0 + 4; z < b.z1 - 3; z += 11) {
        for (int x = b.x0 + 2; x < b.x1 - 2; ++x) {
            const double off = from_path(x, z);
            if (off > 1.6 && off < 2.5 && free(x, z)) {
                t.lamp(x, z);
                if (free(x, z + 1)) {
                    t.set(x, 1, z + 1, stair("dark_oak", Dir::south));
                }
                break;
            }
        }
    }
}

}  // namespace

void build_north(const Town& t) {
    build_library(t);
    garden(t, {135, 2, 238, 47}, Plant::elm, 13);  // Flagstaff Gardens
    garden(t, {391, 2, 465, 47}, Plant::elm, 13);  // Carlton Gardens
}

void build_east(const Town& t) {
    build_sport(t);
    build_south(t);
    garden(t, {433, 72, 466, 190}, Plant::elm, 12);
    garden(t, {433, 192, 466, 344}, Plant::elm, 12);     // the Treasury and Fitzroy Gardens
    garden(t, {320, 452, 376, 509}, Plant::fig, 16);     // Alexandra Gardens
    garden(t, {436, 488, 509, 509}, Plant::palm, 9);     // the Botanic Gardens
    garden(t, {44, 452, 120, 509}, Plant::gum, 11);
}

}  // namespace melbourne
