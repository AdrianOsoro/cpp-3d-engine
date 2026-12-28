#include "landmarks/underground.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "landmarks/shapes.hpp"

namespace {

struct Spot {
    int x, y, z;  // y is the block people stand on
};

// Whether a column lies on the town side of the city wall.
bool in_town(const CityPlan& plan, double x, double z) {
    bool inside = false;
    for (std::size_t i = 0, j = plan.wall.size() - 1; i < plan.wall.size(); j = i++) {
        const Point& a = plan.wall[i];
        const Point& b = plan.wall[j];
        if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) {
            inside = !inside;
        }
    }
    return inside;
}

class Underground {
public:
    Underground(World& world, const CityPlan& plan, std::uint64_t seed)
        : w_(world), plan_(plan), seed_(stream_seed(seed, "underground")), rng_(seed_),
          brick_(world.mix({{"stone_bricks", 4}, {"mossy_stone_bricks", 3}, {"cracked_stone_bricks", 2}, {"cobblestone", 1}})),
          path_(world.mix({{"stone_bricks", 3}, {"andesite", 2}, {"mossy_cobblestone", 2}, {"cobblestone", 1}})),
          cell_(world.mix({{"cobblestone", 3}, {"stone_bricks", 3}, {"mossy_cobblestone", 1}, {"cracked_stone_bricks", 1}})),
          dwarf_(world.mix({{"deepslate_bricks", 4}, {"deepslate_tiles", 3}, {"cracked_deepslate_bricks", 1}, {"polished_blackstone_bricks", 1}})) {}

    void build() {
        sewers();
        alley_entrances();
        crypt_link();
        smugglers();
        hall();
        dungeon();
        hidden_route();
    }

private:
    void put(int x, int y, int z, std::string_view state) { w_.set(x, y, z, w_.id(state)); }

    // ---- Sewers ----

