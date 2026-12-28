#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "country/nature.hpp"

namespace nature {

namespace {

class Finder {
public:
    explicit Finder(Wild& wild) : g_(wild), w_(wild.world), noise_(stream_seed(wild.atlas.seed(), "finds")), rng_(hash_at(noise_, w_.x0(), 0, w_.z0())) {}

    std::vector<Find> place() {
        along_rivers();
        jetties();
        shrines();
        standing_stones();
        huts();
        nests();
        cairns();
        return std::move(found_);
    }

private:
    void note(std::string_view kind, int x, int y, int z) { found_.push_back({kind, {g_.wx(x), y, g_.wz(z)}}); }
    BlockId id(std::string_view name) { return w_.id(name); }
    void set(int x, int y, int z, BlockId block) { w_.set(g_.wx(x), y, g_.wz(z), block); }
    BlockId get(int x, int y, int z) const { return w_.get(g_.wx(x), y, g_.wz(z)); }
    bool wet(int x, int z) const { return g_.inside(x, z) && g_.waters.wet(x, z); }

    // Dams, stepping stones and trunks laid across, where a stream is narrow.
    void along_rivers() {
        constexpr double kNarrow = 4.2;
        int dams = 0;
        for (const Reach& reach : g_.atlas.rivers().reaches(w_.x0(), w_.z0(), w_.x0() + region_size, w_.z0() + region_size)) {
            const double roll = unit_at(noise_, static_cast<int>(reach.x[0]), 1, static_cast<int>(reach.z[0]));
            constexpr std::size_t kMiddle = 2;
            const double mx = reach.x[kMiddle] - w_.x0(), mz = reach.z[kMiddle] - w_.z0();
            double ax = reach.x[kMiddle + 1] - reach.x[kMiddle], az = reach.z[kMiddle + 1] - reach.z[kMiddle];
            const double length = std::hypot(ax, az);
            if (reach.half_to > kNarrow || length < 0.5) {
                continue;
            }
            ax /= length;
            az /= length;
            const int fall = reach.level - reach.next_level, x = static_cast<int>(mx), z = static_cast<int>(mz);
            if (fall >= 2 && fall <= 3 && roll < 0.4 && dams < 3) {
                dams += dam(reach, roll) ? 1 : 0;
            } else if (roll > 0.72 && g_.inside(x, z, 16)) {
                // Straight across, along whichever axis crosses the stream.
                const Dir across = std::abs(ax) > std::abs(az) ? Dir::south : Dir::east;
                cross(x, z, across, reach.level, roll > 0.87);
            }
        }
    }

    void cross(int x, int z, Dir across, int level, bool trunk) {
        // From bank to bank.
        int a = 0, b = 0;
        constexpr int kMost = 9;
        while (a < kMost && wet(x - dx(across) * a, z - dz(across) * a)) {
            ++a;
        }
        while (b < kMost && wet(x + dx(across) * b, z + dz(across) * b)) {
            ++b;
        }
        if (a == 0 || b == 0 || a == kMost || b == kMost) {
            return;
        }
        for (const int end : {-a, b}) {
            const int ex = x + dx(across) * end, ez = z + dz(across) * end;
            if (g_.used(ex, ez) || g_.road_distance(ex, ez) < 6 || g_.top(ex, ez) < level || g_.top(ex, ez) > level + 1) {
                return;
            }
        }
        for (int i = -a + 1; i < b; ++i) {
            if (g_.waters.level(x + dx(across) * i, z + dz(across) * i) != level) {
                return;
            }
        }
        note(trunk ? "log bridge" : "stepping stones", x, level, z);
        const BlockId log = id(dx(across) != 0 ? "oak_log[axis=x]" : "oak_log[axis=z]"), moss = id("moss_carpet");
        const Mix stone = w_.mix({{"stone", 3}, {"mossy_cobblestone", 2}, {"andesite", 2}});
        for (int i = trunk ? -a - 2 : -a + 1; i < (trunk ? b + 2 : b); ++i) {
            const int px = x + dx(across) * i, pz = z + dz(across) * i;
            if (trunk) {
                const int top = g_.top(px, pz);
                if (top < level + 1 || wet(px, pz)) {
                    set(px, level + 1, pz, log);
                    if (rng_.chance(0.3)) {
                        set(px, level + 2, pz, moss);
                    }
                }
            } else if ((i + a) % 2 == 1) {
                for (int y = g_.top(px, pz); y <= level; ++y) {
                    set(px, y, pz, stone.at(px, y, pz));
                }
                set(px, level + 1, pz, air);
            }
            if (g_.inside(px, pz)) {
                g_.used(px, pz) = 1;
            }
        }
    }

