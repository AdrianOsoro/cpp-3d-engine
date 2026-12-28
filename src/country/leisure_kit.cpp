#include "country/leisure_kit.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

#include "building/house.hpp"

namespace leisure {

// ---- Plot ----

Placing::Placing(const Site& site, std::string_view name, bool may_mirror) : site_(site), seed_(stream_seed(site.seed, name)) {
    const Dir front = site.front, right = turn(front, -1), back = opposite(front);
    ux_ = dx(right);
    uz_ = dz(right);
    vx_ = dx(back);
    vz_ = dz(back);
    ox_ = ux_ + vx_ > 0 ? site.x0 : site.x1;
    oz_ = uz_ + vz_ > 0 ? site.z0 : site.z1;
    const bool across = front == Dir::north || front == Dir::south;
    width_ = across ? site.width() : site.depth();
    depth_ = across ? site.depth() : site.width();
    mirrored_ = may_mirror && (seed_ & 1) != 0;
}

Plot::Plot(World& world, const Atlas& atlas, const Site& site, std::string_view name, bool may_mirror)
    : Placing(site, name, may_mirror), world_(&world), atlas_(&atlas) {
    climate_ = atlas.climate((site.x0 + site.x1) / 2.0, (site.z0 + site.z1) / 2.0);
    top_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(depth_), 0);
    cover_.assign(top_.size(), Cover::free);
}

P2 Placing::local(double at_x, double at_z) const {
    const double a = (at_x - ox_) * ux_ + (at_z - oz_) * uz_;
    return {mirrored_ ? width_ - 1 - a : a, (at_x - ox_) * vx_ + (at_z - oz_) * vz_};
}

Dir Placing::dir(Side side) const {
    const Side real = mirrored_ && du(side) != 0 ? across(side) : side;
    return turn(site_.front, static_cast<int>(real) - 2);
}

void Plot::fill(int u0, int h0, int v0, int u1, int h1, int v1, const Mix& mix) const {
    for (int v = std::min(v0, v1); v <= std::max(v0, v1); ++v) {
        for (int u = std::min(u0, u1); u <= std::max(u0, u1); ++u) {
            for (int h = std::min(h0, h1); h <= std::max(h0, h1); ++h) {
                put(u, h, v, mix);
            }
        }
    }
}

void Plot::set_top(int u, int v, int h, const Mix& surface, const Mix& below) {
    if (!inside(u, v)) {
        return;
    }
    const int old = top_[index(u, v)];
    for (int k = h + 1; k <= old; ++k) {
        put(u, k, v, air);
    }
    for (int k = std::min(old, h - 2); k < h; ++k) {
        put(u, k, v, below);
    }
    put(u, h, v, surface);
    top_[index(u, v)] = h;
}

void Plot::mark(const Rect2& r, Cover cover) {
    for (int v = r.v0; v <= r.v1; ++v) {
        for (int u = r.u0; u <= r.u1; ++u) {
            mark(u, v, cover);
        }
    }
}

bool Plot::all_free(const Rect2& r) const {
    for (int v = r.v0; v <= r.v1; ++v) {
        for (int u = r.u0; u <= r.u1; ++u) {
            if (!inside(u, v) || cover(u, v) != Cover::free) {
                return false;
            }
        }
    }
    return true;
}

std::string Plot::facing(std::string_view name, Side side, std::string_view rest) const {
    return std::format("{}[facing={}{}{}]", name, name_of(dir(side)), rest.empty() ? "" : ",", rest);
}

std::string Plot::stairs(std::string_view family, Side up, bool upside_down) const {
    return std::format("{}_stairs[facing={},half={}]", family, name_of(dir(up)), upside_down ? "top" : "bottom");
}

std::string Plot::axis(std::string_view name, bool along_u) const { return std::format("{}[axis={}]", name, (ux_ != 0) == along_u ? "x" : "z"); }

void Plot::door(int u, int h, int v, Side in, std::string_view wood, const Side* partner) const {
    const bool hinge_right = partner != nullptr && dir(*partner) == turn(dir(in), -1);
    const std::string rest = std::format("hinge={},open=false,powered=false", hinge_right ? "right" : "left");
    put(u, h, v, facing(std::string(wood) + "_door", in, "half=lower," + rest));
    put(u, h + 1, v, facing(std::string(wood) + "_door", in, "half=upper," + rest));
}

void Plot::bed(int u, int h, int v, Side head, std::string_view colour) const {
    const std::string name = std::string(colour) + "_bed";
    put(u, h, v, facing(name, head, "occupied=false,part=foot"));
    put(u + du(head), h, v + dv(head), facing(name, head, "occupied=false,part=head"));
}

void Plot::ivy(int u, int h, int v) const {
    if (get(u, h, v) != air) {
        return;
    }
    for (const Side side : all_sides) {
        const BlockId wall = get(u + du(side), h, v + dv(side));
        if (wall == air) {
            continue;
        }
        const std::string& state = world_->state(wall);
        if (!state.contains('[') && !state.contains("glass") && !state.contains("water") && !state.contains("grass") && !state.contains("wall") &&
            !state.contains("fence") && !state.contains("bars") && !state.contains("carpet") && !state.contains("cobweb")) {
            put(u, h, v, std::format("vine[{}=true]", name_of(dir(side))));
            return;
        }
    }
}

Mix soil(const Plot& plot) {
    World& w = plot.world();
    switch (plot.climate()) {
        case Climate::cold: return w.mix({{"snow_block", 9}, {"grass_block[snowy=false]", 1}, {"podzol[snowy=false]", 1}});
        case Climate::dry: return w.mix({{"sand", 5}, {"red_sand", 3}, {"coarse_dirt", 1}});
        default: return w.mix({{"grass_block[snowy=false]", 14}, {"moss_block", 1}, {"coarse_dirt", 1}});
    }
}

Mix subsoil(const Plot& plot) { return Mix(plot.id(plot.climate() == Climate::dry ? "sandstone" : "dirt")); }

// ---- Curves ----

namespace {

double bend(double a, double b, double c, double d, double t) {
    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t);
}

template <typename Point, typename Between, typename Length>
std::vector<Point> spline(const std::vector<Point>& p, bool closed, double step, Between between, Length length) {
    std::vector<Point> out;
    const int n = static_cast<int>(p.size());
    const auto at = [&](int i) { return p[static_cast<std::size_t>(closed ? (i % n + n) % n : std::clamp(i, 0, n - 1))]; };
    for (int i = 0; i < (closed ? n : n - 1); ++i) {
        const int pieces = std::max(1, static_cast<int>(std::ceil(length(at(i), at(i + 1)) / step)));
        for (int k = 0; k < pieces; ++k) {
            out.push_back(between(at(i - 1), at(i), at(i + 1), at(i + 2), static_cast<double>(k) / pieces));
        }
    }
    if (!closed) {
        out.push_back(p.back());
    }
    return out;
}

}  // namespace

std::vector<P2> curve(const std::vector<P2>& through, bool closed, double step) {
    return spline(
        through, closed, step,
        [](P2 a, P2 b, P2 c, P2 d, double t) { return P2{bend(a.u, b.u, c.u, d.u, t), bend(a.v, b.v, c.v, d.v, t)}; },
        [](P2 a, P2 b) { return std::hypot(b.u - a.u, b.v - a.v); });
}

std::vector<P3> curve(const std::vector<P3>& through, bool closed, double step) {
    return spline(
        through, closed, step,
        [](P3 a, P3 b, P3 c, P3 d, double t) {
            return P3{bend(a.u, b.u, c.u, d.u, t), bend(a.h, b.h, c.h, d.h, t), bend(a.v, b.v, c.v, d.v, t)};
        },
        [](P3 a, P3 b) { return std::hypot(b.u - a.u, b.h - a.h, b.v - a.v); });
}

// ---- Paths ----

Paving gravel_path(World& w) {
    return {w.mix({{"gravel", 5}, {"andesite", 1}}), w.mix({{"gravel", 1}, {"coarse_dirt", 1}, {"rooted_dirt", 1}}), ""};
}
Paving brick_path(World& w) {
    return {w.mix({{"bricks", 5}, {"granite", 1}}), w.mix({{"polished_andesite", 1}}), "brick_slab"};
}
Paving stone_path(World& w) {
    return {w.mix({{"stone_bricks", 4}, {"andesite", 2}, {"polished_andesite", 1}}), w.mix({{"cobblestone", 2}, {"mossy_cobblestone", 1}}), "stone_brick_slab"};
}
Paving asphalt(World& w) {
    return {w.mix({{"gray_concrete", 9}, {"cyan_terracotta", 1}}), w.mix({{"light_gray_concrete", 1}}), "gray_concrete_slab"};
}

void pave(Plot& plot, const Rect2& area, const Paving& paving) {
    for (int v = area.v0; v <= area.v1; ++v) {
        for (int u = area.u0; u <= area.u1; ++u) {
            const bool edge = u == area.u0 || u == area.u1 || v == area.v0 || v == area.v1;
            if (plot.cover(u, v) == Cover::water || plot.cover(u, v) == Cover::built) {
                continue;
            }
            // An edge never draws a line across a path that is already there.
            if (!edge || plot.cover(u, v) == Cover::free) {
                plot.put(u, plot.top(u, v), v, edge ? paving.edge : paving.middle);
            }
            plot.mark(u, v, Cover::path);
        }
    }
}

