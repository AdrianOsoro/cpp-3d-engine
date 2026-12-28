#include "building/lift.hpp"

#include <algorithm>
#include <format>

namespace {

constexpr int kLanding = 3;  // blocks in front of the doors that stay clear

// `along` counts from the button's wall block towards the doors, `in` from the front wall into the shaft.
struct Frame {
    const LiftPlan& p;
    int x(int along, int in) const { return p.x + (dx(p.out) != 0 ? 0 : along * p.doors) - dx(p.out) * in; }
    int z(int along, int in) const { return p.z + (dx(p.out) != 0 ? along * p.doors : 0) - dz(p.out) * in; }
};

}  // namespace

void build_lift(World& w, const LiftPlan& p) {
    const Frame f{p};
    const BlockId wall = w.id("light_gray_concrete"), frame = w.id("polished_andesite"), light = w.id("sea_lantern"), lid = w.id("smooth_stone");
    for (int y = p.floors.front() + 1; y <= p.top; ++y) {
        for (int along = 0; along <= 3; ++along) {
            for (int in = 0; in <= 3; ++in) {
                const bool inside = (along == 1 || along == 2) && (in == 1 || in == 2);
                w.set(f.x(along, in), y, f.z(along, in), inside ? air : in == 0 ? frame : wall);
            }
        }
    }
    for (int along = 0; along <= 3; ++along) {
        for (int in = 0; in <= 3; ++in) {
            w.set(f.x(along, in), p.top + 1, f.z(along, in), lid);
        }
    }
    // A door faces the way one goes in; its hinge is on the outer side, seen that way.
    const Dir inwards = opposite(p.out), right = turn(inwards, 1);
    const int to_right = dx(right) != 0 ? dx(right) * p.doors : dz(right) * p.doors;  // of the second door from the first
    for (const int y : p.floors) {
        for (int along = 1; along <= 2; ++along) {
            const bool is_right = (along == 2) == (to_right > 0);
            for (const bool upper : {false, true}) {
                w.set(f.x(along, 0), y + 1 + (upper ? 1 : 0), f.z(along, 0),
                      w.id(std::format("iron_door[facing={},half={},hinge={},open=false,powered=false]", name_of(inwards), upper ? "upper" : "lower", is_right ? "right" : "left")));
            }
            w.set(f.x(along, 3), y + 3, f.z(along, 3), light);
        }
        // The landing is clear and has a floor.
        for (int along = 0; along <= 2; ++along) {
            for (int out = 1; out <= kLanding; ++out) {
                for (int h = 1; h <= 2; ++h) {
                    w.set(f.x(along, -out), y + h, f.z(along, -out), air);
                }
            }
        }
        w.set(f.x(0, -1), y + 2, f.z(0, -1), w.id(std::format("polished_blackstone_button[face=wall,facing={},powered=false]", name_of(p.out))));
    }
}

LiftFootprint footprint(const LiftPlan& p) {
    const Frame f{p};
    const int xa = f.x(0, -kLanding), xb = f.x(3, 3), za = f.z(0, -kLanding), zb = f.z(3, 3);
    return {std::min(xa, xb), std::min(za, zb), std::max(xa, xb), std::max(za, zb)};
}