    // Beavers: branches and mud across the stream at a fall, and their lodge in the pool above.
    bool dam(const Reach& reach, double roll) {
        const double ex = reach.x[Reach::kPoints - 1] - w_.x0(), ez = reach.z[Reach::kPoints - 1] - w_.z0();
        const int x = static_cast<int>(ex), z = static_cast<int>(ez);
        if (!g_.inside(x, z, 20) || g_.climate(x, z) == Climate::dry || g_.road_distance(x, z) < 14) {
            return false;
        }
        const Mix sticks = w_.mix({{"stripped_spruce_wood[axis=x]", 2}, {"stripped_oak_wood[axis=z]", 2}, {"mangrove_roots", 3}, {"packed_mud", 2}, {"spruce_wood[axis=x]", 2}, {"coarse_dirt", 1}});
        int built = 0;
        constexpr int kReach = 10;
        std::vector<std::pair<int, int>> line;
        for (int oz = -kReach; oz <= kReach; ++oz) {
            for (int ox = -kReach; ox <= kReach; ++ox) {
                const int px = x + ox, pz = z + oz;
                if (!wet(px, pz) || g_.waters.level(px, pz) != reach.next_level) {
                    continue;
                }
                const bool step = std::ranges::any_of(all_dirs, [&](Dir d) { return wet(px + dx(d), pz + dz(d)) && g_.waters.level(px + dx(d), pz + dz(d)) == reach.level; });
                if (step) {
                    line.emplace_back(px, pz);
                }
            }
        }
        if (line.size() < 3) {
            return false;
        }
        for (const auto& [px, pz] : line) {
            const double leak = unit_at(noise_, px, 2, pz);
            if (leak < 0.15) {
                continue;  // here some water still comes through
            }
            for (int y = g_.top(px, pz); y <= reach.level + (leak > 0.6 ? 1 : 0); ++y) {
                set(px, y, pz, sticks.at(px * 3, y * 3, pz * 3));
            }
            ++built;
        }
        // The lodge.
        const double lx = reach.x[3] - w_.x0(), lz = reach.z[3] - w_.z0();
        if (roll < 0.3 && wet(static_cast<int>(lx), static_cast<int>(lz))) {
            for (int oz = -3; oz <= 3; ++oz) {
                for (int ox = -3; ox <= 3; ++ox) {
                    const int px = static_cast<int>(lx) + ox, pz = static_cast<int>(lz) + oz;
                    const double high = 2.9 - std::hypot(ox, oz) * 0.95 + 0.6 * unit_at(noise_, px, 3, pz);
                    if (high < 0 || !g_.inside(px, pz) || (wet(px, pz) && g_.waters.level(px, pz) != reach.level)) {
                        continue;
                    }
                    for (int y = g_.top(px, pz) + 1; y <= reach.level + static_cast<int>(high); ++y) {
                        set(px, y, pz, sticks.at(px * 3, y * 3, pz * 3));
                    }
                    g_.used(px, pz) = 1;
                }
            }
        }
        if (built > 0) {
            note("beaver dam", x, reach.level, z);
        }
        return built > 0;
    }

    // Wooden landing stages on the lakes.
    void jetties() {
        int built = 0;
        for (int tries = 0; tries < 900 && built < 4; ++tries) {
            const int x = rng_.pick(20, region_size - 21), z = rng_.pick(20, region_size - 21);
            if (wet(x, z) || g_.used(x, z) || g_.waters.out(x, z) > 2 || !g_.waters.still(x, z) || g_.road_distance(x, z) < 8) {
                continue;
            }
            const int level = g_.waters.level(x, z), length = rng_.pick(6, 11);
            if (g_.top(x, z) < level || g_.top(x, z) > level + 1) {
                continue;
            }
            for (const Dir d : all_dirs) {
                bool open = true;
                for (int i = 1; i <= length + 2 && open; ++i) {
                    for (int s = -2; s <= 2 && open; ++s) {
                        const int px = x + dx(d) * i + dz(d) * s, pz = z + dz(d) * i + dx(d) * s;
                        open = (i < 3 || wet(px, pz)) && get(px, level + 1, pz) == air && !g_.used(px, pz);
                    }
                }
                if (open && wet(x + dx(d) * 2, z + dz(d) * 2)) {
                    jetty(x, z, d, level, length);
                    ++built;
                    break;
                }
            }
        }
    }