void pave_disc(Plot& plot, double cu, double cv, double radius, const Paving& paving) {
    for (int v = static_cast<int>(cv - radius) - 1; v <= cv + radius + 1; ++v) {
        for (int u = static_cast<int>(cu - radius) - 1; u <= cu + radius + 1; ++u) {
            const double away = std::hypot(u - cu, v - cv);
            if (away > radius || plot.cover(u, v) == Cover::water || plot.cover(u, v) == Cover::built) {
                continue;
            }
            const bool edge = away > radius - 1;
            if (!edge || plot.cover(u, v) == Cover::free) {
                plot.put(u, plot.top(u, v), v, edge ? paving.edge : paving.middle);
            }
            plot.mark(u, v, Cover::path);
        }
    }
}

void pave_along(Plot& plot, const std::vector<P2>& line, double half_width, const Paving& paving) {
    for (const bool edge : {true, false}) {
        const double r = edge ? half_width : half_width - 1;
        for (const P2& p : line) {
            for (int v = static_cast<int>(std::floor(p.v - r)); v <= static_cast<int>(std::ceil(p.v + r)); ++v) {
                for (int u = static_cast<int>(std::floor(p.u - r)); u <= static_cast<int>(std::ceil(p.u + r)); ++u) {
                    const Cover now = plot.cover(u, v);
                    if (std::hypot(u - p.u, v - p.v) > r || now == Cover::water || now == Cover::built || (edge && now != Cover::free)) {
                        continue;
                    }
                    plot.put(u, plot.top(u, v), v, edge ? paving.edge : paving.middle);
                    if (!edge) {
                        plot.mark(u, v, Cover::path);
                    }
                }
            }
        }
    }
    // Marked last, so that the edge of one piece does not stop the middle of the next.
    for (const P2& p : line) {
        for (int v = static_cast<int>(std::floor(p.v - half_width)); v <= static_cast<int>(std::ceil(p.v + half_width)); ++v) {
            for (int u = static_cast<int>(std::floor(p.u - half_width)); u <= static_cast<int>(std::ceil(p.u + half_width)); ++u) {
                if (std::hypot(u - p.u, v - p.v) <= half_width && plot.cover(u, v) == Cover::free) {
                    plot.mark(u, v, Cover::path);
                }
            }
        }
    }
}

bool pave_way(Plot& plot, P2 from, P2 to, double half_width, const Paving& paving) {
    const int W = plot.width(), D = plot.depth();
    const auto index = [&](int u, int v) { return static_cast<std::size_t>(v * W + u); };
    const auto blocked = [&](int u, int v) {
        const Cover c = plot.cover(u, v);
        return !plot.inside(u, v) || c == Cover::built || c == Cover::water || c == Cover::planted;
    };
    const int su = static_cast<int>(std::lround(from.u)), sv = static_cast<int>(std::lround(from.v)), gu = static_cast<int>(std::lround(to.u)), gv = static_cast<int>(std::lround(to.v));
    if (!plot.inside(su, sv) || !plot.inside(gu, gv)) {
        return false;
    }
    std::vector<int> cost(static_cast<std::size_t>(W * D), std::numeric_limits<int>::max()), back(cost.size(), -1);
    std::vector<std::vector<int>> buckets(1);
    cost[index(su, sv)] = 0;
    buckets[0].push_back(static_cast<int>(index(su, sv)));
    const int goal = static_cast<int>(index(gu, gv));
    const int room = std::max(1, static_cast<int>(half_width));
    bool found = false;
    for (std::size_t b = 0; b < buckets.size() && !found; ++b) {
        for (std::size_t i = 0; i < buckets[b].size() && !found; ++i) {
            const int at = buckets[b][i];
            if (cost[static_cast<std::size_t>(at)] != static_cast<int>(b)) {
                continue;
            }
            if (at == goal) {
                found = true;
                break;
            }
            const int u = at % W, v = at / W;
            for (const Side side : all_sides) {
                const int nu = u + du(side), nv = v + dv(side);
                if (!plot.inside(nu, nv) || (blocked(nu, nv) && static_cast<int>(index(nu, nv)) != goal) || std::abs(plot.top(nu, nv) - plot.top(u, v)) > 1) {
                    continue;
                }
                int price = plot.cover(nu, nv) == Cover::path ? 5 : 10;
                for (const Side other : all_sides) {
                    price += blocked(nu + du(other) * room, nv + dv(other) * room) ? 12 : 0;
                }
                const int total = static_cast<int>(b) + price;
                if (total < cost[index(nu, nv)]) {
                    cost[index(nu, nv)] = total;
                    back[index(nu, nv)] = at;
                    if (static_cast<std::size_t>(total) >= buckets.size()) {
                        buckets.resize(static_cast<std::size_t>(total) + 1);
                    }
                    buckets[static_cast<std::size_t>(total)].push_back(static_cast<int>(index(nu, nv)));
                }
            }
        }
    }
    if (!found) {
        return false;
    }
    std::vector<P2> cells;
    for (int at = goal; at >= 0; at = back[static_cast<std::size_t>(at)]) {
        cells.push_back({static_cast<double>(at % W), static_cast<double>(at / W)});
    }
    std::vector<P2> through;
    for (std::size_t i = 0; i < cells.size(); i += 7) {
        through.push_back(cells[i]);
    }
    if (cells.size() % 7 != 1) {
        through.push_back(cells.back());
    }
    pave_along(plot, curve(through), half_width, paving);
    pave_along(plot, cells, std::min(half_width, 1.0), paving);  // the exact way, in case the smooth one cuts a corner
    return true;
}

// ---- The drive ----

namespace {

enum class Land : std::uint8_t { open, field, road, closed };

bool any_of_names(std::string_view name, std::initializer_list<std::string_view> names) { return std::ranges::contains(names, name); }

// Reads the finished land around a site, and finds and lays a way through it.
class Drive {
public:
    Drive(Plot& plot, int u, double half_width, const Paving& paving)
        : plot_(plot), w_(plot.world()), paving_(paving), half_(half_width), start_x_(plot.x(u, 0)), start_z_(plot.z(u, 0)) {
        for (const std::string& state : w_.palette().states()) {
            lands_.push_back(land_of(state));
        }
        const Site& s = plot.site();
        const int rx = w_.x0() / region_size, rz = w_.z0() / region_size;
        for (const Site& other : sites_in(plot.atlas(), rx, rz)) {
            if (other.x0 != s.x0 || other.z0 != s.z0) {
                others_.push_back(other);
            }
        }
        x0_ = std::max(w_.x0() + 3, std::min(start_x_, static_cast<int>(s.road_x)) - kSpread);
        x1_ = std::min(w_.x0() + region_size - 4, std::max(start_x_, static_cast<int>(s.road_x)) + kSpread);
        z0_ = std::max(w_.z0() + 3, std::min(start_z_, static_cast<int>(s.road_z)) - kSpread);
        z1_ = std::min(w_.z0() + region_size - 4, std::max(start_z_, static_cast<int>(s.road_z)) + kSpread);
        for (const auto& road : plot.atlas().roads(rx, rz)) {
            for (const RoadPoint& p : road->points) {
                if (p.carried != Carried::tunnel && p.x > x0_ - 20 && p.x < x1_ + 20 && p.z > z0_ - 20 && p.z < z1_ + 20) {
                    roads_.push_back({p.x, p.z, half_width_of(road->kind)});
                }
            }
        }
        const auto cells = static_cast<std::size_t>((x1_ - x0_ + 1) * (z1_ - z0_ + 1));
        height_.resize(cells);
        land_.resize(cells);
        for (int z = z0_; z <= z1_; ++z) {
            for (int x = x0_; x <= x1_; ++x) {
                survey(x, z);
            }
        }
    }

    void build() {
        const std::vector<Step> way = find();
        if (way.empty()) {
            return;
        }
        lay(way);
    }

private:
    static constexpr int kSpread = 70;   // how far a drive may go round things
    static constexpr double kGrade = 0.5;
    struct Near {
        double x, z, half_width;
    };
    struct Step {
        double x, z, height;
    };

    static Land land_of(std::string_view state) {
        state.remove_prefix(std::string_view("minecraft:").size());
        const std::string_view name = state.substr(0, state.find('['));
        if (any_of_names(name, {"farmland", "wheat", "carrots", "potatoes", "beetroots", "oak_fence", "oak_fence_gate", "short_grass"})) {
            return Land::field;
        }
        if (any_of_names(name, {"grass_block", "moss_block", "coarse_dirt", "podzol", "snow_block", "sand", "red_sand", "smooth_sandstone", "sandstone",
                                "stone", "andesite", "tuff", "dirt", "gravel", "terracotta", "orange_terracotta", "red_sandstone",
                                "yellow_terracotta", "brown_terracotta", "white_terracotta", "cobblestone", "mossy_cobblestone"})) {
            return Land::open;
        }
        return Land::closed;
    }

