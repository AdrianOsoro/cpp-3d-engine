#include "country/farm_kit.hpp"

#include <algorithm>
#include <array>

namespace {

constexpr int kBay = 4;  // from one post to the next

// How far the roof has risen this many blocks in from the eaves.
int rise(Shape shape, int in) {
    switch (shape) {
        case Shape::gable: return in;
        case Shape::gambrel: return in <= 2 ? 2 * in : 2 + in;
        case Shape::low: return in / 2;
    }
    return in;
}

struct Place {
    int u, v;
};
// A cell of a wall: `i` runs along it, `out` away from the building.
Place on_wall(const Walls& w, Side side, int i, int out) {
    switch (side) {
        case Side::front: return {i, w.v0 - out};
        case Side::back: return {i, w.v1 + out};
        case Side::left: return {w.u0 - out, i};
        case Side::right: return {w.u1 + out, i};
    }
    return {};
}
bool runs_along_u(Side side) { return side == Side::front || side == Side::back; }

bool is_post(int i, int from, int to) { return i == from || i == to || ((i - from) % kBay == 0 && to - i >= 3); }

}  // namespace

int Walls::ridge() const {
    const int span = ridge_along_u ? v1 - v0 + 3 : u1 - u0 + 3;
    return height + rise(shape, (span - 1) / 2);
}

void raise_shell(Piecework& p, const Walls& b) {
    const Stuff& s = p.stuff;
    for (int v = b.v0 - 1; v <= b.v1 + 1; ++v) {
        for (int u = b.u0 - 1; u <= b.u1 + 1; ++u) {
            for (int y = 1; y <= b.ridge() + 2; ++y) {
                p.f.put(u, y, v, air);
            }
            if (u >= b.u0 && u <= b.u1 && v >= b.v0 && v <= b.v1) {
                p.f.put(u, 0, v, s.floor);
            }
        }
    }
    for (const Side side : all_sides) {
        const int from = runs_along_u(side) ? b.u0 : b.v0, to = runs_along_u(side) ? b.u1 : b.v1;
        for (int i = from; i <= to; ++i) {
            const auto [u, v] = on_wall(b, side, i, 0);
            const bool post = is_post(i, from, to);
            for (int y = 0; y <= b.height; ++y) {
                if (y < 2) {
                    p.f.put(u, y, v, s.base);
                } else if (post) {
                    p.f.put(u, y, v, p.log("y"));
                } else {
                    p.f.put(u, y, v, s.wall);
                }
            }
            const auto [ou, ov] = on_wall(b, side, i, 1);
            if (post) {
                p.f.put(ou, 1, ov, p.f.facing(s.base_stairs, across(side), "half=bottom"));
                p.f.put(ou, b.height - 1, ov, p.f.facing(s.trim_stairs, across(side), "half=top"));
            }
        }
        // A rail along the top binds the posts together.
        for (int i = from + 1; i < to; ++i) {
            const auto [u, v] = on_wall(b, side, i, 0);
            p.f.put(u, b.height, v, p.beam(runs_along_u(side) ? Side::right : Side::back));
        }
    }

    // The roof.
    const int a0 = (b.ridge_along_u ? b.v0 : b.u0) - 1, a1 = (b.ridge_along_u ? b.v1 : b.u1) + 1;  // across the ridge
    const int l0 = (b.ridge_along_u ? b.u0 : b.v0) - 1, l1 = (b.ridge_along_u ? b.u1 : b.v1) + 1;  // along it
    for (int a = a0; a <= a1; ++a) {
        const int in = std::min(a - a0, a1 - a);
        const bool lower_half = a - a0 < a1 - a, middle = (a1 - a0) % 2 == 0 && in == (a1 - a0) / 2;
        const int y = b.height + rise(b.shape, in), below = in == 0 ? y : b.height + rise(b.shape, in - 1) + 1;
        const Side up = b.ridge_along_u ? (lower_half ? Side::back : Side::front) : (lower_half ? Side::right : Side::left);
        for (int l = l0; l <= l1; ++l) {
            const int u = b.ridge_along_u ? l : a, v = b.ridge_along_u ? a : l;
            const bool rim = l == l0 || l == l1;
            if ((l == l0 + 1 || l == l1 - 1) && in > 0) {
                for (int k = b.height + 1; k < y; ++k) {
                    p.f.put(u, k, v, (a - a0 - 1) % kBay == 0 ? Mix(p.w.id(p.log("y"))) : s.wall);
                }
            }
            for (int k = below; k < y; ++k) {
                p.f.put(u, k, v, rim ? Mix(p.w.id(p.planks())) : s.roof);
            }
            if (b.shape == Shape::low) {
                p.f.put(u, y, v, in == 1 ? Mix(s.roof) : Mix(p.w.id((rim ? s.trim_slab : s.roof_slab) + (in % 2 == 0 ? "[type=bottom]" : "[type=top]"))));
            } else if (middle) {
                p.f.put(u, y, v, s.roof);
                p.f.put(u, y + 1, v, (rim ? s.trim_slab : s.roof_slab) + "[type=bottom]");
            } else {
                p.f.put(u, y, v, p.f.facing(rim ? s.trim_stairs : s.roof_stairs, up, "half=bottom"));
            }
        }
    }

    // Tie beams across, each second one with a lantern.
    int n = 0;
    for (int l = l0 + 1 + kBay; l < l1 - 2; l += kBay, ++n) {
        for (int a = a0 + 2; a <= a1 - 2; ++a) {
            p.f.put(b.ridge_along_u ? l : a, b.height, b.ridge_along_u ? a : l, p.beam(b.ridge_along_u ? Side::back : Side::right));
        }
        if (n % 2 == 0) {
            const int a = (a0 + a1) / 2;
            p.f.put(b.ridge_along_u ? l : a, b.height - 1, b.ridge_along_u ? a : l, "lantern[hanging=true]");
        }
    }
    if (n == 0) {
        // Too short for a tie beam of its own.
        const int a = (a0 + a1) / 2, l = (l0 + l1) / 2;
        for (int k = a0 + 2; k <= a1 - 2; ++k) {
            p.f.put(b.ridge_along_u ? l : k, b.height, b.ridge_along_u ? k : l, p.beam(b.ridge_along_u ? Side::back : Side::right));
        }
        p.f.put(b.ridge_along_u ? l : a, b.height - 1, b.ridge_along_u ? a : l, "lantern[hanging=true]");
    }
    // A pitching window high in each gable.
    if (b.shape != Shape::low) {
        const int a = (a0 + a1) / 2;
        for (const int l : {l0 + 1, l1 - 1}) {
            for (int k = b.height + 2; k <= b.height + 3 && k < b.height + rise(b.shape, (a1 - a0) / 2); ++k) {
                p.f.put(b.ridge_along_u ? l : a, k, b.ridge_along_u ? a : l, "glass_pane");
            }
        }
    }
}