    void jetty(int x, int z, Dir d, int level, int length) {
        const Mix boards = w_.mix({{"spruce_slab[type=bottom]", 5}, {"oak_slab[type=bottom]", 1}});
        const BlockId post = id("spruce_log[axis=y]"), fence = id("spruce_fence"), lantern = id("lantern[hanging=false]");
        const auto at = [&](int i, int s) { return std::pair{x + dx(d) * i + dz(d) * s, z + dz(d) * i + dx(d) * s}; };
        for (int i = -1; i <= length; ++i) {
            const bool head = i > length - 3;
            for (int s = head ? -2 : -1; s <= (head ? 2 : 1); ++s) {
                const auto [px, pz] = at(i, s);
                const bool edge = std::abs(s) == (head ? 2 : 1);
                if (edge && !head && s < 0) {
                    continue;  // two boards wide up to the head
                }
                if (g_.top(px, pz) <= level) {
                    set(px, level + 1, pz, boards.at(px, level, pz));
                }
                if (edge && i > 0 && (i % 4 == 0 || i == length)) {
                    for (int y = g_.top(px, pz) + 1; y <= level + 1; ++y) {
                        set(px, y, pz, post);
                    }
                    if (i == length) {
                        set(px, level + 2, pz, fence);
                        if (s > 0) {
                            set(px, level + 3, pz, lantern);
                        }
                    }
                }
                g_.used(px, pz) = 1;
            }
        }
        note("jetty", x, level, z);
        const auto [bx, bz] = at(length - 2, -2);
        set(bx, level + 2, bz, id("barrel[facing=up,open=false]"));
        set(bx, level + 1, bz, post);
    }

    // Small stone shrines where people pass on foot.
    void shrines() {
        int built = 0;
        for (const auto& road : g_.roads.roads) {
            if (road->kind == RoadKind::freeway || built >= 3) {
                continue;
            }
            for (std::size_t i = 40; i + 20 < road->points.size() && built < 3; i += 60 + static_cast<std::size_t>(rng_.pick(0, 80))) {
                const RoadPoint& p = road->points[i];
                const double side = rng_.chance(0.5) ? 1 : -1, off = half_width_of(road->kind) + 3.2;
                const int x = static_cast<int>(std::floor(p.x - w_.x0() - p.along_z * side * off)), z = static_cast<int>(std::floor(p.z - w_.z0() + p.along_x * side * off));
                if (!g_.inside(x, z, 6) || p.carried != Carried::ground || std::abs(g_.top(x, z) - static_cast<int>(p.height)) > 1) {
                    continue;
                }
                const auto [low, high] = g_.span(x, z, 1);
                if (low != high || !g_.is_free(x, z, 1, 0.5)) {
                    continue;
                }
                const double fx = p.along_z * side, fz = -p.along_x * side;  // back towards the road
                shrine(x, high, z, std::abs(fx) > std::abs(fz) ? (fx > 0 ? Dir::east : Dir::west) : (fz > 0 ? Dir::south : Dir::north));
                ++built;
            }
        }
    }

    void shrine(int x, int y, int z, Dir front) {
        const Mix stone = w_.mix({{"stone_bricks", 4}, {"mossy_stone_bricks", 2}, {"cracked_stone_bricks", 1}});
        const Dir right = turn(front, 1);
        for (int f = -1; f <= 1; ++f) {
            for (int r = -1; r <= 1; ++r) {
                const int px = x + dx(front) * f + dx(right) * r, pz = z + dz(front) * f + dz(right) * r;
                set(px, y, pz, stone.at(px, y, pz));
                for (int k = 1; k <= 5; ++k) {
                    set(px, y + k, pz, air);
                }
                if (f == -1) {
                    for (int k = 1; k <= 3; ++k) {
                        set(px, y + k, pz, stone.at(px, y + k, pz));
                    }
                } else if (f == 0 && r != 0) {
                    set(px, y + 1, pz, id("stone_brick_wall"));
                    set(px, y + 2, pz, id("stone_brick_wall"));
                    set(px, y + 3, pz, id("stone_brick_wall"));
                }
            }
        }
        set(x, y + 1, z, id("chiseled_stone_bricks"));
        static constexpr std::array kGifts{"candle[candles=3,lit=true]", "potted_poppy", "white_candle[candles=2,lit=true]", "potted_cornflower"};
        set(x, y + 2, z, id(rng_.of(kGifts)));
        // A little pitched roof over the niche.
        for (int r = -1; r <= 1; ++r) {
            set(x + dx(right) * r, y + 4, z + dz(right) * r, id("cobblestone_stairs[facing=" + std::string(name_of(opposite(front))) + ",half=bottom,shape=straight]"));
            set(x + dx(right) * r - dx(front), y + 4, z + dz(right) * r - dz(front), stone.at(x + r, y + 4, z));
            set(x + dx(right) * r - dx(front), y + 5, z + dz(right) * r - dz(front), id("cobblestone_slab[type=bottom]"));
        }
        note("shrine", x, y, z);
        const int lx = x + dx(front) + dx(right), lz = z + dz(front) + dz(right);
        set(lx, y + 1, lz, id("lantern[hanging=false]"));
        set(x + dx(front) - dx(right), y + 1, z + dz(front) - dz(right), id("potted_fern"));
        g_.take(x, z, 2);
    }

