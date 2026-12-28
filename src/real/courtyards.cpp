// No courtyard is a cage: ground that buildings close in on every side gets a passage to the outside, two blocks wide,
// through the narrowest wing. Courts within courts lead from one to the next.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <tuple>
#include <vector>

#include "real/rooms.hpp"
#include "real/site.hpp"

namespace real::built {

namespace {

constexpr int kSmallest = 16;    // columns; less is a shaft for light
constexpr int kLarge = 8000;     // so much open ground is no courtyard
constexpr int kLongest = 45;     // of a passage
constexpr int kHeadroom = 3;
constexpr int kPastStairs = 60;  // worth this many blocks of detour not to cut a building's stairs

struct Court {
    int size = 0, x0 = 1 << 30, z0 = 1 << 30, x1 = -(1 << 30), z1 = -(1 << 30);
    bool outside = false;  // reaches the end of what this tile knows
};
struct Passage {
    int worth, x, z;  // the first column inside the wing; the second lane runs beside it, to the right
    Dir way;
    int length, from, to;
};

// Buildings with ways in of their own, and roofs on posts.
bool lets_through(const Building& b) { return b.sort == "roof" || b.sort == "train_station" || b.from >= 3; }
bool leave_alone(const Building& b) { return b.sort == "stadium" || b.sort == "grandstand"; }

class Courtyards {
public:
    Courtyards(World& world, const Tile& tile, const Field& field) : world_(world), tile_(tile), field_(field), x0_(tile.region_x * region_size - kMargin), z0_(tile.region_z * region_size - kMargin), piece_(static_cast<std::size_t>(kTileSide) * kTileSide, kWing) {}

    void open_up() {
        find_courts();
        find_water();
        std::vector<Passage> all;
        for (int z = z0_ + 1; z < z0_ + kTileSide - 1; ++z) {
            for (int x = x0_ + 1; x < x0_ + kTileSide - 1; ++x) {
                const int here = piece(x, z);
                if (here == kWing || courts_[static_cast<std::size_t>(here)].outside || courts_[static_cast<std::size_t>(here)].size < kSmallest) {
                    continue;
                }
                for (const Dir d : all_dirs) {
                    if (piece(x + dx(d), z + dz(d)) == kWing) {
                        measure(x, z, d, here, all);
                    }
                }
            }
        }
        std::ranges::sort(all, [](const Passage& a, const Passage& b) { return std::tuple(a.worth, a.x, a.z, static_cast<int>(a.way)) < std::tuple(b.worth, b.x, b.z, static_cast<int>(b.way)); });
        // The shortest first, until every court leads outside.
        std::vector<int> group(courts_.size());
        std::iota(group.begin(), group.end(), 0);
        const auto root = [&](int n) {
            while (group[static_cast<std::size_t>(n)] != n) {
                n = group[static_cast<std::size_t>(n)];
            }
            return n;
        };
        int first = -1;
        for (std::size_t n = 0; n < courts_.size(); ++n) {
            if (courts_[n].outside) {
                first = first == -1 ? static_cast<int>(n) : first;
                group[n] = first;
            }
        }
        for (const Passage& p : all) {
            const int a = root(p.from), b = root(p.to);
            if (a != b) {
                group[static_cast<std::size_t>(a == first ? b : a)] = a == first ? a : b;
                cut(p);
            }
        }
    }

private:
    static constexpr int kWing = -1, kUnseen = -2;

    std::size_t at(int x, int z) const { return static_cast<std::size_t>(z - z0_) * kTileSide + static_cast<std::size_t>(x - x0_); }
    int piece(int x, int z) const { return field_.known(x, z) ? piece_[at(x, z)] : kWing; }
    bool mine(int x, int z) const { return x >= world_.x0() && z >= world_.z0() && x < world_.x0() + region_size && z < world_.z0() + region_size; }