    bool within(int x, int z) const { return x >= x0_ && x <= x1_ && z >= z0_ && z <= z1_; }
    std::size_t index(int x, int z) const { return static_cast<std::size_t>((z - z0_) * (x1_ - x0_ + 1) + (x - x0_)); }

    void survey(int x, int z) {
        int y = top_y - 1;
        while (y > bottom_y && (w_.get(x, y, z) == air || (land(w_.get(x, y, z)) == Land::field && land(w_.get(x, y - 1, z)) != Land::closed))) {
            --y;
        }
        height_[index(x, z)] = y;
        Land kind = land(w_.get(x, y, z));
        const Site& own = plot_.site();
        const auto in_box = [&](const Site& s, int margin) { return x >= s.x0 - margin && x <= s.x1 + margin && z >= s.z0 - margin && z <= s.z1 + margin; };
        if (in_box(own, 0)) {
            kind = Land::closed;
        }
        for (const Site& other : others_) {
            if (in_box(other, 3)) {
                kind = Land::closed;
            }
        }
        for (const Near& road : roads_) {
            if (std::hypot(x + 0.5 - road.x, z + 0.5 - road.z) < road.half_width - 1) {
                kind = Land::road;
                break;
            }
        }
        land_[index(x, z)] = kind;
    }
    Land land(BlockId id) const { return id < lands_.size() ? lands_[id] : Land::closed; }

    std::vector<Step> find() const {
        // Dijkstra's search with whole-number costs in buckets, so that ties always break the same way.
        const Site& s = plot_.site();
        const Dir out = s.front;
        int sx = start_x_ + dx(out), sz = start_z_ + dz(out);
        if (!within(sx, sz)) {
            return {};
        }
        std::vector<int> cost(height_.size(), std::numeric_limits<int>::max());
        std::vector<int> from(height_.size(), -1);
        std::vector<std::vector<int>> buckets(1);
        const int columns = x1_ - x0_ + 1;
        cost[index(sx, sz)] = 0;
        buckets[0].push_back(static_cast<int>(index(sx, sz)));
        int goal = -1;
        for (std::size_t b = 0; b < buckets.size() && goal < 0; ++b) {
            for (std::size_t i = 0; i < buckets[b].size(); ++i) {
                const int at = buckets[b][i];
                if (cost[static_cast<std::size_t>(at)] != static_cast<int>(b)) {
                    continue;
                }
                const int x = x0_ + at % columns, z = z0_ + at / columns;
                if (land_[static_cast<std::size_t>(at)] == Land::road && std::abs(height_[static_cast<std::size_t>(at)] - s.road_height) < 12) {
                    goal = at;
                    break;
                }
                for (int step_z = -1; step_z <= 1; ++step_z) {
                    for (int step_x = -1; step_x <= 1; ++step_x) {
                        const int nx = x + step_x, nz = z + step_z;
                        if ((step_x == 0 && step_z == 0) || !within(nx, nz)) {
                            continue;
                        }
                        const std::size_t n = index(nx, nz);
                        if (land_[n] == Land::closed) {
                            continue;
                        }
                        const int climb = std::abs(height_[n] - height_[static_cast<std::size_t>(at)]);
                        int price = (step_x != 0 && step_z != 0 ? 14 : 10) + 12 * climb + (land_[n] == Land::field ? 14 : 0);
                        for (const auto& [near_x, near_z] : {std::pair{3, 0}, {-3, 0}, {0, 3}, {0, -3}}) {
                            if (within(nx + near_x, nz + near_z) && land_[index(nx + near_x, nz + near_z)] == Land::closed) {
                                price += 12;
                            }
                        }
                        const int total = static_cast<int>(b) + price;
                        if (total < cost[n]) {
                            cost[n] = total;
                            from[n] = at;
                            if (static_cast<std::size_t>(total) >= buckets.size()) {
                                buckets.resize(static_cast<std::size_t>(total) + 1);
                            }
                            buckets[static_cast<std::size_t>(total)].push_back(static_cast<int>(n));
                        }
                    }
                }
            }
        }
        if (goal < 0) {
            return {};
        }
        std::vector<int> cells;
        for (int at = goal; at >= 0; at = from[static_cast<std::size_t>(at)]) {
            cells.push_back(at);
        }
        std::ranges::reverse(cells);
        std::vector<P2> through{{start_x_ + 0.0, start_z_ + 0.0}};
        for (std::size_t i = 0; i + 4 < cells.size(); i += 6) {
            through.push_back({static_cast<double>(x0_ + cells[i] % columns), static_cast<double>(z0_ + cells[i] / columns)});
        }
        through.push_back({static_cast<double>(x0_ + cells.back() % columns), static_cast<double>(z0_ + cells.back() / columns)});
        std::vector<Step> way;
        for (const P2& p : curve(through)) {
            const int x = std::clamp(static_cast<int>(std::lround(p.u)), x0_, x1_), z = std::clamp(static_cast<int>(std::lround(p.v)), z0_, z1_);
            way.push_back({p.u, p.v, static_cast<double>(height_[index(x, z)])});
        }
        return way;
    }

    void lay(std::vector<Step> way) {
        const int n = static_cast<int>(way.size());
        const auto at = [&](int i) -> Step& { return way[static_cast<std::size_t>(std::clamp(i, 0, n - 1))]; };
        // An even slope: average the land, hold both ends, then limit the grade from each end.
        std::vector<double> even(way.size());
        for (int i = 0; i < n; ++i) {
            double sum = 0;
            for (int k = -14; k <= 14; ++k) {
                sum += at(i + k).height;
            }
            even[static_cast<std::size_t>(i)] = sum / 29;
        }
        even.front() = plot_.site().ground;
        const double end = at(n - 1).height;
        even.back() = end;
        for (int i = 1; i < n; ++i) {
            double& h = even[static_cast<std::size_t>(i)];
            h = std::clamp(h, even[static_cast<std::size_t>(i - 1)] - kGrade / 2, even[static_cast<std::size_t>(i - 1)] + kGrade / 2);
        }
        even.back() = end;
        for (int i = n - 2; i >= 0; --i) {
            double& h = even[static_cast<std::size_t>(i)];
            h = std::clamp(h, even[static_cast<std::size_t>(i + 1)] - kGrade / 2, even[static_cast<std::size_t>(i + 1)] + kGrade / 2);
        }
        constexpr int kBank = 7;
        const int reach = static_cast<int>(half_) + kBank + 1;
        std::vector<double> nearest(height_.size(), 1e9);
        std::vector<double> level(height_.size(), 0);
        for (int i = 0; i < n; ++i) {
            const int cx = static_cast<int>(std::lround(at(i).x)), cz = static_cast<int>(std::lround(at(i).z));
            for (int z = cz - reach; z <= cz + reach; ++z) {
                for (int x = cx - reach; x <= cx + reach; ++x) {
                    if (!within(x, z)) {
                        continue;
                    }
                    const double away = std::hypot(x - at(i).x, z - at(i).z);
                    if (away < nearest[index(x, z)]) {
                        nearest[index(x, z)] = away;
                        level[index(x, z)] = even[static_cast<std::size_t>(i)];
                    }
                }
            }
        }
        const BlockId dirt = w_.id("dirt");
        for (int z = z0_; z <= z1_; ++z) {
            for (int x = x0_; x <= x1_; ++x) {
                const std::size_t i = index(x, z);
                const Land kind = land_[i];
                if (nearest[i] > reach || kind == Land::closed || kind == Land::road) {
                    continue;
                }
                const int old = height_[i];
                const BlockId surface = w_.get(x, old, z);
                const double off = nearest[i] - half_;
                if (off > 0) {
                    const int most = static_cast<int>(std::floor(level[i] + off)), least = static_cast<int>(std::ceil(level[i] - off));
                    const int now = std::clamp(old, std::min(least, most), std::max(least, most));
                    if (now != old) {
                        raise(x, z, old, now, land(surface) == Land::field ? w_.id("grass_block[snowy=false]") : surface, dirt);
                    } else if (off < 1.5 && kind == Land::field) {
                        raise(x, z, old, old, w_.id("grass_block[snowy=false]"), dirt);
                    }
                    continue;
                }
                const bool half = !paving_.slab.empty() && level[i] - std::floor(level[i]) >= 0.5;
                const int now = static_cast<int>(std::floor(level[i]));
                raise(x, z, old, now, dirt, dirt);
                w_.set(x, now, z, (off > -1 ? paving_.edge : paving_.middle).at(x, now, z));
                if (half) {
                    w_.set(x, now + 1, z, w_.id(paving_.slab + "[type=bottom]"));
                }
            }
        }
    }

    // Brings one column to a new height, with nothing left standing on it.
    void raise(int x, int z, int old, int now, BlockId surface, BlockId below) {
        for (int y = std::min(old, now); y < now; ++y) {
            w_.set(x, y, z, below);
        }
        if (now <= old) {
            w_.set(x, now - 1, z, below);  // so that sand never hangs over nothing
        }
        w_.set(x, now, z, surface);
        for (int y = now + 1; y <= std::max(old + 3, now + 4); ++y) {
            w_.set(x, y, z, air);
        }
    }