    void sewers() {
        Map<float> distance(1e6f);
        for (std::size_t r = 0; r < plan_.roads.size(); ++r) {
            const Road& road = plan_.roads[r];
            if (road.use != Use::main_road) {
                continue;
            }
            // The part inside the walls, as deep as the lowest ground nearby asks for, falling no faster than people climb.
            std::vector<RoadSample> line;
            for (const RoadSample& s : road.samples) {
                if (!Map<int>::inside(static_cast<int>(s.x), static_cast<int>(s.z)) || !in_town(plan_, s.x, s.z) || s.z > 418 ||
                    plan_.wall_distance(static_cast<int>(s.x), static_cast<int>(s.z)) < 9 || plan_.castle.contains(static_cast<int>(s.x), static_cast<int>(s.z) - 12)) {
                    break;
                }
                line.push_back(s);
            }
            std::vector<double> floor(line.size());
            for (std::size_t i = 0; i < line.size(); ++i) {
                double low = line[i].height;
                for (int dz = -4; dz <= 4; ++dz) {
                    for (int dx = -4; dx <= 4; ++dx) {
                        const int x = static_cast<int>(line[i].x) + dx, z = static_cast<int>(line[i].z) + dz;
                        if (Map<int>::inside(x, z)) {
                            low = std::min<double>(low, plan_.ground(x, z));
                        }
                    }
                }
                floor[i] = low - 9;
            }
            for (std::size_t i = 1; i < floor.size(); ++i) {
                floor[i] = std::min(floor[i], floor[i - 1] + 0.24);
            }
            for (std::size_t i = floor.size(); i-- > 1;) {
                floor[i - 1] = std::min(floor[i - 1], floor[i] + 0.24);
            }
            for (std::size_t i = 0; i < line.size(); ++i) {
                for (int z = static_cast<int>(line[i].z) - 5; z <= static_cast<int>(line[i].z) + 5; ++z) {
                    for (int x = static_cast<int>(line[i].x) - 5; x <= static_cast<int>(line[i].x) + 5; ++x) {
                        const auto d = static_cast<float>(std::hypot(x + 0.5 - line[i].x, z + 0.5 - line[i].z));
                        if (Map<int>::inside(x, z) && d < 4.4f && (level_(x, z) == 0 || d < distance(x, z))) {
                            const int here = static_cast<int>(std::floor(floor[i]));
                            // Where two sewers meet they share the lower floor.
                            level_(x, z) = here;
                            distance(x, z) = d;
                        }
                    }
                }
                along_.push_back({static_cast<int>(line[i].x), static_cast<int>(std::floor(floor[i])), static_cast<int>(line[i].z)});
            }
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int y = level_(x, z);
                if (y == 0) {
                    continue;
                }
                const float d = distance(x, z);
                const int ceiling = y + (d < 1.6f ? 5 : 4);
                for (int h = y - 2; h <= ceiling; ++h) {
                    const bool wall = d > 3.1f || h == ceiling;
                    w_.set(x, h, z, h == y && !wall ? path_.at(x, h, z) : wall || h <= y ? brick_.at(x, h, z) : air);
                }
                if (d < 0.9f) {
                    // The channel lies one below the walkways, so its steps stay between its own banks.
                    w_.set(x, y, z, air);
                    put(x, y - 1, z, "water[level=0]");
                }
            }
        }
        // Arches and lamps every so often, and planks to cross on.
        for (std::size_t i = 12; i < along_.size(); i += 26) {
            const Spot& s = along_[i];
            for (int z = s.z - 3; z <= s.z + 3; ++z) {
                for (int x = s.x - 3; x <= s.x + 3; ++x) {
                    if (level_(x, z) != s.y || distance(x, z) > 3.1f) {
                        continue;
                    }
                    if (distance(x, z) < 0.9f && (std::abs(x - s.x) + std::abs(z - s.z)) <= 1) {
                        put(x, s.y, z, "spruce_slab[type=top]");
                    }
                    if (distance(x, z) > 2.4f && (x + z) % 4 == 0) {
                        w_.set_if_air(x, s.y + 3, z, w_.id("lantern[hanging=true]"));
                    } else if (unit_at(seed_, x, s.y, z) < 0.12 && distance(x, z) > 2.0f) {
                        w_.set_if_air(x, s.y + 1, z, w_.id(unit_at(seed_ ^ 1, x, 0, z) < 0.5 ? "brown_mushroom" : "moss_carpet"));
                    }
                }
            }
        }
    }

    // A lined passage, two wide and three high, from one place to another: along one axis and then the other, going up or
    // down as soon as it can. `x_first` says which axis comes first.
    void passage(Spot from, Spot to, bool x_first, const Mix& lining, std::string_view family) {
        struct Cell {
            int x, y, z;
            Dir way;
        };
        std::vector<Cell> cells;
        Spot at = from;
        for (int leg = 0; leg < 2; ++leg) {
            const bool along_x = (leg == 0) == x_first;
            const int distance = along_x ? to.x - at.x : to.z - at.z;
            const Dir way = along_x ? (distance > 0 ? Dir::east : Dir::west) : (distance > 0 ? Dir::south : Dir::north);
            for (int i = 0; i < std::abs(distance); ++i) {
                at.x += dx(way);
                at.z += dz(way);
                const bool turning = i == 0 || i + 1 == std::abs(distance);
                if (!turning && at.y != to.y) {
                    at.y += to.y > at.y ? 1 : -1;
                }
                cells.push_back({at.x, at.y, at.z, way});
            }
        }
        const auto lined = [&](int x, int y, int z) {
            const BlockId here = w_.get(x, y, z);
            if (here != air && w_.state(here) != "minecraft:water[level=0]") {
                w_.set(x, y, z, lining.at(x, y, z));
            }
        };
        for (const Cell& c : cells) {
            for (int a = -1; a <= 2; ++a) {
                for (int b = -1; b <= 1; ++b) {
                    for (int h = -1; h <= 5; ++h) {
                        lined(c.x + (dx(c.way) != 0 ? b : a), c.y + h, c.z + (dx(c.way) != 0 ? a : b));
                    }
                }
            }
        }
        int last = from.y;
        for (std::size_t i = 0; i < cells.size(); ++i) {
            const Cell& c = cells[i];
            const bool down = c.y < last;
            const bool up = i + 1 < cells.size() && cells[i + 1].y > c.y;
            for (int w = 0; w <= 1; ++w) {
                const int x = c.x + (dx(c.way) != 0 ? 0 : w), z = c.z + (dx(c.way) != 0 ? w : 0);
                for (int h = 1; h <= (up || down ? 4 : 3); ++h) {
                    w_.set(x, c.y + h, z, air);
                }
                w_.set(x, c.y, z, lining.at(x, c.y, z));
                if (down) {
                    put(x, c.y + 1, z, stairs(family, opposite(c.way)));
                }
            }
            if (up) {
                for (int w = 0; w <= 1; ++w) {
                    put(c.x + (dx(c.way) != 0 ? 0 : w), c.y + 1, c.z + (dx(c.way) != 0 ? w : 0), stairs(family, c.way));
                }
            }
            if (i % 9 == 4) {
                const int h = up || down ? 4 : 3;
                w_.set_if_air(c.x, c.y + h, c.z, w_.id("lantern[hanging=true]"));
            }
            last = c.y;
        }
    }

    const Spot* nearest_sewer(int x, int z) const {
        const Spot* best = nullptr;
        for (const Spot& s : along_) {
            if (best == nullptr || std::hypot(s.x - x, s.z - z) < std::hypot(best->x - x, best->z - z)) {
                best = &s;
            }
        }
        return best;
    }

    void alley_entrances() {
        std::vector<Spot> made;
        for (const Road& road : plan_.roads) {
            if (road.use != Use::alley || made.size() >= 9) {
                continue;
            }
            for (std::size_t i = 8; i + 8 < road.samples.size() && made.size() < 9; i += 3) {
                const RoadSample& s = road.samples[i];
                // At the edge of the alley, so carts still pass.
                const int x = static_cast<int>(s.x - s.along_z * (road.width / 2.0 - 0.4)), z = static_cast<int>(s.z + s.along_x * (road.width / 2.0 - 0.4));
                if (!Map<int>::inside(x, z) || plan_.use(x, z) != Use::alley || plan_.water(x, z) != 0) {
                    continue;
                }
                const Spot* sewer = nearest_sewer(x, z);
                const double away = std::hypot(sewer->x - x, sewer->z - z);
                const bool fresh = std::ranges::all_of(made, [&](const Spot& other) { return std::hypot(other.x - x, other.z - z) > 38; });
                const int top = plan_.ground(x, z);
                if (away < 6 || away > 40 || !fresh || top - sewer->y < 6 || top - sewer->y > 26 || w_.get(x, top + 1, z) != air || w_.get(x, top + 2, z) != air) {
                    continue;
                }
                // Someone must be able to step off the ladder.
                if (std::ranges::none_of(all_dirs, [&](Dir d) {
                        const int nx = x + dx(d), nz = z + dz(d);
                        return plan_.use(nx, nz) == Use::alley && plan_.ground(nx, nz) == top && w_.get(nx, top + 1, nz) == air;
                    })) {
                    continue;
                }
                passage({x, sewer->y, z}, *sewer, true, brick_, "stone_brick");
                // A shaft with a ladder, and its hatch thrown open.
                for (int y = sewer->y; y <= top; ++y) {
                    for (int a = -1; a <= 1; ++a) {
                        for (int b = -1; b <= 1; ++b) {
                            const bool shaft = a == 0 && b == 0;
                            if (!shaft && y < top && (y > sewer->y + 3 || a * (sewer->x - x) < 0 || b != 0)) {
                                w_.set(x + a, y, z + b, brick_.at(x + a, y, z + b));
                            }
                        }
                    }
                    if (y > sewer->y) {
                        put(x, y, z, "ladder[facing=south]");
                        w_.set(x, y, z - 1, y == top ? w_.get(x, top, z - 1) : brick_.at(x, y, z - 1));
                    } else {
                        w_.set(x, y, z, brick_.at(x, y, z));
                    }
                }
                for (int h = 1; h <= 3; ++h) {
                    w_.set(x + (sewer->x > x ? 1 : -1), sewer->y + h, z, air);
                }
                put(x, top + 1, z - 1, "spruce_trapdoor[facing=south,half=bottom,open=true]");
                made.push_back({x, top, z});
            }
        }
    }

    // From the crypt's south wall down to the sewer under the nearest main road.
    void crypt_link() {
        const int cx = (plan_.cathedral.x0 + plan_.cathedral.x1) / 2;
        const int z = plan_.cathedral.z0 + 43;  // the crypt's south wall
        const int floor = plan_.cathedral_y - 8;
        const Spot* sewer = nearest_sewer(cx, z + 60);
        const Mix stone = w_.mix({{"deepslate_bricks", 3}, {"cobbled_deepslate", 2}, {"tuff_bricks", 2}});
        passage({cx - 3, floor, z - 2}, *sewer, false, stone, "deepslate_brick");
        put(cx - 4, floor + 1, z - 2, "candle[candles=3,lit=true]");
    }

    // What the customs men have not found: a dry cellar off the sewer near the harbour.
    void smugglers() {
        const Spot* s = nullptr;
        for (const Spot& each : along_) {
            if (s == nullptr || each.z > s->z) {
                s = &each;
            }
        }
        const int x0 = s->x + 8, z0 = s->z - 8, y = s->y;
        for (int z = z0; z <= z0 + 7; ++z) {
            for (int x = x0; x <= x0 + 8; ++x) {
                for (int h = 0; h <= 4; ++h) {
                    const bool wall = x == x0 || x == x0 + 8 || z == z0 || z == z0 + 7 || h == 0 || h == 4;
                    w_.set(x, y + h, z, wall ? brick_.at(x, y + h, z) : air);
                }
            }
        }
        passage({s->x + 1, y, z0 + 3}, {x0 + 1, y, z0 + 3}, true, brick_, "stone_brick");
        static constexpr std::array goods{"barrel[facing=up]", "chest[facing=south]", "white_wool", "barrel[facing=up]", "decorated_pot[facing=south]", "hay_block[axis=y]", "gold_block"};
        for (int i = 0; i < 7; ++i) {
            put(x0 + 1 + i, y + 1, z0 + 1, goods[static_cast<std::size_t>(i)]);
            if (i % 2 == 0) {
                put(x0 + 1 + i, y + 2, z0 + 1, "barrel[facing=south]");
            }
        }
        put(x0 + 6, y + 1, z0 + 5, "spruce_fence");
        put(x0 + 6, y + 2, z0 + 5, "red_carpet");
        put(x0 + 7, y + 1, z0 + 5, "spruce_stairs[facing=east,half=bottom]");
        put(x0 + 5, y + 1, z0 + 5, "spruce_stairs[facing=west,half=bottom]");
        put(x0 + 6, y + 3, z0 + 4, "lantern[hanging=true]");
    }

    // ---- Dwarven hall ----

    static constexpr int kHallX0 = 324, kHallX1 = 364, kHallZ0 = 16, kHallZ1 = 86, kHallY = 112;

    void hall() {
        const int mx = (kHallX0 + kHallX1) / 2;
        const BlockId gold = w_.id("gold_block"), lava = w_.id("lava[level=0]");
        const Mix floor = w_.mix({{"polished_deepslate", 4}, {"deepslate_tiles", 2}, {"polished_blackstone", 1}});
        for (int z = kHallZ0; z <= kHallZ1; ++z) {
            for (int x = kHallX0; x <= kHallX1; ++x) {
                const int edge = std::min({x - kHallX0, kHallX1 - x, z - kHallZ0, kHallZ1 - z});
                // A barrel vault with ribs above every pair of columns.
                const double t = (x - mx) / 19.0;
                const bool rib = (z - kHallZ0) % 12 == 5 || (z - kHallZ0) % 12 == 6;
                const int vault = kHallY + 15 + static_cast<int>(12 * std::sqrt(std::max(0.0, 1 - t * t))) - (rib ? 1 : 0);
                for (int y = kHallY - 3; y <= vault + 2; ++y) {
                    const bool solid = edge == 0 || y <= kHallY || y > vault;
                    w_.set(x, y, z, solid ? (y == kHallY ? floor : dwarf_).at(x, y, z) : air);
                }
                if (edge == 0) {
                    continue;
                }
                // Two channels of lava run the length of the hall, under slabs of stone people can cross on.
                const int off = std::abs(x - mx);
                if (off == 5 && edge > 3) {
                    const bool bridge = (z - kHallZ0) % 12 == 0 || (z - kHallZ0) % 12 == 11;
                    w_.set(x, kHallY, z, bridge ? floor.at(x, kHallY, z) : lava);
                } else if ((off == 4 || off == 6) && edge > 2) {
                    put(x, kHallY, z, "chiseled_polished_blackstone");
                } else if (off <= 1 && (z - kHallZ0) % 4 == 0) {
                    w_.set(x, kHallY, z, off == 0 ? gold : w_.id("polished_blackstone"));
                }
                if (rib && y_free(x, vault, z)) {
                    put(x, vault, z, "polished_blackstone_bricks");
                }
            }
        }
        for (int z = kHallZ0 + 11; z < kHallZ1 - 4; z += 12) {
            for (const int side : {-1, 1}) {
                column(mx + side * 11, z, side);
            }
        }
        face(mx, kHallZ0 + 1, Dir::south, 21);
        for (int z = kHallZ0 + 17; z < kHallZ1 - 10; z += 24) {
            face(kHallX0 + 1, z, Dir::east, 13);
            face(kHallX1 - 1, z, Dir::west, 13);
        }
        forge(mx);
        throne(mx);
        // Lamps on long chains down the middle.
        for (int z = kHallZ0 + 5; z < kHallZ1 - 3; z += 12) {
            int y = kHallY + 14;
            while (w_.get(mx, y + 1, z) == air) {
                ++y;
            }
            for (; y > kHallY + 13; --y) {
                put(mx, y, z, "iron_chain[axis=y]");
            }
            put(mx, y, z, "waxed_copper_block");
            for (const Dir d : all_dirs) {
                put(mx + dx(d), y, z + dz(d), "waxed_cut_copper");
                put(mx + dx(d), y - 1, z + dz(d), "lantern[hanging=true]");
            }
        }
    }

    bool y_free(int x, int y, int z) const { return w_.get(x, y, z) == air; }

    // Five wide with cut corners; a band of runes, and lava burning in niches behind bars.
    void column(int cx, int cz, int side) {
        for (int y = kHallY + 1; y_column(cx, y, cz); ++y) {
            const int h = y - kHallY;
            const bool foot = h <= 2, head = !y_free(cx, y + 3, cz);
            for (int a = -3; a <= 3; ++a) {
                for (int b = -3; b <= 3; ++b) {
                    const int far = std::max(std::abs(a), std::abs(b)), both = std::abs(a) + std::abs(b);
                    const bool wide = foot || head;
                    if (far > (wide ? 3 : 2) || both > (wide ? 5 : 3)) {
                        continue;
                    }
                    const bool band = h == 8 || h == 9 || h == 14;
                    w_.set(cx + a, y, cz + b, wide ? w_.id("polished_blackstone_bricks") : band ? w_.id(h == 14 ? "gold_block" : "chiseled_deepslate") : dwarf_.at(cx + a, y, cz + b));
                }
            }
            if (h >= 4 && h <= 6) {
                // The niche opens to the middle of the hall.
                const int x = cx - side * 2;
                if (h == 4) {
                    put(x + side, y, cz, "magma_block");
                }
                put(x + side, y, cz, h == 4 ? "lava[level=0]" : "air");
                put(x, y, cz, "iron_bars");
            }
        }
    }
    bool y_column(int x, int y, int z) const { return y < kHallY + 40 && y_free(x, y, z); }

    // A bearded face carved out of the end wall: helmet, brows, burning eyes, a nose, and a beard down to the floor.
    // Each letter is how far that part stands out; the left half mirrors the right.
    void face(int x, int z, Dir out, int high) {
        static constexpr std::array rows{
            "3332211", "3333321", "2222222", "4444433", "3.oo.33", "4.oo.22", "4222222", "5322222", "5433321",
            "4444432", "2mm4432", "3333332", "3434332", "3434321", "3434310", "2434210", "2343100", "1342000", "0231000", "0120000", "0010000"};
        const Mix skin = w_.mix({{"polished_andesite", 3}, {"andesite", 2}, {"stone", 1}});
        const Mix beard = w_.mix({{"waxed_exposed_cut_copper", 3}, {"waxed_exposed_copper", 1}, {"waxed_cut_copper", 1}});
        const Dir side = turn(out, 1);
        const int step = high >= 20 ? 1 : 0;
        for (int row = 0; row < high; ++row) {
            const std::string_view line = rows[static_cast<std::size_t>(std::min<int>(row, static_cast<int>(rows.size()) - 1))];
            for (int a = -6; a <= 6; ++a) {
                const char c = line[static_cast<std::size_t>(std::abs(a))];
                const int deep = c == '.' ? 1 : c == 'o' || c == 'm' ? 0 : c - '0';
                const int y = kHallY + high - row;
                for (int k = 0; k < deep + step; ++k) {
                    const int px = x + dx(out) * k + dx(side) * a, pz = z + dz(out) * k + dz(side) * a;
                    w_.set(px, y, pz, row < 3 ? w_.id(row == 2 ? "gold_block" : "polished_blackstone_bricks") : row == 3 || row > 8 ? beard.at(px, y, pz) : skin.at(px, y, pz));
                }
                if (c == 'o') {
                    // Eyes of fire, set deep.
                    const int k = deep + step - 1;
                    put(x + dx(out) * k + dx(side) * a, y, z + dz(out) * k + dz(side) * a, "shroomlight");
                } else if (c == 'm') {
                    put(x + dx(side) * a, y, z + dz(side) * a, "magma_block");
                }
            }
        }
    }

    void forge(int mx) {
        // Along the east wall at the south end: a lava pool, hearths, anvils and racks.
        for (int z = kHallZ1 - 16; z <= kHallZ1 - 6; ++z) {
            for (int x = kHallX1 - 5; x <= kHallX1 - 1; ++x) {
                const bool rim = x == kHallX1 - 5 || z == kHallZ1 - 16 || z == kHallZ1 - 6;
                put(x, kHallY + 1, z, rim ? "polished_blackstone_bricks" : "lava[level=0]");
            }
            for (int h = 2; h <= 9; ++h) {
                put(kHallX1 - 1, kHallY + h, z, h < 4 && z % 3 == 0 ? "blast_furnace[facing=west,lit=true]" : "bricks");
            }
        }
        static constexpr std::array tools{"anvil[facing=west]", "smithing_table", "grindstone[face=floor,facing=west]", "water_cauldron[level=3]", "anvil[facing=west]", "stonecutter[facing=west]"};
        for (int i = 0; i < 6; ++i) {
            put(kHallX1 - 8, kHallY + 1, kHallZ1 - 16 + i * 2, tools[static_cast<std::size_t>(i)]);
        }
        for (int i = 0; i < 5; ++i) {
            put(mx + 9 + i, kHallY + 1, kHallZ1 - 2, i % 2 == 0 ? "raw_iron_block" : "coal_block");
            put(mx + 9 + i, kHallY + 2, kHallZ1 - 2, i == 2 ? "raw_gold_block" : "air");
        }
        // Long tables for the smiths across from it.
        for (int z = kHallZ1 - 18; z <= kHallZ1 - 5; ++z) {
            put(kHallX0 + 5, kHallY + 1, z, "dark_oak_slab[type=top]");
            put(kHallX0 + 4, kHallY + 1, z, "dark_oak_stairs[facing=west,half=bottom]");
            put(kHallX0 + 6, kHallY + 1, z, "dark_oak_stairs[facing=east,half=bottom]");
            if (z % 4 == 0) {
                put(kHallX0 + 5, kHallY + 2, z, "lantern[hanging=false]");
            }
        }
    }

    void throne(int mx) {
        // Before the great face: steps, and a seat between two braziers.
        const int z = kHallZ0 + 8;
        for (int k = 0; k < 3; ++k) {
            for (int a = -4 + k; a <= 4 - k; ++a) {
                for (int b = -2 + k; b <= 2 - k; ++b) {
                    put(mx + a, kHallY + 1 + k, z + b, b == 2 - k ? "polished_blackstone_brick_stairs[facing=north,half=bottom]" : "polished_blackstone_bricks");
                }
            }
        }
        put(mx, kHallY + 4, z, "polished_blackstone_brick_stairs[facing=north,half=bottom]");
        put(mx, kHallY + 4, z - 1, "gold_block");
        put(mx, kHallY + 5, z - 1, "chiseled_polished_blackstone");
        for (const int a : {-6, 6}) {
            put(mx + a, kHallY + 1, z + 1, "polished_blackstone_bricks");
            put(mx + a, kHallY + 2, z + 1, "campfire[lit=true,signal_fire=false]");
        }
    }

    // ---- Dungeon and hidden stair ----

    static constexpr int kDungeonX0 = 243, kDungeonX1 = 273, kDungeonZ0 = 56, kDungeonZ1 = 79;

    void dungeon() {
        const int y = plan_.castle_y - 12;
        for (int z = kDungeonZ0; z <= kDungeonZ1; ++z) {
            for (int x = kDungeonX0; x <= kDungeonX1; ++x) {
                const bool edge = x == kDungeonX0 || x == kDungeonX1 || z == kDungeonZ0 || z == kDungeonZ1;
                for (int h = 0; h <= 6; ++h) {
                    w_.set(x, y + h, z, edge || h == 0 || h >= 5 ? cell_.at(x, y + h, z) : air);
                }
            }
        }
        // Cells on both sides of a passage, behind bars, each with a gate, straw and a chain.
        for (int i = 0; i < 6; ++i) {
            const int x0 = kDungeonX0 + i * 5;
            for (const bool north : {true, false}) {
                const int front = north ? kDungeonZ0 + 6 : kDungeonZ0 + 12;
                const int back = north ? kDungeonZ0 + 1 : kDungeonZ0 + 17;
                for (int z = std::min(front, back); z <= std::max(front, back); ++z) {
                    for (int h = 1; h <= 4; ++h) {
                        w_.set(x0 + 5, y + h, z, cell_.at(x0 + 5, y + h, z));
                    }
                }
                if (!north) {
                    for (int x = x0; x <= x0 + 5; ++x) {
                        for (int h = 1; h <= 4; ++h) {
                            w_.set(x, y + h, back + 1, cell_.at(x, y + h, back + 1));
                        }
                    }
                }
                for (int x = x0 + 1; x <= x0 + 4; ++x) {
                    for (int h = 1; h <= 4; ++h) {
                        const bool gate = x == x0 + 2;
                        if (gate && h <= 2) {
                            put(x, y + h, front, std::format("iron_door[facing={},half={},hinge=left,open=true,powered=false]", north ? "south" : "north", h == 1 ? "lower" : "upper"));
                        } else {
                            put(x, y + h, front, "iron_bars");
                        }
                    }
                }
                put(x0 + 1, y + 1, back, i % 2 == 0 ? "hay_block[axis=x]" : "brown_carpet");
                put(x0 + 4, y + 1, back, i % 3 == 0 ? "cauldron" : "decorated_pot[facing=south]");
                put(x0 + 3, y + 4, back, "iron_chain[axis=y]");
                put(x0 + 3, y + 3, back, "iron_chain[axis=y]");
            }
            put(x0 + 3, y + 4, kDungeonZ0 + 9, "lantern[hanging=true]");
        }
        // Down from the kitchen, and through to the passage between the cells.
        const int z = kDungeonZ1 - 3;
        flight(w_, kDungeonX0 + 2, y, z, Dir::east, 12, 2, "stone_brick", cell_);
        for (int zz = kDungeonZ0 + 8; zz <= z + 1; ++zz) {
            for (int h = 1; h <= 4; ++h) {
                w_.set(kDungeonX0 + 1, y + h, zz, air);
            }
        }
        for (int h = 1; h <= 4; ++h) {
            w_.set(kDungeonX0 + 2, y + h, kDungeonZ0 + 9, air);
        }
        // The guard's corner by the stair, and a rail round the opening in the kitchen floor.
        put(kDungeonX1 - 2, y + 1, z, "spruce_fence");
        put(kDungeonX1 - 2, y + 2, z, "brown_carpet");
        put(kDungeonX1 - 3, y + 1, z, "spruce_stairs[facing=west,half=bottom]");
        put(kDungeonX1 - 5, y + 1, z + 1, "barrel[facing=up]");
        put(kDungeonX1 - 2, y + 4, z, "lantern[hanging=true]");
        for (int x = kDungeonX0 + 9; x <= kDungeonX0 + 13; ++x) {
            put(x, plan_.castle_y + 1, z - 1, "iron_bars");
            put(x, plan_.castle_y + 1, z + 2, "iron_bars");
        }
        put(kDungeonX0 + 9, plan_.castle_y + 1, z, "iron_bars");
        put(kDungeonX0 + 9, plan_.castle_y + 1, z + 1, "iron_bars");
    }

    // One cell's back wall has a hole behind the straw. Whoever dug it broke into something far older.
    void hidden_route() {
        const int y = plan_.castle_y - 12;
        constexpr int z = 45;  // between two of the faces in the hall's west wall
        passage({kDungeonX1 - 3, y, kDungeonZ0 + 2}, {kHallX0 + 2, kHallY, z}, false, dwarf_, "deepslate_brick");
        // A slab hangs low over the hole at the prison end; the other has a carved frame.
        for (int w = 0; w <= 1; ++w) {
            put(kDungeonX1 - 3 + w, y + 3, kDungeonZ0, "cobblestone_slab[type=top]");
        }
        for (int h = 1; h <= 4; ++h) {
            for (const int w : {-1, 2}) {
                put(kHallX0 + 1, kHallY + h, z + w, h == 4 ? "gold_block" : "polished_blackstone_bricks");
            }
        }
        for (int w = 0; w <= 1; ++w) {
            put(kHallX0 + 1, kHallY + 4, z + w, "chiseled_polished_blackstone");
        }
    }

    World& w_;
    const CityPlan& plan_;
    std::uint64_t seed_;
    Rng rng_;
    Mix brick_, path_, cell_, dwarf_;
    Map<int> level_{0};         // the sewer walkway's height over each column, or 0
    std::vector<Spot> along_;   // down the middle of every sewer
};

}  // namespace

void build_underground(World& world, const CityPlan& plan, std::uint64_t seed) { Underground(world, plan, seed).build(); }
