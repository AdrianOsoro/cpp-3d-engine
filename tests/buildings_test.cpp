// Real buildings on made-up tiles: walls closed at any angle, doors one can reach, rooms with light, stairs one can walk,
// the same building from both sides of a border, the true height, and nothing that changes by itself.
#include "real/whole_tile.hpp"
#include "real/buildings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <memory>
#include <numbers>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "check.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "life/network.hpp"
#include "life/real_roads.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"
#include "real/survey.hpp"
#include "real/lines.hpp"
#include "real/region.hpp"
#include "real/shape.hpp"
#include "real/span.hpp"

namespace {

constexpr float kLand = 10;
constexpr int kGround = real::kSea + 10;

struct Site {
    double x, z, angle;  // the middle of the front, and how far it is turned
};
struct Cube {
    int x, y, z;
};

real::Line turned(const Site& s, const std::vector<std::pair<double, double>>& points) {
    const double c = std::cos(s.angle * std::numbers::pi / 180), n = std::sin(s.angle * std::numbers::pi / 180);
    real::Line line;
    for (const auto& [u, v] : points) {
        line.push_back({s.x + u * c - v * n, s.z + u * n + v * c});
    }
    return line;
}

// Bare land with a street 7 blocks before the front, which looks to -v.
real::Tile street_at(const Site& s, int region_x = 0) {
    real::Tile tile;
    tile.region_x = region_x;
    tile.land.assign(static_cast<std::size_t>(real::kTileSide) * real::kTileSide, kLand);
    real::Way way;
    way.id = 5;
    way.kind = real::WayKind::secondary;
    way.points = turned(s, {{-90, -12}, {90, -12}});
    way.width = 10;
    way.name = "Test Street";
    tile.ways.push_back(way);
    return tile;
}

real::Building& add(real::Tile& tile, std::int64_t id, real::Line outer, float height, std::string sort) {
    real::Building b;
    b.id = id;
    b.outline.outer = std::move(outer);
    b.height = height;
    b.height_measured = true;
    b.sort = std::move(sort);
    tile.buildings.push_back(std::move(b));
    return tile.buildings.back();
}

World built(const real::Tile& tile) {
    const real::Span span = real::span_of(tile);
    World world(tile.region_x, tile.region_z, span.bottom, span.top);
    const BlockId ground = world.id("smooth_stone");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int y = real::ground_y(tile, x, z);
            world.set(x, y, z, ground);
            world.set(x, y - 1, z, ground);
        }
    }
    real::build_buildings(world, tile);
    settle_plants(world);
    connect_blocks(world);
    return world;
}

// What a body, light and a ladder make of each kind of block.
struct Kinds {
    std::vector<std::uint8_t> open, clear, glow, climb;
    explicit Kinds(const World& world) {
        for (const std::string& full : world.palette().states()) {
            const std::string_view s = std::string_view(full).substr(std::string_view("minecraft:").size());
            const auto any = [&](std::initializer_list<std::string_view> words) { return std::ranges::any_of(words, [&](std::string_view w) { return s.contains(w); }); };
            const bool passes = s == "air" || any({"_door[", "carpet", "torch", "_sign", "banner", "button", "pressure_plate", "ladder", "rail[", "short_grass", "fern"});
            climb.push_back(s.starts_with("ladder"));
            open.push_back(passes);
            clear.push_back(passes || any({"glass", "slab", "stairs", "fence", "iron_bars", "chain", "lantern", "trapdoor", "wall[", "pot", "bed[", "chest", "lectern", "brewing", "bell", "leaves", "candle", "hopper", "anvil", "grindstone", "stonecutter", "campfire", "rod", "head", "skull"}));
            glow.push_back(any({"lantern", "froglight", "glowstone", "shroomlight"}) ? 15 : any({"torch", "end_rod"}) ? 14 : 0);
        }
    }
    static bool is(const std::vector<std::uint8_t>& list, BlockId id) { return id < list.size() && list[id] != 0; }
};

// All that lies round one building.
class Box {
public:
    using Marks = std::vector<std::uint8_t>;

    Box(const World& world, const real::built::Shape& s, int high)
        : world_(world), kinds_(world), x0_(s.x0 - kMargin), z0_(s.z0 - kMargin), w_(s.w + 2 * kMargin), d_(s.d + 2 * kMargin), h_(high + 8) {}

    bool in(const Cube& p) const { return p.x >= x0_ && p.x < x0_ + w_ && p.z >= z0_ && p.z < z0_ + d_ && p.y >= y0_ && p.y < y0_ + h_ && world_.inside(p.x, p.y, p.z); }
    std::size_t at(const Cube& p) const {
        return (static_cast<std::size_t>(p.y - y0_) * static_cast<std::size_t>(d_) + static_cast<std::size_t>(p.z - z0_)) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(p.x - x0_);
    }
    bool open(int x, int y, int z) const { return Kinds::is(kinds_.open, world_.get(x, y, z)); }
    bool ladder(int x, int y, int z) const { return Kinds::is(kinds_.climb, world_.get(x, y, z)); }
    bool stands(int x, int y, int z) const { return open(x, y, z) && open(x, y + 1, z) && (!open(x, y - 1, z) || ladder(x, y, z)); }

