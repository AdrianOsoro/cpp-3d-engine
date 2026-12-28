#include "building/house.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "building/frame.hpp"
#include "words/labels.hpp"

namespace {

// A box of floors with its own roof. A house is one or more of these joined together.
struct Wing {
    int u0, v0, u1, v1;  // outer faces of the walls, both included
    int floors;
    Roof roof;
    bool ridge_along_u;
    Pitch pitch;
    bool contains(int u, int v) const { return u >= u0 && u <= u1 && v >= v0 && v <= v1; }
};

struct Room {
    int u0, v0, u1, v1;
    int floor;
};

class House {
public:
    House(World& world, const Lot& lot, const Style& style, Rng rng)
        : world_(world), style_(style), m_(style.materials), rng_(rng), width_(lot.width()), depth_(lot.depth()),
          f_(make_frame(world, lot)) {}

    void build() {
        choose_shape();
        int y = 0;
        for (int i = 0; i <= tallest_; ++i) {
            level_.push_back(y);
            y += i == 0 ? style_.ground_height : style_.upper_height;
        }
        clear_site();
        for (int i = 0; i < tallest_; ++i) {
            build_floor(i);
        }
        build_roofs();
        for (int i = 0; i < tallest_; ++i) {
            build_facades(i);
        }
        build_stairs();
        build_chimney();
        furnish();
        ivy();
        label_house(world_, style_.trade, f_.x(door_u_, door_v_ - 1), f_.y() + 1, f_.z(door_u_, door_v_ - 1), f_.dir(Side::front), rng_.bits());
    }

private:
    static Frame make_frame(World& world, const Lot& lot) {
        switch (lot.front) {
            case Dir::south: return {world, lot.x0, lot.y, lot.z1, Dir::south};
            case Dir::north: return {world, lot.x1, lot.y, lot.z0, Dir::north};
            case Dir::east: return {world, lot.x1, lot.y, lot.z1, Dir::east};
            default: return {world, lot.x0, lot.y, lot.z0, Dir::west};
        }
    }

    // ---- Shape ----

    void choose_shape() {
        const int floors = rng_.pick(style_.min_floors, style_.max_floors);
        const int w = width_ - 2;  // one block all round is kept for sills, pillars and eaves
        const int d = depth_ - 2;
        const Roof roof = rng_.of(style_.roofs);
        const bool gable_to_street = style_.trade == Trade::merchant || style_.trade == Trade::warehouse ||
                                     (w <= d && rng_.chance(0.8)) || (w < d + 4 && rng_.chance(0.3));
        const auto wing = [&](int u0, int v0, int u1, int v1, int n, bool along_u) {
            wings_.push_back({u0, v0, u1, v1, n, roof, along_u, style_.pitch});
        };
        const int shape = rng_.pick(0, 9);
        if (w >= 13 && d >= 11 && shape <= 3) {  // U: two wings embrace a front court
            const int side = w / 3;
            wing(1, d / 2, w, d, floors, true);
            wing(1, 1, side, d, floors - (rng_.chance(0.3) && floors > 1), false);
            wing(w - side + 1, 1, w, d, floors - (rng_.chance(0.3) && floors > 1), false);
        } else if (w >= 9 && d >= 9 && shape <= 6) {  // L: a main house with a wing behind
            const int part = std::max(6, w / 2);
            wing(1, 1, w, std::max(7, d / 2 + 1), floors, !gable_to_street || w > 9);
            const bool left = rng_.chance(0.5);
            wing(left ? 1 : w - part + 1, 1, left ? part : w, d, std::max(1, floors - rng_.pick(0, 1)), false);
        } else {
            wing(1, 1, w, d, floors, !gable_to_street);
        }
        if (w >= 12 && d >= 9 && style_.trade != Trade::warehouse && style_.trade != Trade::shack && rng_.chance(0.4)) {
            // A corner tower, one floor taller than the rest.
            const bool left = rng_.chance(0.5);
            wings_.push_back({left ? 1 : w - 5, 1, left ? 6 : w, 6, floors + 1, Roof::hip, true, Pitch::steep});
        }
        for (const Wing& each : wings_) {
            tallest_ = std::max(tallest_, each.floors);
        }
    }

    // How far a floor leans out at the front.
    int jetty(int floor) const { return style_.jetty && floor > 0 ? 1 : 0; }

