// Rock is taken away only where nobody could ever see that it is gone.
#include "real/hollow.hpp"

#include <algorithm>
#include <cstdlib>

#include "check.hpp"

int main() {
    using real::kCrust;
    constexpr int kBottom = 0, kTop = 128, kGround = 70;
    World world(-1, 2, kBottom, kTop);
    const BlockId stone = world.id("stone"), bedrock = world.id("bedrock"), dirt = world.id("dirt"), wall = world.id("light_gray_concrete");
    const int x0 = world.x0(), z0 = world.z0(), last = region_size - 1;
    world.box(x0, kBottom, z0, x0 + last, kBottom, z0 + last, bedrock);
    world.box(x0, kBottom + 1, z0, x0 + last, kGround - 1, z0 + last, stone);
    world.box(x0, kGround, z0, x0 + last, kGround, z0 + last, dirt);
    // A cliff, and a tunnel with its lining.
    world.box(x0 + 200, 40, z0 + 100, x0 + 260, kGround, z0 + 160, air);
    world.box(x0 + 300, 20, z0 + 300, x0 + 400, 26, z0 + 306, wall);
    world.box(x0 + 300, 21, z0 + 301, x0 + 400, 25, z0 + 305, air);
    const World before = world;
    real::hollow_out(world);

    long gone = 0;
    for (int y = kBottom; y < kTop; ++y) {
        for (int z = z0; z <= z0 + last; ++z) {
            for (int x = x0; x <= x0 + last; ++x) {
                const BlockId was = before.get(x, y, z), is = world.get(x, y, z);
                if (was == is) {
                    continue;
                }
                CHECK(was == stone && is == air);
                CHECK(x != x0 && z != z0 && x != x0 + last && z != z0 + last);
                ++gone;
                // Everything next to it and well beyond is rock too.
                if ((x + y + z) % 97 == 0) {
                    for (int dy = -kCrust; dy <= kCrust; ++dy) {
                        for (int dz = -kCrust; dz <= kCrust; ++dz) {
                            for (int dx = -kCrust; dx <= kCrust; ++dx) {
                                if (before.inside(x + dx, y + dy, z + dz)) {
                                    const BlockId near = before.get(x + dx, y + dy, z + dz);
                                    CHECK(near == stone || near == bedrock);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    CHECK(gone > 510L * 510 * (kGround - kCrust - 2) * 9 / 10);
    CHECK(world.get(x0 + 50, kGround - kCrust, z0 + 50) == stone && world.get(x0 + 50, kGround - kCrust - 1, z0 + 50) == air);
    CHECK(world.get(x0 + 50, kBottom, z0 + 50) == bedrock);
}