    // Where plain air reaches from the sky.
    Marks wind() const {
        return flood({x0_, y0_ + h_ - 1, z0_}, [&](const Cube& p, const auto& go) {
            for (const Cube& q : beside(p)) {
                if (in(q) && world_.get(q.x, q.y, q.z) == air) {
                    go(q);
                }
            }
        });
    }
    // Where a person comes who starts on the street.
    Marks walk(int x, int z) const {
        CHECK(stands(x, kGround + 1, z));
        return flood({x, kGround + 1, z}, [&](const Cube& p, const auto& go) {
            for (const Dir d : all_dirs) {
                for (int up = 1; up >= -2; --up) {
                    const Cube q{p.x + dx(d), p.y + up, p.z + dz(d)};
                    const bool head = up == 1 ? open(p.x, p.y + 2, p.z) : up == 0 || open(q.x, p.y + 1, q.z);
                    if (in(q) && head && stands(q.x, q.y, q.z)) {
                        go(q);
                    }
                }
            }
            for (const int up : {1, -1}) {
                const Cube q{p.x, p.y + up, p.z};
                if (in(q) && open(q.x, q.y, q.z) && (ladder(p.x, p.y, p.z) || ladder(q.x, q.y, q.z))) {
                    go(q);
                }
            }
        });
    }
    Marks light() const {
        Marks level(size(), 0);
        std::deque<Cube> queue;
        for (int y = y0_; y < y0_ + h_; ++y) {
            for (int z = z0_; z < z0_ + d_; ++z) {
                for (int x = x0_; x < x0_ + w_; ++x) {
                    if (const BlockId id = world_.get(x, y, z); in({x, y, z}) && Kinds::is(kinds_.glow, id)) {
                        level[at({x, y, z})] = kinds_.glow[id];
                        queue.push_back({x, y, z});
                    }
                }
            }
        }
        while (!queue.empty()) {
            const Cube p = queue.front();
            queue.pop_front();
            const int here = level[at(p)];
            for (const Cube& q : beside(p)) {
                if (in(q) && Kinds::is(kinds_.clear, world_.get(q.x, q.y, q.z)) && level[at(q)] + 1 < here) {
                    level[at(q)] = static_cast<std::uint8_t>(here - 1);
                    queue.push_back(q);
                }
            }
        }
        return level;
    }

private:
    static constexpr int kMargin = 14;
    std::size_t size() const { return static_cast<std::size_t>(w_) * static_cast<std::size_t>(d_) * static_cast<std::size_t>(h_); }
    static std::array<Cube, 6> beside(const Cube& p) {
        return {{{p.x + 1, p.y, p.z}, {p.x - 1, p.y, p.z}, {p.x, p.y + 1, p.z}, {p.x, p.y - 1, p.z}, {p.x, p.y, p.z + 1}, {p.x, p.y, p.z - 1}}};
    }
    template <typename Spread>
    Marks flood(const Cube& start, const Spread& spread) const {
        Marks seen(size(), 0);
        std::deque<Cube> queue{start};
        seen[at(start)] = 1;
        while (!queue.empty()) {
            const Cube p = queue.front();
            queue.pop_front();
            spread(p, [&](const Cube& q) {
                if (seen[at(q)] == 0) {
                    seen[at(q)] = 1;
                    queue.push_back(q);
                }
            });
        }
        return seen;
    }

    const World& world_;
    Kinds kinds_;
    int x0_, z0_, y0_ = kGround - 1, w_, d_, h_;
};

int problems = 0;
void expect(bool good, std::string_view what, std::string_view where, double angle, long seen, long wanted) {
    if (!good) {
        ++problems;
        std::println("{} at {} degrees: {} ({} of {})", where, angle, what, seen, wanted);
    }
}

void check_building(const World& world, const real::Building& b, const Site& site, std::string_view what, long passage = 0) {
    const real::built::Shape s = real::built::shape_of(b.outline);
    const int high = static_cast<int>(std::lround(b.height));
    const Box box(world, s, high);
    const real::Metres start = turned(site, {{0, -5}}).front();
    const Box::Marks wind = box.wind(), light = box.light(), walk = box.walk(static_cast<int>(std::floor(start.x)), static_cast<int>(std::floor(start.z)));
    int highest = 0;
    long drafts = 0, rooms = 0, reached = 0, dark = 0;
    std::vector<long> all(static_cast<std::size_t>(high) + 16, 0), come = all;
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            if (!s.inner(x, z)) {
                continue;
            }
            int roof = world.top() - 1;
            while (roof > kGround && world.get(x, roof, z) == air) {
                --roof;
            }
            highest = std::max(highest, roof - kGround);
            for (int y = kGround + 1; y < std::min(roof, kGround + high - 1); ++y) {
                const std::size_t here = box.at({x, y, z}), h = static_cast<std::size_t>(y - kGround);
                drafts += wind[here];
                if (box.stands(x, y, z)) {
                    ++rooms, ++all[h];
                    if (walk[here] != 0) {
                        ++reached, ++come[h];
                        dark += light[here] == 0 ? 1 : 0;
                    }
                }
            }
        }
    }
    expect(drafts <= passage, "the wind blows in", what, site.angle, drafts, 0);
    expect(rooms > 0 && reached * 100 >= rooms * 85, "places one can reach", what, site.angle, reached, rooms);
    expect(dark == 0, "dark places", what, site.angle, dark, reached);
    for (std::size_t h = 0; h < all.size(); ++h) {
        if (all[h] * 100 > s.area * 47L) {  // less is a room for machines or the top of furniture
            expect(come[h] * 10 >= all[h] * 8, "a storey one can walk, at " + std::to_string(h), what, site.angle, come[h], all[h]);
        }
    }
    constexpr int kOnTop = 4;  // chimneys, rooms for machines
    expect(highest >= high - 1 && highest <= high + kOnTop, "height", what, site.angle, highest, high);
}