    Plot& plot_;
    World& w_;
    const Paving& paving_;
    double half_;
    int start_x_, start_z_;
    int x0_ = 0, x1_ = 0, z0_ = 0, z1_ = 0;
    std::vector<Land> lands_;
    std::vector<Site> others_;
    std::vector<Near> roads_;
    std::vector<int> height_;
    std::vector<Land> land_;
};

}  // namespace

void build_drive(Plot& plot, int u, double half_width, const Paving& paving) { Drive(plot, u, half_width, paving).build(); }

// ---- Plants ----

namespace {

constexpr int kCrown = 5;  // how far a tree may reach from its trunk

void leaves(const Plot& p, double cu, double ch, double cv, double r, double rh, BlockId leaf, std::uint64_t seed) {
    for (int h = static_cast<int>(ch - rh) - 1; h <= ch + rh + 1; ++h) {
        for (int v = static_cast<int>(cv - r) - 1; v <= cv + r + 1; ++v) {
            for (int u = static_cast<int>(cu - r) - 1; u <= cu + r + 1; ++u) {
                const double a = (u - cu) / r, b = (h - ch) / rh, c = (v - cv) / r;
                if (a * a + b * b + c * c < 0.8 + 0.4 * unit_at(seed, u, h, v)) {
                    p.put_if_air(u, h, v, leaf);
                }
            }
        }
    }
}

}  // namespace

Plant common_tree(Climate climate, Rng& rng) {
    const double roll = rng.unit();
    switch (climate) {
        case Climate::cold: return roll < 0.6 ? Plant::spruce : roll < 0.93 ? Plant::pine : Plant::dead;
        case Climate::dry: return roll < 0.45 ? Plant::palm : roll < 0.9 ? Plant::acacia : Plant::dead;
        default: return roll < 0.6 ? Plant::oak : roll < 0.88 ? Plant::birch : roll < 0.9 ? Plant::cherry : Plant::spruce;
    }
}

void plant(Plot& p, int u, int v, Plant kind, Rng& rng) {
    if (u < kCrown || v < kCrown || u >= p.width() - kCrown || v >= p.depth() - kCrown) {
        kind = Plant::bush;
    }
    const int h = p.top(u, v) + 1;
    p.mark(u, v, Cover::planted);
    const std::uint64_t seed = rng.bits();
    static constexpr std::array kTrees{Tree::oak, Tree::birch, Tree::spruce, Tree::pine, Tree::cypress, Tree::cherry, Tree::willow};
    switch (kind) {
        case Plant::acacia: {
            const BlockId log = p.id("acacia_log[axis=y]"), leaf = p.id("acacia_leaves[persistent=true]");
            const int tall = rng.pick(5, 7);
            const double lean_u = rng.range(-0.4, 0.4), lean_v = rng.range(-0.4, 0.4);
            double tu = u, tv = v;
            for (int k = 0; k < tall; ++k) {
                const int bu = static_cast<int>(std::lround(tu)), bv = static_cast<int>(std::lround(tv));
                p.put(bu, h + k, bv, log);
                tu += k > 1 ? lean_u : 0;
                tv += k > 1 ? lean_v : 0;
                if (static_cast<int>(std::lround(tu)) != bu || static_cast<int>(std::lround(tv)) != bv) {
                    p.put(static_cast<int>(std::lround(tu)), h + k, static_cast<int>(std::lround(tv)), log);
                }
            }
            leaves(p, tu, h + tall, tv, 3.2, 0.8, leaf, seed);
            leaves(p, tu, h + tall + 1, tv, 1.8, 0.7, leaf, seed ^ 1);
            break;
        }
        case Plant::palm: {
            const BlockId log = p.id("jungle_log[axis=y]"), leaf = p.id("jungle_leaves[persistent=true]");
            const int tall = rng.pick(6, 9);
            const double lean_u = rng.range(-0.22, 0.22), lean_v = rng.range(-0.22, 0.22);
            int bu = u, bv = v;
            for (int k = 0; k < tall; ++k) {
                const int nu = static_cast<int>(std::lround(u + lean_u * k)), nv = static_cast<int>(std::lround(v + lean_v * k));
                p.put(nu, h + k, bv, log);
                p.put(nu, h + k, nv, log);
                bu = nu;
                bv = nv;
            }
            p.put(bu, h + tall, bv, leaf);
            for (int arm = 0; arm < 8; ++arm) {
                const double angle = arm * 0.7854 + 0.2;
                for (int k = 1; k <= 3; ++k) {
                    const int lu = static_cast<int>(std::lround(bu + std::cos(angle) * k)), lv = static_cast<int>(std::lround(bv + std::sin(angle) * k));
                    p.put_if_air(lu, h + tall - (k == 3 ? 1 : 0), lv, leaf);
                }
            }
            break;
        }
        case Plant::dead: {
            const BlockId log = p.id("stripped_oak_log[axis=y]"), wood = p.id("stripped_oak_wood[axis=y]");
            const int tall = rng.pick(4, 7);
            for (int k = 0; k < tall; ++k) {
                p.put(u, h + k, v, log);
            }
            for (int k = 0; k < 3; ++k) {
                const Side side = all_sides[rng.pick(0, 3)];
                const int at = h + rng.pick(2, tall - 1);
                p.put(u + du(side), at, v + dv(side), wood);
                p.put(u + du(side), at + 1, v + dv(side), wood);
                p.put(u + 2 * du(side), at + 1, v + 2 * dv(side), wood);
            }
            break;
        }
        case Plant::bush: {
            const BlockId leaf = p.id(p.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : p.climate() == Climate::dry ? "acacia_leaves[persistent=true]"
                                      : rng.chance(0.3) ? "flowering_azalea_leaves[persistent=true]" : "oak_leaves[persistent=true]");
            p.put(u, h, v, leaf);
            for (const Side side : all_sides) {
                if (rng.chance(0.5) && p.cover(u + du(side), v + dv(side)) == Cover::free && p.top(u + du(side), v + dv(side)) == h - 1) {
                    p.put_if_air(u + du(side), h, v + dv(side), leaf);
                }
            }
            if (rng.chance(0.4)) {
                p.put_if_air(u, h + 1, v, leaf);
            }
            break;
        }
        default: {
            // Trees grow straight into the world, so near the border whatever reaches across it is taken back.
            constexpr int kReach = 10, kTall = 34;
            struct Cell {
                int x, y, z;
                BlockId was;
            };
            std::vector<Cell> beyond;
            World& w = p.world();
            const Site& s = p.site();
            const int cx = p.x(u, v), cz = p.z(u, v);
            for (int z = cz - kReach; z <= cz + kReach; ++z) {
                for (int x = cx - kReach; x <= cx + kReach; ++x) {
                    if (x < s.x0 || x > s.x1 || z < s.z0 || z > s.z1) {
                        for (int y = p.y(h) - 3; y < p.y(h) + kTall; ++y) {
                            beyond.push_back({x, y, z, w.get(x, y, z)});
                        }
                    }
                }
            }
            grow_tree(w, cx, p.y(h), cz, kTrees[static_cast<std::size_t>(kind)], Rng(seed));
            for (const Cell& cell : beyond) {
                if (w.get(cell.x, cell.y, cell.z) != cell.was) {
                    w.set(cell.x, cell.y, cell.z, cell.was);
                }
            }
        }
    }
}

