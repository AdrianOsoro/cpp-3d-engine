#include "building/culture_kit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace culture {

namespace {

constexpr int kClearAbove = 46;   // rows emptied above a lot before building
constexpr int kDeepest = 16;      // foundations reach at most this far down to the land
constexpr unsigned char kFree = 0, kTaken = 1, kDivider = 2, kDoorway = 3, kKept = 4;

Frame frame_of(World& world, const Lot& lot) {
    switch (lot.front) {
        case Dir::south: return {world, lot.x0, lot.y, lot.z1, Dir::south};
        case Dir::north: return {world, lot.x1, lot.y, lot.z0, Dir::north};
        case Dir::east: return {world, lot.x1, lot.y, lot.z1, Dir::east};
        default: return {world, lot.x0, lot.y, lot.z0, Dir::west};
    }
}

// Ground that carries a foundation, as opposed to air, water and plants.
bool carries(const World& world, BlockId block) {
    if (block == air) {
        return false;
    }
    const std::string& state = world.state(block);
    for (const char* loose : {"water", "leaves", "_log", "short_", "tall_", "fern", "poppy", "dandelion", "tulip", "cornflower", "daisy", "bluet", "allium", "bush", "snow[", "vine", "cactus", "ice"}) {
        if (state.contains(loose)) {
            return false;
        }
    }
    return state != "minecraft:snow";
}

}  // namespace

Builder::Builder(World& world, const Lot& lot, Look style, std::uint64_t seed)
    : look(std::move(style)), f_(frame_of(world, lot)), rng_(stream_seed(seed, "culture house")), width_(lot.width()), depth_(lot.depth()), lot_y_(lot.y) {}

std::string Builder::pole(const std::string& name) const {
    return name.ends_with("_log") || name.ends_with("_stem") || name.ends_with("_pillar") || name.ends_with("bamboo_block") || name.ends_with("_wood") ? name + "[axis=y]" : name;
}
std::string Builder::lying(const std::string& name, Side along) const {
    return pole(name) == name ? name : f_.axis(name, along);
}
std::string Builder::trapdoor(const std::string& wood, Side side, bool open, bool top) const {
    return f_.facing(wood + "_trapdoor", side, std::format("half={},open={},powered=false,waterlogged=false", top ? "top" : "bottom", open ? "true" : "false"));
}

bool Builder::in_plan(int u, int v, int storey) const {
    return std::ranges::any_of(masses, [&](const Mass& m) { return storey < m.floors && m.contains(u, v); });
}
bool Builder::is_wall(int u, int v, int storey) const {
    if (!in_plan(u, v, storey)) {
        return false;
    }
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            if (!in_plan(u + a, v + b, storey)) {
                return true;
            }
        }
    }
    return false;
}
bool Builder::keeps_clear(int u, int v) const { return std::abs(u - door_u) <= 1 && v < door_v_ - porch; }

int Builder::highest(int u, int v) const {
    int h = kClearAbove;
    while (h > 0 && is_air(u, h, v)) {
        --h;
    }
    return h;
}

Mix Builder::wall_mix(int u, int v, int storey) const {
    for (const Mass& m : masses) {
        if (m.paint >= 0 && storey < m.floors && m.contains(u, v)) {
            return look.paints[static_cast<std::size_t>(m.paint) % look.paints.size()];
        }
    }
    return storey == 0 ? look.low : look.high;
}

void Builder::raise() {
    for (const Mass& m : masses) {
        tallest_ = std::max(tallest_, m.floors);
    }
    taken_.assign(static_cast<std::size_t>(tallest_), std::vector<unsigned char>(static_cast<std::size_t>(width_ * depth_), kFree));
    choose_door();
    place_stairs();
    prepare();
    build_floors();
    build_roofs();
    build_hearth();
    gable_windows();
    build_deck();
    for (int s = 0; s < tallest_; ++s) {
        facades(s);
    }
    build_door();
    build_stairs();
    if (divide) {
        build_partitions();
    }
}

// ---- The ground ----

void Builder::prepare() {
    for (int v = 0; v < depth_; ++v) {
        for (int u = 0; u < width_; ++u) {
            const bool house = in_plan(u, v, 0) || on_deck(u, v);
            const bool edge = u == 0 || v == 0 || u == width_ - 1 || v == depth_ - 1;
            // A plinth under the house, a retaining wall round the yard, and soil between.
            const Mix& fill = (house && !open_below) || edge ? look.base : look.ground;
            for (int h = -1; h > -kDeepest && !(h < -1 && carries(world(), get(u, h, v))); --h) {
                put(u, h, v, fill);
            }
            for (int h = 1; h <= kClearAbove; ++h) {
                put(u, h, v, air);
            }
            put(u, 0, v, house && !open_below ? look.base : look.ground);
            if (house && !open_below) {
                for (int h = 1; h <= raised; ++h) {
                    put(u, h, v, look.base);
                }
            }
        }
    }
    if (open_below) {
        for (int v = 0; v < depth_; ++v) {
            for (int u = 0; u < width_; ++u) {
                const auto holds = [&](int a, int b) { return in_plan(a, b, 0) || on_deck(a, b); };
                if (!holds(u, v)) {
                    continue;
                }
                const bool rim_u = !holds(u - 1, v) || !holds(u + 1, v), rim_v = !holds(u, v - 1) || !holds(u, v + 1);
                if ((rim_u && rim_v) || (rim_u && v % 4 == 2) || (rim_v && u % 4 == 2) || (u % 4 == 2 && v % 4 == 2)) {
                    for (int h = 0; h < raised; ++h) {
                        put(u, h, v, pole(look.post));
                    }
                }
            }
        }
    }
}

void Builder::build_floors() {
    const BlockId planks = world().id(look.floor);
    for (int s = 0; s <= tallest_; ++s) {
        const int y = floor_at(s);
        for (int v = 0; v < depth_; ++v) {
            for (int u = 0; u < width_; ++u) {
                if (is_wall(u, v, s)) {
                    const Mix wall = wall_mix(u, v, s);
                    const bool along_u = (in_plan(u - 1, v, s) && is_wall(u - 1, v, s)) || (in_plan(u + 1, v, s) && is_wall(u + 1, v, s));
                    for (int h = 0; h < look.storey; ++h) {
                        if (look.log.empty() || (s == 0 && h == 0)) {
                            put(u, y + h, v, wall);
                        } else {
                            put(u, y + h, v, lying(look.log, along_u ? Side::right : Side::back));
                        }
                    }
                } else if (in_plan(u, v, s)) {
                    put(u, y, v, planks);
                } else if (s > 0 && in_plan(u, v, s - 1)) {
                    // The top of a lower part: a ceiling, and the last course of its walls.
                    if (is_wall(u, v, s - 1)) {
                        put(u, y, v, wall_mix(u, v, s - 1));
                    } else {
                        put(u, y, v, planks);
                    }
                }
            }
        }
    }
}

// ---- Roofs ----

// Height of a roof's surface in half blocks, counted from the bottom of the row where the storey above would begin.
int Builder::roof_height(const Mass& m, int u, int v) const {
    const int au = std::min(u - m.u0, m.u1 - u), av = std::min(v - m.v0, m.v1 - v);
    const bool all_round = m.roof == RoofForm::hip || m.roof == RoofForm::curved;
    const int a = all_round ? std::min(au, av) : m.ridge_u ? av : au;
    const double half = ((m.ridge_u ? m.v1 - m.v0 : m.u1 - m.u0)) / 2.0;
    constexpr int kWall = 4, kEaves = 2;
    switch (m.roof) {
        case RoofForm::gable:
        case RoofForm::hip: return kWall + 2 * a;
        case RoofForm::steep: return a < 0 ? kEaves : kWall + 4 * a;
        case RoofForm::shallow: return kWall + a;
        case RoofForm::curved: {
            static constexpr int kRise[]{4, 5, 7, 9, 12, 15, 19, 23, 27, 31, 35, 39};
            if (a < 0) {
                return au < 0 && av < 0 ? kWall : kWall - 1;  // the corners turn up
            }
            return kRise[std::min(a, 11)];
        }
        case RoofForm::gambrel: {
            const int knee = std::max(1, static_cast<int>(std::lround(half * 0.4)));
            return a < 0 ? kEaves : a <= knee ? kWall + 4 * a : kWall + 4 * knee + (a - knee);
        }
        case RoofForm::vault: {
            const double off = (half - a) / (half + 0.5);
            return kWall + static_cast<int>(std::lround(1.8 * half * std::sqrt(std::max(0.0, 1 - off * off))));
        }
        case RoofForm::dome: {
            const double cu = (m.u0 + m.u1) / 2.0, cv = (m.v0 + m.v1) / 2.0, r = std::min(m.u1 - m.u0, m.v1 - m.v0) / 2.0;
            const double off = std::hypot(u - cu, v - cv) / (r + 0.3);
            return off >= 1 ? kWall : kWall + static_cast<int>(std::lround(2 * r * std::sqrt(1 - off * off)));
        }
        case RoofForm::shed: return kWall + (m.ridge_u ? v - m.v0 : u - m.u0);
        case RoofForm::flat: break;
    }
    return kWall;
}