    bool is_open_country(int x, int z) const {
        const Wood wood = wood_at(g_.atlas, g_.wx(x), g_.wz(z), g_.height(x, z), g_.weather.rough(x, z));
        return wood == Wood::open || wood == Wood::meadow || wood == Wood::heath || wood == Wood::moor;
    }

    // A ring of stones older than anyone remembers.
    void standing_stones() {
        for (int tries = 0; tries < 260; ++tries) {
            const int x = rng_.pick(24, region_size - 25), z = rng_.pick(24, region_size - 25);
            const auto [low, high] = g_.span(x, z, 9);
            if (high - low > 3 || !is_open_country(x, z) || !g_.is_free(x, z, 10, 6, 4)) {
                continue;
            }
            const Mix stone = w_.mix({{"stone", 4}, {"andesite", 3}, {"mossy_cobblestone", 2}, {"tuff", 1}});
            const int count = rng_.pick(8, 12);
            const double radius = rng_.range(6, 8.4), turn_by = rng_.range(0, 1);
            const int lintel = rng_.pick(0, count - 1);
            for (int i = 0; i < count; ++i) {
                const double angle = turn_by + i * 2 * std::numbers::pi / count;
                const int px = x + static_cast<int>(std::lround(std::cos(angle) * radius)), pz = z + static_cast<int>(std::lround(std::sin(angle) * radius));
                const bool wide_x = std::abs(std::sin(angle)) > std::abs(std::cos(angle));
                const int tall = i == lintel || i == (lintel + 1) % count ? 4 : rng_.chance(0.15) ? 1 : rng_.pick(2, 5);
                for (int k = 0; k < 2; ++k) {
                    const int qx = px + (wide_x ? k : 0), qz = pz + (wide_x ? 0 : k), ground = g_.top(qx, qz);
                    for (int y = ground; y <= ground + tall - (k == 1 && tall != 4 ? 1 : 0); ++y) {
                        set(qx, y, qz, stone.at(qx, y, qz));
                    }
                }
            }
            const int y = g_.top(x, z);
            set(x, y + 1, z, id("chiseled_tuff"));
            for (const Dir d : all_dirs) {
                set(x + dx(d), y, z + dz(d), id("mossy_cobblestone"));
            }
            set(x, y + 2, z, id("candle[candles=4,lit=true]"));
            note("standing stones", x, y, z);
            g_.take(x, z, 10);
            return;
        }
    }

    // One room of logs in the forest, with what a hunter needs.
    void huts() {
        for (int tries = 0; tries < 400; ++tries) {
            const int x = rng_.pick(20, region_size - 21), z = rng_.pick(20, region_size - 21);
            const auto [low, high] = g_.span(x, z, 5);
            if (high - low > 3 || is_open_country(x, z) || g_.climate(x, z) == Climate::dry || !g_.is_free(x, z, 7, 10, 5)) {
                continue;
            }
            hut(x, high, z, all_dirs[rng_.pick(0, 3)]);
            return;
        }
    }