void plant_rest(Plot& p, double trees, double grass, double flowers) {
    Rng rng(stream_seed(p.seed(), "plants"));
    const std::uint64_t noise = rng.bits();
    World& w = p.world();
    const std::array soil{w.id("grass_block[snowy=false]"), w.id("moss_block"), w.id("podzol[snowy=false]"), w.id("coarse_dirt")};
    const BlockId snow = w.id("snow_block"), sand = w.id("sand"), red_sand = w.id("red_sand");
    const auto near_free = [&](int u, int v, int by) { return p.all_free({u - by, v - by, u + by, v + by}); };
    for (int gv = 0; gv + 5 <= p.depth(); gv += 5) {
        for (int gu = 0; gu + 5 <= p.width(); gu += 5) {
            const int u = gu + rng.pick(0, 4), v = gv + rng.pick(0, 4);
            const double roll = rng.unit(), wood = 0.4 + 1.2 * noise2(noise ^ 1, u / 18.0, v / 18.0);
            Rng own(rng.bits());
            if (roll < trees * wood && near_free(u, v, 1) && p.get(u, p.top(u, v) + 1, v) == air && p.get(u, p.top(u, v) + 7, v) == air) {
                plant(p, u, v, common_tree(p.climate(), own), own);
            }
        }
    }
    static constexpr std::array kFlowers{"poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "pink_tulip", "red_tulip"};
    for (int v = 0; v < p.depth(); ++v) {
        for (int u = 0; u < p.width(); ++u) {
            const int h = p.top(u, v);
            if ((p.cover(u, v) != Cover::free && p.cover(u, v) != Cover::lawn) || p.get(u, h + 1, v) != air) {
                continue;
            }
            const BlockId under = p.get(u, h, v);
            const double roll = unit_at(noise, u, h, v);
            if (std::ranges::contains(soil, under)) {
                if (roll < grass) {
                    p.put(u, h + 1, v, p.climate() == Climate::cold ? "fern" : "short_grass");
                } else if (roll < grass + flowers * 2 * noise2(noise ^ 2, u / 9.0, v / 9.0)) {
                    p.put(u, h + 1, v, kFlowers[static_cast<std::size_t>(noise2(noise ^ 3, u / 13.0, v / 13.0) * 16) % kFlowers.size()]);
                } else if (roll > 0.992 && near_free(u, v, 1)) {
                    plant(p, u, v, Plant::bush, rng);
                }
            } else if (under == sand || under == red_sand) {
                if (roll < 0.03) {
                    p.put(u, h + 1, v, roll < 0.012 ? "dead_bush" : "short_dry_grass");
                } else if (roll > 0.995 && near_free(u, v, 1)) {
                    bool alone = true;
                    for (const Side side : all_sides) {
                        alone &= p.get(u + du(side), h + 1, v + dv(side)) == air && p.get(u + du(side), h + 2, v + dv(side)) == air;
                    }
                    if (alone) {
                        p.put(u, h + 1, v, "cactus[age=0]");
                        p.put(u, h + 2, v, "cactus[age=0]");
                        p.mark(Rect2{u - 1, v - 1, u + 1, v + 1}, Cover::planted);
                    }
                }
            } else if (under == snow && roll > 0.994 && near_free(u, v, 1)) {
                plant(p, u, v, Plant::bush, rng);
            }
        }
    }
}

void hedge(Plot& p, int u0, int v0, int u1, int v1, int height) {
    const std::string_view leaf = p.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : "oak_leaves[persistent=true]";
    for (int v = std::min(v0, v1); v <= std::max(v0, v1); ++v) {
        for (int u = std::min(u0, u1); u <= std::max(u0, u1); ++u) {
            for (int h = 1; h <= height; ++h) {
                p.put_if_air(u, p.top(u, v) + h, v, leaf);
            }
            p.mark(u, v, Cover::planted);
        }
    }
}

void flower_bed(Plot& p, const Rect2& area, Rng& rng) {
    static constexpr std::array kBeds{"red_tulip", "pink_tulip", "white_tulip", "orange_tulip", "allium", "cornflower", "oxeye_daisy", "azure_bluet"};
    const std::string_view a = rng.of(kBeds), b = rng.of(kBeds);
    for (int v = area.v0; v <= area.v1; ++v) {
        for (int u = area.u0; u <= area.u1; ++u) {
            p.put(u, 0, v, "grass_block[snowy=false]");
            const bool edge = u == area.u0 || u == area.u1 || v == area.v0 || v == area.v1;
            p.put(u, 1, v, edge ? a : b);
            p.mark(u, v, Cover::planted);
        }
    }
}

// ---- Things ----

void lamp(Plot& p, int u, int v, std::string_view post, int height) {
    const int h = p.top(u, v);
    for (int k = 1; k <= height; ++k) {
        p.put(u, h + k, v, post);
    }
    p.put(u, h + height + 1, v, "lantern[hanging=false]");
    p.mark(u, v, Cover::built);
}

void bench(Plot& p, int u, int v, Side faces, std::string_view wood, int length) {
    const bool along_u = dv(faces) != 0;
    const std::string name(wood);
    for (int i = 0; i < length; ++i) {
        const int at = i - length / 2, bu = u + (along_u ? at : 0), bv = v + (along_u ? 0 : at);
        p.put(bu, p.top(bu, bv) + 1, bv, p.stairs(name, across(faces)));
        p.mark(bu, bv, Cover::built);
    }
}

void picnic_table(Plot& p, int u, int v, bool along_u, std::string_view wood) {
    const std::string name(wood);
    const int h = p.top(u, v) + 1;
    for (int i = -1; i <= 1; ++i) {
        const int tu = u + (along_u ? i : 0), tv = v + (along_u ? 0 : i);
        p.put(tu, h, tv, name + "_slab[type=top]");
        for (const int side : {-1, 1}) {
            const int su = tu + (along_u ? 0 : side), sv = tv + (along_u ? side : 0);
            p.put(su, h, sv, name + "_slab[type=bottom]");
            p.mark(su, sv, Cover::built);
        }
        p.mark(tu, tv, Cover::built);
    }
}

void bin(Plot& p, int u, int v) {
    p.put(u, p.top(u, v) + 1, v, "composter[level=0]");
    p.mark(u, v, Cover::built);
}

void flag(Plot& p, int u, int v, int height, std::string_view colour, std::string_view second) {
    const int h = p.top(u, v);
    for (int k = 1; k <= height; ++k) {
        p.put(u, h + k, v, k == 1 ? "polished_andesite" : "iron_bars");
    }
    for (int i = 1; i <= 3; ++i) {
        p.put(u + i, h + height, v, std::string(colour) + "_wool");
        p.put(u + i, h + height - 1, v, std::string(i == 3 ? colour : second) + "_wool");
    }
    p.mark(u, v, Cover::built);
}

void fence_line(Plot& p, int u0, int v0, int u1, int v1, std::string_view fence) {
    for (int v = std::min(v0, v1); v <= std::max(v0, v1); ++v) {
        for (int u = std::min(u0, u1); u <= std::max(u0, u1); ++u) {
            p.put_if_air(u, p.top(u, v) + 1, v, fence);
            if (p.cover(u, v) == Cover::free) {
                p.mark(u, v, Cover::planted);
            }
        }
    }
}

void fence_round(Plot& p, const Rect2& a, std::string_view fence) {
    fence_line(p, a.u0, a.v0, a.u1, a.v0, fence);
    fence_line(p, a.u0, a.v1, a.u1, a.v1, fence);
    fence_line(p, a.u0, a.v0, a.u0, a.v1, fence);
    fence_line(p, a.u1, a.v0, a.u1, a.v1, fence);
}

std::string_view car_colour(Rng& rng) {
    static constexpr std::array kColours{"white", "light_gray", "gray", "black", "red", "blue", "cyan", "green", "orange", "yellow", "brown", "light_blue"};
    return rng.of(kColours);
}

void vehicle(Plot& p, int u, int v, Side nose, Vehicle kind, std::string_view colour) {
    const int ground = p.top(u, v);
    // i counts from the nose backwards, k across.
    const auto put = [&](int i, int k, int h, const std::string& state) {
        const int pu = u - du(nose) * i + (dv(nose) != 0 ? k : 0), pv = v - dv(nose) * i + (du(nose) != 0 ? k : 0);
        p.put(pu, ground + h, pv, state);
        p.mark(pu, pv, Cover::built);
    };
    const std::string body = std::string(colour) + "_concrete", glass = "black_stained_glass", slab = body + "_slab";
    const int front = kind == Vehicle::truck || kind == Vehicle::bus ? -5 : kind == Vehicle::car ? -2 : -3;
    const int back = kind == Vehicle::truck || kind == Vehicle::bus ? 5 : 2;
    const auto wheel_row = [&](int i) {
        return kind == Vehicle::truck || kind == Vehicle::bus ? i == -4 || i == 3 || i == 4 : i == front + 1 || i == back - 0;
    };
    for (int i = front; i <= back; ++i) {
        for (int k = -1; k <= 1; ++k) {
            const bool wheel = k != 0 && wheel_row(i);
            const bool cargo = kind == Vehicle::truck && i > -3;
            put(i, k, 1, wheel ? "black_concrete" : i == front ? p.facing("smooth_quartz_stairs", across(nose), "half=top") : cargo ? "gray_concrete" : body);
        }
    }
    const auto row = [&](int i, int h, const std::string& side, const std::string& middle) {
        put(i, -1, h, side);
        put(i, 0, h, middle);
        put(i, 1, h, side);
    };
    switch (kind) {
        case Vehicle::car:
            row(-2, 2, "air", "air");
            row(-1, 2, p.stairs(body, across(nose)), p.stairs(body, across(nose)));
            row(0, 2, glass, glass);
            row(1, 2, glass, glass);
            row(2, 2, p.stairs(body, nose), p.stairs(body, nose));
            row(0, 3, slab + "[type=bottom]", slab + "[type=bottom]");
            row(1, 3, slab + "[type=bottom]", slab + "[type=bottom]");
            break;
        case Vehicle::pickup:
            row(-3, 2, slab + "[type=bottom]", slab + "[type=bottom]");
            row(-2, 2, glass, glass);
            row(-1, 2, glass, body);
            row(0, 2, slab + "[type=bottom]", "air");
            row(1, 2, slab + "[type=bottom]", "barrel[facing=up]");
            row(2, 2, slab + "[type=bottom]", slab + "[type=bottom]");
            row(-2, 3, slab + "[type=bottom]", slab + "[type=bottom]");
            row(-1, 3, slab + "[type=bottom]", slab + "[type=bottom]");
            break;
        case Vehicle::van:
            row(-3, 2, p.stairs(body, across(nose)), p.stairs(body, across(nose)));
            for (int i = -2; i <= 2; ++i) {
                row(i, 2, i < 1 ? glass : body, i == -2 ? glass : body);
                row(i, 3, "smooth_quartz_slab[type=bottom]", "smooth_quartz_slab[type=bottom]");
            }
            break;
        case Vehicle::truck:
            for (int i = -5; i <= -4; ++i) {
                row(i, 2, glass, i == -5 ? glass : body);
                row(i, 3, body, body);
            }
            for (int i = -2; i <= 5; ++i) {
                for (int h = 2; h <= 4; ++h) {
                    row(i, h, h == 3 ? body : "white_concrete", "white_concrete");
                }
            }
            break;
        case Vehicle::bus:
            for (int i = -5; i <= 5; ++i) {
                row(i, 2, i % 3 == 0 && i != -5 ? body : glass, i == -5 || i == 5 ? glass : "air");
                row(i, 3, body, body);
            }
            break;
    }
}

void car_park(Plot& p, const Rect2& area, double full, Rng& rng, bool rows_along_u) {
    const Mix ground = p.world().mix({{"gray_concrete", 7}, {"cyan_terracotta", 1}});
    p.fill(area.u0, 0, area.v0, area.u1, 0, area.v1, ground);
    p.mark(area, Cover::path);
    const int length = rows_along_u ? area.width() : area.depth(), width = rows_along_u ? area.depth() : area.width();
    const auto cell = [&](int along, int over) { return rows_along_u ? std::pair{area.u0 + along, area.v0 + over} : std::pair{area.u0 + over, area.v0 + along}; };
    // Rows of bays 6 deep, with 5 blocks to drive between them.
    std::vector<std::pair<int, bool>> rows;  // where a row starts, and whether noses point to the low side
    for (int over = 0; over + 6 <= width; over += rows.size() % 2 == 1 ? 11 : 6) {
        rows.emplace_back(over, rows.size() % 2 == 0);
    }
    for (const auto& [over, low] : rows) {
        for (int along = 1; along + 4 <= length - 1; along += 4) {
            for (int k = 0; k < 6; ++k) {
                const auto [lu, lv] = cell(along, over + k);
                p.put(lu, 0, lv, "white_concrete");
                if (along + 8 > length - 1) {
                    const auto [eu, ev] = cell(along + 4, over + k);
                    p.put(eu, 0, ev, "white_concrete");
                }
            }
            const double roll = rng.unit();
            const Vehicle kind = roll < 0.72 ? Vehicle::car : roll < 0.88 ? Vehicle::van : Vehicle::pickup;
            const std::string_view colour = car_colour(rng);
            if (!rng.chance(full)) {
                continue;
            }
            const auto [cu, cv] = cell(along + 2, over + (low ? (kind == Vehicle::car ? 2 : 3) : (kind == Vehicle::car ? 3 : 2)));
            vehicle(p, cu, cv, rows_along_u ? (low ? Side::front : Side::back) : (low ? Side::left : Side::right), kind, colour);
        }
    }
}

void kiosk(Plot& p, int u, int v, Side faces, std::string_view colour, std::string_view second, Rng& rng) {
    const int g = p.top(u, v);
    static constexpr std::array kGoods{"cake[bites=0]", "potted_red_tulip", "melon", "pumpkin", "brown_mushroom_block", "honeycomb_block", "hay_block[axis=y]"};
    const auto at = [&](int k, int out) {  // k across, out towards the customers
        return std::pair{u + du(faces) * out + (dv(faces) != 0 ? k : 0), v + dv(faces) * out + (du(faces) != 0 ? k : 0)};
    };
    for (int out = -2; out <= 2; ++out) {
        for (int k = -2; k <= 2; ++k) {
            const auto [pu, pv] = at(k, out);
            p.mark(pu, pv, Cover::built);
            p.put(pu, g, pv, "smooth_stone");
            const std::string_view stripe = (k & 1) == 0 ? colour : second;
            const bool eaves = std::abs(k) == 2 || std::abs(out) == 2;
            if (out == 2) {
                p.put(pu, g + 4, pv, p.stairs(std::string(stripe) + "_wool", across(faces)));
            } else {
                p.put(pu, g + 4, pv, std::string(stripe) + (eaves ? "_wool_slab[type=bottom]" : "_wool"));
            }
            if (std::abs(k) == 2 && std::abs(out) == 2) {
                for (int h = 1; h <= 3; ++h) {
                    p.put(pu, g + h, pv, "birch_fence");
                }
            } else if (out == 2) {
                continue;
            } else if (out == 1) {
                p.put(pu, g + 1, pv, p.facing("barrel", faces, "open=false"));
                if (std::abs(k) != 2 && rng.chance(0.5)) {
                    p.put(pu, g + 2, pv, rng.of(kGoods));
                }
            } else if (eaves) {
                for (int h = 1; h <= 3; ++h) {
                    p.put(pu, g + h, pv, h == 1 ? std::string(colour) + "_terracotta" : "white_terracotta");
                }
            } else if (out == -1) {
                p.put(pu, g + 1, pv, k == 0 ? p.facing("smoker", faces, "lit=false") : k == 1 ? p.facing("barrel", faces, "open=false") : std::string("water_cauldron[level=3]"));
            }
        }
    }
    p.put(u, g + 3, v, "lantern[hanging=true]");
}

void parasol(Plot& p, int u, int v, std::string_view colour) {
    const int g = p.top(u, v);
    for (int h = 1; h <= 2; ++h) {
        p.put(u, g + h, v, "birch_fence");
    }
    p.put(u, g + 3, v, std::format("{}_wool", colour));
    for (const Side side : all_sides) {
        p.put_if_air(u + du(side), g + 3, v + dv(side), std::format("{}_wool_slab[type=bottom]", colour));
        const int su = u + du(side), sv = v + dv(side);
        if (du(side) != 0) {
            p.put_if_air(su, g + 1, sv, "birch_slab[type=top]");
        }
        p.mark(su, sv, Cover::built);
    }
    p.mark(u, v, Cover::built);
}

void campfire_ring(Plot& p, int u, int v, Rng& rng, bool lit) {
    const int g = p.top(u, v);
    const Mix ash = p.world().mix({{"coarse_dirt", 2}, {"gravel", 1}, {"podzol[snowy=false]", 1}});
    for (int b = -3; b <= 3; ++b) {
        for (int a = -3; a <= 3; ++a) {
            if (std::hypot(a, b) < 3.6 && p.cover(u + a, v + b) != Cover::built) {
                p.put(u + a, g, v + b, ash);
                p.mark(u + a, v + b, Cover::path);
            }
        }
    }
    p.put(u, g, v, "stone_bricks");
    p.put(u, g + 1, v, p.facing("campfire", Side::front, lit ? "lit=true,signal_fire=false,waterlogged=false" : "lit=false,signal_fire=false,waterlogged=false"));
    for (const Side side : all_sides) {
        p.put(u + du(side), g + 1, v + dv(side), "cobblestone_slab[type=bottom]");
        if (rng.chance(0.85)) {
            const bool along_u = dv(side) != 0;
            for (int i = 0; i < 2; ++i) {
                p.put(u + 3 * du(side) + (along_u ? i : 0), g + 1, v + 3 * dv(side) + (along_u ? 0 : i), p.axis("stripped_spruce_log", along_u));
            }
        }
    }
    p.mark(Rect2{u - 1, v - 1, u + 1, v + 1}, Cover::built);
}

void washing_line(Plot& p, int u, int v, int length, bool along_u, Rng& rng) {
    const int g = p.top(u, v);
    static constexpr std::array kClothes{"white", "light_blue", "red", "yellow", "pink", "lime"};
    for (int i = 0; i < length; ++i) {
        const int pu = u + (along_u ? i : 0), pv = v + (along_u ? 0 : i);
        const bool post = i == 0 || i == length - 1;
        for (int h = 1; h <= 3; ++h) {
            if (post) {
                p.put(pu, g + h, pv, "spruce_fence");
            }
        }
        if (!post) {
            p.put(pu, g + 3, pv, "spruce_fence");
            if (rng.chance(0.7)) {
                p.put(pu, g + 2, pv, p.facing(std::string(rng.of(kClothes)) + "_wall_banner", along_u ? Side::front : Side::left) );
            }
        }
        p.mark(pu, pv, Cover::built);
    }
}

void beam(const Plot& p, P3 a, P3 b, const Mix& what) {
    const int steps = std::max(1, static_cast<int>(std::ceil(2 * std::max({std::abs(b.u - a.u), std::abs(b.h - a.h), std::abs(b.v - a.v)}))));
    for (int i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        p.put(static_cast<int>(std::lround(lerp(a.u, b.u, t))), static_cast<int>(std::lround(lerp(a.h, b.h, t))), static_cast<int>(std::lround(lerp(a.v, b.v, t))), what);
    }
}

// ---- Buildings ----

Skin make_skin(World& w, std::string_view name) {
    const Mix cobble = w.mix({{"cobblestone", 4}, {"stone", 1}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    const Mix bricks = w.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"andesite", 1}});
    const Mix slate = w.mix({{"deepslate_tiles", 7}, {"cracked_deepslate_tiles", 1}});
    if (name == "chalet") {
        return {w.mix({{"spruce_planks", 4}, {"stripped_spruce_wood[axis=y]", 1}}), cobble, "spruce_log[axis=y]", "dark_oak", "dark_oak", w.mix({{"dark_oak_planks", 1}}), "spruce_planks", "spruce"};
    }
    if (name == "brick") {
        return {w.mix({{"bricks", 6}, {"granite", 1}}), bricks, "polished_andesite", "stone_brick", "deepslate_tile", slate, "polished_andesite", "dark_oak"};
    }
    if (name == "white") {
        return {w.mix({{"white_terracotta", 3}, {"calcite", 2}}), bricks, "stripped_birch_log[axis=y]", "birch", "brick", w.mix({{"bricks", 5}, {"granite", 1}}), "birch_planks", "birch"};
    }
    if (name == "sandstone") {
        return {w.mix({{"smooth_sandstone", 3}, {"sandstone", 2}, {"cut_sandstone", 1}}), w.mix({{"cut_sandstone", 1}}), "chiseled_sandstone", "smooth_sandstone", "red_sandstone",
                w.mix({{"smooth_red_sandstone", 1}}), "smooth_sandstone", "acacia"};
    }
    if (name == "barn") {
        return {w.mix({{"red_terracotta", 4}, {"mangrove_planks", 3}}), cobble, "stripped_birch_log[axis=y]", "birch", "spruce", w.mix({{"spruce_planks", 1}}), "spruce_planks", "birch"};
    }
    if (name == "dark") {
        return {w.mix({{"dark_oak_planks", 3}, {"spruce_planks", 1}, {"gray_terracotta", 1}}), cobble, "stripped_dark_oak_log[axis=y]", "spruce", "deepslate_tile", slate, "dark_oak_planks", "dark_oak", "gray_stained_glass_pane"};
    }
    if (name == "modern") {
        return {w.mix({{"white_concrete", 1}}), w.mix({{"light_gray_concrete", 1}}), "light_gray_concrete", "smooth_quartz", "smooth_quartz", w.mix({{"light_gray_concrete", 1}}), "polished_andesite", "birch", "light_blue_stained_glass_pane"};
    }
    return {bricks, cobble, "polished_andesite", "stone_brick", "deepslate_tile", slate, "polished_andesite", "spruce"};
}