    void find_courts() {
        for (int z = z0_; z < z0_ + kTileSide; ++z) {
            for (int x = x0_; x < x0_ + kTileSide; ++x) {
                const int owner = field_.owner(x, z);
                if (owner == -1 || field_.street(x, z) <= 0 || lets_through(tile_.buildings[static_cast<std::size_t>(owner)])) {
                    piece_[at(x, z)] = kUnseen;
                }
            }
        }
        std::vector<std::pair<int, int>> queue;
        for (int z = z0_; z < z0_ + kTileSide; ++z) {
            for (int x = x0_; x < x0_ + kTileSide; ++x) {
                if (piece_[at(x, z)] != kUnseen) {
                    continue;
                }
                const int number = static_cast<int>(courts_.size());
                Court c;
                queue.assign(1, {x, z});
                piece_[at(x, z)] = number;
                for (std::size_t n = 0; n < queue.size(); ++n) {
                    const auto [cx, cz] = queue[n];
                    c.x0 = std::min(c.x0, cx), c.x1 = std::max(c.x1, cx), c.z0 = std::min(c.z0, cz), c.z1 = std::max(c.z1, cz);
                    for (const Dir d : all_dirs) {
                        const int nx = cx + dx(d), nz = cz + dz(d);
                        if (!field_.known(nx, nz)) {
                            c.outside = true;
                        } else if (piece_[at(nx, nz)] == kUnseen) {
                            piece_[at(nx, nz)] = number;
                            queue.emplace_back(nx, nz);
                        }
                    }
                }
                c.size = static_cast<int>(queue.size());
                c.outside = c.outside || c.size >= kLarge;
                courts_.push_back(c);
            }
        }
    }

    void find_water() {
        wet_.assign(piece_.size(), 0);
        for (const Area& a : tile_.areas) {
            if (a.kind > AreaKind::wetland || a.outline.outer.empty()) {
                continue;
            }
            const auto [left, right] = std::ranges::minmax(a.outline.outer, {}, &Metres::x);
            const auto [top, bottom] = std::ranges::minmax(a.outline.outer, {}, &Metres::z);
            for (int z = std::max(z0_, static_cast<int>(top.z) - 1); z <= std::min(z0_ + kTileSide - 1, static_cast<int>(bottom.z) + 1); ++z) {
                for (int x = std::max(x0_, static_cast<int>(left.x) - 1); x <= std::min(x0_ + kTileSide - 1, static_cast<int>(right.x) + 1); ++x) {
                    // Only the shore matters: what lies before a wing.
                    if (piece_[at(x, z)] != kWing && beside_wing(x, z) && holds(a.outline, x + 0.5, z + 0.5)) {
                        wet_[at(x, z)] = 1;
                    }
                }
            }
        }
    }
    bool beside_wing(int x, int z) const { return std::ranges::any_of(all_dirs, [&](Dir d) { return field_.known(x + dx(d), z + dz(d)) && piece(x + dx(d), z + dz(d)) == kWing; }); }
    bool wet(int x, int z) const { return wet_[at(x, z)] != 0; }

    // A passage across the region's edge needs the neighbour to know the court too, and to come to the same result. One that
    // lies on our side alone is whole whatever the neighbour does.
    bool shared(const Court& c, int x, int z) const {
        const auto near = [](int low, int high, int line) { return high - line < kMargin && line - low <= kMargin; };
        const int right = world_.x0() + region_size, below = world_.z0() + region_size;
        return (x >= world_.x0() || near(c.x0, c.x1, world_.x0())) && (x < right || near(c.x0, c.x1, right)) && (z >= world_.z0() || near(c.z0, c.z1, world_.z0())) && (z < below || near(c.z0, c.z1, below));
    }
    bool all_mine(const Court& c) const {
        constexpr int kAround = kLongest;
        return c.x0 - kAround >= world_.x0() && c.z0 - kAround >= world_.z0() && c.x1 + kAround < world_.x0() + region_size && c.z1 + kAround < world_.z0() + region_size;
    }

    void measure(int x, int z, Dir d, int from, std::vector<Passage>& all) const {
        const Dir right = turn(d, 1);
        if (piece(x + dx(right), z + dz(right)) != from || wet(x, z) || wet(x + dx(right), z + dz(right))) {
            return;
        }
        const Court& court = courts_[static_cast<std::size_t>(from)];
        const bool see_stairs = all_mine(court);
        int stairs = 0;
        for (int n = 1; n <= kLongest; ++n) {
            const int ax = x + n * dx(d), az = z + n * dz(d), bx = ax + dx(right), bz = az + dz(right);
            if (!field_.known(ax, az) || !field_.known(bx, bz) || !shared(court, ax, az) || !shared(court, bx, bz)) {
                return;
            }
            const int a = piece(ax, az), b = piece(bx, bz);
            if (a == from || b == from) {
                return;  // the same court goes on behind
            }
            if (a == b && a != kWing) {
                if (!wet(ax, az) && !wet(bx, bz) && courts_[static_cast<std::size_t>(a)].size >= kSmallest && std::abs(ground_y(tile_, x, z) - ground_y(tile_, ax, az)) <= n - 1) {
                    all.push_back({n - 1 + (stairs > 0 ? kPastStairs : 0), x + dx(d), z + dz(d), d, n - 1, from, a});
                }
                return;
            }
            for (const auto& [cx, cz] : {std::pair{ax, az}, std::pair{bx, bz}}) {
                if (const int owner = field_.owner(cx, cz); owner != -1 && leave_alone(tile_.buildings[static_cast<std::size_t>(owner)])) {
                    return;
                }
            }
            // Benches are stairs too, but only on the floor.
            for (int side = -2; side <= 3 && see_stairs; ++side) {
                const int cx = ax + side * dx(right), cz = az + side * dz(right), y = ground_y(tile_, cx, cz);
                for (int h = 2; h <= 4 && piece(cx, cz) == kWing; ++h) {
                    stairs += world_.state(world_.get(cx, y + h, cz)).contains("_stairs[") ? 1 : 0;
                }
            }
        }
    }