    void hut(int x, int y, int z, Dir front) {
        const Dir right = turn(front, 1);
        constexpr int kWide = 3, kDeep = 3;
        const Mix footing = w_.mix({{"cobblestone", 3}, {"mossy_cobblestone", 2}, {"stone", 1}});
        const auto at = [&](int f, int r) { return std::pair{x + dx(front) * f + dx(right) * r, z + dz(front) * f + dz(right) * r}; };
        const auto put = [&](int f, int r, int k, std::string_view state) {
            const auto [px, pz] = at(f, r);
            set(px, y + k, pz, id(state));
        };
        const auto named = [&](std::string_view block, Dir d, std::string_view rest = "") { return std::string(block) + "[facing=" + std::string(name_of(d)) + std::string(rest) + "]"; };
        const std::string wall_side = dx(front) != 0 ? "spruce_log[axis=x]" : "spruce_log[axis=z]", wall_front = dx(front) != 0 ? "spruce_log[axis=z]" : "spruce_log[axis=x]";
        for (int f = -kDeep - 1; f <= kDeep + 3; ++f) {
            for (int r = -kWide - 1; r <= kWide + 1; ++r) {
                const auto [px, pz] = at(f, r);
                const bool floor = f >= -kDeep && f <= kDeep + 2 && std::abs(r) <= kWide;
                for (int k = 1; k <= 9; ++k) {
                    set(px, y + k, pz, air);
                }
                if (!floor) {
                    continue;
                }
                for (int k = 0; k > -5 && (k == 0 || get(px, y + k, pz) == air); --k) {
                    set(px, y + k, pz, k == 0 && f <= kDeep ? id("spruce_planks") : k == 0 ? id("stripped_spruce_wood[axis=" + std::string(dx(front) != 0 ? "z" : "x") + "]") : footing.at(px, y + k, pz));
                }
                const bool side = std::abs(r) == kWide, end = f == -kDeep || f == kDeep;
                if (f > kDeep || (!side && !end)) {
                    continue;
                }
                for (int k = 1; k <= 3; ++k) {
                    // Logs lie on each other and cross at the corners.
                    put(f, r, k, side && end ? (k % 2 == 0 ? wall_side : wall_front) : side ? wall_side : wall_front);
                }
                // Gables.
                for (int k = 4; k <= 3 + kWide - std::abs(r) && end; ++k) {
                    put(f, r, k, "stripped_spruce_log[axis=y]");
                }
            }
        }
        // The roof hangs over all round, and over the porch.
        for (int f = -kDeep - 1; f <= kDeep + 2; ++f) {
            for (int r = -kWide - 1; r <= kWide + 1; ++r) {
                const int k = 4 + kWide - std::abs(r);
                if (r == 0) {
                    put(f, r, k, "dark_oak_slab[type=bottom]");
                    put(f, r, k - 1, "dark_oak_planks");
                } else {
                    put(f, r, k, named("dark_oak_stairs", r > 0 ? opposite(right) : right, ",half=bottom,shape=straight"));
                }
            }
        }
        for (const int r : {-kWide, kWide}) {
            for (int k = 1; k <= 3; ++k) {
                put(kDeep + 2, r, k, "stripped_spruce_log[axis=y]");
            }
        }
        // Door and windows.
        put(kDeep, 0, 1, named("spruce_door", front, ",half=lower,hinge=left,open=false,powered=false"));
        put(kDeep, 0, 2, named("spruce_door", front, ",half=upper,hinge=left,open=false,powered=false"));
        for (const int r : {-kWide, kWide}) {
            put(0, r, 2, "glass_pane");
            put(1, r, 2, "glass_pane");
        }
        put(-kDeep, 0, 2, "glass_pane");
        // Inside.
        const Dir back = opposite(front);
        put(-2, -2, 1, named("red_bed", back, ",occupied=false,part=head"));
        put(-1, -2, 1, named("red_bed", back, ",occupied=false,part=foot"));
        put(-2, 2, 1, named("furnace", front, ",lit=false"));
        put(-2, 1, 1, "crafting_table");
        put(0, 2, 1, "barrel[facing=up,open=false]");
        put(1, 2, 1, named("chest", opposite(right), ",type=single"));
        put(2, -2, 1, "spruce_fence");
        put(2, -2, 2, "spruce_pressure_plate[powered=false]");
        put(-1, 0, 1, "brown_carpet");
        put(0, 0, 1, "brown_carpet");
        put(0, 0, 5, "lantern[hanging=true]");
        // The porch: a lantern, firewood and a bench.
        put(kDeep + 1, 0, 5, "lantern[hanging=true]");
        put(kDeep + 1, -2, 1, named("spruce_stairs", back, ",half=bottom,shape=straight"));
        put(kDeep + 1, 2, 1, wall_front);
        put(kDeep + 1, 2, 2, wall_front);
        put(kDeep + 1, 1, 1, wall_front);
        // A step down to the ground.
        for (int i = kDeep + 3; i <= kDeep + 7; ++i) {
            const auto [px, pz] = at(i, 0);
            const int ground = g_.top(px, pz), want = y - (i - kDeep - 2);
            if (ground >= want) {
                set(px, ground, pz, id("dirt_path"));
                set(px, ground + 1, pz, air);
                continue;
            }
            for (int k = ground + 1; k <= want; ++k) {
                set(px, k, pz, footing.at(px, k, pz));
            }
        }
        const auto [fx, fz] = at(kDeep + 5, 4);
        if (g_.inside(fx, fz) && !g_.used(fx, fz)) {
            const int ground = g_.top(fx, fz);
            set(fx, ground + 1, fz, id("campfire[facing=north,lit=false,signal_fire=false]"));
            set(fx + 1, ground, fz, id("coarse_dirt"));
        }
        note("hut", x, y, z);
        g_.take(x, z, 6);
        g_.take(x + dx(front) * 7, z + dz(front) * 7, 2);
        g_.take(fx, fz, 1);
    }