void at_angle(double angle) {
    const Site site{256, 200, angle};
    {
        real::Tile tile = street_at(site);
        add(tile, 1001, turned(site, {{-22, 0}, {22, 0}, {22, 34}, {-22, 34}}), 14, "office");
        check_building(built(tile), tile.buildings[0], site, "office block");
        add(tile, 1002, turned(site, {{-13, 6}, {13, 6}, {13, 28}, {-13, 28}}), 74, "office");
        check_building(built(tile), tile.buildings[1], site, "tower on its podium");
    }
    {
        real::Tile tile = street_at(site);
        constexpr int kHouses = 5, kWide = 7;
        for (int n = 0; n < kHouses; ++n) {
            const double u = (n - 2.5) * kWide;
            add(tile, 2001 + n, turned(site, {{u, 0}, {u + 7, 0}, {u + 7, 12}, {u + 4, 12}, {u + 4, 19}, {u, 19}}), 8.6F, "terrace");
        }
        check_building(built(tile), tile.buildings[2], site, "terrace");
    }
    {
        real::Tile tile = street_at(site);
        add(tile, 3001, turned(site, {{-8, 0}, {8, 0}, {8, 13}, {2, 13}, {2, 17}, {-8, 17}}), 5.6F, "house").roof = real::RoofKind::hipped;
        check_building(built(tile), tile.buildings[0], site, "house");
    }
    {
        real::Tile tile = street_at(site);
        add(tile, 4001, turned(site, {{-24, 0}, {24, 0}, {24, 44}, {-24, 44}}), 19, "apartments").outline.holes.push_back(turned(site, {{-10, 14}, {-10, 30}, {10, 30}, {10, 14}}));
        check_building(built(tile), tile.buildings[0], site, "flats round a courtyard", 2 * 3 * 24);  // two lanes three high lead through a wing 14 deep, slantwise at some angles
    }
}

// On a hill, with the street only four blocks before the doors: wherever one walks past, two blocks stay free side by side.
void footpaths(double angle) {
    const Site site{256, 200, angle};
    real::Tile tile = street_at(site);
    tile.ways[0].points = turned(site, {{-90, -9}, {90, -9}});
    const double c = std::cos(angle * std::numbers::pi / 180), n = std::sin(angle * std::numbers::pi / 180);
    for (int z = 0; z < real::kTileSide; ++z) {
        for (int x = 0; x < real::kTileSide; ++x) {
            const double u = (x - real::kMargin - site.x) * c + (z - real::kMargin - site.z) * n;
            constexpr double kSlope = 0.09;
            tile.land[static_cast<std::size_t>(z) * real::kTileSide + static_cast<std::size_t>(x)] = kLand + static_cast<float>(std::clamp(u, -60.0, 60.0) * kSlope);
        }
    }
    static constexpr std::array kSorts{"retail", "office", "terrace"};
    for (int k = 0; k < 3; ++k) {
        const double u = -45 + k * 30;
        add(tile, 6001 + k, turned(site, {{u, 0}, {u + 29, 0}, {u + 29, 20}, {u, 20}}), 11, kSorts[static_cast<std::size_t>(k)]);
    }
    const World world = built(tile);
    const Kinds kinds(world);
    long narrow = 0, looked = 0;
    for (double u = -44; u <= 43; u += 0.5) {
        double run = 0, widest = 0;
        for (double v = -0.25; v > -4; v -= 0.25) {
            const real::Metres at = turned(site, {{u, v}}).front();
            const int x = static_cast<int>(std::floor(at.x)), z = static_cast<int>(std::floor(at.z)), y = real::ground_y(tile, x, z);
            const bool free = Kinds::is(kinds.open, world.get(x, y + 1, z)) && Kinds::is(kinds.open, world.get(x, y + 2, z));
            run = free ? run + 0.25 : 0;
            widest = std::max(widest, run);
        }
        ++looked;
        narrow += widest < 2 ? 1 : 0;
    }
    expect(narrow == 0, "a footpath without two free blocks", "shops on a hill", angle, narrow, looked);
}