    void cut(const Passage& p) {
        const Dir right = turn(p.way, 1);
        const BlockId floor = world_.id("stone_bricks"), wall = world_.id("bricks"), ceiling = world_.id("smooth_stone"), lamp = world_.id("sea_lantern");
        const int start = ground_y(tile_, p.x - dx(p.way), p.z - dz(p.way)), end = ground_y(tile_, p.x + p.length * dx(p.way), p.z + p.length * dz(p.way));
        const auto level = [&](int n) { return end > start ? std::max(start, end - (p.length - std::max(n, 0))) : std::min(start, end + (p.length - std::max(n, 0))); };
        // The rooms on both sides had one floor before; each side gets doors into the passage where there is room behind them.
        std::vector<std::pair<int, int>> doors;
        for (const int side : {-1, 2}) {
            const int out = side < 0 ? -1 : 1;
            int last = -10;
            for (int n = 1; n < p.length - 1; ++n) {
                const int x = p.x + n * dx(p.way) + side * dx(right), z = p.z + n * dz(p.way) + side * dz(right), y = level(n);
                const auto room = [&](int bx, int bz) { return mine(bx, bz) && piece(bx, bz) == kWing && world_.get(bx, y, bz) != air && world_.get(bx, y + 1, bz) == air && world_.get(bx, y + 2, bz) == air; };
                if (n - last > 3 && mine(x, z) && piece(x, z) == kWing && room(x + out * dx(right), z + out * dz(right))) {
                    doors.emplace_back(n, side);
                    last = n;
                }
            }
        }
        for (int n = -1; n <= p.length; ++n) {
            // The floor climbs or falls from one end to the other, a block at a time.
            const int y = level(n);
            for (int side = -1; side <= 2; ++side) {
                const int x = p.x + n * dx(p.way) + side * dx(right), z = p.z + n * dz(p.way) + side * dz(right);
                if (!mine(x, z)) {
                    continue;
                }
                const bool wing = piece(x, z) == kWing, lane = side == 0 || side == 1;
                if (n == -1 || n == p.length || !wing) {
                    // Nothing stands or hangs before the ends.
                    const int ground = ground_y(tile_, x, z);
                    for (int h = 1; h <= kHeadroom && lane; ++h) {
                        world_.set(x, ground + h, z, air);
                    }
                    continue;
                }
                bool at_the_edge = false;
                for (const Dir d : all_dirs) {
                    at_the_edge = at_the_edge || piece(x + dx(d), z + dz(d)) != kWing;
                }
                for (int h = 1; h <= kHeadroom; ++h) {
                    if (lane) {
                        world_.set(x, y + h, z, air);
                    } else if (at_the_edge) {
                        world_.set_if_air(x, y + h, z, wall);
                    } else {
                        world_.set(x, y + h, z, wall);
                    }
                }
                if (std::ranges::find(doors, std::pair{n, side}) != doors.end()) {
                    const Dir in = side < 0 ? opposite(right) : right;
                    world_.set(x, y + 1, z, world_.id(door("spruce", in, false)));
                    world_.set(x, y + 2, z, world_.id(door("spruce", in, true)));
                }
                if (lane) {
                    world_.set(x, y, z, floor);
                    world_.set(x, y + kHeadroom + 1, z, side == 0 && n % 5 == 1 ? lamp : ceiling);
                }
            }
        }
    }

    World& world_;
    const Tile& tile_;
    const Field& field_;
    int x0_, z0_;
    std::vector<int> piece_;
    std::vector<std::uint8_t> wet_;  // water right before a wing: no passage leads into it
    std::vector<Court> courts_;
};

}  // namespace

void open_courtyards(World& world, const Tile& tile, const Field& field) { Courtyards(world, tile, field).open_up(); }

}  // namespace real::built