void build_hall(Plot& p, const Hall& hall, const Skin& skin) {
    const Rect2& r = hall.walls;
    const int H = hall.height;
    const std::string trim_slab = skin.trim + "_slab[type=top]", roof_slab = skin.roof + "_slab[type=bottom]";
    p.mark(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, Cover::built);
    p.clear(r.u0 - 1, 1, r.v0 - 1, r.u1 + 1, H + 2, r.v1 + 1);
    p.fill(r.u0, 0, r.v0, r.u1, 0, r.v1, skin.floor);
    for (int h = 1; h <= H; ++h) {
        const Mix& wall = h == 1 ? skin.plinth : skin.wall;
        p.fill(r.u0, h, r.v0, r.u1, h, r.v0, wall);
        p.fill(r.u0, h, r.v1, r.u1, h, r.v1, wall);
        p.fill(r.u0, h, r.v0, r.u0, h, r.v1, wall);
        p.fill(r.u1, h, r.v0, r.u1, h, r.v1, wall);
    }
    // Each wall in turn: i counts along it from its low corner, and `out` away from it.
    for (const Side side : all_sides) {
        const bool along_u = dv(side) != 0;
        const int length = along_u ? r.width() : r.depth();
        const auto put = [&](int i, int out, int h, const auto& what) {
            const int u = along_u ? r.u0 + i : (side == Side::right ? r.u1 : r.u0) + du(side) * out;
            const int v = along_u ? (side == Side::back ? r.v1 : r.v0) + dv(side) * out : r.v0 + i;
            p.put(u, h, v, what);
        };
        const int bays = std::max(1, static_cast<int>(std::lround(static_cast<double>(length - 1) / hall.bay)));
        std::vector<int> posts;
        for (int b = 0; b <= bays; ++b) {
            posts.push_back(static_cast<int>(std::lround(static_cast<double>(b) * (length - 1) / bays)));
        }
        const auto opened = [&](int i) {
            return std::ranges::any_of(hall.openings, [&](const Opening& o) { return o.side == side && i >= o.at - 1 && i <= o.at + o.wide; });
        };
        for (const int i : posts) {
            for (int h = 1; h < H; ++h) {
                put(i, 0, h, std::string_view(skin.post));
                if (!opened(i)) {
                    if (h == H - 1) {
                        put(i, 1, h, p.stairs(skin.trim, across(side)));
                    } else {
                        put(i, 1, h, h == 1 ? skin.plinth : Mix(p.id(skin.post)));
                    }
                }
            }
        }
        for (std::size_t b = 0; hall.windows && b + 1 < posts.size(); ++b) {
            const int from = posts[b] + 1, to = posts[b + 1] - 1, space = to - from + 1;
            if (space < 1) {
                continue;
            }
            const int wide = space >= 4 ? space - 2 : space >= 3 ? 1 : space, left = from + (space - wide) / 2;
            bool blocked = false;
            for (int i = from; i <= to; ++i) {
                blocked |= opened(i);
            }
            if (blocked) {
                continue;
            }
            for (int i = left; i < left + wide; ++i) {
                for (int h = 2; h <= H - 2; ++h) {
                    put(i, 0, h, std::string_view(skin.glass));
                }
                put(i, 1, 1, trim_slab);
                put(i, 1, H - 1, p.stairs(skin.trim, across(side), true));
            }
        }
        if (hall.cap != Cap::gable) {
            for (int i = -1; i <= length; ++i) {
                put(i, 1, H, p.stairs(skin.trim, across(side), true));
            }
        }
        for (const Opening& o : hall.openings) {
            if (o.side != side) {
                continue;
            }
            for (int i = o.at; i < o.at + o.wide; ++i) {
                for (int h = 1; h <= (o.wide > 2 ? 3 : 2); ++h) {
                    put(i, 0, h, air);
                }
                put(i, 0, 0, std::string_view(skin.floor));
                put(i, 1, 0, std::string_view(skin.floor));
                for (int h = 1; h <= 3; ++h) {
                    put(i, 1, h, air);
                }
                if (o.wide <= 2) {
                    const int u = along_u ? r.u0 + i : side == Side::right ? r.u1 : r.u0;
                    const int v = along_u ? (side == Side::back ? r.v1 : r.v0) : r.v0 + i;
                    const Side partner = i == o.at ? (along_u ? Side::right : Side::back) : (along_u ? Side::left : Side::front);
                    p.door(u, 1, v, across(side), skin.wood, o.wide == 2 ? &partner : nullptr);
                    put(i, 1, 4 <= H ? 4 : 3, skin.trim + "_slab[type=bottom]");
                }
            }
            if (o.wide <= 2) {
                put(o.at - 1, 1, 3, p.facing("wall_torch", side));
                put(o.at + o.wide, 1, 3, p.facing("wall_torch", side));
            }
        }
    }
    // The roof.
    const int rise = hall.steep ? 2 : 1;
    if (hall.cap == Cap::flat) {
        p.fill(r.u0, H + 1, r.v0, r.u1, H + 1, r.v1, skin.roof_fill);
        for (int v = r.v0 - 1; v <= r.v1 + 1; ++v) {
            for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                if (u < r.u0 || u > r.u1 || v < r.v0 || v > r.v1) {
                    p.put(u, H + 1, v, skin.trim + "_slab[type=bottom]");
                } else if (u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1) {
                    p.put(u, H + 2, v, skin.trim + "_slab[type=bottom]");
                }
            }
        }
    } else {
        for (int v = r.v0 - 1; v <= r.v1 + 1; ++v) {
            for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                const int in_u = std::min(u - r.u0 + 1, r.u1 + 1 - u), in_v = std::min(v - r.v0 + 1, r.v1 + 1 - v);
                const bool by_v = hall.cap == Cap::gable ? hall.ridge_along_u : in_v <= in_u;
                const int t = hall.cap == Cap::gable ? (hall.ridge_along_u ? in_v : in_u) : std::min(in_u, in_v);
                const bool low = by_v ? v - r.v0 + 1 == t : u - r.u0 + 1 == t;
                const bool ridge = by_v ? v - r.v0 + 1 == r.v1 + 1 - v : u - r.u0 + 1 == r.u1 + 1 - u;
                const Side up = by_v ? (low ? Side::back : Side::front) : (low ? Side::right : Side::left);
                const int h = H + t * rise + (hall.cap == Cap::hip ? 1 : 0);
                const bool end = hall.cap == Cap::gable && (hall.ridge_along_u ? in_u : in_v) == 0;
                const std::string& family = end ? skin.trim : skin.roof;
                p.put(u, h, v, ridge ? family + "_slab[type=bottom]" : p.stairs(family, up));
                if (rise == 2 && t > 0) {
                    p.put(u, h - 1, v, end ? Mix(p.id(skin.trim + "_slab[type=double]")) : skin.roof_fill);
                }
                const bool gable_wall = hall.cap == Cap::gable && (hall.ridge_along_u ? u == r.u0 || u == r.u1 : v == r.v0 || v == r.v1);
                if (gable_wall && t > 0) {
                    for (int k = H + 1; k < h; ++k) {
                        const int middle = hall.ridge_along_u ? std::abs(2 * v - r.v0 - r.v1) : std::abs(2 * u - r.u0 - r.u1);
                        const int span = hall.ridge_along_u ? r.depth() : r.width();
                        p.put(u, k, v, k > H + 1 && k < H + 5 && middle <= 2 && h - k > 1 && span > 8 ? Mix(p.id(skin.glass)) : skin.wall);
                    }
                }
            }
        }
    }
    // Beams across the room carry its lamps.
    if (hall.ceiling_lights) {
        const bool along_u = hall.ridge_along_u;
        const int length = along_u ? r.width() : r.depth();
        for (int i = hall.bay; i < length - 2; i += hall.bay) {
            for (int k = 1; k < (along_u ? r.depth() : r.width()) - 1; ++k) {
                p.put(along_u ? r.u0 + i : r.u0 + k, H, along_u ? r.v0 + k : r.v0 + i, trim_slab);
            }
            const int span = along_u ? r.depth() : r.width();
            for (const int k : span > 14 ? std::vector{span / 4, span / 2, span - 1 - span / 4} : std::vector{span / 2}) {
                p.put(along_u ? r.u0 + i : r.u0 + k, H - 1, along_u ? r.v0 + k : r.v0 + i, "lantern[hanging=true]");
            }
        }
    }
}