void cut_opening(Piecework& p, const Walls& b, Side side, int from, int to, int height) {
    for (int i = from; i <= to; ++i) {
        for (int out = 0; out <= 1; ++out) {
            const auto [u, v] = on_wall(b, side, i, out);
            for (int y = 1; y <= height; ++y) {
                p.f.put(u, y, v, air);
            }
        }
        const auto [u, v] = on_wall(b, side, i, 0);
        p.f.put(u, 0, v, p.stuff.floor);
        if (height < b.height) {
            p.f.put(u, height + 1, v, p.beam(runs_along_u(side) ? Side::right : Side::back));
        }
    }
    for (const int i : {from - 1, to + 1}) {
        const auto [u, v] = on_wall(b, side, i, 0);
        for (int y = 1; y <= height + 1; ++y) {
            p.f.put(u, y, v, p.log("y"));
        }
    }
}

void hang_door(Piecework& p, const Walls& b, Side side, int at) {
    cut_opening(p, b, side, at, at, 2);
    const auto [u, v] = on_wall(b, side, at, 0);
    p.f.put(u, 1, v, p.f.facing(p.stuff.wood + "_door", across(side), "half=lower,hinge=left,open=false,powered=false"));
    p.f.put(u, 2, v, p.f.facing(p.stuff.wood + "_door", across(side), "half=upper,hinge=left,open=false,powered=false"));
    // A lamp over it, on a bracket.
    const auto [ou, ov] = on_wall(b, side, at, 1);
    if (b.height > 4) {
        p.f.put(ou, 4, ov, p.f.facing(p.stuff.trim_stairs, across(side), "half=top"));
        p.f.put(ou, 3, ov, "lantern[hanging=true]");
    }
}

void fold_doors(Piecework& p, const Walls& b, Side side, int from, int to, int height) {
    const int leaf = (to - from + 1) / 2;
    for (int k = 1; k <= leaf; ++k) {
        for (const int i : {from - k, to + k}) {
            const auto [u, v] = on_wall(b, side, i, 1);
            for (int y = 1; y <= height; ++y) {
                p.f.put(u, y, v, p.f.facing((y == 1 || y == height ? "birch" : p.stuff.wood) + "_trapdoor", side, "half=bottom,open=true,powered=false,waterlogged=false"));
            }
        }
    }
}

void add_windows(Piecework& p, const Walls& b, Side side, int sill, int head) {
    const int from = runs_along_u(side) ? b.u0 : b.v0, to = runs_along_u(side) ? b.u1 : b.v1;
    for (int i = from + 1; i < to; ++i) {
        if (is_post(i, from, to) || is_post(i - 1, from, to) || is_post(i + 1, from, to)) {
            continue;
        }
        const auto [u, v] = on_wall(b, side, i, 0);
        const auto [ou, ov] = on_wall(b, side, i, 1);
        bool whole = true;
        for (int y = 1; y <= head; ++y) {
            whole = whole && p.f.get(u, y, v) != air && p.f.get(ou, y, ov) == air && !p.w.state(p.f.get(u, y, v)).contains("_door");
        }
        if (!whole) {
            continue;
        }
        for (int y = sill; y <= head; ++y) {
            p.f.put(u, y, v, "glass_pane");
        }
        p.f.put(ou, sill - 1, ov, p.stuff.trim_slab + "[type=top]");
        p.f.put(ou, head + 1, ov, p.f.facing(p.stuff.trim_stairs, across(side), "half=top"));
    }
}

void fence_round(Piecework& p, int u0, int v0, int u1, int v1, std::string_view fence) {
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            if (u == u0 || u == u1 || v == v0 || v == v1) {
                p.f.put_if_air(u, 1, v, fence);
            }
        }
    }
}