// Two regions build a tower, a shop and long flats on their border; each tile also has a house the other does not know.
void borders() {
    const Site site{512, 200, 28};
    const auto side = [&](int region) {
        real::Tile tile = street_at(site, region);
        add(tile, 1001, turned(site, {{-30, 0}, {14, 0}, {14, 30}, {-30, 30}}), 60, "office");
        add(tile, 1002, turned(site, {{14, 0}, {34, 0}, {34, 24}, {14, 24}}), 15, "retail");
        add(tile, 1003, turned(site, {{-70, 40}, {70, 40}, {70, 60}, {-70, 60}}), 24, "apartments");
        const double x = region == 0 ? 400 : 624;
        add(tile, 1010 + region, {{x, 150}, {x + 10, 150}, {x + 10, 160}, {x, 160}}, 9, "house");
        return tile;
    };
    const real::Tile west = side(0), east = side(1);
    const World a = built(west), b = built(east);
    long compared = 0, different = 0;
    for (std::size_t n = 0; n < 3; ++n) {
        const real::built::Shape s = real::built::shape_of(west.buildings[n].outline);
        const int high = static_cast<int>(west.buildings[n].height);
        // How much of each height is solid on either side of the border: floors, roofs and rooms must meet.
        for (int y = kGround; y < kGround + high + 3; ++y) {
            long left = 0, right = 0, all = 0;
            for (int z = s.z0; z < s.z0 + s.d; ++z) {
                if (s.deep(511, z) >= 3 && s.deep(512, z) >= 3) {
                    ++all;
                    left += a.get(511, y, z) != air ? 1 : 0;
                    right += b.get(512, y, z) != air ? 1 : 0;
                }
            }
            if (all > 5) {
                ++compared;
                different += std::abs(left - right) * 2 > all ? 1 : 0;
            }
        }
    }
    expect(compared > 50 && different == 0, "heights that do not meet", "border", site.angle, different, compared);
}

// One building does not change because another stands far away.
void same_again() {
    const Site site{256, 200, 28};
    const auto print_of = [&](bool more) {
        real::Tile tile = street_at(site);
        const real::Line outline = turned(site, {{-22, 0}, {22, 0}, {22, 34}, {-22, 34}});
        add(tile, 1001, outline, 40, "office");
        if (more) {
            add(tile, 77, {{20, 400}, {40, 400}, {40, 420}, {20, 420}}, 12, "house");
        }
        const World world = built(tile);
        std::uint64_t sum = 1469598103934665603ULL;
        const real::built::Shape s = real::built::shape_of({outline, {}});
        constexpr int kAround = 9;
        for (int y = kGround; y < kGround + 60; ++y) {
            for (int z = s.z0 - kAround; z < s.z0 + s.d + kAround; ++z) {
                for (int x = s.x0 - kAround; x < s.x0 + s.w + kAround; ++x) {
                    for (const char c : world.palette().states()[world.get(x, y, z)]) {
                        sum = (sum ^ static_cast<std::uint8_t>(c)) * 1099511628211ULL;
                    }
                }
            }
        }
        return sum;
    };
    const std::uint64_t alone = print_of(false);
    CHECK(alone == print_of(false));
    CHECK(alone == print_of(true));
}