void build_lodge(Plot& p, const Rect2& lot, Side front, const Style& style, Rng& rng) {
    const int xa = p.x(lot.u0, lot.v0), xb = p.x(lot.u1, lot.v1), za = p.z(lot.u0, lot.v0), zb = p.z(lot.u1, lot.v1);
    Lot place{};
    place.x0 = std::min(xa, xb);
    place.x1 = std::max(xa, xb);
    place.z0 = std::min(za, zb);
    place.z1 = std::max(za, zb);
    place.y = p.y(p.top(lot.mid_u(), lot.mid_v()));
    place.front = p.dir(front);
    place.district = District::crafts;
    build_house(p.world(), place, style, Rng(rng.bits()));
    p.mark(Rect2{lot.u0 - 1, lot.v0 - 1, lot.u1 + 1, lot.v1 + 1}, Cover::built);
}

Style lodge_style(World& w, std::string_view name, int low, int high) {
    const Skin skin = make_skin(w, name);
    Style s;
    s.trade = name == "brick" || name == "modern" ? Trade::mansion : Trade::townhouse;
    Materials& m = s.materials;
    m.base = name == "chalet" ? skin.plinth : skin.wall;
    m.wall = skin.wall;
    m.base_stairs = name == "sandstone" ? "sandstone_stairs" : "cobblestone_stairs";
    m.base_slab = name == "sandstone" ? "sandstone_slab" : "cobblestone_slab";
    m.base_wall = name == "sandstone" ? "sandstone_wall" : "cobblestone_wall";
    m.post = name == "chalet" ? "spruce_log" : name == "white" ? "stripped_birch_log" : name == "dark" ? "stripped_dark_oak_log" : name == "barn" ? "stripped_birch_log" : skin.post;
    m.trim_stairs = skin.trim + "_stairs";
    m.trim_slab = skin.trim + "_slab";
    m.planks = skin.wood + "_planks";
    m.wood = skin.wood;
    m.roof = skin.roof_fill;
    m.roof_stairs = skin.roof + "_stairs";
    m.roof_slab = skin.roof + "_slab";
    m.roof_trim_stairs = skin.trim + "_stairs";
    m.roof_trim_slab = skin.trim + "_slab";
    m.glass = skin.glass;
    s.min_floors = low;
    s.max_floors = high;
    s.timber = name == "chalet";
    s.balconies = name == "chalet" ? 0.5 : 0.15;
    s.flowers = 0.7;
    return s;
}