    bool in_wing(const Wing& w, int u, int v, int floor) const {
        const int lean = w.v0 == 1 ? jetty(floor) : 0;
        return floor < w.floors && u >= w.u0 && u <= w.u1 && v >= w.v0 - lean && v <= w.v1;
    }
    bool solid_plan(int u, int v, int floor) const {
        return std::ranges::any_of(wings_, [&](const Wing& w) { return in_wing(w, u, v, floor); });
    }
    bool is_wall(int u, int v, int floor) const {
        if (!solid_plan(u, v, floor)) {
            return false;
        }
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                if (!solid_plan(u + a, v + b, floor)) {
                    return true;
                }
            }
        }
        return false;
    }
    bool is_inside(int u, int v, int floor) const { return solid_plan(u, v, floor) && !is_wall(u, v, floor); }

    void clear_site() {
        for (int u = 0; u < width_; ++u) {
            for (int v = 0; v < depth_; ++v) {
                for (int y = 1; y < level_.back() + 14; ++y) {
                    f_.put(u, y, v, air);
                }
                f_.put(u, 0, v, m_.base);
            }
        }
    }

    void build_floor(int floor) {
        const int y = level_[static_cast<std::size_t>(floor)];
        const int height = floor == 0 ? style_.ground_height : style_.upper_height;
        const Mix& wall = floor == 0 ? m_.base : m_.wall;
        const BlockId planks = world_.id(floor == 0 && style_.trade == Trade::workshop ? "polished_andesite" : m_.planks);
        for (int u = 0; u < width_; ++u) {
            for (int v = -1; v < depth_; ++v) {
                if (is_inside(u, v, floor)) {
                    f_.put(u, y, v, planks);
                } else if (is_wall(u, v, floor)) {
                    for (int h = 0; h < height; ++h) {
                        f_.put(u, y + h, v, wall);
                    }
                }
            }
        }
    }

    // ---- Facades ----

    struct Run {
        int u, v;       // first cell
        int along_u, along_v;
        int length;
        Side out;
    };

    std::vector<Run> runs(int floor) const {
        std::vector<Run> out;
        for (const Side side : all_sides) {
            const bool horizontal = dv(side) != 0;
            const int lines = horizontal ? depth_ : width_;
            const int cells = horizontal ? width_ : depth_;
            for (int line = -1; line < lines; ++line) {
                int start = -2;
                for (int c = -1; c <= cells; ++c) {
                    const int u = horizontal ? c : line;
                    const int v = horizontal ? line : c;
                    const bool faces = solid_plan(u, v, floor) && !solid_plan(u + du(side), v + dv(side), floor);
                    if (faces && start == -2) {
                        start = c;
                    }
                    if (!faces && start != -2) {
                        out.push_back({horizontal ? start : line, horizontal ? line : start, horizontal ? 1 : 0, horizontal ? 0 : 1, c - start, side});
                        start = -2;
                    }
                }
            }
        }
        return out;
    }

    void build_facades(int floor) {
        const int y = level_[static_cast<std::size_t>(floor)];
        const int height = floor == 0 ? style_.ground_height : style_.upper_height;
        const std::vector<Run> all = runs(floor);
        const Run* door_run = nullptr;
        if (floor == 0) {
            // The front door goes in the longest wall nearest the street.
            for (const Run& run : all) {
                if (run.out == Side::front && run.length >= 3 &&
                    (door_run == nullptr || run.v < door_run->v || (run.v == door_run->v && run.length > door_run->length))) {
                    door_run = &run;
                }
            }
        }
        for (const Run& run : all) {
            build_run(run, floor, y, height, &run == door_run);
        }
    }

    void build_run(const Run& run, int floor, int y, int height, bool has_door) {
        const auto at = [&](int i, int out) {
            return std::pair{run.u + run.along_u * i + du(run.out) * out, run.v + run.along_v * i + dv(run.out) * out};
        };
        const auto put = [&](int i, int out, int h, const auto& what) {
            const auto [u, v] = at(i, out);
            f_.put(u, y + h, v, what);
        };
        const auto put_outside = [&](int i, int h, std::string_view what) {
            const auto [u, v] = at(i, 1);
            if (!solid_plan(u, v, floor)) {
                f_.put_if_air(u, y + h, v, what);
            }
        };
        const Side along = run.along_u != 0 ? Side::right : Side::back;
        const bool log_post = m_.post.ends_with("_log");
        const std::string upright = log_post ? m_.post + "[axis=y]" : m_.post;
        const std::string beam = log_post ? f_.axis(m_.post, along) : m_.post;
        const bool frame = style_.timber && floor > 0;

        // Divide the wall into bays, with a post at each division.
        const int inner = run.length - 2;
        const int bays = std::max(1, static_cast<int>(std::lround(inner / 4.4)));
        std::vector<int> posts{0};
        for (int b = 1; b < bays; ++b) {
            posts.push_back(static_cast<int>(std::lround(static_cast<double>(b) * (run.length - 1) / bays)));
        }
        posts.push_back(run.length - 1);
        for (const int p : posts) {
            const bool corner = p == 0 || p == run.length - 1;
            if (corner || frame || floor > 0) {
                for (int h = 0; h < height; ++h) {
                    put(p, 0, h, upright);
                }
            }
            if (floor == 0) {
                // Buttresses at street level: a visible, heavy base.
                for (int h = 1; h < height - 1; ++h) {
                    const auto [u, v] = at(p, 1);
                    if (!solid_plan(u, v, 0) && f_.get(u, y + h, v) == air && !(style_.crooked && !corner)) {
                        if (h == height - 2) {
                            f_.put(u, y + h, v, f_.facing(m_.base_stairs, across(run.out), "half=bottom"));
                        } else {
                            f_.put(u, y + h, v, m_.base);
                        }
                    }
                }
            }
        }
        if (frame) {
            for (int i = 1; i < run.length - 1; ++i) {
                put(i, 0, 0, beam);
                if (floor + 1 == tallest_ || rng_.chance(0.0)) {
                    put(i, 0, height - 1, beam);
                }
            }
        }
        // A course along the top of each floor throws a shadow line. Under a jetty it becomes brackets.
        const bool jetty_above = run.out == Side::front && jetty(floor + 1) > jetty(floor) && floor + 1 < tallest_ && run.v == 1;
        for (int i = 0; i < run.length; ++i) {
            if (jetty_above) {
                if (std::ranges::find(posts, i) != posts.end()) {
                    put_outside(i, height - 1, f_.facing(m_.trim_stairs, across(run.out), "half=top"));
                }
            } else if (!frame || floor + 1 == tallest_) {
                put_outside(i, height - 1, f_.facing(m_.trim_stairs, across(run.out), "half=top"));
            }
        }

        const int door_bay = has_door ? (bays > 2 ? bays / 2 : rng_.pick(0, bays - 1)) : -1;
        for (int b = 0; b < bays; ++b) {
            const int from = posts[static_cast<std::size_t>(b)] + 1;
            const int to = posts[static_cast<std::size_t>(b) + 1] - 1;
            if (to < from) {
                continue;
            }
            if (b == door_bay) {
                build_door(run, at, put, put_outside, (from + to) / 2, height);
                continue;
            }
            const auto [mu, mv] = at((from + to) / 2, -1);
            if (!is_inside(mu, mv, floor)) {
                continue;  // no room behind this piece of wall
            }
            build_window(run, at, put, put_outside, floor, from, to, height, along);
        }
    }

    void build_door(const Run& run, auto at, auto put, auto put_outside, int i, int height) {
        const std::string door = m_.wood + "_door";
        const Side in = across(run.out);
        put(i, 0, 1, f_.facing(door, in, "half=lower,hinge=left,open=false,powered=false"));
        put(i, 0, 2, f_.facing(door, in, "half=upper,hinge=left,open=false,powered=false"));
        put(i, 0, 3, m_.post.ends_with("_log") ? f_.axis(m_.post, Side::right) : m_.post);
        for (const int side : {-1, 1}) {
            put(i + side, 0, 1, m_.post.ends_with("_log") ? m_.post + "[axis=y]" : m_.post);
            put(i + side, 0, 2, m_.post.ends_with("_log") ? m_.post + "[axis=y]" : m_.post);
        }
        const auto [u, v] = at(i, 1);
        f_.put(u, f_.y() - f_.y(), v, m_.base);
        for (int h = 1; h <= 3; ++h) {
            f_.put(u, h, v, air);
        }
        if (height > 4) {
            // A small canopy with a lamp beside it.
            for (int k = -1; k <= 1; ++k) {
                const auto [cu, cv] = at(i + k, 1);
                if (f_.get(cu, 4, cv) == air) {
                    f_.put(cu, 4, cv, m_.trim_slab + "[type=bottom]");
                }
            }
        }
        put_outside(i + 1, 3, "lantern[hanging=true]");
        door_u_ = run.u + run.along_u * i;
        door_v_ = run.v + run.along_v * i;
    }

    void build_window(const Run& run, auto at, auto put, auto put_outside, int floor, int from, int to, int height, Side along) {
        const int space = to - from + 1;
        const bool store = style_.trade == Trade::warehouse;
        const int wide = std::min(space, space >= 5 ? 3 : space >= 4 ? 2 : space == 3 ? (rng_.chance(0.5) ? 1 : 3) : space);
        const int left = from + (space - wide) / 2;
        const int right = left + wide - 1;
        const int sill = 2;
        const int head = std::min(height - 2, sill + (style_.trade == Trade::mansion && height > 4 ? 2 : 1));
        if (store && floor == 0 && rng_.chance(0.5)) {
            // Warehouses stack goods against blank bays instead.
            for (int i = from; i <= to; ++i) {
                if (rng_.chance(0.6)) {
                    put_outside(i, 1, rng_.chance(0.6) ? "barrel[facing=up]" : f_.axis("stripped_spruce_log", along));
                }
            }
        }
        for (int i = left; i <= right; ++i) {
            for (int h = sill; h <= head; ++h) {
                put(i, 0, h, m_.glass);
            }
            if (style_.timber && floor > 0) {
                put(i, 0, sill - 1, m_.planks);
            }
        }
        const Side in = across(run.out);
        const bool flowers = rng_.chance(style_.flowers);
        const bool shutters = rng_.chance(style_.shutters);
        const bool balcony = floor > 0 && run.out == Side::front && wide >= 2 && rng_.chance(style_.balconies * 2);
        if (balcony) {
            for (int i = left - 1; i <= right + 1; ++i) {
                put_outside(i, 0, m_.trim_slab + "[type=top]");
                put_outside(i, 1, m_.wood + "_fence");
            }
            return;
        }
        static constexpr std::array flower_pots{"potted_red_tulip", "potted_cornflower", "potted_allium", "potted_oxeye_daisy",
                                                "potted_poppy", "potted_pink_tulip", "potted_dandelion", "potted_fern"};
        const std::string_view pot = rng_.of(flower_pots);
        for (int i = left; i <= right; ++i) {
            put_outside(i, sill - 1, m_.trim_slab + "[type=top]");
            if (flowers) {
                put_outside(i, sill, i % 2 == 0 || wide < 3 ? std::string(pot) : std::string("potted_fern"));
            }
            if (!shutters) {
                put_outside(i, head + 1, f_.facing(m_.trim_stairs, in, "half=top"));
            }
        }
        if (shutters) {
            for (const int i : {left - 1, right + 1}) {
                for (int h = sill; h <= head; ++h) {
                    put_outside(i, h, f_.facing(m_.wood + "_trapdoor", run.out, "half=bottom,open=true"));
                }
            }
        }
        (void)at;
    }

    // ---- Roofs ----

    struct RoofCell {
        int height = -1;  // top block of the roof here
        int thickness = 1;
        Side up = Side::back;
        bool ridge = false;
        bool trim = false;
        bool half = false;
    };

    int wall_top(const Wing& w) const { return level_[static_cast<std::size_t>(w.floors)] - 1; }

    void build_roofs() {
        constexpr int margin = 3;
        const int columns = width_ + 2 * margin;
        std::vector<RoofCell> cells(static_cast<std::size_t>(columns * (depth_ + 2 * margin)));
        const auto cell = [&](int u, int v) -> RoofCell& {
            return cells[static_cast<std::size_t>((v + margin) * columns + u + margin)];
        };
        for (const Wing& w : wings_) {
            const int lean = w.v0 == 1 ? jetty(w.floors - 1) : 0;
            const int u0 = w.u0 - 1, u1 = w.u1 + 1, v0 = w.v0 - lean - 1, v1 = w.v1 + 1;
            const int base = wall_top(w);
            for (int u = u0; u <= u1; ++u) {
                for (int v = v0; v <= v1; ++v) {
                    const int from_u = std::min(u - u0, u1 - u);
                    const int from_v = std::min(v - v0, v1 - v);
                    RoofCell r;
                    int t = 0;
                    bool across_u = false;  // slopes along u
                    if (w.roof == Roof::gable) {
                        across_u = !w.ridge_along_u;
                        t = across_u ? from_u : from_v;
                        r.trim = (across_u ? from_v : from_u) == 0;
                    } else {
                        across_u = from_u < from_v;
                        t = std::min(from_u, from_v);
                    }
                    const int span = across_u || w.roof != Roof::gable ? std::min(u1 - u0, w.roof == Roof::gable ? u1 - u0 : v1 - v0) : v1 - v0;
                    r.ridge = (span % 2 == 0) && t == span / 2;
                    r.up = across_u ? (u - u0 < u1 - u ? Side::right : Side::left) : (v - v0 < v1 - v ? Side::back : Side::front);
                    if (w.roof == Roof::mansard) {
                        // Steep to the first break, then nearly flat.
                        r.height = base + (t <= 2 ? t * 2 : 4 + (t - 2) / 2);
                        r.thickness = t <= 2 && t > 0 ? 2 : 1;
                        r.half = t > 2;
                        r.ridge = false;
                        if (t > 2 && (t - 2) % 2 == 0) {
                            r.thickness = 1;
                        }
                    } else if (w.pitch == Pitch::steep) {
                        // Three up for every two in.
                        r.height = base + t + t / 2;
                        r.thickness = t % 2 == 0 && t > 0 ? 2 : 1;
                    } else if (w.pitch == Pitch::shallow) {
                        r.height = base + (t + 1) / 2;
                        r.half = true;
                    } else {
                        r.height = base + t;
                    }
                    if (t == 0) {
                        r.thickness = 1;
                    }
                    if (r.height > cell(u, v).height) {
                        cell(u, v) = r;
                    }
                    // Close the triangle under a gable, or the sides under a mansard.
                    if (in_wing(w, u, v, w.floors - 1) && w.roof == Roof::gable) {
                        const bool end = across_u ? (v == v0 + 1 || v == v1 - 1) : (u == u0 + 1 || u == u1 - 1);
                        if (end) {
                            for (int y = base + 1; y <= r.height - r.thickness; ++y) {
                                f_.put(u, y, v, m_.wall);
                            }
                        }
                    }
                }
            }
            gable_windows(w, base, u0, u1, v0, v1);
        }
        const BlockId slab_low = world_.id(m_.roof_slab + "[type=bottom]");
        const BlockId slab_high = world_.id(m_.roof_slab + "[type=top]");
        for (int v = -margin; v < depth_ + margin; ++v) {
            for (int u = -margin; u < width_ + margin; ++u) {
                const RoofCell& r = cell(u, v);
                if (r.height < 0) {
                    continue;
                }
                // Outside the lot, never build over a neighbour's walls.
                const bool outside = u < 0 || u >= width_ || v < -2 || v >= depth_;
                if (outside && f_.get(u, r.height, v) != air) {
                    continue;
                }
                if (outside && (u < 0 || u >= width_ || v >= depth_)) {
                    continue;
                }
                const std::string& stairs = r.trim ? m_.roof_trim_stairs : m_.roof_stairs;
                for (int k = 1; k < r.thickness; ++k) {
                    f_.put(u, r.height - k, v, r.trim ? Mix(world_.id(m_.roof_trim_stairs == "spruce_stairs" ? "spruce_planks" : m_.roof_trim_slab + "[type=double]")) : m_.roof);
                }
                if (r.half) {
                    f_.put(u, r.height, v, (r.height * 2 + u + v) % 2 == 0 && false ? slab_low : half_block(r, cell, u, v) ? slab_low : slab_high);
                } else if (r.ridge) {
                    f_.put(u, r.height, v, m_.roof);
                    if (f_.get(u, r.height + 1, v) == air) {
                        f_.put(u, r.height + 1, v, (r.trim ? m_.roof_trim_slab : m_.roof_slab) + "[type=bottom]");
                    }
                } else {
                    f_.put(u, r.height, v, f_.facing(stairs, r.up, "half=bottom"));
                }
            }
        }
        for (const Wing& w : wings_) {
            dormers(w);
            if (w.roof == Roof::hip && w.u1 - w.u0 <= 6 && w.v1 - w.v0 <= 6) {
                finial(w);
            }
        }
    }

    static bool half_block(const RoofCell& r, auto cell, int u, int v) {
        // Two columns share each height on a shallow slope; the lower one takes the lower half.
        const RoofCell& uphill = cell(u + du(r.up), v + dv(r.up));
        return uphill.height == r.height;
    }

    void finial(const Wing& w) {
        const int u = (w.u0 + w.u1) / 2;
        const int v = (w.v0 + w.v1) / 2;
        int y = wall_top(w) + 14;
        while (y > wall_top(w) && f_.get(u, y, v) == air) {
            --y;
        }
        f_.put(u, y + 1, v, m_.base_wall);
        f_.put(u, y + 2, v, "waxed_lightning_rod[facing=up]");
    }

    void gable_windows(const Wing& w, int base, int u0, int u1, int v0, int v1) {
        if (w.roof != Roof::gable) {
            return;
        }
        const bool across_u = !w.ridge_along_u;
        const int span = across_u ? u1 - u0 : v1 - v0;
        if (span < 7) {
            return;
        }
        const int middle = (across_u ? u0 + u1 : v0 + v1) / 2;
        for (const int end : {0, 1}) {
            const int line = across_u ? (end == 0 ? v0 + 1 : v1 - 1) : (end == 0 ? u0 + 1 : u1 - 1);
            const Side out = across_u ? (end == 0 ? Side::front : Side::back) : (end == 0 ? Side::left : Side::right);
            for (int k = middle; k <= middle + (span % 2); ++k) {
                const int u = across_u ? k : line;
                const int v = across_u ? line : k;
                for (int h = 2; h <= 3; ++h) {
                    f_.put(u, base + h, v, m_.glass);
                }
                f_.put_if_air(u + du(out), base + 1, v + dv(out), m_.trim_slab + "[type=top]");
            }
        }
    }

    void dormers(const Wing& w) {
        const int along = w.ridge_along_u ? w.u1 - w.u0 : w.v1 - w.v0;
        const int span = w.ridge_along_u ? w.v1 - w.v0 : w.u1 - w.u0;
        if (w.roof == Roof::hip || along < 8 || span < 7 || style_.trade == Trade::shack || w.pitch == Pitch::shallow || !rng_.chance(0.75)) {
            return;
        }
        const int base = wall_top(w);
        const std::array<Side, 2> faces = w.ridge_along_u ? std::array{Side::front, Side::back} : std::array{Side::left, Side::right};
        const int count = std::max(1, along / 6);
        for (const Side face : faces) {
            for (int n = 0; n < count; ++n) {
                const int at = (w.ridge_along_u ? w.u0 : w.v0) + (2 * n + 1) * along / (2 * count);
                const int lean = w.v0 == 1 ? jetty(w.floors - 1) : 0;
                const int line = face == Side::front ? w.v0 - lean : face == Side::back ? w.v1 : face == Side::left ? w.u0 : w.u1;
                const auto cell = [&](int side, int in) {
                    return w.ridge_along_u ? std::pair{at + side, line - dv(face) * in} : std::pair{line - du(face) * in, at + side};
                };
                const Side to_right = w.ridge_along_u ? Side::right : Side::back;
                // Skip it if another wing's roof covers this spot.
                const auto [tu, tv] = cell(0, 1);
                if (std::ranges::any_of(wings_, [&](const Wing& other) { return &other != &w && other.contains(tu, tv); })) {
                    continue;
                }
                for (int in = 1; in <= 4; ++in) {
                    for (int side = -1; side <= 1; ++side) {
                        const auto [u, v] = cell(side, in);
                        for (int h = 2; h <= 3; ++h) {
                            if (side != 0) {
                                if (in < 3) {
                                    f_.put(u, base + h, v, m_.wall);
                                }
                            } else {
                                f_.put(u, base + h, v, in == 1 ? world_.id(m_.glass) : air);
                            }
                        }
                    }
                }
                for (int in = 0; in <= 4; ++in) {
                    for (const int side : {-2, -1, 0, 1, 2}) {
                        const auto [u, v] = cell(side, in);
                        const int y = base + (std::abs(side) == 2 ? 3 : std::abs(side) == 1 ? 4 : 5);
                        if (in > 1 && f_.get(u, y, v) != air) {
                            continue;
                        }
                        if (std::abs(side) == 2 && in > 2) {
                            continue;
                        }
                        const Side up = side < 0 ? to_right : across(to_right);
                        f_.put(u, y, v, side == 0 ? m_.roof_slab + "[type=bottom]" : f_.facing(in == 0 ? m_.roof_trim_stairs : m_.roof_stairs, up, "half=bottom"));
                    }
                }
            }
        }
    }

    // ---- Inside ----

    struct Cell {
        int u, v;
    };

    bool reserved(int u, int v) const {
        return std::ranges::any_of(keep_clear_, [&](const Cell& c) { return c.u == u && c.v == v; });
    }

    void build_stairs() {
        keep_clear_.push_back({door_u_, door_v_ + 1});
        keep_clear_.push_back({door_u_, door_v_ + 2});
        // Flights stack above each other in the wing that has every floor.
        const Wing& tall = *std::ranges::max_element(wings_, {}, &Wing::floors);
        const std::string stairs = m_.wood + "_stairs";
        const int u0 = tall.u0 + 1, u1 = tall.u1 - 1, v0 = tall.v0 + 1, v1 = tall.v1 - 1;
        const int longest = std::max(style_.ground_height, style_.upper_height);
        for (int floor = 0; floor + 1 < tallest_; ++floor) {
            const int y = level_[static_cast<std::size_t>(floor)];
            const int rise = floor == 0 ? style_.ground_height : style_.upper_height;
            const auto flight = [&](int u, int v, Side way) {
                for (int i = 0; i < rise; ++i) {
                    const int cu = u + du(way) * i;
                    const int cv = v + dv(way) * i;
                    f_.put(cu, y + 1 + i, cv, f_.facing(stairs, way, "half=bottom"));
                    if (i > 0) {
                        f_.put_if_air(cu, y + i, cv, f_.facing(stairs, across(way), "half=top"));
                    }
                    for (int h = 2; h <= 4; ++h) {
                        if (y + i + h <= y + rise + 3) {
                            f_.put(cu, y + i + h, cv, air);
                        }
                    }
                    keep_clear_.push_back({cu, cv});
                }
                keep_clear_.push_back({u - du(way), v - dv(way)});
                keep_clear_.push_back({u + du(way) * rise, v + dv(way) * rise});
            };
            if (u1 - u0 + 1 >= longest + 2) {
                flight(u0 + 1, v1, Side::right);
            } else if (v1 - v0 + 1 >= longest + 2) {
                flight(u0, v0 + 1, Side::back);
            } else {
                spiral(u0, v1, y, rise, stairs);
            }
        }
    }

    // A tight stair turning round a 2x2 well, for houses too small for a straight flight.
    void spiral(int u0, int v1, int y, int rise, const std::string& stairs) {
        const std::array<Cell, 4> turn_cells{{{u0, v1 - 1}, {u0, v1}, {u0 + 1, v1}, {u0 + 1, v1 - 1}}};
        constexpr std::array<Side, 4> ways{Side::back, Side::right, Side::front, Side::left};
        // Start so that the last step leaves the well towards the room.
        const int last = 2;
        const int first = ((last - (rise - 1)) % 4 + 4) % 4;
        for (const Cell& c : turn_cells) {
            for (int h = 1; h <= rise + 3; ++h) {
                if (h <= rise || f_.get(c.u, y + h, c.v) != air) {
                    f_.put(c.u, y + h, c.v, air);
                }
            }
            keep_clear_.push_back(c);
        }
        for (int i = 0; i < rise; ++i) {
            const auto k = static_cast<std::size_t>((first + i) % 4);
            f_.put(turn_cells[k].u, y + 1 + i, turn_cells[k].v, f_.facing(stairs, i + 1 == rise ? Side::front : ways[k], "half=bottom"));
        }
        for (int a = -1; a <= 2; ++a) {
            keep_clear_.push_back({u0 + a, v1 - 2});
            keep_clear_.push_back({u0 + 2, v1 - 1 + std::min(a, 1)});
        }
    }

    void build_chimney() {
        if (style_.trade == Trade::warehouse) {
            return;
        }
        // On the outside of a side wall, from the ground to above the ridge, with a hearth behind it.
        const Wing& w = wings_.front();
        const bool left = rng_.chance(0.5);
        const int u = left ? w.u0 : w.u1;
        const int v = (w.v0 + w.v1) / 2 + 1;
        const Side in = left ? Side::right : Side::left;
        if (!is_wall(u, v, 0) || !is_inside(u + du(in), v, 0) || reserved(u + du(in), v)) {
            return;
        }
        const Mix flue = style_.trade == Trade::workshop ? world_.mix({{"bricks", 3}, {"granite", 1}}) : m_.base;
        int top = wall_top(w) + 2;
        for (int y = wall_top(w) + 14; y > top; --y) {
            const bool roof_near = f_.get(u, y, v) != air || f_.get(u + du(in) * 2, y, v) != air || f_.get(u + du(in) * 3, y, v) != air;
            if (roof_near) {
                top = y + 2;
                break;
            }
        }
        for (int y = 1; y <= top; ++y) {
            f_.put(u, y, v, flue);
            if (y < wall_top(w)) {
                f_.put(u - du(in), y, v, flue);
            }
        }
        f_.put(u, top + 1, v, "campfire[lit=true,signal_fire=false]");
        f_.put(u, 1, v, "campfire[lit=true,signal_fire=false]");
        f_.put(u, 2, v, air);
        for (const int side : {-1, 1}) {
            if (is_inside(u + du(in), v + side, 0) && !reserved(u + du(in), v + side)) {
                f_.put(u + du(in), 1, v + side, m_.base);
                f_.put(u + du(in), 2, v + side, m_.base_slab + "[type=bottom]");
            }
        }
        keep_clear_.push_back({u + du(in), v});
    }

    void furnish() {
        for (int floor = 0; floor < tallest_; ++floor) {
            // Each wing gives one or two rooms on each floor it has.
            for (std::size_t i = 0; i < wings_.size(); ++i) {
                const Wing& w = wings_[i];
                if (floor >= w.floors) {
                    continue;
                }
                Room room{w.u0 + 1, w.v0 + 1, w.u1 - 1, w.v1 - 1, floor};
                const int length = room.v1 - room.v0 + 1;
                if (wings_.size() == 1 && length >= 9 && style_.trade != Trade::warehouse && style_.trade != Trade::tavern) {
                    const int wall = room.v0 + length / 2;
                    partition(room, wall);
                    furnish_room({room.u0, room.v0, room.u1, wall - 1, floor}, 0);
                    furnish_room({room.u0, wall + 1, room.u1, room.v1, floor}, 1);
                } else {
                    furnish_room(room, static_cast<int>(i));
                }
            }
        }
    }

    void partition(const Room& room, int wall) {
        const int y = level_[static_cast<std::size_t>(room.floor)];
        const int height = room.floor == 0 ? style_.ground_height : style_.upper_height;
        // The gap goes where nothing else needs the space on either side.
        int gap = -1;
        for (int u = room.u1 - 1; u > room.u0; --u) {
            if (!reserved(u, wall)) {
                gap = u;
                break;
            }
        }
        for (int u = room.u0; u <= room.u1; ++u) {
            if (u == gap || reserved(u, wall)) {
                continue;
            }
            for (int h = 1; h < height; ++h) {
                f_.put(u, y + h, wall, h < 3 || style_.trade == Trade::shack ? world_.id(m_.planks) : m_.wall.main());
            }
        }
        for (int h = 3; h < height; ++h) {
            f_.put(gap, y + h, wall, m_.planks);
        }
        keep_clear_.push_back({gap, wall - 1});
        keep_clear_.push_back({gap, wall});
        keep_clear_.push_back({gap, wall + 1});
    }

    enum class Purpose { shop, kitchen, tavern, workshop, storage, bedroom, study, parlour };

    Purpose purpose_of(const Room& room, int part) {
        if (style_.trade == Trade::warehouse) {
            return room.floor + 1 == tallest_ && part == 0 ? Purpose::study : Purpose::storage;
        }
        if (room.floor == 0) {
            if (part == 0) {
                switch (style_.trade) {
                    case Trade::merchant: return Purpose::shop;
                    case Trade::tavern: return Purpose::tavern;
                    case Trade::workshop: return Purpose::workshop;
                    case Trade::netloft: return Purpose::storage;
                    case Trade::mansion: return Purpose::parlour;
                    case Trade::chapterhouse: return Purpose::study;
                    case Trade::townhouse: return rng_.chance(0.5) ? Purpose::shop : Purpose::parlour;
                    default: return Purpose::kitchen;
                }
            }
            return Purpose::kitchen;
        }
        if (part == 1 && rng_.chance(0.5)) {
            return Purpose::study;
        }
        return Purpose::bedroom;
    }

    void furnish_room(const Room& room, int part) {
        const Purpose purpose = purpose_of(room, part);
        const int y = level_[static_cast<std::size_t>(room.floor)] + 1;
        const int height = room.floor == 0 ? style_.ground_height : style_.upper_height;
        const auto free_cell = [&](int u, int v) {
            return is_inside(u, v, room.floor) && !reserved(u, v) && f_.get(u, y, v) == air && f_.get(u, y + 1, v) == air &&
                   f_.get(u, y - 1, v) != air;
        };

        // Things that stand against walls.
        static constexpr std::array shop{"barrel[facing=up]", "chest", "bookshelf", "barrel[facing=up]", "composter[level=0]", "decorated_pot"};
        static constexpr std::array kitchen{"furnace", "smoker", "crafting_table", "barrel[facing=up]", "water_cauldron[level=3]", "hay_block", "chest"};
        static constexpr std::array tavern{"barrel[facing=up]", "barrel[facing=up]", "smoker", "chest", "decorated_pot"};
        static constexpr std::array workshop{"blast_furnace", "anvil", "smithing_table", "grindstone[face=floor]", "stonecutter", "barrel[facing=up]", "fletching_table", "crafting_table", "loom", "cartography_table"};
        static constexpr std::array storage{"barrel[facing=up]", "hay_block", "chest", "barrel[facing=up]", "stripped_spruce_log[axis=x]", "white_wool", "composter[level=0]"};
        static constexpr std::array bedroom{"chest", "bookshelf", "loom", "decorated_pot", "barrel[facing=up]"};
        static constexpr std::array study{"bookshelf", "bookshelf", "lectern", "cartography_table", "chiseled_bookshelf", "enchanting_table"};
        static constexpr std::array parlour{"bookshelf", "decorated_pot", "chest", "jukebox", "flower_pot"};
        const auto item = [&]() -> std::string_view {
            switch (purpose) {
                case Purpose::shop: return rng_.of(shop);
                case Purpose::kitchen: return rng_.of(kitchen);
                case Purpose::tavern: return rng_.of(tavern);
                case Purpose::workshop: return rng_.of(workshop);
                case Purpose::storage: return rng_.of(storage);
                case Purpose::bedroom: return rng_.of(bedroom);
                case Purpose::study: return rng_.of(study);
                default: return rng_.of(parlour);
            }
        };

        if (purpose == Purpose::bedroom) {
            place_beds(room, y, free_cell);
        }
        const double fill = purpose == Purpose::storage ? 0.75 : purpose == Purpose::workshop ? 0.55 : 0.42;
        for (int v = room.v0; v <= room.v1; ++v) {
            for (int u = room.u0; u <= room.u1; ++u) {
                if (!free_cell(u, v) || !rng_.chance(fill)) {
                    continue;
                }
                // Only one side may touch a wall, or two in a corner; and there must be space to stand before it.
                for (const Side wall : all_sides) {
                    const int bu = u + du(wall), bv = v + dv(wall);
                    const int cu = u - du(wall), cv = v - dv(wall);
                    if (is_inside(bu, bv, room.floor) || !free_cell(cu, cv)) {
                        continue;
                    }
                    const std::string_view what = item();
                    if (what.contains('[') || what == "bookshelf" || what == "crafting_table" || what == "smithing_table" ||
                        what == "fletching_table" || what == "cartography_table" || what == "hay_block" || what == "jukebox" ||
                        what == "enchanting_table" || what == "white_wool" || what == "flower_pot") {
                        f_.put(u, y, v, what);
                    } else {
                        f_.put(u, y, v, f_.facing(what, across(wall)));
                    }
                    if (what == "bookshelf" || (purpose == Purpose::storage && rng_.chance(0.4))) {
                        if (f_.get(u, y + 1, v) == air && f_.get(bu, y + 1, bv) != world_.id(m_.glass)) {
                            f_.put(u, y + 1, v, what);
                        }
                    }
                    break;
                }
            }
        }

        // The middle of the room.
        const int mu = (room.u0 + room.u1) / 2;
        const int mv = (room.v0 + room.v1) / 2;
        const bool roomy = room.u1 - room.u0 >= 4 && room.v1 - room.v0 >= 4;
        if (purpose == Purpose::shop && room.v1 - room.v0 >= 3) {
            // A counter across the shop with a way past it.
            for (int u = room.u0; u < room.u1; ++u) {
                if (free_cell(u, mv)) {
                    f_.put(u, y, mv, (u - room.u0) % 3 == 1 ? "barrel[facing=up]" : m_.wood + "_slab[type=top]");
                }
            }
        } else if (roomy) {
            static constexpr std::array rugs{"red_carpet", "blue_carpet", "green_carpet", "cyan_carpet", "brown_carpet", "purple_carpet"};
            const std::string_view rug = rng_.of(rugs);
            const int step = purpose == Purpose::tavern ? 4 : 99;
            for (int tv = purpose == Purpose::tavern ? room.v0 + 2 : mv; tv < room.v1; tv += step) {
                for (int tu = purpose == Purpose::tavern ? room.u0 + 2 : mu; tu < room.u1; tu += step) {
                    if (purpose == Purpose::storage || purpose == Purpose::workshop || !free_cell(tu, tv)) {
                        continue;
                    }
                    f_.put(tu, y, tv, m_.wood + "_fence");
                    f_.put(tu, y + 1, tv, rug);
                    for (const Side s : {Side::left, Side::right}) {
                        if (free_cell(tu + du(s), tv + dv(s))) {
                            f_.put(tu + du(s), y, tv + dv(s), f_.facing(m_.wood + "_stairs", s, "half=bottom"));
                        }
                    }
                }
            }
            if (purpose == Purpose::bedroom || purpose == Purpose::parlour) {
                for (int v = mv - 1; v <= mv + 1; ++v) {
                    for (int u = mu - 1; u <= mu + 1; ++u) {
                        if (free_cell(u, v)) {
                            f_.put(u, y, v, rug);
                        }
                    }
                }
            }
        }

        // Light: a lantern under the ceiling, or under a tie beam where the room is open to the roof.
        const bool open_above = room.floor + 1 >= tallest_ || !solid_plan(mu, mv, room.floor + 1);
        for (int k = 0; k < (room.v1 - room.v0 > 8 || room.u1 - room.u0 > 8 ? 2 : 1); ++k) {
            const int lu = room.u1 - room.u0 > 8 ? (k == 0 ? (room.u0 + mu) / 2 : (room.u1 + mu) / 2) : mu;
            const int lv = room.u1 - room.u0 > 8 ? mv : room.v1 - room.v0 > 8 ? (k == 0 ? (room.v0 + mv) / 2 : (room.v1 + mv) / 2) : mv;
            const int ceiling = y - 1 + height;
            if (open_above) {
                const bool along_u = room.u1 - room.u0 <= room.v1 - room.v0;
                const std::string beam = f_.axis(m_.post.ends_with("_log") ? m_.post : "stripped_spruce_log", along_u ? Side::right : Side::back);
                for (int c = along_u ? room.u0 : room.v0; c <= (along_u ? room.u1 : room.v1); ++c) {
                    f_.put_if_air(along_u ? c : lu, ceiling - 1, along_u ? lv : c, beam);
                }
                f_.put_if_air(lu, ceiling - 2, lv, "lantern[hanging=true]");
            } else {
                f_.put_if_air(lu, ceiling - 1, lv, "lantern[hanging=true]");
            }
        }
    }

    void place_beds(const Room& room, int y, auto free_cell) {
        static constexpr std::array beds{"red_bed", "blue_bed", "green_bed", "white_bed", "yellow_bed", "brown_bed", "cyan_bed"};
        const int wanted = (room.u1 - room.u0) * (room.v1 - room.v0) > 30 ? 2 : 1;
        int placed = 0;
        for (int v = room.v1; v > room.v0 && placed < wanted; --v) {
            for (const int u : {room.u1, room.u0}) {
                // Head against the back, foot towards the front, with a free side to get in.
                const int beside = u == room.u1 ? u - 1 : u + 1;
                if (placed < wanted && free_cell(u, v) && free_cell(u, v - 1) && free_cell(beside, v - 1)) {
                    const std::string bed(rng_.of(beds));
                    f_.put(u, y, v, f_.facing(bed, Side::back, "part=head"));
                    f_.put(u, y, v - 1, f_.facing(bed, Side::back, "part=foot"));
                    keep_clear_.push_back({beside, v - 1});
                    ++placed;
                }
            }
        }
    }

    // ---- Age ----

    void ivy() {
        if (style_.trade == Trade::warehouse || !rng_.chance(0.35)) {
            return;
        }
        const int top = level_.back() - 1;
        for (const Side side : all_sides) {
            if (!rng_.chance(0.5)) {
                continue;
            }
            const std::uint64_t seed = rng_.bits();
            for (int c = 0; c < std::max(width_, depth_); ++c) {
                const int reach = static_cast<int>(top * noise2(seed, c / 2.5, 0) * 1.3) - 2;
                for (int y = 1; y <= std::min(reach, top); ++y) {
                    // Find the wall behind the outermost free cell on this side.
                    const int u = dv(side) != 0 ? c : side == Side::left ? 0 : width_ - 1;
                    const int v = du(side) != 0 ? c : side == Side::front ? 0 : depth_ - 1;
                    if (u >= width_ || v >= depth_ || f_.get(u, y, v) != air) {
                        continue;
                    }
                    const BlockId behind = f_.get(u - du(side), y, v - dv(side));
                    if (behind == air || behind == world_.id(m_.glass) || !world_.state(behind).ends_with("s") || (door_u_ == u && y < 4)) {
                        continue;
                    }
                    f_.put(u, y, v, std::format("vine[{}=true]", name_of(f_.dir(across(side)))));
                }
            }
        }
    }

    World& world_;
    const Style& style_;
    const Materials& m_;
    Rng rng_;
    int width_, depth_;
    Frame f_;
    std::vector<Wing> wings_;
    std::vector<int> level_;
    int tallest_ = 0;
    int door_u_ = 0, door_v_ = 0;
    std::vector<Cell> keep_clear_;
};

}  // namespace

void build_house(World& world, const Lot& lot, const Style& style, Rng rng) { House(world, lot, style, rng).build(); }