// Fences, sheds and yards on the true map: where two regions meet, no more breaks off than anywhere else inside them.
void yards_meet(const std::filesystem::path& tiles) {
    struct Pair {
        int x, z;
        bool east;  // the neighbour lies to the east, or else to the south
    };
    for (const Pair& p : {Pair{-10, -9, true}, Pair{-9, -9, false}}) {
        const int nx = p.x + (p.east ? 1 : 0), nz = p.z + (p.east ? 0 : 1);
        if (!real::has_tile(tiles, p.x, p.z) || !real::has_tile(tiles, nx, nz)) {
            continue;
        }
        const real::Tile first = real::load_whole_tile(tiles, p.x, p.z), second = real::load_whole_tile(tiles, nx, nz);
        const World a = built(first), b = built(second);
        // What stands one and two blocks over the ground at `across` from the border's line and `along` it.
        const auto stands = [&](int across, int along, bool fences) {
            const World& w = across < region_size ? a : b;
            const real::Tile& tile = across < region_size ? first : second;
            const int x = p.x * region_size + (p.east ? across : along), z = p.z * region_size + (p.east ? along : across), y = real::ground_y(tile, x, z);
            const std::string_view one = w.state(w.get(x, y + 1, z)), two = w.state(w.get(x, y + 2, z));
            return fences ? one.contains("_fence[") || one.contains("_wall[") || one.contains("iron_bars") : one != "minecraft:air" && two != "minecraft:air";
        };
        for (const bool fences : {true, false}) {
            // Things in one column that nothing within a block goes on from in the next, both ways.
            const auto broken = [&](int across) {
                int count = 0;
                for (int along = 2; along < region_size - 2; ++along) {
                    for (const int side : {0, 1}) {
                        const int here = across + side, next = across + 1 - side, behind = here + (side == 0 ? -1 : 1);
                        const bool comes = stands(here, along, fences) && (stands(behind, along, fences) || stands(behind, along - 1, fences) || stands(behind, along + 1, fences)) && !stands(here, along - 1, fences) && !stands(here, along + 1, fences);
                        count += comes && !stands(next, along, false) && !stands(next, along - 1, false) && !stands(next, along + 1, false) && !stands(next, along, true) && !stands(next, along - 1, true) && !stands(next, along + 1, true) ? 1 : 0;
                    }
                }
                return count;
            };
            int most = 0;
            for (int across = 20; across < 2 * region_size - 20; across += 11) {
                most = std::abs(across - region_size) > 20 ? std::max(most, broken(across)) : most;
            }
            const int edge = broken(region_size - 1);
            std::println("border of {},{}: {} {} broken off, at most {} inside", p.x, p.z, edge, fences ? "fences" : "things", most);
            expect(edge <= most + 1, fences ? "fences that break off" : "things that break off", "the true border", 0, edge, most);
        }
        // A shed is three by three with a door: none may be cut in two.
        int cut = 0, sheds = 0;
        for (int along = 1; along < region_size - 1; ++along) {
            for (const int across : {region_size - 3, region_size - 2, region_size - 1, region_size, region_size + 1, region_size + 2}) {
                const auto roof = [&](int c, int l) {
                    const World& w = c < region_size ? a : b;
                    const int x = p.x * region_size + (p.east ? c : l), z = p.z * region_size + (p.east ? l : c), y = real::ground_y(c < region_size ? first : second, x, z);
                    for (int h = 2; h <= 4; ++h) {
                        if (w.state(w.get(x, y + h, z)).contains("concrete_slab[type=bottom")) {
                            return true;
                        }
                    }
                    return false;
                };
                const World& w = across < region_size ? a : b;
                const int x = p.x * region_size + (p.east ? across : along), z = p.z * region_size + (p.east ? along : across), y = real::ground_y(across < region_size ? first : second, x, z);
                const bool middle = w.get(x, y, z) != air && w.state(w.get(x, y, z)).contains("smooth_stone") && w.get(x, y + 1, z) == air && w.get(x, y + 2, z) == air && w.state(w.get(x, y + 3, z)).contains("concrete_slab[type=bottom");
                // Verandas have such a floor and roof too, but no door of a shed beside every place on them.
                int doors = 0, walls = 0;
                for (const Dir d : all_dirs) {
                    const int c = across + (p.east ? dx(d) : dz(d)), l = along + (p.east ? dz(d) : dx(d));
                    const World& beside = c < region_size ? a : b;
                    const std::string_view s = beside.state(beside.get(x + dx(d), y + 1, z + dz(d)));
                    doors += s.contains("spruce_door") ? 1 : 0;
                    walls += l >= 0 && s != "minecraft:air" ? 1 : 0;
                }
                if (!middle || doors != 1 || walls < 3) {
                    continue;
                }
                ++sheds;
                for (int c = -1; c <= 1; ++c) {
                    for (int l = -1; l <= 1; ++l) {
                        cut += roof(across + c, along + l) ? 0 : 1;
                    }
                }
            }
        }
        std::println("border of {},{}: {} sheds on it", p.x, p.z, sheds);
        expect(cut == 0, "sheds cut in two", "the true border", 0, cut, sheds * 9L);
    }
}

// Four wings round a court, by themselves and across a border: one can walk out without opening a door.
void courts_open() {
    for (const double angle : {0.0, 28.0, 62.0}) {
        for (const double middle : {256.0, 506.0}) {
            const Site site{middle, 200, angle};
            const auto side = [&](int region) {
                real::Tile tile = street_at(site, region);
                add(tile, 1001, turned(site, {{-22, 0}, {22, 0}, {22, 10}, {-22, 10}}), 9, "school");
                add(tile, 1002, turned(site, {{-22, 34}, {22, 34}, {22, 42}, {-22, 42}}), 9, "school");
                add(tile, 1003, turned(site, {{-22, 10}, {-12, 10}, {-12, 34}, {-22, 34}}), 9, "school");
                add(tile, 1004, turned(site, {{12, 10}, {22, 10}, {22, 34}, {12, 34}}), 9, "school");
                // Raised parts on top, as the map draws large blocks: the court stays closed under them.
                for (std::size_t n = 0; n < 4 && angle > 50; ++n) {
                    real::Building part = tile.buildings[tile.buildings.size() - 4];
                    part.id += 100;
                    part.from = 9;
                    part.height = 16;
                    tile.buildings.push_back(part);
                }
                return tile;
            };
            const World a = built(side(0)), b = built(side(1));
            const auto free = [&](int x, int z) {
                const World& w = x < region_size ? a : b;
                const auto passes = [&](int y) {
                    const std::string_view s = w.state(w.get(x, y, z));
                    return w.get(x, y, z) == air || s.contains("grass") || s.contains("fern") || s.contains("sign");
                };
                return passes(kGround + 1) && passes(kGround + 2);
            };
            const real::Metres start = turned(site, {{0, 22}}).front(), street = turned(site, {{0, -8}}).front();
            std::vector<char> seen(static_cast<std::size_t>(region_size) * 2 * region_size, 0);
            std::deque<std::pair<int, int>> queue{{static_cast<int>(start.x), static_cast<int>(start.z)}};
            bool out = false;
            while (!queue.empty() && !out) {
                const auto [x, z] = queue.front();
                queue.pop_front();
                out = std::hypot(x - street.x, z - street.z) < 3;
                for (const Dir d : all_dirs) {
                    const int nx = x + dx(d), nz = z + dz(d);
                    if (nx < 1 || nz < 1 || nx >= 2 * region_size - 1 || nz >= region_size - 1 || !free(nx, nz)) {
                        continue;
                    }
                    if (char& been = seen[static_cast<std::size_t>(nz) * 2 * region_size + static_cast<std::size_t>(nx)]; been == 0) {
                        been = 1;
                        queue.emplace_back(nx, nz);
                    }
                }
            }
            expect(out, "a court without a way out", "court", angle, static_cast<long>(middle), 0);
        }
    }
}