void Builder::build_roofs() {
    constexpr int kNone = -1;
    for (int floors = 1; floors <= tallest_; ++floors) {
        const int y = floor_at(floors);
        std::vector<int> field(static_cast<std::size_t>(width_ * depth_), kNone);
        std::vector<bool> verge(field.size(), false);
        const auto index = [&](int u, int v) { return static_cast<std::size_t>(v * width_ + u); };
        for (const Mass& m : masses) {
            if (m.floors != floors) {
                continue;
            }
            for (int v = m.v0 - m.eaves; v <= m.v1 + m.eaves; ++v) {
                for (int u = m.u0 - m.eaves; u <= m.u1 + m.eaves; ++u) {
                    if (!on_lot(u, v) || in_plan(u, v, floors)) {
                        continue;
                    }
                    if (m.roof == RoofForm::flat) {
                        if (m.contains(u, v)) {
                            const bool rim = is_wall(u, v, floors - 1);
                            put(u, y, v, rim ? wall_mix(u, v, floors - 1) : look.trim.full);
                            if (rim) {
                                put(u, y + 1, v, wall_mix(u, v, floors - 1));
                            }
                        }
                        continue;
                    }
                    const int t = roof_height(m, u, v);
                    if (t > field[index(u, v)]) {
                        field[index(u, v)] = t;
                        // The corners round a dome belong to the walls.
                        verge[index(u, v)] = (m.roof == RoofForm::dome && t == 4) || (!in_plan(u, v, floors - 1) && (m.roof == RoofForm::curved || (m.ridge_u ? u < m.u0 || u > m.u1 : v < m.v0 || v > m.v1)));
                    }
                }
            }
        }
        const auto at = [&](int u, int v) { return on_lot(u, v) ? field[index(u, v)] : kNone; };
        for (int v = 0; v < depth_; ++v) {
            for (int u = 0; u < width_; ++u) {
                const int t = at(u, v);
                if (t == kNone) {
                    continue;
                }
                const RoofSet& set = verge[index(u, v)] ? look.trim : look.roof;
                int lowest = t;
                for (const Side s : all_sides) {
                    const int next = at(u + du(s), v + dv(s));
                    lowest = next == kNone ? lowest : std::min(lowest, next);
                }
                const int top = (t + 1) / 2 - 1;
                const int bottom = std::min(top, lowest / 2);
                if (is_wall(u, v, floors - 1)) {
                    const Mix wall = wall_mix(u, v, floors - 1);
                    const bool along_u = is_wall(u - 1, v, floors - 1) || is_wall(u + 1, v, floors - 1);
                    constexpr int kBand = 4;
                    for (int h = 1; h < bottom; ++h) {
                        if (!look.log.empty()) {
                            put(u, y + h, v, lying(look.log, along_u ? Side::right : Side::back));
                        } else if (h % kBand == 0 && !look.beam.empty()) {
                            put(u, y + h, v, lying(look.beam, along_u ? Side::right : Side::back));
                        } else {
                            put(u, y + h, v, wall);
                        }
                    }
                }
                for (int h = bottom; h < top; ++h) {
                    put(u, y + h, v, set.full);
                }
                if (t % 2 != 0) {
                    put(u, y + top, v, set.slab + "[type=bottom]");
                    continue;
                }
                // A stair wherever the roof falls away on one side only.
                std::optional<Side> down;
                bool ridge = false;
                for (const Side s : {Side::front, Side::back, Side::left, Side::right}) {
                    const int below = at(u + du(s), v + dv(s)), above = at(u - du(s), v - dv(s));
                    const bool falls = below != kNone && below <= t - 2, rises = above != kNone && above > t;
                    ridge |= falls && above != kNone && above <= t - 2;
                    if (!down && ((falls && above != kNone && above >= t) || (below == kNone && rises && !in_plan(u + du(s), v + dv(s), floors)))) {
                        down = s;
                    }
                }
                if (down) {
                    put(u, y + top, v, facing(set.stairs, across(*down), "half=bottom"));
                } else if (ridge) {
                    put(u, y + top, v, look.trim.slab + "[type=bottom]");
                } else {
                    put(u, y + top, v, set.full);
                }
            }
        }
        // Where the eaves of two roofs meet, a corner can be left touching nothing.
        for (int v = 0; v < depth_; ++v) {
            for (int u = 0; u < width_; ++u) {
                const int t = at(u, v), row = y + (t + 1) / 2 - 1;
                const auto held = [&](int a, int b) { return on_lot(a, b) && !is_air(a, row, b); };
                if (t == kNone || !is_air(u, row - 1, v) || !is_air(u, row + 1, v) || std::ranges::any_of(all_sides, [&](Side s) { return held(u + du(s), v + dv(s)); })) {
                    continue;
                }
                for (const Side s : all_sides) {
                    if (on_lot(u + du(s), v + dv(s)) && !is_air(u + du(s), row + 1, v + dv(s))) {
                        put(u + du(s), row, v + dv(s), look.trim.full);
                        break;
                    }
                }
            }
        }
    }
}

// Small windows high in the gables, one above the other where the roof is steep.
void Builder::gable_windows() {
    for (const Mass& m : masses) {
        if (m.roof == RoofForm::flat || m.roof == RoofForm::hip || m.roof == RoofForm::curved || m.roof == RoofForm::dome || m.roof == RoofForm::shed || m.roof == RoofForm::shallow) {
            continue;
        }
        const int y = floor_at(m.floors);
        for (const Side out : m.ridge_u ? std::array{Side::left, Side::right} : std::array{Side::front, Side::back}) {
            const int u = out == Side::left ? m.u0 : out == Side::right ? m.u1 : (m.u0 + m.u1) / 2;
            const int v = out == Side::front ? m.v0 : out == Side::back ? m.v1 : (m.v0 + m.v1) / 2;
            const Side along = m.ridge_u ? Side::back : Side::right;
            for (int h = 2; h <= 12; h += 5) {
                bool fits = true;
                for (int k = 0; k < 2; ++k) {
                    fits = fits && !is_air(u, y + h + k, v) && is_air(u + du(out), y + h + k, v + dv(out)) && is_air(u - du(out), y + h + k, v - dv(out)) && !in_plan(u, v, m.floors);
                }
                for (const int side : {-1, 1}) {
                    fits = fits && !is_air(u + side * du(along), y + h + 2, v + side * dv(along)) && is_air(u + side * du(along) + du(out), y + h + 1, v + side * dv(along) + dv(out));
                }
                if (!fits) {
                    break;
                }
                put(u, y + h, v, look.glass);
                put(u, y + h + 1, v, look.glass);
                if (!look.sill.empty()) {
                    put_if_air(u + du(out), y + h - 1, v + dv(out), look.sill + "[type=top]");
                }
                for (const int side : {-1, 1}) {
                    for (int k = 0; k < 2 && !look.shutter.empty(); ++k) {
                        put_if_air(u + side * du(along) + du(out), y + h + k, v + side * dv(along) + dv(out), trapdoor(look.shutter, out, true, false));
                    }
                }
            }
        }
    }
}

// ---- Facades ----

