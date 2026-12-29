// Werribee Park Mansion, 1877: two storeys in the Italian manner behind a colonnade, with a tower of four storeys over the
// entrance (flickr.com/photos/82134796@N03/52631758276), of brick faced with honey-coloured Barrabool freestone
// (en.wikipedia.org/wiki/Werribee_Park). The outline is the map's and takes in the later wings. It does not say which side is
// the front: the one that looks at the fountain in the garden is taken. Heights are judged by eye.
#include <cmath>

#include "real/country.hpp"
#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

constexpr int kHigh = 12, kFirst = 6;  // to the parapet; to the upper floor
// The front in the map: its two corners, and the way it looks, towards the fountain.
constexpr Point kLeft{-24028, 16045.5}, kRight{-24050, 16060.5};

bool is_mansion(const Job& j) { return j.b.name == "Werribee Park Mansion"; }

}  // namespace

void dress_werribee(Job& j) {
    if (!is_mansion(j)) {
        return;
    }
    Look& l = j.look;
    l = Look{};
    l.style = Style::civic;
    l.wall = {{"cut_sandstone", 5}, {"sandstone", 1}}, l.trim = l.trim_family = "smooth_sandstone", l.plinth = "stone_bricks";
    l.windows = Windows::arched, l.bay = 5, l.wide = 2, l.glass = "gray_stained_glass";
    l.storey = 5, l.ground = kFirst, l.cornice = l.bands = true;
    l.floor = "spruce_planks", l.partition = "white_terracotta", l.wood = "dark_oak";
    l.use_ground = Use::lobby, l.use_upper = Use::hotel;
    j.high = kHigh;
}

void crown_werribee(Job& j) {
    if (!is_mansion(j)) {
        return;
    }
    iron_roof(j);
    constexpr int kDeep = 3, kPosts = 4, kTower = 25;
    constexpr double kHalf = 3.6;
    const double long_way = std::hypot(kRight.x - kLeft.x, kRight.z - kLeft.z);
    const Point middle{(kLeft.x + kRight.x) / 2, (kLeft.z + kRight.z) / 2};
    const Turned t{middle, (kRight.x - kLeft.x) / long_way, (kRight.z - kLeft.z) / long_way};
    const BlockId floor = j.id("smooth_stone"), stone = j.id("smooth_sandstone"), column = j.id("smooth_quartz"), rail = j.id("sandstone_wall"), roof = j.id("smooth_sandstone");
    // The colonnade runs in front of both storeys: every column outside whose way to the wall is short.
    for (const WallSpot& w : j.shape.walls) {
        if (std::abs(t.v(w.x, w.z)) > 4 || std::abs(t.u(w.x, w.z)) > long_way / 2 + 1) {
            continue;
        }
        for (int n = 1; n <= kDeep; ++n) {
            const int x = w.x + n * dx(w.out), z = w.z + n * dz(w.out);
            const int ground = ground_y(j.tile, x, z) - j.base;
            const bool posted = w.i % kPosts == 0;
            j.jut(x, kFirst, z, floor);
            j.jut(x, kHigh - 1, z, roof);
            if (n < kDeep) {
                continue;
            }
            for (int h = ground + 1; h < kHigh - 1; ++h) {
                if (h == kFirst) {
                    continue;
                }
                const bool arch = h == kFirst - 1 || h == kHigh - 2;
                if (posted || arch) {
                    j.jut(x, h, z, posted && !arch ? column : stone, true);
                } else if (h == kFirst + 1) {
                    j.jut(x, h, z, rail);
                }
            }
        }
    }
    // The tower stands behind the front's middle, on the side away from the garden.
    const Frame f = frame_of(j.b.outline);
    const double side = t.v(static_cast<int>(f.cx), static_cast<int>(f.cz)) > 0 ? 1 : -1;
    const Point at{middle.x - side * t.uz * (kHalf + 0.5), middle.z + side * t.ux * (kHalf + 0.5)};
    const Turned tower{at, t.ux, t.uz};
    const int from = j.base + eaves_of(j) - 1;
    belfry(j.world, tower, kHalf, from, j.base + kTower - from, "cut_sandstone", "smooth_sandstone");
    // A low roof over the lookout, with the flagpole on top.
    spire(j.world, tower, kHalf - 1, j.base + kTower, 3, false, "gray_concrete", "gray_concrete");
    rod(j.world, at, j.base + kTower + 3, 5);
}

}  // namespace real::built
