#include "shops/stairs.hpp"

#include <algorithm>
#include <format>
#include <string>

namespace shops {

namespace {

constexpr int kHead = 4;  // kept free above every step

}  // namespace

void escalator(const Kit& kit, int u, int h, int v, Side up, int rise) {
    const bool along_u = du(up) != 0;
    const std::string step = kit.stairs("polished_blackstone", up), under = kit.stairs("polished_andesite", across(up), true);
    for (int i = -1; i <= rise; ++i) {
        for (int w = 0; w < 4; ++w) {
            const int cu = u + du(up) * i + (along_u ? 0 : w), cv = v + dv(up) * i + (along_u ? w : 0);
            const bool side = w == 0 || w == 3;
            const int at = h + 1 + i;
            if (i < 0 || i == rise) {
                // The balustrades run on past the ends, where a yellow line says to mind the step.
                const int floor = i < 0 ? h : h + rise;
                if (side) {
                    kit.put(cu, floor + 1, cv, "glass_pane");
                } else {
                    kit.put(cu, floor, cv, "yellow_concrete");
                }
                continue;
            }
            for (int k = at + 1; k <= at + kHead; ++k) {
                kit.put(cu, k, cv, air);
            }
            kit.put(cu, at, cv, side ? kit.id("light_gray_concrete") : kit.id(step));
            if (side) {
                kit.put(cu, at + 1, cv, "glass_pane");
            }
            if (i > 0) {
                kit.put(cu, at - 1, cv, under);
            }
        }
    }
}

void travelator(const Kit& kit, int u, int h, int v, Side up, int rise) {
    const bool along_u = du(up) != 0;
    const int length = 2 * rise;
    for (int i = -1; i <= length; ++i) {
        for (int w = 0; w < 5; ++w) {
            const int cu = u + du(up) * i + (along_u ? 0 : w), cv = v + dv(up) * i + (along_u ? w : 0);
            const bool side = w == 0 || w == 4;
            if (i < 0 || i == length) {
                const int floor = i < 0 ? h : h + rise;
                if (side) {
                    kit.put(cu, floor + 1, cv, "glass_pane");
                } else {
                    kit.put(cu, floor, cv, "yellow_concrete");
                }
                continue;
            }
            const int at = h + 1 + i / 2;
            for (int k = at; k <= at + kHead; ++k) {
                kit.put(cu, k, cv, air);
            }
            if (side) {
                kit.put(cu, at, cv, "light_gray_concrete");
                kit.put(cu, at + 1, cv, "glass_pane");
            } else {
                kit.put(cu, at, cv, i % 2 == 0 ? "polished_blackstone_slab[type=bottom]" : "polished_blackstone");
            }
            if (at - 1 > h) {
                kit.put(cu, at - 1, cv, i % 2 == 0 ? "light_gray_concrete" : "smooth_stone_slab[type=top]");
            }
        }
    }
}

void lift(const Kit& kit, int u, int v, Side out, const std::vector<int>& floors, int top) {
    const int in = -dv(out);
    for (int h = floors.front() + 1; h <= top; ++h) {
        for (int a = 0; a <= 3; ++a) {
            for (int b = 0; b <= 3; ++b) {
                const bool inside = (a == 1 || a == 2) && (b == 1 || b == 2), corner = (a == 0 || a == 3) && (b == 0 || b == 3);
                kit.put(u + a, h, v + in * b, inside ? air : corner || b == 0 ? kit.id("light_gray_concrete") : kit.id("light_blue_stained_glass"));
            }
        }
    }
    kit.box(u, top + 1, std::min(v, v + 3 * in), u + 3, top + 1, std::max(v, v + 3 * in), "smooth_stone");
    // The cabin's floor stays at the bottom; every door opens on the shaft and is shut.
    for (const int floor : floors) {
        for (int a = 1; a <= 2; ++a) {
            const bool right_hinge = (a == 2) != (out == Side::back);
            for (const bool upper : {false, true}) {
                kit.put(u + a, floor + (upper ? 2 : 1), v,
                        kit.facing("iron_door", across(out), std::format("half={},hinge={},open=false,powered=false", upper ? "upper" : "lower", right_hinge ? "right" : "left")));
            }
            kit.put(u + a, floor + 3, v + 3 * in, "sea_lantern");
        }
        for (int a = 0; a <= 2; ++a) {
            for (int b = 1; b <= 3; ++b) {
                kit.clear(u + a, floor + 1, v - in * b, u + a, floor + 2, v - in * b);
            }
        }
        kit.put(u, floor + 2, v - in, kit.facing("polished_blackstone_button", out, "face=wall,powered=false"));
    }
}

}  // namespace shops
