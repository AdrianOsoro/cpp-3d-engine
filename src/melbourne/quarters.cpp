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

// Lawns behind the houses, with a paved lane and washing lines.
void yards(const Town& t, const Block& b, bool lane_along_x) {
    for (int z = b.z0; z <= b.z1; ++z) {
        for (int x = b.x0; x <= b.x1; ++x) {
            const int off = lane_along_x ? z - (b.z0 + b.z1) / 2 : x - (b.x0 + b.x1) / 2;
            const int at = lane_along_x ? x : z;
            if (std::abs(off) <= 1) {
                t.set(x, 0, z, t.cobbles);
            } else if (std::abs(off) == 2) {
                // Fences of old palings with a gate for each house.
                t.set(x, 1, z, at % 7 == 3 ? "spruce_fence_gate[facing=north,in_wall=false,open=true,powered=false]" : "spruce_fence");
            } else if (at % 14 == 5 && std::abs(off) == 5) {
                t.plant(x, z, Plant::small);
            }
        }
    }
}

}  // namespace

void build_north(const Town& t) {
    build_library(t);
    build_market(t);
    garden(t, {135, 2, 176, 47}, Plant::elm, 12);  // Flagstaff Gardens
    build_exhibition(t);
    garden(t, {391, 2, 465, 47}, Plant::elm, 13);  // Carlton Gardens
    // Carlton: one row towards Victoria Street, one towards a lane behind it.
    build_terraces(t, {278, 37, 328, 49}, Dir::south, true);
    build_terraces(t, {331, 37, 381, 49}, Dir::south, true);
    yards(t, {278, 24, 381, 36}, true);
    build_terraces(t, {278, 11, 328, 23}, Dir::north, false);
    build_terraces(t, {331, 11, 381, 23}, Dir::north, true);
    for (int z = 6; z <= 10; ++z) {
        for (int x = 272; x <= 386; ++x) {
            t.set(x, 0, z, z == 8 ? t.cobbles : t.bluestone);
        }
    }
    build_terraces(t, {44, 37, 120, 49}, Dir::south, true);
    garden(t, {44, 2, 120, 34}, Plant::gum, 11);
}

void build_east(const Town& t) {
    build_sport(t);
    build_south(t);
    build_parliament(t);
    build_shrine(t);
    garden(t, {433, 72, 466, 200}, Plant::elm, 12);
    garden(t, {433, 257, 466, 344}, Plant::elm, 12);     // the Treasury and Fitzroy Gardens
    garden(t, {320, 452, 376, 509}, Plant::fig, 16);     // Alexandra Gardens
    garden(t, {380, 484, 467, 509}, Plant::fig, 14);     // the Botanic Gardens
    garden(t, {44, 452, 120, 509}, Plant::gum, 11);
    // Fitzroy above the freeway and Richmond below it, along the far side of Hoddle Street.
    build_terraces(t, {481, 72, 493, 150}, Dir::west, true);
    build_terraces(t, {481, 154, 493, 239}, Dir::west, true);
    build_terraces(t, {481, 273, 493, 344}, Dir::west, true);
    build_terraces(t, {481, 2, 493, 48}, Dir::west, true);
    for (const auto& [z0, z1] : {std::pair{72, 239}, std::pair{273, 344}, std::pair{2, 48}}) {
        yards(t, {494, z0, 510, z1}, false);
    }
}

}  // namespace melbourne
