#include "building/house.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "building/frame.hpp"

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
        cloth_ = rng_.pick(0, 7);
        patch_ = rng_.chance(style_.trade == Trade::shack ? 0.6 : stately() ? 0.05 : 0.25) ? rng_.bits() | 1 : 0;
        int y = 0;
        for (int i = 0; i <= tallest_; ++i) {
            level_.push_back(y);
            y += i == 0 ? style_.ground_height : style_.upper_height;
        }
        clear_site();
        choose_chimney();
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
        keep_rooms_open();
        doorstep();
        posts_on_ledges();
        if (style_.mending) {
            builders();
        }
        ivy();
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
                // A garden strip round grand houses, paving round the others.
                if (style_.trade == Trade::mansion && !solid_plan(u, v, 0)) {
                    f_.put(u, 0, v, "grass_block[snowy=false]");
                    const double bed = unit_at(0x6a7d, f_.x(u, v), 0, f_.z(u, v));
                    if (v > 0 && bed < 0.7) {
                        f_.put(u, 1, v, bed < 0.15 ? "blue_orchid" : bed < 0.3 ? "oxeye_daisy" : bed < 0.4 ? "white_tulip" : bed < 0.5 ? "allium" : "short_grass");
                    }
                } else {
                    f_.put(u, 0, v, m_.base);
                }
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
                // On the right-hand side they are only brackets, so two houses never close the gap between them.
                for (int h = run.out == Side::right ? height - 2 : 1; h < height - 1; ++h) {
                    const auto [u, v] = at(p, 1);
                    if (!solid_plan(u, v, 0) && f_.get(u, y + h, v) == air && !(style_.crooked && !corner)) {
                        if (h == height - 2) {
                            f_.put(u, y + h, v, f_.facing(m_.base_stairs, across(run.out), run.out == Side::right ? "half=top" : "half=bottom"));
                        } else {
                            f_.put(u, y + h, v, m_.base);
                        }
                    }
                }
            } else if (!style_.timber && !style_.crooked) {
                // Slim stone uprights stand out from the upper walls and carry the course above.
                for (int h = 0; h < height - 1; ++h) {
                    put_outside(p, h, m_.base_wall);
                }
            }
        }
        if (frame) {
            for (int i = 1; i < run.length - 1; ++i) {
                put(i, 0, 0, beam);
                if (floor + 1 == tallest_) {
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
            } else if (floor + 1 == tallest_ || (floor == 0 ? !frame : !frame && !stately())) {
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
            if (floor > 0 && to - from >= 5 && !style_.timber && !style_.crooked) {
                // A wide bay gets two more uprights, framing its window.
                for (const int p : {from, to}) {
                    for (int h = 0; h < height - 1; ++h) {
                        put_outside(p, h, m_.base_wall);
                    }
                }
            }
            if (b == door_bay) {
                build_door(run, at, put, put_outside, (from + to) / 2, height);
                continue;
            }
            const auto [mu, mv] = at((from + to) / 2, -1);
            if (!is_inside(mu, mv, floor)) {
                continue;  // no room behind this piece of wall
            }
            if (chimney_.built && run.out == chimney_.side && run.v + run.along_v * from <= chimney_.v + 2 && run.v + run.along_v * to >= chimney_.v - 1) {
                continue;  // the chimney takes this bay
            }
            const auto [ou, ov] = at((from + to) / 2, 1);
            if (f_.get(ou, y + 2, ov) != air || f_.get(ou, y + 3, ov) != air) {
                continue;  // another wing's roof lies against it
            }
            build_window(run, at, put, put_outside, floor, from, to, height, along);
        }
    }

    // Grand houses keep their courses for the ground floor and the cornice, so the storeys between read as one.
    bool stately() const { return style_.trade == Trade::mansion || style_.trade == Trade::chapterhouse; }
    bool sells() const { return style_.trade == Trade::merchant || style_.trade == Trade::tavern || (style_.trade == Trade::townhouse && style_.jetty); }

    // A bay window: a glazed box standing out from the wall, open to the room behind it.
    void oriel(auto put, int middle, int height) {
        for (int i = middle - 1; i <= middle + 1; ++i) {
            put(i, 1, 0, m_.planks);
            put(i, 1, 1, m_.wall);
            put(i, 1, 2, m_.glass);
            put(i, 1, height - 1, m_.roof_slab + "[type=bottom]");
            for (int h = 3; h < height - 1; ++h) {
                put(i, 1, h, m_.glass);
            }
            if (i == middle) {
                put(i, 0, 0, m_.planks);
                for (int h = 1; h < height - 1; ++h) {
                    put(i, 0, h, air);
                }
            }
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
        f_.put(u, 0, v, m_.base);
        for (int h = 1; h <= 3; ++h) {
            f_.put(u, h, v, air);
        }
        if (style_.trade == Trade::mansion && height > 4) {
            // Two columns and a pediment.
            for (const int k : {-2, 2}) {
                for (int h = 1; h <= 3; ++h) {
                    const auto [cu, cv] = at(i + k, 1);
                    f_.put(cu, h, cv, h == 1 || h == 3 ? "chiseled_quartz_block" : "quartz_pillar[axis=y]");
                }
            }
            for (int k = -2; k <= 2; ++k) {
                const auto [cu, cv] = at(i + k, 1);
                f_.put(cu, 4, cv, k == 0 ? "chiseled_quartz_block" : "smooth_quartz");
                if (std::abs(k) == 2) {
                    f_.put(cu, 4, cv, f_.facing("smooth_quartz_stairs", k < 0 ? Side::right : Side::left, "half=bottom"));
                }
            }
        } else if (height > 4) {
            // A small canopy with a lamp beside it.
            for (int k = -1; k <= 1; ++k) {
                const auto [cu, cv] = at(i + k, 1);
                if (f_.get(cu, 4, cv) == air) {
                    f_.put(cu, 4, cv, m_.trim_slab + "[type=bottom]");
                }
            }
        }
        put_outside(i + 1, 3, "lantern[hanging=true]");
        if (sells()) {
            put_outside(i - 1, 3, f_.facing(m_.wood + "_wall_hanging_sign", Side::left));
        }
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
        if (floor > 0 && run.out == Side::front && space >= 3 && !style_.crooked && rng_.chance(sells() || style_.trade == Trade::mansion ? 0.3 : 0.12)) {
            const auto [bu, bv] = at((from + to) / 2, 1);
            if (!solid_plan(bu, bv, floor) && f_.get(bu, level_[static_cast<std::size_t>(floor)] + 1, bv) == air) {
                oriel(put, (from + to) / 2, height);
                return;
            }
        }
        if (floor == 0 && run.out == Side::front && sells() && height > 4) {
            // A shop front: goods on the sill under a striped awning.
            static constexpr std::array cloths{"red", "blue", "green", "yellow", "orange", "cyan", "purple", "brown"};
            static constexpr std::array wares{"barrel[facing=up]", "composter[level=8]", "pumpkin", "melon", "hay_block[axis=y]", "decorated_pot", "potted_fern", "potted_red_tulip"};
            const std::string cloth = cloths[static_cast<std::size_t>(cloth_) % cloths.size()];
            for (int i = left - (left > from); i <= right + (right < to); ++i) {
                put_outside(i, 4, f_.facing((i % 2 == 0 ? cloth : std::string("white")) + "_wool_stairs", in, "half=bottom"));
            }
            for (int i = left; i <= right; ++i) {
                put_outside(i, 1, rng_.chance(0.5) ? std::string(wares[static_cast<std::size_t>(rng_.pick(0, 7))]) : m_.trim_slab + "[type=top]");
            }
            return;
        }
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
        int wing = -1;
    };

    static constexpr int roof_margin = 3;

    RoofCell& roof_cell(int u, int v) {
        return roof_[static_cast<std::size_t>((v + roof_margin) * (width_ + 2 * roof_margin) + u + roof_margin)];
    }

    int wall_top(const Wing& w) const { return level_[static_cast<std::size_t>(w.floors)] - 1; }

    // How far a roof has climbed `t` blocks in from its eaves.
    static int climb(const Wing& w, int t) {
        if (w.roof == Roof::mansard) {
            return t <= 2 ? t * 2 : 4 + (t - 2) / 2;  // steep to the first break, then nearly flat
        }
        return w.pitch == Pitch::steep ? t + t / 2 : w.pitch == Pitch::shallow ? (t + 1) / 2 : t;
    }

    // Whether this spot is well inside another wing that is at least as tall, so nothing of this wing shows there.
    bool swallowed(const Wing& w, int u, int v) const {
        return std::ranges::any_of(wings_, [&](const Wing& other) {
            return &other != &w && other.floors >= w.floors && u > other.u0 && u < other.u1 && v > other.v0 && v < other.v1;
        });
    }

    void build_roofs() {
        roof_.assign(static_cast<std::size_t>((width_ + 2 * roof_margin) * (depth_ + 2 * roof_margin)), {});
        for (std::size_t index = 0; index < wings_.size(); ++index) {
            const Wing& w = wings_[index];
            const int lean = w.v0 == 1 ? jetty(w.floors - 1) : 0;
            const int u0 = w.u0 - 1, u1 = w.u1 + 1, v0 = w.v0 - lean - 1, v1 = w.v1 + 1;
            const int base = wall_top(w);
            for (int u = u0; u <= u1; ++u) {
                for (int v = v0; v <= v1; ++v) {
                    const int from_u = std::min(u - u0, u1 - u);
                    const int from_v = std::min(v - v0, v1 - v);
                    RoofCell r;
                    r.wing = static_cast<int>(index);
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
                    const int span = w.roof != Roof::gable ? std::min(u1 - u0, v1 - v0) : across_u ? u1 - u0 : v1 - v0;
                    r.up = across_u ? (u - u0 < u1 - u ? Side::right : Side::left) : (v - v0 < v1 - v ? Side::back : Side::front);
                    r.height = base + climb(w, t);
                    // Each row reaches down to the one below it, so the roof holds together and keeps the rain out.
                    r.thickness = t == 0 ? 1 : climb(w, t) - climb(w, t - 1) + 1;
                    r.half = w.roof == Roof::mansard ? t > 2 : w.pitch == Pitch::shallow;
                    r.ridge = w.roof != Roof::mansard && span % 2 == 0 && t == span / 2;
                    if (r.height > roof_cell(u, v).height) {
                        roof_cell(u, v) = r;
                    }
                    // Close the triangle under a gable.
                    const bool end = w.roof == Roof::gable && in_wing(w, u, v, w.floors - 1) && (across_u ? (v == v0 + 1 || v == v1 - 1) : (u == u0 + 1 || u == u1 - 1));
                    if (end && !swallowed(w, u, v)) {
                        const int middle = across_u ? (u0 + u1) / 2 : (v0 + v1) / 2;
                        const int off = std::abs((across_u ? u : v) - middle);
                        for (int y = base + 1; y <= r.height - r.thickness; ++y) {
                            // Timbered houses carry their frame on into the gable.
                            if (style_.timber && (off % 3 == 2 || y == base + 5)) {
                                f_.put(u, y, v, !m_.post.ends_with("_log") ? m_.post : off % 3 == 2 ? m_.post + "[axis=y]" : f_.axis(m_.post, across_u ? Side::right : Side::back));
                            } else {
                                f_.put(u, y, v, m_.wall);
                            }
                        }
                    }
                }
            }
        }
        // Where another wing's roof passes over the head of a wall, the wall goes on up to it.
        for (std::size_t index = 0; index < wings_.size(); ++index) {
            const Wing& w = wings_[index];
            const int lean = w.v0 == 1 ? jetty(w.floors - 1) : 0;
            for (int v = w.v0 - lean; v <= w.v1; ++v) {
                for (int u = w.u0; u <= w.u1; ++u) {
                    const bool edge = u == w.u0 || u == w.u1 || v == w.v0 - lean || v == w.v1;
                    const RoofCell& r = roof_cell(u, v);
                    for (int y = wall_top(w) + 1; edge && r.wing != static_cast<int>(index) && !swallowed(w, u, v) && y <= r.height - r.thickness; ++y) {
                        if (f_.get(u, y, v) == air) {
                            f_.put(u, y, v, m_.wall);
                        }
                    }
                }
            }
        }
        const BlockId slab_low = world_.id(m_.roof_slab + "[type=bottom]");
        const BlockId slab_high = world_.id(m_.roof_slab + "[type=top]");
        const Mix trim = Mix(world_.id(m_.roof_trim_stairs.starts_with("spruce") ? "spruce_planks" : m_.roof_trim_slab + "[type=double]"));
        for (int v = -roof_margin; v < depth_ + roof_margin; ++v) {
            for (int u = -roof_margin; u < width_ + roof_margin; ++u) {
                const RoofCell& r = roof_cell(u, v);
                if (r.height < 0) {
                    continue;
                }
                // Never build over a neighbour's lot; a jetty's eaves may lean over the street.
                if (u < 0 || u >= width_ || v >= depth_ || (v < -2 && f_.get(u, r.height, v) != air)) {
                    continue;
                }
                if (style_.mending && u > width_ / 2 && !r.trim && !r.ridge && v > 1) {
                    // The tiles are off here: every third rafter shows, and a few planks of the new boarding.
                    if ((r.up == Side::left || r.up == Side::right ? v : u) % 3 == 0 || (r.height < wall_top(wings_.front()) + 3 && r.up != Side::front)) {
                        for (int k = 0; k < r.thickness; ++k) {
                            f_.put(u, r.height - k, v, k == 0 ? "oak_planks" : "stripped_oak_log[axis=y]");
                        }
                    }
                    continue;
                }
                const bool mended = patch_ != 0 && !r.trim && noise2(patch_, u / 2.6, (v + r.height) / 2.6) > 0.72;
                const std::string wood = m_.roof_stairs.starts_with("spruce") ? "oak" : "spruce";
                const std::string stairs = r.trim ? m_.roof_trim_stairs : mended ? wood + "_stairs" : m_.roof_stairs;
                for (int k = 1; k < r.thickness; ++k) {
                    f_.put(u, r.height - k, v, r.trim ? trim : m_.roof);
                }
                if (r.half) {
                    const bool low = half_block(r, u, v);
                    f_.put(u, r.height, v, mended ? world_.id(wood + (low ? "_slab[type=bottom]" : "_slab[type=top]")) : low ? slab_low : slab_high);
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
            gable_windows(w);
        }
        for (std::size_t index = 0; index < wings_.size(); ++index) {
            const Wing& w = wings_[index];
            dormers(w, static_cast<int>(index));
            if (w.roof == Roof::hip && w.u1 - w.u0 <= 6 && w.v1 - w.v0 <= 6) {
                finial(w);
            }
        }
    }

    bool half_block(const RoofCell& r, int u, int v) {
        // Two columns share each height on a shallow slope; the lower one takes the lower half.
        const int nu = u + du(r.up), nv = v + dv(r.up);
        return nu >= -roof_margin && nu < width_ + roof_margin && nv >= -roof_margin && nv < depth_ + roof_margin && roof_cell(nu, nv).height == r.height;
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

    void gable_windows(const Wing& w) {
        const bool across_u = !w.ridge_along_u;
        const int lean = w.v0 == 1 ? jetty(w.floors - 1) : 0;
        const int from = across_u ? w.u0 : w.v0 - lean, to = across_u ? w.u1 : w.v1;
        if (w.roof != Roof::gable || to - from < 5) {
            return;
        }
        const int base = wall_top(w);
        const int middle = (from + to) / 2;
        const int tall = to - from >= 8 ? 2 : 1;
        for (const int end : {0, 1}) {
            const int line = across_u ? (end == 0 ? w.v0 - lean : w.v1) : (end == 0 ? w.u0 : w.u1);
            const Side out = across_u ? (end == 0 ? Side::front : Side::back) : (end == 0 ? Side::left : Side::right);
            if (chimney_.built && out == chimney_.side) {
                continue;
            }
            for (int k = middle; k <= middle + ((to - from) % 2); ++k) {
                const int u = across_u ? k : line;
                const int v = across_u ? line : k;
                // Only where there is a gable, with open air before it.
                if (swallowed(w, u, v) || roof_cell(u, v).height <= base + 2 + tall || f_.get(u + du(out), base + 2, v + dv(out)) != air) {
                    continue;
                }
                for (int h = 2; h < 2 + tall; ++h) {
                    f_.put(u, base + h, v, m_.glass);
                }
                f_.put_if_air(u + du(out), base + 1, v + dv(out), m_.trim_slab + "[type=top]");
            }
        }
    }

    void dormers(const Wing& w, int index) {
        const int along = w.ridge_along_u ? w.u1 - w.u0 : w.v1 - w.v0;
        const int lean = w.v0 == 1 ? jetty(w.floors - 1) : 0;
        const int span = w.ridge_along_u ? w.v1 - w.v0 + lean : w.u1 - w.u0;
        if (along < 7 || style_.trade == Trade::shack || w.pitch == Pitch::shallow || !rng_.chance(0.75)) {
            return;
        }
        const int base = wall_top(w);
        const int sill = climb(w, 2);  // where the roof is one block behind the wall
        const int ridge = climb(w, span / 2 + 1);
        const bool shed = rng_.chance(0.3) || w.roof == Roof::mansard;
        const int glass = ridge >= sill + 4 && !shed ? 2 : 1;
        if (ridge < sill + glass + (shed ? 1 : 2)) {
            return;  // it would stick out above the ridge
        }
        const std::array<Side, 2> faces = w.ridge_along_u ? std::array{Side::front, Side::back} : std::array{Side::left, Side::right};
        const int count = std::max(1, (along - 1) / 6);
        for (const Side face : faces) {
            for (int n = 0; n < count; ++n) {
                const int at = (w.ridge_along_u ? w.u0 : w.v0) + ((2 * n + 1) * along + count) / (2 * count);
                const int line = face == Side::front ? w.v0 - lean : face == Side::back ? w.v1 : face == Side::left ? w.u0 : w.u1;
                const auto cell = [&](int side, int in) {
                    return w.ridge_along_u ? std::pair{at + side, line - dv(face) * in} : std::pair{line - du(face) * in, at + side};
                };
                // It needs this wing's own unbroken slope under it, and no chimney.
                bool clear = true;
                for (int side = -2; side <= 2; ++side) {
                    for (int in = 0; in <= 3; ++in) {
                        const auto [u, v] = cell(side, in);
                        clear &= u >= 0 && u < width_ && v >= -1 && v < depth_ && roof_cell(u, v).wing == index && !roof_cell(u, v).trim && roof_cell(u, v).height == base + climb(w, in + 1) &&
                                 !(chimney_.built && std::abs(u - chimney_.u) <= 2 && v >= chimney_.v - 1 && v <= chimney_.v + 2);
                    }
                }
                if (clear) {
                    dormer(cell, base + sill, glass, shed, w.ridge_along_u ? Side::right : Side::back);
                }
            }
        }
    }

    // A window standing upright in the slope, with cheeks at its sides and a small roof running back into the big one.
    void dormer(auto cell, int sill, int glass, bool shed, Side to_right) {
        const int eaves = sill + glass;
        const auto over_roof = [&](int side, int in, int y) {
            const auto [u, v] = cell(side, in);
            return in < 2 || y > roof_cell(u, v).height;
        };
        for (int in = 1; in <= 6; ++in) {
            for (int side = -1; side <= 1; ++side) {
                const auto [u, v] = cell(side, in);
                for (int y = in == 1 ? sill : sill + 1; y <= eaves; ++y) {
                    if (in == 1) {
                        f_.put(u, y, v, side == 0 && y > sill ? Mix(world_.id(m_.glass)) : m_.wall);
                    } else if (over_roof(side, in, y)) {
                        f_.put(u, y, v, side == 0 ? Mix(air) : m_.wall);
                    } else if (side == 0 && in == 2) {
                        f_.put(u, y, v, air);
                    }
                }
            }
        }
        {
            const auto [u, v] = cell(0, 0);
            f_.put_if_air(u, sill, v, m_.trim_slab + "[type=top]");
        }
        for (int in = 0; in <= 6; ++in) {
            for (int side = -2; side <= 2; ++side) {
                const auto [u, v] = cell(side, in);
                const int off = std::abs(side);
                if (shed) {
                    // One slope, falling towards the street.
                    if (over_roof(side, in, eaves + 1) && in < 6) {
                        f_.put(u, eaves + 1, v, in == 0 ? m_.roof_trim_slab + "[type=bottom]" : m_.roof_slab + (in < 2 ? "[type=bottom]" : "[type=double]"));
                    }
                    continue;
                }
                const int y = eaves + 2 - off;
                if (!over_roof(side, in, y)) {
                    continue;
                }
                if (off == 0) {
                    f_.put(u, y, v, (in == 0 ? m_.roof_trim_slab : m_.roof_slab) + "[type=bottom]");
                    if (in > 0) {
                        f_.put(u, y - 1, v, in == 1 ? m_.wall : m_.roof);
                    }
                } else {
                    f_.put(u, y, v, f_.facing(in == 0 ? m_.roof_trim_stairs : m_.roof_stairs, side < 0 ? to_right : across(to_right), "half=bottom"));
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
        arrivals_.push_back({door_u_, door_v_ + 1});
        // Flights stack above each other in the wing that has every floor.
        const Wing& tall = *std::ranges::max_element(wings_, {}, &Wing::floors);
        const std::string stairs = m_.wood + "_stairs";
        const int u0 = tall.u0 + 1, u1 = tall.u1 - 1, v0 = tall.v0 + 1, v1 = tall.v1 - 1;
        std::vector<int> rises;
        for (int floor = 0; floor + 1 < tallest_; ++floor) {
            rises.push_back(level_[static_cast<std::size_t>(floor) + 1] - level_[static_cast<std::size_t>(floor)]);
        }
        if (rises.empty()) {
            return;
        }
        const int longest = *std::ranges::max_element(rises);
        const bool sideways = u1 - u0 + 1 >= longest + 2 && v1 - v0 >= 2;
        if (!sideways && !(v1 - v0 + 1 >= longest + 2 && u1 - u0 >= 2)) {
            spiral(u0, v1, rises, stairs);
            return;
        }
        // One straight flight along a wall on each floor, all starting from the same end, with a way back beside it.
        const Side way = sideways ? Side::right : Side::back;
        const Cell start = sideways ? Cell{u0 + 1, v1} : Cell{u0, v0 + 1};
        const Side beside = sideways ? Side::front : Side::right;
        for (int floor = 0; floor + 1 < tallest_; ++floor) {
            const int y = level_[static_cast<std::size_t>(floor)];
            const int rise = rises[static_cast<std::size_t>(floor)];
            for (int i = 0; i < rise; ++i) {
                const int cu = start.u + du(way) * i;
                const int cv = start.v + dv(way) * i;
                f_.put(cu, y + 1 + i, cv, f_.facing(stairs, way, "half=bottom"));
                flights_.push_back({cu, cv});
                if (i > 0 && floor == 0) {
                    // Higher flights leave this out: it would hang in the way of whoever climbs the one below.
                    f_.put(cu, y + i, cv, f_.facing(stairs, across(way), "half=top"));
                }
                for (int h = 2; h <= 4; ++h) {  // the head is 2.3 above the next step
                    f_.put(cu, y + i + h, cv, air);
                }
                // Steps only meet at their edges, so where no wall carries them a string of planks does.
                const int bu = cu - du(beside), bv = cv - dv(beside);
                if (!is_wall(bu, bv, floor)) {
                    f_.put(bu, y + 1 + i, bv, m_.planks);
                    f_.put(bu, y + i, bv, m_.planks);
                    keep_clear_.push_back({bu, bv});
                    flights_.push_back({bu, bv});
                }
            }
            for (int i = -1; i <= rise; ++i) {
                keep_clear_.push_back({start.u + du(way) * i, start.v + dv(way) * i});
                keep_clear_.push_back({start.u + du(way) * i + du(beside), start.v + dv(way) * i + dv(beside)});
            }
            arrivals_.push_back({start.u + du(way) * rise, start.v + dv(way) * rise});
        }
    }

    // A tight stair turning round a 2x2 well, for houses too small for a straight flight. It runs on from floor to
    // floor without a break.
    void spiral(int u0, int v1, const std::vector<int>& rises, const std::string& stairs) {
        const std::array<Cell, 4> turn_cells{{{u0, v1 - 1}, {u0, v1}, {u0 + 1, v1}, {u0 + 1, v1 - 1}}};
        constexpr std::array<Side, 4> ways{Side::back, Side::right, Side::front, Side::left};
        // The second cell is in the corner, so no flight may end there; and the last cell touches no wall, so its steps
        // should be the ones level with a floor.
        int first = -1;
        bool post = false;
        for (const bool strict : {true, false}) {
            for (int tried = 0; tried < 4 && first < 0; ++tried) {
                bool good = tried != 1;
                int step = tried;
                int y = 1;
                for (const int rise : rises) {
                    for (int i = 0; i < rise; ++i, ++step, ++y) {
                        good &= !strict || step % 4 != 3 || y == 1 || i + 1 == rise;
                    }
                    good &= (step - 1) % 4 != 1;
                }
                if (good) {
                    first = tried;
                    post = !strict;
                }
            }
        }
        first = std::max(first, 0);
        const int top = level_[rises.size()];
        for (const Cell& c : turn_cells) {
            for (int h = 1; h <= top; ++h) {
                f_.put(c.u, h, c.v, air);
            }
            keep_clear_.push_back(c);
            flights_.push_back(c);
        }
        // Where the corner is not one of the house's own, two plank walls stand in for it.
        for (const Cell& c : {Cell{u0 - 1, v1 - 1}, Cell{u0 - 1, v1}, Cell{u0, v1 + 1}, Cell{u0 + 1, v1 + 1}}) {
            bool used = false;
            for (int h = 1; h <= top; ++h) {
                const auto floor = static_cast<int>(std::ranges::upper_bound(level_, h) - level_.begin()) - 1;
                if (is_inside(c.u, c.v, floor)) {
                    f_.put(c.u, h, c.v, m_.planks);
                    used = true;
                }
            }
            if (used) {
                keep_clear_.push_back(c);
                flights_.push_back(c);
            }
        }
        int step = first;
        int y = 1;
        for (const int rise : rises) {
            for (int i = 0; i < rise; ++i) {
                const auto k = static_cast<std::size_t>(step % 4);
                f_.put(turn_cells[k].u, y, turn_cells[k].v, f_.facing(stairs, ways[k], "half=bottom"));
                ++y;
                ++step;
            }
            const int last = (step - 1) % 4;
            arrivals_.push_back(last == 0 ? Cell{u0, v1 - 2} : last == 2 ? Cell{u0 + 2, v1} : Cell{u0 + 1, v1 - 2});
        }
        if (post) {
            // A post beside the well holds up the steps on that side.
            for (int h = 1; h < top; ++h) {
                f_.put(u0 + 2, h, v1 - 1, "stripped_" + m_.wood + "_log[axis=y]");
            }
            flights_.push_back({u0 + 2, v1 - 1});
        }
        for (int a = 0; a <= 2; ++a) {
            keep_clear_.push_back({u0 + a, v1 - 2});
            keep_clear_.push_back({u0 + 2, v1 - a});
        }
    }

    // ---- Chimney ----

    struct Chimney {
        bool built = false;
        int u = 0, v = 0;  // in the wall line; it is two deep (v and v + 1) and has a breast outside the wall
        Side side = Side::left;
        int kind = 0;
    };

    void choose_chimney() {
        if (style_.trade == Trade::warehouse || style_.trade == Trade::watchtower) {
            return;
        }
        const Wing& w = wings_.front();
        for (const bool left : {rng_.chance(0.5), true, false}) {
            const int u = left ? w.u0 : w.u1;
            const int in = left ? 1 : -1;
            const int v = (w.v0 + w.v1) / 2;
            bool fits = v > w.v0 && v + 2 <= w.v1;
            for (int k = v; k <= v + 1; ++k) {
                // It must stand on an outside wall, with a room behind it on the ground floor.
                fits &= is_wall(u, k, 0) && !solid_plan(u - in, k, 0) && !solid_plan(u - in, k, tallest_ - 1) && is_inside(u + in, k, 0);
            }
            if (fits) {
                chimney_ = {true, u, v, left ? Side::left : Side::right, rng_.pick(0, 2)};
                return;
            }
        }
    }

    void build_chimney() {
        if (!chimney_.built) {
            return;
        }
        const auto [built, u, v, side, kind] = chimney_;
        const int out = du(side);
        const bool poor = style_.trade == Trade::shack;
        const Mix brick = world_.mix({{"bricks", 5}, {"granite", 1}});
        const Mix& flue = !poor && kind == (style_.trade == Trade::workshop ? 0 : 1) ? brick : m_.base;
        const bool bricks = &flue == &brick;
        const std::string family = bricks ? "brick" : m_.base_stairs.substr(0, m_.base_stairs.size() - 7);
        // High enough to clear every roof within a few steps.
        int top = wall_top(wings_.front()) + 2;
        for (int du_ = -1; du_ <= 5; ++du_) {
            for (int k = v - 1; k <= v + 2; ++k) {
                const int cu = u - out * du_;
                if (cu >= 0 && cu < width_ && k >= 0 && k < depth_ && roof_cell(cu, k).height >= 0) {
                    top = std::max(top, std::min(roof_cell(cu, k).height + 2, wall_top(wings_.front()) + 9));
                }
            }
        }
        // Grand houses show a broad stack; on others it narrows above the eaves to the thickness of the wall.
        const bool broad = stately() || width_ >= 13;
        const int narrow = wall_top(wings_.front());
        const int shoulder = level_[1] + 1;
        for (int y = 1; y <= top; ++y) {
            for (int k = v; k <= v + 1; ++k) {
                if (poor && k == v + 1 && y > shoulder) {
                    continue;  // the poor save on stone
                }
                f_.put(u, y, k, flue);
                if (broad || y < narrow) {
                    f_.put(u + out, y, k, flue);
                } else if (y == narrow) {
                    f_.put(u + out, y, k, f_.facing(family + "_stairs", across(side), "half=bottom"));
                }
            }
            // The breast is wider at the bottom and draws in at a sloping shoulder.
            for (const int k : {v - 1, v + 2}) {
                if (y < shoulder) {
                    f_.put(u + out, y, k, flue);
                } else if (y == shoulder) {
                    f_.put(u + out, y, k, f_.facing(family + "_stairs", k < v ? Side::back : Side::front, "half=bottom"));
                }
            }
        }
        // The head: a course of another stone, pots, and smoke.
        const std::string cap = bricks ? "polished_andesite" : poor ? "mud_bricks" : "bricks";
        const std::string pot = poor ? "cobblestone_wall" : bricks ? "brick_wall" : m_.base_wall;
        for (int k = v; k <= (poor ? v : v + 1); ++k) {
            for (const int cu : {u, u + out}) {
                if (!broad && cu != u) {
                    continue;
                }
                if (kind != 0) {
                    f_.put(cu, top - 1, k, cap);
                }
                const bool smokes = poor || !broad ? k == v : (cu == u) == (k == v);
                f_.put(cu, top + 1, k, smokes ? "campfire[lit=true,signal_fire=false]" : pot);
                if (!smokes && kind == 2) {
                    f_.put(cu, top + 2, k, pot);
                }
            }
            // Overhang where there is room for it.
            if (broad) {
                f_.put_if_air(u - out, top, k, f_.facing(family + "_stairs", side, "half=top"));
            }
        }
        if (broad) {
            for (const int cu : {u, u + out}) {
                f_.put_if_air(cu, top, v - 1, f_.facing(family + "_stairs", Side::back, "half=top"));
                f_.put_if_air(cu, top, v + 2, f_.facing(family + "_stairs", Side::front, "half=top"));
            }
        }
        // The hearth, open to the room, under a mantelpiece.
        for (int k = v; k <= v + 1; ++k) {
            if (reserved(u - out, k)) {
                continue;
            }
            f_.put(u, 1, k, k == v ? "campfire[lit=true,signal_fire=false]" : "air");
            f_.put(u, 2, k, air);
            f_.put_if_air(u - out, 3, k, m_.trim_slab + "[type=top]");
            keep_clear_.push_back({u - out, k});
        }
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
        // Over the gap, and over other cells that must stay clear, it goes on as a lintel.
        for (int u = room.u0; u <= room.u1; ++u) {
            for (int h = 3; h < height && !stairs_at({u, wall}); ++h) {
                f_.put_if_air(u, y + h, wall, m_.planks);
            }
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
            if (purpose == Purpose::parlour && room.floor == 0 && free_cell(mu, mv + 1)) {
                f_.put(mu, y - 1, mv + 1, "shroomlight");  // glows through the edge of the carpet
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
            int lv = room.u1 - room.u0 > 8 ? mv : room.v1 - room.v0 > 8 ? (k == 0 ? (room.v0 + mv) / 2 : (room.v1 + mv) / 2) : mv;
            while (lv > room.v0 && stairs_at({lu, lv})) {
                --lv;  // never where heads pass on the stairs
            }
            const int ceiling = y - 1 + height;
            if (open_above) {
                const bool along_u = room.u1 - room.u0 <= room.v1 - room.v0;
                const std::string beam = f_.axis(m_.post.ends_with("_log") ? m_.post : "stripped_spruce_log", along_u ? Side::right : Side::back);
                // It runs both ways to the first wall, through other wings too; with no wall at either end there is none.
                std::vector<int> cells;
                bool held = false;
                for (const int step : {-1, 1}) {
                    for (int c = step < 0 ? 0 : 1;; c += step) {
                        const int bu = along_u ? lu + c : lu, bv = along_u ? lv : lv + c;
                        if (!is_inside(bu, bv, room.floor)) {
                            held |= is_wall(bu, bv, room.floor);
                            break;
                        }
                        if (stairs_at({bu, bv})) {
                            break;
                        }
                        cells.push_back(c);
                    }
                }
                for (const int c : held ? cells : std::vector<int>{}) {
                    const int bu = along_u ? lu + c : lu, bv = along_u ? lv : lv + c;
                    f_.put_if_air(bu, ceiling - 1, bv, beam);
                    // Struts from the beam to the roof.
                    if (std::abs(c) % 3 == 2) {
                        f_.put_if_air(bu, ceiling, bv, m_.wood + "_fence");
                    }
                }
                if (f_.get(lu, ceiling - 1, lv) == air) {
                    f_.put(lu, ceiling - 1, lv, "lantern[hanging=true]");
                } else {
                    f_.put_if_air(lu, ceiling, lv, "lantern[hanging=false]");
                }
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

    // Walks every floor from its door or stair, and takes away whatever cuts part of it off.
    void keep_rooms_open() {
        const auto passable = [&](int u, int y, int v) {
            const std::string_view name = world_.state(f_.get(u, y, v));
            return name == "minecraft:air" || name.ends_with("_carpet");
        };
        for (int floor = 0; floor < tallest_ && floor < static_cast<int>(arrivals_.size()); ++floor) {
            const int y = level_[static_cast<std::size_t>(floor)] + 1;
            const auto index = [&](int u, int v) { return static_cast<std::size_t>((v + 1) * width_ + u); };
            const auto walkable = [&](int u, int v) {
                return is_inside(u, v, floor) && passable(u, y, v) && passable(u, y + 1, v) && f_.get(u, y - 1, v) != air;
            };
            const auto clear = [&](int u, int v) {
                const bool bed = world_.state(f_.get(u, y, v)).contains("_bed");
                f_.put(u, y, v, air);
                f_.put(u, y + 1, v, air);
                for (const Side s : all_sides) {
                    if (bed && world_.state(f_.get(u + du(s), y, v + dv(s))).contains("_bed")) {
                        f_.put(u + du(s), y, v + dv(s), air);
                    }
                }
            };
            const Cell start = arrivals_[static_cast<std::size_t>(floor)];
            if (!is_inside(start.u, start.v, floor)) {
                continue;
            }
            if (!walkable(start.u, start.v)) {
                clear(start.u, start.v);
            }
            for (int round = 0; round < 40; ++round) {
                std::vector<bool> seen(static_cast<std::size_t>((depth_ + 1) * width_), false);
                std::vector<Cell> queue{start};
                seen[index(start.u, start.v)] = true;
                for (std::size_t i = 0; i < queue.size(); ++i) {
                    for (const Side s : all_sides) {
                        const Cell next{queue[i].u + du(s), queue[i].v + dv(s)};
                        if (walkable(next.u, next.v) && !seen[index(next.u, next.v)]) {
                            seen[index(next.u, next.v)] = true;
                            queue.push_back(next);
                        }
                    }
                }
                // Look through one or two cells of furniture for somewhere not reached yet.
                bool changed = false;
                for (std::size_t i = 0; i < queue.size() && !changed; ++i) {
                    for (const Side s : all_sides) {
                        const Cell a{queue[i].u + du(s), queue[i].v + dv(s)};
                        const Cell b{a.u + du(s), a.v + dv(s)};
                        const Cell c{b.u + du(s), b.v + dv(s)};
                        const auto blocked = [&](Cell at) { return is_inside(at.u, at.v, floor) && !walkable(at.u, at.v) && f_.get(at.u, y - 1, at.v) != air && !stairs_at(at); };
                        const auto wanted = [&](Cell at) { return walkable(at.u, at.v) && !seen[index(at.u, at.v)]; };
                        if (blocked(a) && wanted(b)) {
                            clear(a.u, a.v);
                            changed = true;
                        } else if (blocked(a) && blocked(b) && wanted(c)) {
                            clear(a.u, a.v);
                            clear(b.u, b.v);
                            changed = true;
                        }
                        if (changed) {
                            break;
                        }
                    }
                }
                if (!changed) {
                    break;
                }
            }
        }
    }

    // Whether this cell belongs to a flight of stairs or its well, on any floor.
    bool stairs_at(Cell at) const { return std::ranges::any_of(flights_, [&](const Cell& c) { return c.u == at.u && c.v == at.v; }); }

    // ---- Around the house ----

    bool open_to_walk(int u, int y, int v) const { return f_.get(u, y, v) == air && f_.get(u, y + 1, v) == air; }

    // Where the street is more than a step above the floor, steps go down to the door. The paving has to give way for them:
    // a step before the door itself would leave too little height under the lintel.
    void doorstep() {
        const int from = door_v_ == 1 ? 1 : 99;
        for (int k = from; k <= 5; ++k) {
            if (f_.get(door_u_, k, -k) == air || f_.get(door_u_, k + 1, -k) == air) {
                return;
            }
            for (int h = k + 1; h <= k + 3; ++h) {
                f_.put(door_u_, h, -k, air);
            }
            f_.put(door_u_, k, -k, f_.facing(m_.base_stairs, Side::front, "half=bottom"));
        }
    }

    // Courses, wall heads and beams are wide enough to stand on, which makes long shelves nobody can get to. A post on every
    // third block turns them back into ledges.
    void posts_on_ledges() {
        const std::string post = m_.wood + "_fence";
        for (std::size_t floor = 1; floor < level_.size(); ++floor) {
            const int y = level_[floor];
            const auto ledge = [&](int u, int v) {
                return u >= 0 && u < width_ && v >= -1 && v < depth_ && !solid_plan(u, v, static_cast<int>(floor)) && f_.get(u, y - 1, v) != air && open_to_walk(u, y, v);
            };
            std::vector<bool> seen(static_cast<std::size_t>((depth_ + 1) * width_), false);
            for (int v = -1; v < depth_; ++v) {
                for (int u = 0; u < width_; ++u) {
                    std::vector<Cell> cells;
                    const auto visit = [&](int a, int b) {
                        if (ledge(a, b) && !seen[static_cast<std::size_t>((b + 1) * width_ + a)]) {
                            seen[static_cast<std::size_t>((b + 1) * width_ + a)] = true;
                            cells.push_back({a, b});
                        }
                    };
                    visit(u, v);
                    for (std::size_t i = 0; i < cells.size(); ++i) {
                        const Cell c = cells[i];
                        for (const Side s : all_sides) {
                            visit(c.u + du(s), c.v + dv(s));
                        }
                    }
                    for (std::size_t i = 0; i < cells.size() && cells.size() > 5; ++i) {
                        bool covered = false;
                        for (int up = 2; up <= 12; ++up) {
                            covered |= f_.get(cells[i].u, y + up, cells[i].v) != air;
                        }
                        if (covered && (f_.x(cells[i].u, cells[i].v) + f_.z(cells[i].u, cells[i].v)) % 3 == 0) {
                            f_.put(cells[i].u, y, cells[i].v, post);
                        }
                    }
                }
            }
        }
    }

    // Scaffolding against the front, with a ladder and a stack of new tiles.
    void builders() {
        const int top = wall_top(wings_.front());
        const int from = width_ / 2 + 1, to = width_ - 2;
        for (int u = from; u <= to; ++u) {
            const bool pole = u == from || u == to;
            for (int y = 1; y <= top + 1; ++y) {
                if (pole) {
                    f_.put_if_air(u, y, -1, "spruce_fence");
                } else if (y == top - 1) {
                    f_.put_if_air(u, y, -1, "spruce_slab[type=top]");
                }
            }
        }
        f_.put(from, top + 2, -1, "lantern[hanging=false]");
        for (int u = from + 1; u < to; u += 2) {
            f_.put_if_air(u, top, -1, u % 4 == 0 ? "bricks" : "spruce_planks");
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
    int cloth_ = 0;                // colour of its awnings
    std::uint64_t patch_ = 0;      // where the roof has been mended, or 0
    std::vector<Cell> keep_clear_;
    std::vector<Cell> flights_;
    std::vector<Cell> arrivals_;  // where one first stands on each floor
    std::vector<RoofCell> roof_;
    Chimney chimney_;
};

}  // namespace

void build_house(World& world, const Lot& lot, const Style& style, Rng rng) { House(world, lot, style, rng).build(); }

// Air, or something one walks through.
static bool is_plant(std::string_view state) {
    return std::ranges::any_of(std::array{"minecraft:air", "minecraft:vine", "short_grass", "white_tulip", "allium", "blue_orchid", "oxeye_daisy"},
                               [&](std::string_view name) { return state.contains(name); }) && !state.contains("potted");
}

void close_gaps(World& world, const Lot& lot) {
    const auto open = [&](int x, int y, int z) {
        // A flower pot is low enough to step over, and an open shutter lies flat against the wall.
        const auto free = [&](int h) {
            const std::string_view there = world.state(world.get(x, h, z));
            return is_plant(there) || there.contains("potted_") || there.contains("open=true");
        };
        return free(y) && free(y + 1) && !free(y - 1);
    };
    const auto solid = [&](int x, int y, int z) {
        return !is_plant(world.state(world.get(x, y, z)));
    };
    // The places that one can walk to from here and back again, up to a limit.
    const auto walk_from = [&](int x, int y, int z, std::size_t limit) {
        std::vector<std::array<int, 3>> seen{{x, y, z}};
        for (std::size_t i = 0; i < seen.size() && seen.size() < limit; ++i) {
            const auto [cx, cy, cz] = seen[i];
            for (const Dir d : all_dirs) {
                for (const int up : {0, 1, -1}) {
                    const std::array<int, 3> next{cx + dx(d), cy + up, cz + dz(d)};
                    if (!open(next[0], next[1], next[2])) {
                        continue;
                    }
                    // Jumping up a step needs room overhead, on the way out or on the way back.
                    const bool climbs = up == 0 || (up > 0 ? !solid(cx, cy + 2, cz) : !solid(next[0], next[1] + 2, next[2]));
                    if (climbs && std::ranges::find(seen, next) == seen.end()) {
                        seen.push_back(next);
                    }
                    break;
                }
            }
        }
        return seen;
    };
    const auto dead_end = [&](int x, int y, int z) { return walk_from(x, y, z, 14).size() < 14; };
    const BlockId post = world.id("spruce_fence");
    const bool grand = lot.district == District::nobles || lot.district == District::cathedral;
    for (int z = lot.z0; z <= lot.z1; ++z) {
        for (int x = lot.x0; x <= lot.x1; ++x) {
            const bool side_x = x == lot.x0 || x == lot.x1;
            const bool side_z = z == lot.z0 || z == lot.z1;
            if (side_x == side_z || (x + z) % 3 != 0) {
                continue;
            }
            const int ox = !side_x ? 0 : x == lot.x0 ? -1 : 1;  // outwards
            const int oz = !side_z ? 0 : z == lot.z0 ? -1 : 1;
            const bool front = dx(lot.front) == ox && dz(lot.front) == oz;
            // A strip beside the house that leads nowhere, because a wall, a bank or a drop shuts it in: hedges for the
            // rich, firewood for the rest.
            const int y = lot.y + 1;
            const auto wall = [&](int out) { return solid(x + ox * out, y, z + oz * out) && solid(x + ox * out, y + 1, z + oz * out); };
            const bool narrow = wall(1) || wall(2) || wall(3);  // squeezed between this house and the next one
            if (!front && open(x, y, z) && solid(x - ox, y, z - oz) && (narrow || dead_end(x, y, z))) {
                world.set(x, y, z, world.id(grand ? "flowering_azalea_leaves[persistent=true]" : side_x ? "spruce_log[axis=x]" : "spruce_log[axis=z]"));
                if (!grand && solid(x + ox, y, z + oz)) {
                    world.set(x, y + 1, z, world.get(x, y, z));
                }
            }
            // Posts on ledges under cover, where the neighbour's ledge meets this one.
            for (int h = y; h < y + 24; ++h) {
                const std::string_view under = world.state(world.get(x, h - 1, z));
                if (h < y + 2 && (front || (!under.contains("_slab") && !under.contains("_log") && !under.contains("barrel")))) {
                    continue;  // the ground itself
                }
                if (!open(x, h, z) || (!solid(x + ox, h, z + oz) && !solid(x - ox, h, z - oz))) {
                    continue;
                }
                for (int up = h + 2; up <= h + 12; ++up) {
                    if (solid(x, up, z)) {
                        world.set(x, h, z, post);
                        break;
                    }
                }
            }
        }
    }
    // What is still a closed slot or yard between houses gets bushes or stacks of logs under the eaves, posts if it is a ledge.
    const auto covered = [&](const std::array<int, 3>& p) {
        for (int up = 2; up <= 14; ++up) {
            if (solid(p[0], p[1] + up, p[2])) {
                return true;
            }
        }
        return false;
    };
    for (int z = lot.z0; z <= lot.z1; ++z) {
        for (int x = lot.x0; x <= lot.x1; ++x) {
            if (x != lot.x0 && x != lot.x1 && z != lot.z0 && z != lot.z1) {
                continue;
            }
            for (int y = lot.y; y < lot.y + 25; ++y) {
                if (!open(x, y, z)) {
                    continue;
                }
                constexpr std::size_t yard = 14;
                const auto slot = walk_from(x, y, z, yard);
                if (slot.size() >= yard || std::ranges::count_if(slot, covered) < 6) {
                    continue;
                }
                for (const std::array<int, 3>& p : slot) {
                    const auto [px, py, pz] = p;
                    if ((px + pz) % 3 != 0 || !covered(p)) {
                        continue;
                    }
                    const bool ground = world.state(world.get(px, py - 1, pz)).contains("grass_block");
                    world.set(px, py, pz, !ground && py > lot.y + 1 ? post : world.id(grand ? "flowering_azalea_leaves[persistent=true]" : "spruce_log[axis=x]"));
                }
            }
        }
    }
}