    // Storks nest on dead trees by the water.
    void nests() {
        int built = 0;
        for (int tries = 0; tries < 500 && built < 2; ++tries) {
            const int x = rng_.pick(16, region_size - 17), z = rng_.pick(16, region_size - 17);
            const double out = g_.waters.out(x, z);
            if (out < 3 || out > 14 || g_.climate(x, z) != Climate::mild || !g_.is_free(x, z, 2, 6)) {
                continue;
            }
            const int y = g_.top(x, z), tall = rng_.pick(8, 11);
            for (int k = 1; k <= tall; ++k) {
                set(x, y + k, z, id("stripped_oak_log[axis=y]"));
            }
            set(x + 1, y + tall / 2, z, id("stripped_oak_log[axis=x]"));
            const Mix twigs = w_.mix({{"mangrove_roots", 3}, {"stripped_spruce_wood[axis=x]", 2}, {"hay_block[axis=x]", 1}});
            for (int oz = -1; oz <= 1; ++oz) {
                for (int ox = -1; ox <= 1; ++ox) {
                    set(x + ox, y + tall + 1, z + oz, twigs.at(x + ox * 7, y, z + oz * 7));
                    if (ox != 0 || oz != 0) {
                        set(x + ox, y + tall + 2, z + oz, id("brown_carpet"));
                    }
                }
            }
            set(x, y + tall + 2, z, id("white_candle[candles=3,lit=false]"));  // the eggs
            note("stork nest", x, y, z);
            g_.take(x, z, 2);
            ++built;
        }
    }

    // Walkers leave stones on the summits.
    void cairns() {
        constexpr int kEvery = 96, kSummit = 135;
        for (int cz = 0; cz < region_size / kEvery; ++cz) {
            for (int cx = 0; cx < region_size / kEvery; ++cx) {
                int best = 0, bx = 0, bz = 0;
                for (int z = cz * kEvery; z < (cz + 1) * kEvery; z += 3) {
                    for (int x = cx * kEvery; x < (cx + 1) * kEvery; x += 3) {
                        if (g_.top(x, z) > best) {
                            best = g_.top(x, z);
                            bx = x;
                            bz = z;
                        }
                    }
                }
                // A true summit, not the edge of a higher slope.
                if (best < kSummit || !g_.inside(bx, bz, 12) || g_.span(bx, bz, 8).second > best + 1 || !g_.is_free(bx, bz, 2, 6) || g_.atlas.volcano(g_.wx(bx), g_.wz(bz))) {
                    continue;
                }
                const Mix stone = w_.mix({{"cobblestone", 3}, {"andesite", 2}, {"stone", 2}});
                for (int k = 0; k <= 4; ++k) {
                    const int reach = k < 2 ? 1 : 0;
                    for (int oz = -reach; oz <= reach; ++oz) {
                        for (int ox = -reach; ox <= reach; ++ox) {
                            if (std::abs(ox) + std::abs(oz) <= (k == 0 ? 2 : 1)) {
                                set(bx + ox, best + k, bz + oz, stone.at(bx + ox, k, bz + oz));
                            }
                        }
                    }
                }
                set(bx, best + 5, bz, id("cobblestone_wall"));
                note("cairn", bx, best, bz);
                g_.take(bx, bz, 2);
            }
        }
    }

    Wild& g_;
    World& w_;
    std::uint64_t noise_;
    Rng rng_;
    std::vector<Find> found_;
};

}  // namespace

std::vector<Find> place_finds(Wild& wild) { return Finder(wild).place(); }

}  // namespace nature