// A building never takes away water that it does not stand in: a pond in a court, and a lake right behind a wing.
void water_stays() {
    for (const double angle : {0.0, 28.0}) {
        const Site site{256, 200, angle};
        real::Tile tile = street_at(site);
        add(tile, 1001, turned(site, {{-22, 0}, {22, 0}, {22, 10}, {-22, 10}}), 9, "school");
        add(tile, 1002, turned(site, {{-22, 34}, {22, 34}, {22, 40}, {-22, 40}}), 9, "school");
        add(tile, 1003, turned(site, {{-22, 10}, {-12, 10}, {-12, 34}, {-22, 34}}), 9, "school");
        add(tile, 1004, turned(site, {{12, 10}, {22, 10}, {22, 34}, {12, 34}}), 9, "school");
        const real::Span span = real::span_of(tile);
        World world(0, 0, span.bottom, span.top);
        const BlockId water = world.id("water[level=0]");
        world.box(0, kGround - 5, 0, region_size - 1, kGround, region_size - 1, world.mix({{"stone", 1.0}}));
        std::vector<std::tuple<int, int, int>> wet;
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const bool built_on = std::ranges::any_of(tile.buildings, [&](const real::Building& b) { return real::built::shape_of(b.outline).cell(x, z) != real::built::Cell::outside; });
                const double v = -(x + 0.5 - site.x) * std::sin(angle * std::numbers::pi / 180) + (z + 0.5 - site.z) * std::cos(angle * std::numbers::pi / 180);
                if (!built_on && v > 12) {
                    for (const int y : {kGround - 1, kGround, kGround + 1, kGround + 2}) {
                        world.set(x, y, z, water);
                        wet.emplace_back(x, y, z);
                    }
                }
            }
        }
        real::build_buildings(world, tile);
        const auto lost = std::ranges::count_if(wet, [&](const auto& at) { return world.get(std::get<0>(at), std::get<1>(at), std::get<2>(at)) == air; });
        expect(lost == 0, "water taken away", "a school by a lake", angle, lost, static_cast<long>(wet.size()));
    }
}

// A track along a station's wall and one through its hall, and a tram close by a row of shops: what runs there, 3 wide and
// 4 high, meets nothing.
void trains_pass() {
    for (const double angle : {0.0, 28.0}) {
        const Site site{256, 200, angle};
        real::Tile tile = street_at(site);
        add(tile, 1001, turned(site, {{-40, 0}, {40, 0}, {40, 30}, {-40, 30}}), 8, "train_station");
        for (const double v : {15.0, 30.5}) {
            real::Way track;
            track.id = 50 + static_cast<std::int64_t>(v);
            track.kind = real::WayKind::train;
            track.points = turned(site, {{-90, v}, {90, v}});
            track.width = 3;
            tile.ways.push_back(track);
        }
        for (int n = 0; n < 5; ++n) {
            const double left = -40 + 12.0 * n;
            add(tile, 1010 + n, turned(site, {{left, 60}, {left + 12, 60}, {left + 12, 76}, {left, 76}}), 7, "retail");
        }
        real::Way tram;
        tram.id = 90;
        tram.kind = real::WayKind::tram;
        tram.points = turned(site, {{-90, 58}, {90, 58}});
        tram.width = 3;
        tile.ways.push_back(tram);
        const World world = built(tile);
        long stands = 0, looked = 0;
        for (const double v : {15.0, 30.5, 58.0}) {
            for (double u = -60; u <= 60; u += 0.5) {
                for (double side = -1.5; side <= 1.5; side += 0.5) {
                    const real::Metres at = turned(site, {{u, v + side}}).front();
                    for (int h = 2; h <= 5; ++h, ++looked) {
                        stands += world.get(static_cast<int>(std::floor(at.x)), kGround + h, static_cast<int>(std::floor(at.z))) != air ? 1 : 0;
                    }
                }
            }
        }
        expect(stands == 0, "something in a train's way", "a station", angle, stands, looked);
    }
}