void round_tower(Plot& p, int u, int v, double radius, int from_h, int to_h, const Mix& wall) {
    const int r = static_cast<int>(radius) + 1;
    for (int b = -r; b <= r; ++b) {
        for (int a = -r; a <= r; ++a) {
            const double d = std::hypot(a, b);
            if (d > radius + 0.2) {
                continue;
            }
            for (int h = from_h; h <= to_h; ++h) {
                p.put(u + a, h, v + b, d > radius - 0.9 ? wall : Mix(air));
            }
            if (from_h <= 1) {
                p.mark(u + a, v + b, Cover::built);
            }
        }
    }
}

void spire(Plot& p, int u, int v, double radius, int h, int height, const Mix& first, const Mix& second) {
    const int r = static_cast<int>(radius) + 1;
    for (int k = 0; k <= height; ++k) {
        // A slight curve makes the point slender.
        const double t = static_cast<double>(k) / height, here = radius * (1 - t) * (1 - 0.25 * t) + 0.2;
        for (int b = -r; b <= r; ++b) {
            for (int a = -r; a <= r; ++a) {
                const double d = std::hypot(a, b);
                if (d <= here && d > here - 2.1) {
                    const int slice = static_cast<int>((std::atan2(b, a) + 3.2) / 6.2832 * 12);
                    p.put(u + a, h + k, v + b, slice % 2 == 0 ? first : second);
                }
            }
        }
    }
}

void egg(const Plot& p, P3 m, double ru, double rh, double rv, const Mix& what) {
    for (int v = static_cast<int>(m.v - rv) - 1; v <= m.v + rv + 1; ++v) {
        for (int u = static_cast<int>(m.u - ru) - 1; u <= m.u + ru + 1; ++u) {
            for (int h = static_cast<int>(m.h - rh) - 1; h <= m.h + rh + 1; ++h) {
                if (std::hypot((u - m.u) / ru, (h - m.h) / rh, (v - m.v) / rv) <= 1) {
                    p.put(u, h, v, what);
                }
            }
        }
    }
}

void queue_lanes(Plot& p, const Rect2& a, std::string_view rail) {
    const int g = p.top(a.mid_u(), a.mid_v());
    p.fill(a.u0, g, a.v0, a.u1, g, a.v1, "smooth_stone");
    p.mark(a, Cover::path);
    for (int v = a.v0; v <= a.v1; v += 2) {
        const bool gap_right = (v - a.v0) % 4 == 2;
        for (int u = a.u0; u <= a.u1; ++u) {
            if (v != a.v0 && (gap_right ? u == a.u1 - 1 : u == a.u0 + 1)) {
                continue;
            }
            if (v == a.v0 && u == a.u0 + 1) {
                continue;
            }
            p.put(u, g + 1, v, rail);
            p.mark(u, v, Cover::built);
        }
        for (const int u : {a.u0, a.u1}) {
            if (v + 1 <= a.v1) {
                p.put(u, g + 1, v + 1, rail);
                p.mark(u, v + 1, Cover::built);
            }
        }
    }
}

int drop_loose(Plot& p, const Rect2& area, int from_h, int to_h) {
    const int wide = area.width(), deep = area.depth(), tall = to_h - from_h + 1;
    std::vector<unsigned char> held(static_cast<std::size_t>(wide * deep * tall));
    const auto index = [&](int u, int h, int v) { return static_cast<std::size_t>(((v - area.v0) * wide + (u - area.u0)) * tall + (h - from_h)); };
    std::vector<Vec3> queue;
    for (int v = area.v0; v <= area.v1; ++v) {
        for (int u = area.u0; u <= area.u1; ++u) {
            if (p.get(u, from_h, v) != air) {
                held[index(u, from_h, v)] = 1;
                queue.push_back({u, from_h, v});
            }
        }
    }
    static constexpr std::array<Vec3, 6> kSides{Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    while (!queue.empty()) {
        const Vec3 at = queue.back();
        queue.pop_back();
        for (const Vec3& s : kSides) {
            const int u = at.x + s.x, h = at.y + s.y, v = at.z + s.z;
            if (area.contains(u, v) && h >= from_h && h <= to_h && held[index(u, h, v)] == 0 && p.get(u, h, v) != air) {
                held[index(u, h, v)] = 1;
                queue.push_back({u, h, v});
            }
        }
    }
    int dropped = 0;
    for (int v = area.v0; v <= area.v1; ++v) {
        for (int u = area.u0; u <= area.u1; ++u) {
            for (int h = from_h; h <= to_h; ++h) {
                if (held[index(u, h, v)] == 0 && p.get(u, h, v) != air) {
                    p.put(u, h, v, air);
                    ++dropped;
                }
            }
        }
    }
    return dropped;
}

}  // namespace leisure