std::vector<Builder::Run> Builder::runs(int storey) const {
    std::vector<Run> found;
    for (const Side side : all_sides) {
        const bool level = dv(side) != 0;
        const int lines = level ? depth_ : width_, cells = level ? width_ : depth_;
        for (int line = 0; line < lines; ++line) {
            int start = -1;
            for (int c = 0; c <= cells; ++c) {
                const int u = level ? c : line, v = level ? line : c;
                const bool faces = in_plan(u, v, storey) && !in_plan(u + du(side), v + dv(side), storey);
                if (faces && start < 0) {
                    start = c;
                } else if (!faces && start >= 0) {
                    found.push_back({level ? start : line, level ? line : start, level ? 1 : 0, level ? 0 : 1, c - start, side});
                    start = -1;
                }
            }
        }
    }
    return found;
}

void Builder::choose_door() {
    // In the widest wall nearest to the street.
    const Run* best = nullptr;
    const std::vector<Run> all = runs(0);
    for (const Run& run : all) {
        const bool has_wish = door_u >= 0 && door_u > run.u && door_u < run.u + run.length - 1;
        if (run.out != Side::front || run.length < 3 || (door_u >= 0 && !has_wish)) {
            continue;
        }
        if (best == nullptr || run.v < best->v || (run.v == best->v && run.length > best->length)) {
            best = &run;
        }
    }
    if (best == nullptr) {
        best = &*std::ranges::find_if(all, [](const Run& run) { return run.out == Side::front && run.length >= 3; });
        door_u = -1;
    }
    if (door_u < 0) {
        door_u = best->u + best->length / 2;
    }
    door_v_ = best->v;
    if (raised > 0) {
        porch = std::max(porch, 1);
    }
    if (porch > 0 && porch_u1 == 0) {
        porch_u0 = std::max(0, door_u - 1);
        porch_u1 = std::min(width_ - 1, door_u + 1);
    }
    taken(0, door_u, door_v_ + 1) = kKept;
}

void Builder::facades(int storey) {
    const int y = floor_at(storey), H = look.storey;
    for (const Run& run : runs(storey)) {
        const Side along = run.along_u != 0 ? Side::right : Side::back;
        const auto cell = [&](int i, int out) { return std::pair{run.u + run.along_u * i + du(run.out) * out, run.v + run.along_v * i + dv(run.out) * out}; };
        const auto put_at = [&](int i, int out, int h, const std::string& what) {
            const auto [u, v] = cell(i, out);
            put(u, y + h, v, what);
        };
        // Bays between posts. Those on either side of the door are counted from it, so that both have windows.
        std::vector<int> posts;
        const auto divide_span = [&](int from, int to) {
            const int bays = std::max(1, static_cast<int>(std::lround((to - from - 1) / 4.0)));
            for (int b = 0; b <= bays; ++b) {
                const int p = from + static_cast<int>(std::lround(static_cast<double>(b) * (to - from) / bays));
                if (posts.empty() || posts.back() != p) {
                    posts.push_back(p);
                }
            }
        };
        const int door = storey == 0 && run.out == Side::front && run.v == door_v_ && door_u > run.u && door_u < run.u + run.length ? door_u - run.u : -1;
        if (door >= 1 && door <= run.length - 2) {
            divide_span(0, std::max(0, door - 1));
            divide_span(std::min(run.length - 1, door + 1), run.length - 1);
        } else {
            divide_span(0, run.length - 1);
        }
        const int bays = static_cast<int>(posts.size()) - 1;
        for (const int p : posts) {
            const bool corner = p == 0 || p == run.length - 1;
            for (int h = storey == 0 ? 1 : 0; h < H; ++h) {
                if (look.corner == Corner::post && (corner || look.framed)) {
                    put_at(p, 0, h, pole(look.post));
                } else if (look.corner == Corner::quoins && corner && h % 2 == 0) {
                    put_at(p, 0, h, look.post);
                } else if (look.corner == Corner::crossed_logs && corner) {
                    // Every other log runs on past the corner.
                    const bool mine = (h % 2 == 0) == (run.along_u != 0);
                    if (mine) {
                        put_at(p, 0, h, lying(look.log, along));
                        const auto [u, v] = cell(p == 0 ? -1 : run.length, 0);
                        if (!in_plan(u, v, storey)) {
                            put_if_air(u, y + h, v, lying(look.log, along));
                        }
                    }
                }
            }
        }
        if (!look.beam.empty()) {
            for (int i = 0; i < run.length; ++i) {
                if (storey > 0) {
                    put_at(i, 0, 0, lying(look.beam, along));
                }
                const auto [u, v] = cell(i, 0);
                if (!in_plan(u, v, storey + 1)) {
                    put(u, y + H, v, lying(look.beam, along));
                }
            }
        }
        for (int b = 0; b < bays; ++b) {
            window(run, storey, posts[static_cast<std::size_t>(b)] + 1, posts[static_cast<std::size_t>(b) + 1] - 1);
        }
    }
}

void Builder::window(const Run& run, int storey, int from, int to) {
    const int space = to - from + 1, y = floor_at(storey), H = look.storey;
    if (space < 1) {
        return;
    }
    const auto cell = [&](int i, int out) { return std::pair{run.u + run.along_u * i + du(run.out) * out, run.v + run.along_v * i + dv(run.out) * out}; };
    int wide = 1, sill = 2, head = 3;
    switch (look.pane) {
        case Pane::small: wide = 1, sill = head = 2; break;
        case Pane::pair: wide = space >= 4 ? 2 : 1; break;
        case Pane::tall: wide = 1, sill = 1; break;
        case Pane::wide: wide = std::min(space, 3); break;
        case Pane::arch: wide = space >= 3 ? 3 : 1, sill = 1; break;
        case Pane::lattice: wide = space >= 4 ? 2 : 1; break;
        case Pane::screen: wide = space, sill = 1, head = 2; break;
        case Pane::glazed: wide = space, sill = 1, head = H - 1; break;
    }
    head = std::min(head, H - 1);
    if (look.pane != Pane::screen && look.pane != Pane::glazed && wide < space && (space - wide) % 2 != 0 && wide > 1) {
        --wide;  // keep it in the middle
    }
    const int left = from + (space - wide) / 2, right = left + wide - 1;
    for (int i = left - 1; i <= right + 1; ++i) {
        const auto [u, v] = cell(i, 0);
        const bool door = storey == 0 && v == door_v_ && run.out == Side::front && (i < left || i > right ? u == door_u : std::abs(u - door_u) <= 1);
        const bool hearth = hearth_u_ >= 0 && u == hearth_u_ && v == hearth_v_;
        const auto [ou, ov] = cell(i, 1);
        const bool covered = i >= left && i <= right && on_lot(ou, ov) && !is_air(ou, y + sill, ov);
        if (door || hearth || covered) {
            return;
        }
    }
    const auto [mu, mv] = cell((left + right) / 2, -1);
    if (!is_inside(mu, mv, storey)) {
        return;
    }
    const Side along = run.along_u != 0 ? Side::right : Side::back;
    const auto outside = [&](int i, int h, const std::string& what) {
        const auto [u, v] = cell(i, 1);
        if (!in_plan(u, v, storey) && !(storey == 0 && keeps_clear(u, v)) && !(storey == 0 && h <= 2 && on_deck(u, v))) {
            put_if_air(u, y + h, v, what);
        }
    };
    for (int i = left; i <= right; ++i) {
        const auto [u, v] = cell(i, 0);
        for (int h = sill; h <= head; ++h) {
            put(u, y + h, v, look.glass);
        }
        if (look.pane == Pane::arch && wide == 3 && i != left + 1) {
            put(u, y + head, v, facing(look.base_stairs, i == left ? across(along) : along, "half=top"));
        }
        if (look.pane == Pane::screen && H > 3) {
            put(u, y + 3, v, lying(look.post, along));
        }
    }
    if (look.pane == Pane::lattice) {
        // A small roofed box of lattice over the lane.
        for (int i = left; i <= right; ++i) {
            outside(i, sill - 1, look.wood + "_slab[type=top]");
            outside(i, head + 1, look.wood + "_slab[type=bottom]");
        }
        return;
    }
    if (sill > 1 && !look.sill.empty()) {
        const bool flowers = rng_.chance(look.flowers);
        static constexpr std::array kPots{"potted_red_tulip", "potted_cornflower", "potted_allium", "potted_oxeye_daisy", "potted_poppy", "potted_pink_tulip", "potted_azure_bluet"};
        const std::string pot = rng_.of(kPots);
        for (int i = left; i <= right; ++i) {
            outside(i, sill - 1, look.sill + "[type=top]");
            if (flowers) {
                outside(i, sill, pot);
            }
        }
    }
    if (!look.shutter.empty() && wide <= 2 && space >= wide + 2) {
        for (const int i : {left - 1, right + 1}) {
            for (int h = sill; h <= head; ++h) {
                outside(i, h, trapdoor(look.shutter, run.out, true, false));
            }
        }
    }
}