// Behind a row of houses that touch, with a row of garages at the back, every garden can be walked out of: no fence shuts one in.
void yards_have_a_gate() {
    for (const double angle : {0.0, 28.0}) {
        const Site site{256, 200, angle};
        real::Tile tile = street_at(site);
        for (int n = 0; n < 6; ++n) {
            const double left = -24 + 8.0 * n;
            add(tile, 1001 + n, turned(site, {{left, 0}, {left + 8, 0}, {left + 8, 12}, {left, 12}}), 6, "residential");
            add(tile, 1101 + n, turned(site, {{left, 32}, {left + 8, 32}, {left + 8, 38}, {left, 38}}), 3.5, "yes");
        }
        // One end is a wall of building; the other lets people out to the street.
        add(tile, 1201, turned(site, {{-32, 0}, {-24, 0}, {-24, 38}, {-32, 38}}), 6, "residential");
        const World world = built(tile);
        // From the street, a step up or down at a time; gates open.
        const auto open = [&](int x, int y, int z) {
            const std::string_view state = world.state(world.get(x, y, z));
            return state == "minecraft:air" || state.contains("_fence_gate") || state.contains("short_grass") || state.contains("fern") || state.contains("_door");
        };
        const auto start = turned(site, {{0, -12}}).front();
        std::set<std::pair<int, int>> seen{{static_cast<int>(start.x), static_cast<int>(start.z)}};
        std::deque<std::pair<int, int>> next(seen.begin(), seen.end());
        while (!next.empty()) {
            const auto [x, z] = next.front();
            next.pop_front();
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                if (world.inside(nx, kGround, nz) && std::abs(nx - 256) < 120 && std::abs(nz - 200) < 120 && open(nx, kGround + 1, nz) && open(nx, kGround + 2, nz) && seen.emplace(nx, nz).second) {
                    next.emplace_back(nx, nz);
                }
            }
        }
        long reached = 0, looked = 0;
        for (int n = 0; n < 6; ++n) {
            for (const double v : {18.0, 22.0, 26.0}) {
                const auto at = turned(site, {{-20 + 8.0 * n, v}}).front();
                bool found = false;
                for (int a = -2; a <= 2; ++a) {
                    for (int b = -2; b <= 2; ++b) {
                        found = found || seen.contains({static_cast<int>(std::floor(at.x)) + a, static_cast<int>(std::floor(at.z)) + b});
                    }
                }
                ++looked;
                reached += found ? 1 : 0;
            }
        }
        expect(reached == looked, "gardens that nobody can walk out of", "a row of terraces", angle, reached, looked);
    }
}

// Where a footpath, a path or a kerb crosses the rails of a street it lies level with them, as the plan of the streets says, and nothing
// of a building stands there. On a carriageway the road has its own height.
void rails_are_level(const std::filesystem::path& tiles) {
    const auto look = [](const real::Tile& tile, std::string_view what) {
        const real::Span span = real::span_of(tile);
        World world(tile.region_x, tile.region_z, span.bottom, span.top);
        real::build_real_region(world, tile);
        const real::StreetPlan plan(tile);
        const real::Survey survey = real::survey(tile);
        const real::Ground ground = real::shape_ground(survey);
        long uneven = 0, looked = 0;
        for (std::size_t w = 0; w < tile.ways.size(); ++w) {
            const real::Way& way = tile.ways[w];
            if (way.kind != real::WayKind::tram || way.bridge || way.tunnel || way.layer != 0) {
                continue;
            }
            for (float s = 0; s <= plan.length(w); s += 0.5F) {
                const real::Metres at = plan.place(w, s, 0);
                const int x = static_cast<int>(std::floor(at.x)), z = static_cast<int>(std::floor(at.z));
                const double surface = plan.surface(w, s, 0);
                const int y = static_cast<int>(std::ceil(surface)) - 1;
                if (!world.inside(x, y, z) || !world.inside(x, y + 1, z)) {
                    continue;
                }
                const real::Cover cover = ground.cover.at(x, z);
                if (cover != real::Cover::path && cover != real::Cover::footpath && cover != real::Cover::kerb) {
                    continue;
                }
                ++looked;
                const bool half = surface < y + 1, slab = world.state(world.get(x, y, z)).contains("_slab[type=bottom");
                if ((world.get(x, y, z) == air || world.get(x, y + 1, z) != air || half != slab) && ++uneven <= 3) {
                    std::println("  {}: {} at {} {} {} should be {:.1f} high: {} under {}", what, way.name, x, y, z, surface, world.state(world.get(x, y, z)), world.state(world.get(x, y + 1, z)));
                }
            }
        }
        expect(uneven == 0 && looked > 0, "rails that are not level", std::string(what), 0, uneven, looked);
    };
    for (const double angle : {0.0, 28.0}) {
        const Site site{256, 200, angle};
        real::Tile tile = street_at(site);
        real::Way tram;
        tram.id = 90;
        tram.kind = real::WayKind::tram;
        tram.points = turned(site, {{-90, -12}, {90, -12}});
        tram.width = 3;
        tile.ways[0].points = turned(site, {{-90, -7}, {90, -7}});
        tile.ways[0].width = 6;
        real::Way other = tile.ways[0];
        other.id = 6;
        other.points = turned(site, {{90, -17}, {-90, -17}});
        real::Way path;
        path.id = 91;
        path.kind = real::WayKind::footway;
        path.points = turned(site, {{10, -30}, {10, 6}});
        path.width = 3;
        tile.ways.insert(tile.ways.end(), {tram, other, path});
        look(tile, std::format("a crossing at {} degrees", angle));
    }
    for (const auto& [x, z] : {std::pair{0, -1}, std::pair{0, 0}, std::pair{-1, -1}, std::pair{-1, 0}}) {
        if (real::has_tile(tiles, x, z)) {
            look(real::load_whole_tile(tiles, x, z), std::format("region {} {}", x, z));
        }
    }
}

// No lane, turn or track of the finished network of streets round Flinders Street Station runs into a block, whatever stands beside it:
// a building, a veranda or a sign. A vehicle may stop anywhere, so this looks every few centimetres.
void lanes_are_free(const std::filesystem::path& tiles) {
    const std::array<RegionKey, 4> regions{{{0, 0}, {0, -1}, {-1, -1}, {-1, 0}}};
    if (!std::ranges::all_of(regions, [&](const RegionKey& r) { return real::has_tile(tiles, r.first, r.second); })) {
        return;
    }
    Network network(1, std::make_shared<const RealRoads>(tiles));
    for (const RegionKey& r : regions) {
        network.add_region(r);
    }
    long hit = 0, looked = 0;
    for (const RegionKey& r : regions) {
        const real::Tile tile = real::load_whole_tile(tiles, r.first, r.second);
        const real::Span span = real::span_of(tile);
        World world(tile.region_x, tile.region_z, span.bottom, span.top);
        real::build_real_region(world, tile);
        for (const Lane& lane : network.lanes()) {
            constexpr double kLook = 0.1, kHalf = 0.8;
            for (double s = lane.begin; s <= lane.end && !lane.closed; s += kLook, ++looked) {
                if (const auto at = first_block(world, lane.path, s, s, kHalf)) {
                    std::println("  a {} of the {} runs into a block at {:.1f} {:.1f} {:.1f}", lane.is_turn() ? "turn" : "lane", lane.way == Way::tram ? "trams" : "cars", at->x, at->y, at->z);
                    ++hit;
                    break;
                }
            }
        }
    }
    expect(hit == 0 && looked > 0, "lanes that run into something", "the city", 0, hit, looked);
}

void nothing_changes(const World& world) {
    for (const std::string& full : world.palette().states()) {
        const std::string_view s = std::string_view(full).substr(std::string_view("minecraft:").size());
        const bool rusts = (s.contains("copper") || s.contains("lightning_rod")) && !s.starts_with("waxed_");
        const bool moves = s.contains("concrete_powder") || s.contains("daylight_detector") || s.contains("farmland") || s == "sand" || s == "red_sand" || s == "gravel";
        if (rusts || moves) {
            std::println("changes by itself: {}", s);
            ++problems;
        }
    }
}

// The field of the Melbourne Cricket Ground is grass up to the seats: no tree, bush or tuft between them and the boundary.
void field_is_mown(const std::filesystem::path& tiles) {
    long grown = 0, looked = 0;
    for (const int rz : {-1, 0}) {
        if (!real::has_tile(tiles, 2, rz)) {
            return;
        }
        const real::Tile tile = real::load_whole_tile(tiles, 2, rz);
        const real::Span span = real::span_of(tile);
        World world(2, rz, span.bottom, span.top);
        real::build_real_region(world, tile, real::load_lines(tiles, 2, rz));
        for (const real::Building& b : tile.buildings) {
            if (b.name != "Shane Warne Stand" || b.outline.holes.empty() || b.from > 0) {
                continue;
            }
            const real::Outline field{b.outline.holes.front(), {}};
            for (int z = world.z0(); z < world.z0() + region_size; ++z) {
                for (int x = world.x0(); x < world.x0() + region_size; ++x) {
                    if (!real::built::holds(field, x + 0.5, z + 0.5)) {
                        continue;
                    }
                    ++looked;
                    constexpr int kTree = 10;
                    for (int h = 1; h <= kTree; ++h) {
                        const std::string_view state = world.state(world.get(x, real::ground_y(tile, x, z) + h, z));
                        grown += state.contains("leaves") || state.contains("_wood") || state.contains("_log") || state.contains("bush") || state.contains("short_grass") || state.contains("fern") ? 1 : 0;
                    }
                }
            }
        }
    }
    expect(looked > 5000 && grown == 0, "something grows on the field", "MCG", 0, grown, looked);
}

}  // namespace

int main() {
    for (const double angle : {0.0, 28.0, 45.0, 118.0, 163.0, 208.0, 270.0}) {
        at_angle(angle);
    }
    for (const double angle : {0.0, 28.0, 118.0, 208.0}) {
        footpaths(angle);
    }
    borders();
    same_again();
    courts_open();
    water_stays();
    trains_pass();
    // Central Melbourne too, where its tiles are at hand.
    const std::filesystem::path tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
    int real_ones = 0;
    yards_have_a_gate();
    yards_meet(tiles);
    field_is_mown(tiles);
    rails_are_level(tiles);
    lanes_are_free(tiles);
    for (const auto& [x, z] : {std::pair{-1, -1}, std::pair{0, -1}, std::pair{-1, 0}}) {
        if (real::has_tile(tiles, x, z)) {
            nothing_changes(built(real::load_whole_tile(tiles, x, z)));
            ++real_ones;
        }
    }
    std::println("{} problems; {} real tiles looked at", problems, real_ones);
    return problems == 0 ? 0 : 1;
}