void Builder::build_door() {
    const int y = floor_at(0);
    for (const int side : {-1, 1}) {
        for (int h = 1; h <= 3; ++h) {
            put(door_u + side, y + h, door_v_, pole(look.post));
        }
    }
    put(door_u, y + 1, door_v_, facing(look.door + "_door", Side::back, "half=lower,hinge=left,open=false,powered=false"));
    put(door_u, y + 2, door_v_, facing(look.door + "_door", Side::back, "half=upper,hinge=left,open=false,powered=false"));
    put(door_u, y + 3, door_v_, lying(look.post, Side::right));
    put(door_u, y, door_v_, look.base);
    if (porch_roof) {
        put(door_u + 1, y + 3, door_v_ - 1, "lantern[hanging=true]");
        return;
    }
    for (int h = 1; h <= 3; ++h) {
        put(door_u, y + h, door_v_ - 1, air);
    }
    // A small canopy with a lamp under it.
    for (int k = -1; k <= 1; ++k) {
        put_if_air(door_u + k, y + 4, door_v_ - 1, look.trim.slab + "[type=bottom]");
        put(door_u + k, y + 3, door_v_ - 1, air);
    }
    put_if_air(door_u + 1, y + 3, door_v_ - 1, "lantern[hanging=true]");
}

void Builder::build_deck() {
    if (porch == 0) {
        return;
    }
    const int v0 = door_v_ - porch, v1 = door_v_ - 1, y = floor_at(0);
    for (int v = v0; v <= v1; ++v) {
        for (int u = porch_u0; u <= porch_u1; ++u) {
            if (!in_plan(u, v, 0)) {
                put(u, y, v, open_below ? world().id(look.floor) : raised > 0 ? world().id(look.floor) : look.base.main());
            }
        }
    }
    const bool rails = porch_u1 - porch_u0 >= 4;
    if (porch_roof) {
        for (int u = porch_u0; u <= porch_u1; ++u) {
            if ((u - porch_u0) % 4 == 0 || u == porch_u1) {
                if (std::abs(u - door_u) > 0) {
                    for (int h = 1; h <= 3; ++h) {
                        put(u, y + h, v0, look.wood + "_fence");
                    }
                }
            }
        }
        for (int v = v0; v <= v1; ++v) {
            for (int u = porch_u0; u <= porch_u1; ++u) {
                const bool high = v == v1 && porch > 1;
                put_if_air(u, y + 4, v, look.trim.slab + (high ? "[type=top]" : "[type=bottom]"));
            }
        }
    }
    if (rails) {
        for (int u = porch_u0; u <= porch_u1; ++u) {
            if (std::abs(u - door_u) > 1) {
                put_if_air(u, y + 1, v0, look.wood + "_fence");
            }
        }
        for (int v = v0; v <= v1; ++v) {
            put_if_air(porch_u0, y + 1, v, look.wood + "_fence");
            put_if_air(porch_u1, y + 1, v, look.wood + "_fence");
        }
        if (porch >= 2 && door_u - 3 > porch_u0) {
            put_if_air(door_u - 3, y + 1, v1, facing(look.wood + "_stairs", Side::back, "half=bottom"));
        }
    }
}

// ---- Inside ----

bool Builder::on_stairs(int u, int v, int margin) const {
    if (stair_u_ < 0) {
        return false;
    }
    if (ladder_) {
        return std::abs(u - stair_u_) + std::abs(v - stair_v_) <= margin;
    }
    const int along = stair_along_u_ ? u - stair_u_ : v - stair_v_, off = std::abs(stair_along_u_ ? v - stair_v_ : u - stair_u_);
    return along >= -margin && along < look.storey + margin && off == 0;
}

void Builder::place_stairs() {
    if (tallest_ < 2) {
        return;
    }
    const int H = look.storey;
    const auto suits = [&](int u, int v, bool along_u) {
        for (int k = -1; k <= H; ++k) {
            const int a = u + (along_u ? k : 0), b = v + (along_u ? 0 : k);
            for (int s = 0; s < tallest_; ++s) {
                if (!is_inside(a, b, s)) {
                    return false;
                }
            }
            if ((a == door_u && b == door_v_ + 1)) {
                return false;
            }
        }
        return true;
    };
    struct Choice {
        int u, v;
        bool along_u;
    };
    std::vector<Choice> by_wall;
    for (int v = 1; v < depth_ - 1; ++v) {
        for (int u = 1; u < width_ - 1; ++u) {
            for (const bool along_u : {true, false}) {
                if (!suits(u, v, along_u)) {
                    continue;
                }
                bool wall = true;
                for (int s = 0; s < tallest_; ++s) {
                    for (int k = 0; k < H; ++k) {
                        const int a = u + (along_u ? k : 0), b = v + (along_u ? 0 : k);
                        wall = wall && (along_u ? is_wall(a, b + 1, s) || is_wall(a, b - 1, s) : is_wall(a + 1, b, s) || is_wall(a - 1, b, s));
                    }
                }
                // The front wall is for windows and the door.
                if (wall && !(along_u && v == door_v_ + 1)) {
                    by_wall.push_back({u, v, along_u});
                }
            }
        }
    }
    if (!by_wall.empty()) {
        const Choice& c = rng_.of(by_wall);
        stair_u_ = c.u, stair_v_ = c.v, stair_along_u_ = c.along_u;
    } else {
        ladder_ = true;
        for (int v = depth_ - 2; v > 0 && stair_u_ < 0; --v) {
            for (int u = 1; u < width_ - 1 && stair_u_ < 0; ++u) {
                bool good = std::abs(u - door_u) + std::abs(v - door_v_) > 2;
                for (int s = 0; s < tallest_; ++s) {
                    good = good && is_inside(u, v, s) && is_wall(u, v + 1, s);
                }
                if (good) {
                    stair_u_ = u, stair_v_ = v;
                }
            }
        }
    }
    for (int s = 0; s < tallest_; ++s) {
        for (int v = 1; v < depth_ - 1; ++v) {
            for (int u = 1; u < width_ - 1; ++u) {
                if (on_stairs(u, v, 1)) {
                    taken(s, u, v) = kKept;
                }
                if (on_stairs(u, v, 0) && !ladder_) {
                    const int k = stair_along_u_ ? u - stair_u_ : v - stair_v_;
                    taken(s, u, v) = s > 0 && k == H - 1 && s + 1 == tallest_ ? kKept : kTaken;
                }
            }
        }
    }
}

void Builder::build_stairs() {
    if (stair_u_ < 0) {
        return;
    }
    const int H = look.storey;
    for (int s = 0; s + 1 < tallest_; ++s) {
        const int y = floor_at(s);
        if (ladder_) {
            for (int h = 1; h <= H; ++h) {
                put(stair_u_, y + h, stair_v_, facing("ladder", Side::front, "waterlogged=false"));
            }
            continue;
        }
        for (int k = 0; k < H; ++k) {
            const int u = stair_u_ + (stair_along_u_ ? k : 0), v = stair_v_ + (stair_along_u_ ? 0 : k);
            if (k < H - 1) {
                put(u, y + H, v, air);
            }
            put(u, y + k + 1, v, facing(look.wood + "_stairs", stair_along_u_ ? Side::right : Side::back, "half=bottom"));
            if (k > 0 && s == 0) {
                for (int h = 1; h <= k; ++h) {
                    put(u, y + h, v, look.floor);
                }
            }
        }
    }
}

void Builder::build_partitions() {
    for (int s = 0; s < tallest_; ++s) {
        const Mass& m = masses.front();
        if (s >= m.floors) {
            continue;
        }
        const bool across_u = m.u1 - m.u0 >= m.v1 - m.v0;  // the wall stands across the longer side
        const int a0 = across_u ? m.u0 : m.v0, a1 = across_u ? m.u1 : m.v1, b0 = across_u ? m.v0 : m.u0, b1 = across_u ? m.v1 : m.u1;
        if (a1 - a0 < 9) {
            continue;
        }
        const auto at = [&](int a, int b) { return across_u ? std::pair{a, b} : std::pair{b, a}; };
        std::vector<int> good;
        for (int a = a0 + 4; a <= a1 - 4; ++a) {
            bool fits = true;
            for (int b = b0 + 1; b < b1; ++b) {
                const auto [u, v] = at(a, b);
                fits = fits && is_inside(u, v, s) && taken(s, u, v) == kFree && !on_stairs(u, v, 1);
            }
            for (const int b : {b0, b1}) {
                const auto [u, v] = at(a, b);
                fits = fits && is_wall(u, v, s) && !world().state(get(u, floor_at(s) + 2, v)).contains("glass") && !world().state(get(u, floor_at(s) + 2, v)).contains("fence") &&
                       !(u == hearth_u_ && v == hearth_v_) && !(s == 0 && std::abs(u - door_u) <= 1 && v == door_v_);
            }
            if (fits) {
                good.push_back(a);
            }
        }
        if (good.empty()) {
            continue;
        }
        const int a = rng_.of(good);
        int gap = (b0 + b1) / 2;
        // Both sides of the doorway must be clear floor.
        for (int b = b0 + 1; b < b1; ++b) {
            const auto [u, v] = at(a - 1, b);
            const auto [p, q] = at(a + 1, b);
            const auto [ou, ov] = at(a - 1, gap);
            const auto [op, oq] = at(a + 1, gap);
            if ((taken(s, ou, ov) == kTaken || taken(s, op, oq) == kTaken) && taken(s, u, v) != kTaken && taken(s, p, q) != kTaken) {
                gap = b;
            }
        }
        const Mix wall = look.log.empty() ? (s == 0 ? look.low : look.high) : Mix(world().id(look.floor));
        for (int b = b0 + 1; b < b1; ++b) {
            const auto [u, v] = at(a, b);
            for (int h = 1; h < look.storey; ++h) {
                put(u, floor_at(s) + h, v, b == gap && h <= 2 ? Mix(air) : wall);
            }
            taken(s, u, v) = b == gap ? kDoorway : kDivider;
        }
        for (const int side : {-1, 1}) {
            const auto [u, v] = at(a + side, gap);
            if (taken(s, u, v) == kFree) {
                taken(s, u, v) = kKept;
            }
        }
    }
}

// A fire in the wall, with a chimney up the outside of the house.
void Builder::build_hearth() {
    if (look.chimney.empty()) {
        return;
    }
    struct Choice {
        int u, v;
        Side out;
    };
    std::vector<Choice> good;
    for (const Run& run : runs(0)) {
        if (run.out == Side::front) {
            continue;
        }
        for (int i = 2; i < run.length - 2; ++i) {
            const int u = run.u + run.along_u * i, v = run.v + run.along_v * i, ou = u + du(run.out), ov = v + dv(run.out);
            const int iu = u - du(run.out), iv = v - dv(run.out);
            bool fits = on_lot(ou, ov) && is_inside(iu, iv, 0) && !on_stairs(iu, iv, 1) && std::abs(i - run.length / 2) <= 1;
            for (int s = 0; s < tallest_; ++s) {
                fits = fits && !in_plan(ou, ov, s);
            }
            if (fits) {
                good.push_back({u, v, run.out});
            }
        }
    }
    if (good.empty()) {
        return;
    }
    const Choice c = rng_.of(good);
    hearth_u_ = c.u, hearth_v_ = c.v, hearth_out_ = c.out;
    const int ou = c.u + du(c.out), ov = c.v + dv(c.out), y = floor_at(0);
    int top = highest(ou, ov);
    for (int a = -2; a <= 2; ++a) {
        for (int b = -2; b <= 2; ++b) {
            top = std::max(top, on_lot(ou + a, ov + b) ? highest(ou + a, ov + b) : 0);
        }
    }
    for (int h = 0; h <= top + 1; ++h) {
        put(ou, h, ov, look.chimney);
    }
    if (!look.chimney_top.empty()) {
        put(ou, top + 2, ov, look.chimney_top);
    }
    put(c.u, y + 1, c.v, facing("campfire", across(c.out), "lit=true,signal_fire=false,waterlogged=false"));
    put(c.u, y + 2, c.v, air);
    for (int side = -1; side <= 1; ++side) {
        const int u = c.u + (dv(c.out) != 0 ? side : 0), v = c.v + (du(c.out) != 0 ? side : 0);
        put(u, y + 3, v, look.chimney);
        if (side != 0) {
            put(u, y + 1, v, look.chimney);
            put(u, y + 2, v, look.chimney);
        }
    }
    taken(0, c.u - du(c.out), c.v - dv(c.out)) = kKept;
}

std::vector<Builder::Cells> Builder::rooms_of(int storey) const {
    std::vector<Cells> rooms;
    std::vector<bool> seen(static_cast<std::size_t>(width_ * depth_), false);
    for (int v = 0; v < depth_; ++v) {
        for (int u = 0; u < width_; ++u) {
            const auto open = [&](int a, int b) {
                return on_lot(a, b) && is_inside(a, b, storey) && !seen[static_cast<std::size_t>(b * width_ + a)] && taken(storey, a, b) != kDivider && taken(storey, a, b) != kDoorway;
            };
            if (!open(u, v)) {
                continue;
            }
            Cells room{{u, v}};
            seen[static_cast<std::size_t>(v * width_ + u)] = true;
            for (std::size_t i = 0; i < room.size(); ++i) {
                const auto [a, b] = room[i];
                for (const Side s : all_sides) {
                    if (open(a + du(s), b + dv(s))) {
                        seen[static_cast<std::size_t>((b + dv(s)) * width_ + a + du(s))] = true;
                        room.emplace_back(a + du(s), b + dv(s));
                    }
                }
            }
            rooms.push_back(std::move(room));
        }
    }
    return rooms;
}

// Can one still walk from every free cell of a floor to every other?
bool Builder::still_joined(int storey) const {
    std::vector<bool> seen(static_cast<std::size_t>(width_ * depth_), false);
    const auto open = [&](int u, int v) { return on_lot(u, v) && is_inside(u, v, storey) && taken(storey, u, v) != kTaken && taken(storey, u, v) != kDivider; };
    int parts = 0;
    for (int v = 0; v < depth_; ++v) {
        for (int u = 0; u < width_; ++u) {
            if (!open(u, v) || seen[static_cast<std::size_t>(v * width_ + u)]) {
                continue;
            }
            if (++parts > 1) {
                return false;
            }
            Cells queue{{u, v}};
            seen[static_cast<std::size_t>(v * width_ + u)] = true;
            for (std::size_t i = 0; i < queue.size(); ++i) {
                const auto [a, b] = queue[i];
                for (const Side s : all_sides) {
                    const int p = a + du(s), q = b + dv(s);
                    if (open(p, q) && !seen[static_cast<std::size_t>(q * width_ + p)]) {
                        seen[static_cast<std::size_t>(q * width_ + p)] = true;
                        queue.emplace_back(p, q);
                    }
                }
            }
        }
    }
    return true;
}

void Builder::hang_lights(int storey, const Cells& room) {
    constexpr int kReach = 5;  // so that no corner is darker than light level 8
    const int h = floor_at(storey) + look.storey - 1;
    std::vector<bool> lit(room.size(), false);
    while (true) {
        std::size_t best = room.size();
        int most = 0;
        for (std::size_t i = 0; i < room.size(); ++i) {
            const auto [u, v] = room[i];
            if (!is_air(u, h, v) || is_air(u, h + 1, v) || world().state(get(u, h + 1, v)).contains("stairs")) {
                continue;
            }
            int gain = 0;
            for (std::size_t k = 0; k < room.size(); ++k) {
                gain += !lit[k] && std::abs(room[k].first - u) + std::abs(room[k].second - v) <= kReach ? 1 : 0;
            }
            if (gain > most) {
                most = gain, best = i;
            }
        }
        if (most == 0) {
            return;
        }
        put(room[best].first, h, room[best].second, "lantern[hanging=true]");
        for (std::size_t k = 0; k < room.size(); ++k) {
            lit[k] = lit[k] || std::abs(room[k].first - room[best].first) + std::abs(room[k].second - room[best].second) <= kReach;
        }
    }
}

void Builder::furnish(Role role) {
    int storey = 0;
    int y = 0;
    const Cells* room = nullptr;
    // Along a wall: `length` cells side by side, `deep` cells into the room. The maker gets the first cell, the side the
    // wall is on, and the direction in which the other cells follow.
    const auto by_wall = [&](int length, int deep, bool tall, auto make) {
        const std::size_t start = static_cast<std::size_t>(rng_.bits() % room->size());
        for (std::size_t n = 0; n < room->size(); ++n) {
            const auto [u, v] = (*room)[(start + n * 7) % room->size()];
            const int first = rng_.pick(0, 3);
            for (int turned = 0; turned < 4; ++turned) {
                const Side wall = static_cast<Side>((first + turned) & 3), along = static_cast<Side>((static_cast<int>(wall) + 1) & 3);
                bool fits = true;
                for (int i = 0; i < length && fits; ++i) {
                    const int bu = u + du(along) * i + du(wall), bv = v + dv(along) * i + dv(wall);
                    const bool solid = on_lot(bu, bv) && (is_wall(bu, bv, storey) || taken(storey, bu, bv) == kDivider);
                    const std::string& behind = world().state(get(bu, y + 2, bv));
                    fits = solid && !(tall && (behind.contains("glass") || behind.contains("fence") || behind.contains("air")));
                    for (int k = 0; k < deep && fits; ++k) {
                        const int cu = u + du(along) * i - du(wall) * k, cv = v + dv(along) * i - dv(wall) * k;
                        fits = on_lot(cu, cv) && is_inside(cu, cv, storey) && taken(storey, cu, cv) == kFree;
                    }
                }
                if (!fits) {
                    continue;
                }
                const auto mark = [&](unsigned char as) {
                    for (int i = 0; i < length; ++i) {
                        for (int k = 0; k < deep; ++k) {
                            taken(storey, u + du(along) * i - du(wall) * k, v + dv(along) * i - dv(wall) * k) = as;
                        }
                    }
                };
                mark(kTaken);
                if (still_joined(storey)) {
                    make(u, v, wall, along);
                    return true;
                }
                mark(kFree);
            }
        }
        return false;
    };
    const auto in_middle = [&](int wide, int deep, auto make) {
        const std::size_t start = static_cast<std::size_t>(rng_.bits() % room->size());
        for (std::size_t n = 0; n < room->size(); ++n) {
            const auto [u, v] = (*room)[(start + n) % room->size()];
            bool fits = true;
            for (int i = -1; i <= wide && fits; ++i) {
                for (int k = -1; k <= deep && fits; ++k) {
                    const bool rim = i < 0 || k < 0 || i == wide || k == deep;
                    fits = on_lot(u + i, v + k) && is_inside(u + i, v + k, storey) && (rim ? taken(storey, u + i, v + k) != kDivider && taken(storey, u + i, v + k) != kTaken : taken(storey, u + i, v + k) == kFree);
                }
            }
            if (!fits) {
                continue;
            }
            for (int i = 0; i < wide; ++i) {
                for (int k = 0; k < deep; ++k) {
                    taken(storey, u + i, v + k) = kTaken;
                }
            }
            if (still_joined(storey)) {
                make(u, v);
                return true;
            }
            for (int i = 0; i < wide; ++i) {
                for (int k = 0; k < deep; ++k) {
                    taken(storey, u + i, v + k) = kFree;
                }
            }
        }
        return false;
    };
    const std::string stairs = look.wood + "_stairs", slab = look.wood + "_slab", top_slab = slab + "[type=top]";
    const auto bed = [&] {
        by_wall(1, 2, false, [&](int u, int v, Side wall, Side) {
            put(u, y + 1, v, facing(look.cloth + "_bed", wall, "occupied=false,part=head"));
            put(u - du(wall), y + 1, v - dv(wall), facing(look.cloth + "_bed", wall, "occupied=false,part=foot"));
        });
    };
    const auto shelf = [&] {
        by_wall(2, 1, true, [&](int u, int v, Side, Side along) {
            for (int i = 0; i < 2; ++i) {
                put(u + du(along) * i, y + 1, v + dv(along) * i, "bookshelf");
                put(u + du(along) * i, y + 2, v + dv(along) * i, i == 0 ? "bookshelf" : "potted_fern");
            }
        });
    };
    const auto chest = [&] {
        by_wall(1, 1, false, [&](int u, int v, Side wall, Side) { put(u, y + 1, v, facing("chest", across(wall), "type=single,waterlogged=false")); });
    };
    const auto kitchen = [&] {
        by_wall(3, 1, false, [&](int u, int v, Side wall, Side along) {
            put(u, y + 1, v, facing("smoker", across(wall), "lit=false"));
            put(u + du(along), y + 1, v + dv(along), top_slab);
            put(u + du(along), y + 2, v + dv(along), "flower_pot");
            put(u + 2 * du(along), y + 1, v + 2 * dv(along), "water_cauldron[level=3]");
        });
    };
    const auto single = [&](const std::string& state) {
        by_wall(1, 1, false, [&](int u, int v, Side, Side) { put(u, y + 1, v, state); });
    };
    const auto facing_room = [&](const std::string& name, const std::string& rest) {
        by_wall(1, 1, false, [&](int u, int v, Side wall, Side) { put(u, y + 1, v, facing(name, across(wall), rest)); });
    };
    const auto barrels = [&] {
        by_wall(2, 1, true, [&](int u, int v, Side, Side along) {
            put(u, y + 1, v, "barrel[facing=up,open=false]");
            put(u, y + 2, v, facing("barrel", along, "open=false"));
            put(u + du(along), y + 1, v + dv(along), "barrel[facing=up,open=false]");
        });
    };
    const auto table = [&] {
        if (look.low_seats) {
            in_middle(3, 1, [&](int u, int v) {
                put(u + 1, y + 1, v, slab + "[type=bottom]");
                put(u, y + 1, v, look.cloth + "_carpet");
                put(u + 2, y + 1, v, look.cloth + "_carpet");
            });
        } else {
            in_middle(3, 1, [&](int u, int v) {
                put(u, y + 1, v, facing(stairs, Side::left, "half=bottom"));
                put(u + 1, y + 1, v, top_slab);
                put(u + 1, y + 2, v, "candle[candles=2,lit=true,waterlogged=false]");
                put(u + 2, y + 1, v, facing(stairs, Side::right, "half=bottom"));
            });
        }
    };
    const auto bench_by_wall = [&] {
        by_wall(2, 1, false, [&](int u, int v, Side wall, Side along) {
            for (int i = 0; i < 2; ++i) {
                put(u + du(along) * i, y + 1, v + dv(along) * i, look.low_seats ? look.cloth + "_carpet" : facing(stairs, wall, "half=bottom"));
            }
        });
    };
    const auto rug = [&] {
        // Carpets do not stand in anyone's way.
        for (const auto& [u, v] : *room) {
            if (taken(storey, u, v) == kFree && is_air(u, y + 1, v) && !is_air(u, y, v)) {
                int open = 0;
                for (int a = -1; a <= 1; ++a) {
                    for (int b = -1; b <= 1; ++b) {
                        open += taken(storey, u + a, v + b) == kFree && is_inside(u + a, v + b, storey) ? 1 : 0;
                    }
                }
                if (open == 9) {
                    for (int a = -1; a <= 1; ++a) {
                        for (int b = -1; b <= 1; ++b) {
                            put(u + a, y + 1, v + b, (a == 0 && b == 0 ? std::string("white") : look.cloth) + "_carpet");
                        }
                    }
                    return;
                }
            }
        }
    };

    for (storey = 0; storey < tallest_; ++storey) {
        y = floor_at(storey);
        const std::vector<Cells> rooms = rooms_of(storey);
        int number = 0;
        for (const Cells& each : rooms) {
            room = &each;
            hang_lights(storey, each);
            const int size = static_cast<int>(each.size());
            const bool first = storey == 0 && std::ranges::find(each, std::pair{door_u, door_v_ + 1}) != each.end();
            Room out{f_.y() + y + 1, {}};
            for (const auto& [u, v] : each) {
                out.cells.emplace_back(f_.x(u, v), f_.z(u, v));
            }
            built_.rooms.push_back(std::move(out));
            if (role == Role::inn && storey == 0 && first) {
                by_wall(4, 1, true, [&](int u, int v, Side, Side along) {
                    for (int i = 0; i < 4; ++i) {
                        put(u + du(along) * i, y + 1, v + dv(along) * i, "barrel[facing=up,open=false]");
                        put(u + du(along) * i, y + 2, v + dv(along) * i, i % 2 == 0 ? "decorated_pot[cracked=false,facing=north,waterlogged=false]" : "candle[candles=3,lit=true,waterlogged=false]");
                    }
                });
                kitchen();
                for (int n = 0; n < 2 + size / 18; ++n) {
                    table();
                }
                bench_by_wall();
                barrels();
            } else if (role == Role::shop && storey == 0) {
                in_middle(first ? 3 : 2, 1, [&](int u, int v) {
                    for (int i = 0; i < (first ? 3 : 2); ++i) {
                        put(u + i, y + 1, v, look.floor);
                        put(u + i, y + 2, v, i == 0 ? "decorated_pot[cracked=false,facing=north,waterlogged=false]" : i == 1 ? "cake[bites=0]" : "potted_red_tulip");
                    }
                });
                shelf();
                barrels();
                chest();
                shelf();
                barrels();
            } else if (role == Role::workshop && storey == 0) {
                facing_room("blast_furnace", "lit=false");
                single("crafting_table");
                facing_room("stonecutter", "");
                single("smithing_table");
                facing_room("loom", "");
                barrels();
                by_wall(2, 1, true, [&](int u, int v, Side, Side along) {
                    for (int i = 0; i < 2; ++i) {
                        for (int h = 1; h <= 2; ++h) {
                            put(u + du(along) * i, y + h, v + dv(along) * i, lying((look.post.starts_with("stripped_") ? "" : "stripped_") + (look.post.ends_with("_log") ? look.post : std::string("oak_log")), along));
                        }
                    }
                });
                chest();
            } else if (role == Role::hall && storey == 0) {
                if (first) {
                    // Benches face the far wall, where a table stands between lights.
                    by_wall(3, 1, false, [&](int u, int v, Side, Side along) {
                        put(u, y + 1, v, "candle[candles=4,lit=true,waterlogged=false]");
                        put(u + du(along), y + 1, v + dv(along), "chiseled_bookshelf[facing=north]");
                        put(u + 2 * du(along), y + 1, v + 2 * dv(along), "candle[candles=4,lit=true,waterlogged=false]");
                    });
                    for (int n = 0; n < size / 12; ++n) {
                        in_middle(3, 1, [&](int u, int v) {
                            for (int i = 0; i < 3; ++i) {
                                put(u + i, y + 1, v, look.low_seats ? look.cloth + "_carpet" : facing(stairs, Side::front, "half=bottom"));
                            }
                        });
                    }
                }
                bench_by_wall();
                shelf();
            } else if (first) {
                kitchen();
                table();
                barrels();
                if (size > 24) {
                    bench_by_wall();
                    shelf();
                }
                if (tallest_ == 1 && rooms.size() == 1) {
                    bed();
                    chest();
                }
            } else if (storey == 0 && tallest_ > 1) {
                shelf();
                facing_room("loom", "");
                chest();
                bench_by_wall();
            } else {
                bed();
                if (size > 14 || role == Role::inn) {
                    bed();
                }
                chest();
                if (size > 10) {
                    shelf();
                }
                if (size > 24) {
                    table();
                }
            }
            // Larger rooms get more along their walls, so that none looks empty.
            constexpr int kCellsApiece = 11, kFurnished = 14;
            for (int n = 0; n < std::min(5, (size - kFurnished) / kCellsApiece); ++n) {
                switch (rng_.pick(0, 4)) {
                    case 0: shelf(); break;
                    case 1: bench_by_wall(); break;
                    case 2: single("decorated_pot[cracked=false,facing=north,waterlogged=false]"); break;
                    case 3:
                        by_wall(1, 1, false, [&](int u, int v, Side, Side) {
                            put(u, y + 1, v, top_slab);
                            put(u, y + 2, v, "potted_azalea_bush");
                        });
                        break;
                    default: chest(); break;
                }
            }
            if (number++ == 0 || rng_.chance(0.5)) {
                rug();
            }
        }
    }
}

// ---- Outside ----

Built Builder::finish() {
    const int y = floor_at(0);
    int v = door_v_ - porch - 1;
    for (int k = 0; k < raised; ++k, --v) {
        for (int side = -1; side <= 1; ++side) {
            const int u = door_u + side;
            for (int h = 1; h <= 3; ++h) {
                put(u, raised - k + h, v, air);
            }
            put(u, raised - k, v, facing(look.base_stairs, Side::back, "half=bottom"));
            for (int h = 0; h < raised - k; ++h) {
                put(u, h, v, look.base);
            }
        }
    }
    for (; v >= 0; --v) {
        for (int side = -1; side <= 1; ++side) {
            put(door_u + side, 0, v, look.path);
            for (int h = 1; h <= 3; ++h) {
                if (!world().state(get(door_u + side, h, v)).contains("lantern")) {
                    put(door_u + side, h, v, air);
                }
            }
        }
    }
    // Steps on to the street if it lies higher or lower.
    int level = 0;
    constexpr int kFarthest = 10, kLook = 7, kApron = 3;  // the land may be levelled that far round the lot
    for (int i = 1; i <= kFarthest; ++i) {
        int ground = kLook;
        while (ground > -kLook && !carries(world(), f_.get(door_u, ground, -i))) {
            --ground;
        }
        if (std::abs(ground - level) <= 1) {
            level = ground;
            if (i >= kApron) {
                break;  // this is the street
            }
            continue;
        }
        level += ground > level ? 1 : -1;
        for (int side = -1; side <= 1; ++side) {
            for (int h = level + 1; h <= level + 3; ++h) {
                f_.put(door_u + side, h, -i, air);
            }
            f_.put(door_u + side, level, -i, look.base);
            for (int h = level - 1; h > -kLook && !carries(world(), f_.get(door_u + side, h, -i)); --h) {
                f_.put(door_u + side, h, -i, look.base);
            }
        }
    }
    built_.door_x = f_.x(door_u, door_v_);
    built_.door_y = f_.y() + y + 1;
    built_.door_z = f_.z(door_u, door_v_);
    return std::move(built_);
}

void Builder::fence(const std::string& block, int v_to) {
    for (int u = 0; u < width_; ++u) {
        if (is_yard(u, 0)) {
            put_if_air(u, 1, 0, block);
        }
    }
    for (int v = 0; v <= std::min(v_to, depth_ - 1); ++v) {
        for (const int u : {0, width_ - 1}) {
            if (is_yard(u, v)) {
                put_if_air(u, 1, v, block);
            }
        }
    }
    if (v_to >= depth_ - 1) {
        for (int u = 0; u < width_; ++u) {
            if (is_yard(u, depth_ - 1)) {
                put_if_air(u, 1, depth_ - 1, block);
            }
        }
    }
}

void Builder::plant(int u, int v, std::string_view state) {
    if (!is_yard(u, v) || !is_air(u, 1, v)) {
        return;
    }
    put(u, 0, v, "grass_block[snowy=false]");
    put(u, 1, v, state);
}

void Builder::tree(int u, int v, std::string_view log, std::string_view leaves, int height, double radius) {
    if (!is_yard(u, v) || !is_air(u, 1, v)) {
        return;
    }
    put(u, 0, v, "grass_block[snowy=false]");
    const std::string leaf = std::string(leaves) + "[persistent=true]";
    const std::uint64_t noise = rng_.bits();
    const int reach = static_cast<int>(std::ceil(radius));
    for (int a = -reach; a <= reach; ++a) {
        for (int b = -reach; b <= reach; ++b) {
            for (int h = -reach; h <= reach; ++h) {
                if (std::hypot(a, b, h * 1.3) <= radius + 0.6 * unit_at(noise, a, h, b) - 0.3 && height + h > 1) {
                    put_if_air(u + a, height + h, v + b, leaf);
                }
            }
        }
    }
    for (int h = 1; h <= height; ++h) {
        put(u, h, v, std::string(log) + "[axis=y]");
    }
}

void Builder::palm(int u, int v, int height) {
    if (!is_yard(u, v) || !is_air(u, 1, v)) {
        return;
    }
    const std::string leaf = "jungle_leaves[persistent=true]";
    for (const Side s : all_sides) {
        const Side turned = static_cast<Side>((static_cast<int>(s) + 1) & 3);
        for (int i = 1; i <= 3; ++i) {
            put_if_air(u + du(s) * i, height + (i == 3 ? -1 : 0), v + dv(s) * i, leaf);
        }
        put_if_air(u + du(s) + du(turned), height, v + dv(s) + dv(turned), leaf);
        put_if_air(u + 2 * (du(s) + du(turned)), height - 1, v + 2 * (dv(s) + dv(turned)), leaf);
    }
    put_if_air(u, height + 1, v, leaf);
    for (int h = 1; h <= height; ++h) {
        put(u, h, v, "stripped_jungle_log[axis=y]");
    }
}

void Builder::conifer(int u, int v, int height) {
    if (!is_yard(u, v) || !is_air(u, 1, v)) {
        return;
    }
    put(u, 0, v, "podzol[snowy=false]");
    for (int h = 2; h <= height + 1; ++h) {
        const double r = h > height ? 0.2 : h == height ? 1.0 : (height - h) % 2 == 0 ? 1.0 : h <= 3 && height > 4 ? 2.1 : 1.5;  // slim, so that the house shows
        for (int a = -2; a <= 2; ++a) {
            for (int b = -2; b <= 2; ++b) {
                if (std::hypot(a, b) <= r) {
                    put_if_air(u + a, h, v + b, "spruce_leaves[persistent=true]");
                }
            }
        }
    }
    for (int h = 1; h <= height; ++h) {
        put(u, h, v, "spruce_log[axis=y]");
    }
}

void Builder::upper_door(int storey, int u, int v) {
    if (!is_wall(u, v, storey) || !is_inside(u, v + 1, storey) || taken(storey, u, v + 1) == kTaken || taken(storey, u, v + 1) == kDivider) {
        return;
    }
    const int y = floor_at(storey);
    put(u, y + 1, v, facing(look.door + "_door", Side::back, "half=lower,hinge=left,open=false,powered=false"));
    put(u, y + 2, v, facing(look.door + "_door", Side::back, "half=upper,hinge=left,open=false,powered=false"));
    for (int h = 1; h <= 2; ++h) {
        put(u, y + h, v - 1, air);
        for (const int side : {-1, 1}) {
            if (world().state(get(u + side, y + h, v)).contains("glass")) {
                put(u + side, y + h, v, wall_mix(u + side, v, storey));
            }
        }
    }
    taken(storey, u, v + 1) = kKept;
}

void Builder::balcony(int storey, int u0, int u1, int v, const std::string& rail) {
    const int y = floor_at(storey);
    for (int u = u0; u <= u1; ++u) {
        for (int h = 1; h <= 3; ++h) {
            put(u, y + h, v - 1, air);
        }
        put(u, y, v - 1, look.floor);
        if ((u - u0) % 3 == 0 || u == u1) {
            put_if_air(u, y - 1, v - 1, facing(look.wood + "_stairs", Side::back, "half=top"));
        }
        put(u, y + 1, v - 2, air);
        put(u, y + 1, v - 1, air);
    }
    // One block deep, so the rail stands on its outer edge as trapdoors turned up.
    for (int u = u0; u <= u1; ++u) {
        if (on_lot(u, v - 2)) {
            put(u, y, v - 2, look.trim.slab + "[type=top]");
            put(u, y + 1, v - 2, rail);
        }
    }
    for (const int u : {u0, u1}) {
        put(u, y + 1, v - 1, rail);
    }
    upper_door(storey, (u0 + u1) / 2, v);
}

bool Builder::roof_ladder(const Mass& part) {
    const int top = floor_at(part.floors) + 1;
    for (const int side : {1, -1}) {
        const int u = side > 0 ? part.u1 + 1 : part.u0 - 1, wall = u - side;
        for (int v = part.v1 - 1; v > part.v0; --v) {
            bool fits = is_yard(u, v) && is_wall(wall, v, part.floors - 1) && is_inside(wall - side, v, part.floors - 1) && on_roof(wall - side, v, part.floors);
            for (int h = 1; h < top && fits; ++h) {
                const std::string& behind = world().state(get(wall, h, v));
                fits = (is_air(u, h, v) || world().state(get(u, h, v)).contains("slab") || world().state(get(u, h, v)).contains("potted")) && !behind.contains("glass") && !behind.contains("fence") && !behind.contains("air");
            }
            if (!fits) {
                continue;
            }
            for (int h = 1; h < top; ++h) {
                put(u, h, v, facing("ladder", side > 0 ? Side::right : Side::left, "waterlogged=false"));
            }
            for (int h = top; h <= top + 2; ++h) {
                put(u, h, v, air);
                put(wall, h, v, air);
            }
            return true;
        }
    }
    return false;
}

void Builder::pergola(int u0, int v0, int u1, int v1, int h, const std::string& leaves) {
    const std::uint64_t noise = rng_.bits();
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const bool post = (u == u0 || u == u1) && (v == v0 || v == v1);
            for (int k = 0; k < 3 && post; ++k) {
                put_if_air(u, h + k, v, look.wood + "_fence");
            }
            if (post || (u + v) % 2 == 0 || unit_at(noise, u, 0, v) < 0.6) {
                put_if_air(u, h + 3, v, leaves + "[persistent=true]");
            } else {
                put_if_air(u, h + 3, v, look.wood + "_slab[type=bottom]");
            }
        }
    }
}

void Builder::finial(const Mass& part, const std::string& block, int height) {
    const int mu = (part.u0 + part.u1) / 2, mv = (part.v0 + part.v1) / 2;
    for (const bool start : {true, false}) {
        const int u = part.ridge_u ? (start ? part.u0 - part.eaves : part.u1 + part.eaves) : mu;
        const int v = part.ridge_u ? mv : (start ? part.v0 - part.eaves : part.v1 + part.eaves);
        if (!on_lot(u, v)) {
            continue;
        }
        const int top = highest(u, v);
        if (world().state(get(u, top, v)).contains("slab")) {
            put(u, top, v, look.trim.full);
        }
        for (int h = 1; h <= height; ++h) {
            put(u, top + h, v, block);
        }
    }
}

void Builder::lamp(int u, int v, const std::string& post, int height) {
    if (!is_yard(u, v) || !is_air(u, 1, v)) {
        return;
    }
    for (int h = 1; h < height; ++h) {
        put(u, h, v, post);
    }
    put(u, height, v, "lantern[hanging=false]");
}

void Builder::woodpile(int u0, int v, int length, int height, const std::string& log) {
    for (int u = u0; u < u0 + length; ++u) {
        if (!is_yard(u, v)) {
            continue;
        }
        for (int h = 1; h <= height; ++h) {
            put_if_air(u, h, v, lying(log, Side::back));
        }
        put_if_air(u, height + 1, v, look.trim.slab + "[type=bottom]");
    }
}

void Builder::awning(int u0, int u1, int h, int v, const std::string& colour) {
    for (int u = u0; u <= u1; ++u) {
        const std::string cloth = (u - u0) % 2 == 0 ? colour : "white";
        put(u, h, v - 1, cloth + "_wool_slab[type=top]");
        put(u, h, v - 2, cloth + "_wool_slab[type=bottom]");
    }
}

void Builder::stall(int u0, int u1, int v) {
    static const std::array kGoods{"melon", "pumpkin", "hay_block[axis=y]", "honeycomb_block", "dried_kelp_block", "red_mushroom_block"};
    for (int u = u0; u <= u1; ++u) {
        if (!on_lot(u, v) || in_plan(u, v, 0) || std::abs(u - door_u) <= 1 || !is_air(u, on_deck(u, v) ? raised + 1 : 1, v)) {
            continue;
        }
        const int h = on_deck(u, v) ? raised + 1 : 1;
        put(u, h, v, (u - u0) % 3 == 2 ? "barrel[facing=up,open=false]" : rng_.of(kGoods));
    }
}

}  // namespace culture
