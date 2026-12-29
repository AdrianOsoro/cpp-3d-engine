// The outer walls. Everything is laid out along the wall (WallSpot::i), so a bay has the same number of blocks at any angle.
#include <algorithm>
#include <array>
#include <cmath>

#include "real/site.hpp"

namespace real::built {

Mix mix_of(World& world, const std::vector<std::pair<std::string, double>>& parts) {
    std::vector<std::pair<BlockId, double>> blocks;
    for (const auto& [name, weight] : parts) {
        blocks.emplace_back(world.id(name), weight);
    }
    return Mix(std::move(blocks));
}

namespace {

constexpr int kLookOut = 16;   // how far a wall looks for a street
constexpr int kVeranda = 3;    // its depth over the footpath
constexpr int kMostSteps = 6;  // outside or inside a door that does not lie level with the footpath
constexpr double kUnit = 7;    // width of a shop

// Where a place along a face falls in the rhythm of its windows. Bays are centred; what is left over is wall at both ends.
struct Bay {
    int count = 0, size = 0;
    int number = -1, at = -1;  // -1: in the wall at an end
    bool window = false;
};
Bay bay_of(int i, int count, int bay, int wide) {
    Bay b{count / bay, bay};
    if (b.count == 0 && count >= wide + 2) {
        b.count = 1;
        b.size = count;
    }
    const int place = i - (count - b.count * b.size) / 2;
    if (b.count == 0 || place < 0 || place >= b.count * b.size) {
        return b;
    }
    b.number = place / b.size;
    b.at = place % b.size;
    const int left = (b.size - wide + 1) / 2;
    b.window = b.at >= left && b.at < left + wide && i > 0 && i < count - 1;
    return b;
}

// How many steps out from the wall the next street begins; 0 if none is near or another building stands between.
int steps_to_street(const Job& job, const WallSpot& s) {
    for (int n = 1; n <= kLookOut; ++n) {
        const int x = static_cast<int>(std::floor(s.x + 0.5 + s.nx * n)), z = static_cast<int>(std::floor(s.z + 0.5 + s.nz * n));
        const int other = job.field.owner(x, z);
        if (other != -1 && other != job.index) {
            return 0;
        }
        if (job.field.street(x, z) <= 0.5F) {
            return n;
        }
    }
    return 0;
}

// Up to this height, from the base, a neighbour hides the wall.
int hidden_to(const Job& job, const WallSpot& s) {
    int most = -100;
    for (int n = 1; n <= 2; ++n) {
        const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out);
        const int other = job.field.owner(x, z);
        if (other == job.index) {
            break;
        }
        if (other != -1) {
            const Building& o = job.tile.buildings[static_cast<std::size_t>(other)];
            if (o.from < 3 || o.part) {
                most = std::max(most, ground_y(job.tile, x, z) + static_cast<int>(std::lround(o.height)) - job.base);
            }
        }
    }
    return most;
}

class Walls {
public:
    explicit Walls(Job& job)
        : j_(job), l_(job.look), wall_(mix_of(job.world, job.look.wall)), trim_(job.id(l_.trim)), plinth_(job.id(l_.plinth)), glass_(job.id(l_.glass)), spandrel_(job.id(l_.spandrel)),
          mullion_(job.id(l_.mullion)), rail_(job.id("light_gray_stained_glass_pane")),
          puzzle_{job.id("cut_sandstone"), job.id("light_gray_concrete"), job.id("polished_andesite"), job.id("red_sandstone")} {
    }

    void build() {
        for (const WallSpot& s : j_.shape.walls) {
            if (j_.near_region(s.x, s.z, kVeranda + 1)) {
                column(s);
            }
        }
    }

private:
    void column(const WallSpot& s) {
        const Face& face = j_.shape.faces[static_cast<std::size_t>(s.face)];
        const int start = j_.starts_at(s.x, s.z), hidden = hidden_to(j_, s);
        const int outside = ground_y(j_.tile, s.x + dx(s.out), s.z + dz(s.out)) - j_.base;
        if (start == 0) {
            for (int h = std::min({0, outside, ground_y(j_.tile, s.x, s.z) - j_.base}) - 1; h <= 0; ++h) {
                set(s, h, plinth_);
            }
        }
        const Bay b = bay_of(s.i, face.count, l_.bay, l_.wide);
        const bool corner = s.i == 0 || s.i == face.count - 1;
        const int storeys = static_cast<int>(j_.floors.size()) - 1;
        const bool street = steps_to_street(j_, s) > 0;
        if (l_.open_sides && (!street || l_.use_ground == Use::empty)) {
            constexpr int kPosts = 6;
            for (int h = start + 1; h <= j_.deck(); ++h) {
                set(s, h, h >= j_.deck() || corner || s.i % kPosts == 0 ? trim_ : air);
            }
            return;
        }
        for (int k = 0; k < storeys; ++k) {
            const int low = j_.floors[static_cast<std::size_t>(k)], high = j_.floors[static_cast<std::size_t>(k) + 1];
            for (int h = std::max(low, start) + 1; h <= high; ++h) {
                const BlockId wall = wall_.at(s.x, j_.base + h, s.z);
                set(s, h, h <= hidden || h <= outside ? wall : l_.windows == Windows::triangles ? puzzle(s, h) : part(b, corner, k, h - low, high - low, wall));
            }
            if (high > hidden && low >= start) {
                relief(s, b, corner, k, low, high, k == storeys - 1, street);
            }
        }
    }

    void set(const WallSpot& s, int h, BlockId block) { j_.world.set(s.x, j_.base + h, s.z, block); }

    // One block of the wall: storey k, `at` above its floor block, the storey being `tall`.
    BlockId part(const Bay& b, bool corner, int k, int at, int tall, BlockId wall) const {
        const int top = tall - at;  // 0 for the edge of the next floor
        if (corner && l_.windows != Windows::curtain) {
            return l_.pilasters || l_.style == Style::brick_house ? trim_ : wall;
        }
        switch (l_.windows) {
            case Windows::none: return b.at == 0 && l_.pilasters ? trim_ : wall;
            case Windows::curtain: return top == 0 ? spandrel_ : corner || b.at <= 0 ? mullion_ : glass_;
            case Windows::bands: return top == 0 && l_.bands ? trim_ : at >= 2 && b.at > 0 ? glass_ : wall;
            case Windows::grid: return top == 0 && l_.bands ? trim_ : b.window && at >= (k > 0 ? 1 : 2) ? glass_ : wall;
            case Windows::sash: return top == 0 && l_.bands ? trim_ : b.window && at >= 2 && at <= 3 ? glass_ : wall;
            case Windows::arched: return top == 0 && l_.bands ? trim_ : b.window && at >= 2 && at <= 4 && top > 0 ? glass_ : wall;
            case Windows::wide: return b.window && at >= 2 && at <= 3 && top > 0 ? glass_ : wall;
            case Windows::lancet: return top == 0 ? trim_ : b.window && at >= 3 && top >= 2 && at <= 12 ? (at % 5 == 0 ? trim_ : glass_) : wall;
            case Windows::triangles:
            case Windows::loft: return b.window && at >= 2 && top > 0 ? glass_ : wall;
        }
        return wall;
    }

    // Triangles three high, each of one material.
    BlockId puzzle(const WallSpot& s, int h) const {
        const int row = h / 3, in = h % 3, a = (2 * s.i + in + (row % 2) * 3) / 6, b = (2 * s.i - in + 6 + (row % 2) * 3) / 6;
        const std::uint64_t lot = hash_at(j_.seed ^ static_cast<std::uint64_t>(s.face), a, row, b) % 16;
        return lot < 5 ? puzzle_[0] : lot < 9 ? puzzle_[1] : lot < 12 ? puzzle_[2] : lot < 15 ? glass_ : puzzle_[3];
    }

    // What stands out from the wall and throws a shadow. Whole blocks only: slabs and stairs along a slanted wall look like saws.
    void relief(const WallSpot& s, const Bay& b, bool corner, int k, int low, int high, bool top, bool street) {
        const int x = s.x + dx(s.out), z = s.z + dz(s.out);
        // Along a slanted wall anything that stands out looks like a saw: there bands and pilasters lie in the wall.
        const bool monument = l_.style == Style::civic || l_.style == Style::station || l_.style == Style::church;
        if (!monument && std::min(std::abs(s.nx), std::abs(s.nz)) > 0.12) {
            for (int h = std::max(low, 0) + 1; h <= high; ++h) {
                if ((l_.cornice && top && street && h == high) || (l_.pilasters && b.at == 0 && k > 0)) {
                    set(s, h, trim_);
                }
            }
            balcony(s, b, corner, k, low);
            return;
        }
        if (l_.cornice && top && street) {
            j_.jut(x, high, z, trim_);
        }
        if (l_.pilasters && (b.at == 0 || corner) && !(k == 0 && l_.shops && l_.windows != Windows::none)) {
            for (int h = std::max(low, 0) + 1; h < high + (top && l_.cornice && street ? 0 : 1); ++h) {
                j_.jut(x, h, z, trim_);
            }
        }
        if (l_.fins && b.at == 0 && k > 0) {
            for (int h = low + 1; h <= high; ++h) {
                j_.jut(x, h, z, mullion_);
            }
        }
        balcony(s, b, corner, k, low);
    }

    void balcony(const WallSpot& s, const Bay& b, bool corner, int k, int low) {
        const int x = s.x + dx(s.out), z = s.z + dz(s.out);
        const bool here = l_.balconies == Balconies::all ? b.at > 0 : l_.balconies == Balconies::some && b.number % 2 == 0;
        if (here && k > 0 && !corner) {
            const int fx = x + dx(s.out), fz = z + dz(s.out);
            j_.jut(x, low, z, trim_);
            j_.jut(fx, low, fz, trim_);
            j_.jut(fx, low + 1, fz, rail_);
            if (b.at <= 1 || b.at == b.size - 1) {
                j_.jut(x, low + 1, z, rail_);
            }
        }
    }

    Job& j_;
    const Look& l_;
    Mix wall_;
    BlockId trim_, plinth_, glass_, spandrel_, mullion_, rail_;
    std::array<BlockId, 4> puzzle_{};
};

// Ground floor on the street: doors, shop windows, awnings.
class Front {
public:
    explicit Front(Job& job) : j_(job), l_(job.look) {}

    void build() {
        if (j_.from > 0 || (l_.open_sides && l_.use_ground == Use::empty)) {
            return;  // a bridge, or a canopy one walks under anywhere
        }
        const Shape& shape = j_.shape;
        constexpr int kReach = 9;  // of anything a front puts before it
        for (const WallSpot& s : shape.walls) {
            if (!j_.near_region(s.x, s.z, kReach) || j_.starts_at(s.x, s.z) > 0) {
                continue;
            }
            const int street = steps_to_street(j_, s);
            if ((l_.shops || (l_.use_ground == Use::lobby && l_.windows != Windows::none)) && street > 0 && !shape.faces[static_cast<std::size_t>(s.face)].courtyard) {
                shop_front(s);
            }
            if (l_.veranda && street > kVeranda) {
                veranda(s);
            }
        }
        if (l_.use_ground == Use::shops && j_.front >= 0) {
            unit_doors();
        }
        // A long wall on a street has a way in of its own.
        constexpr int kLong = 16;
        for (const WallSpot& s : shape.walls) {
            const Face& face = shape.faces[static_cast<std::size_t>(s.face)];
            if (s.face != j_.front && face.count >= kLong && !face.courtyard && s.i == face.count / 2 && j_.near_region(s.x, s.z, kReach) && steps_to_street(j_, s) > 0) {
                enter(s, l_.wood);
            }
        }
        if (j_.door >= 0) {
            enter(shape.walls[static_cast<std::size_t>(j_.door)], l_.style == Style::glass_tower || l_.style == Style::office ? "pale_oak" : l_.wood);
        }
    }

private:
    int unit(const WallSpot& s) const { return static_cast<int>(std::floor(j_.axis.u(s.x, s.z) / kUnit)); }
    std::uint64_t dice(int n) const { return hash_at(j_.seed, n, 3, 9); }
    const std::string* name_of_unit(int number) const {
        const bool known = number >= 0 && static_cast<std::size_t>(number) < j_.units.size() && !j_.units[static_cast<std::size_t>(number)].name.empty();
        return known ? &j_.units[static_cast<std::size_t>(number)].name : nullptr;
    }
    // The colour over a shop: its own if it is one of the well-known ones.
    std::string board(int number) const {
        struct Brand {
            std::string_view name, colour;
        };
        static constexpr std::array<Brand, 22> kBrands{{{"Coles", "red"}, {"Woolworths", "green"}, {"ALDI", "blue"}, {"7-Eleven", "orange"}, {"McDonald", "red"}, {"Hungry Jack", "red"}, {"KFC", "red"}, {"Subway", "green"},
                                                        {"Commonwealth", "yellow"}, {"ANZ", "blue"}, {"Westpac", "red"}, {"NAB", "black"}, {"Australia Post", "red"}, {"Chemist Warehouse", "blue"}, {"Priceline", "pink"},
                                                        {"JB Hi-Fi", "yellow"}, {"Kmart", "blue"}, {"Target", "red"}, {"Officeworks", "blue"}, {"Bunnings", "green"}, {"Telstra", "light_blue"}, {"Optus", "cyan"}}};
        if (const std::string* name = name_of_unit(number)) {
            for (const Brand& b : kBrands) {
                if (name->contains(b.name)) {
                    return std::string(b.colour) + "_concrete";
                }
            }
        }
        static constexpr std::array<std::string_view, 9> kBoards{"black", "green", "white", "red", "blue", "gray", "brown", "cyan", "yellow"};
        return std::string(kBoards[dice(number) % kBoards.size()]) + "_concrete";
    }

    void set(const WallSpot& s, int h, std::string_view block) { j_.world.set(s.x, j_.base + h, s.z, j_.id(block)); }

    void shop_front(const WallSpot& s) {
        const Face& face = j_.shape.faces[static_cast<std::size_t>(s.face)];
        const int outside = ground_y(j_.tile, s.x + dx(s.out), s.z + dz(s.out)) - j_.base;
        const int tall = l_.use_ground == Use::hall_shop ? std::min(6, j_.deck() - 1) : j_.floors[1];
        const bool main = s.face == j_.front;
        const int number = main ? unit(s) : 40 + s.i / static_cast<int>(kUnit);
        const bool pier = s.i == 0 || s.i == face.count - 1 || (main ? j_.axis.u(s.x, s.z) - number * kUnit < 1 : s.i % static_cast<int>(kUnit) == 0);
        const bool glassy = l_.style == Style::glass_tower;
        for (int h = std::max(1, outside + 1); h < tall; ++h) {
            if (pier) {
                set(s, h, glassy ? l_.mullion : l_.trim);
            } else if (h == tall - 1 && l_.shops) {
                set(s, h, board(number));
            } else if (h == 1 && l_.shops && l_.style == Style::victorian) {
                set(s, h, dice(number) % 2 == 0 ? "dark_oak_planks" : "polished_blackstone");
            } else {
                set(s, h, glassy ? l_.glass : "glass");
            }
        }
    }

    void veranda(const WallSpot& s) {
        const int number = unit(s);
        const bool home = l_.style == Style::terrace, storeyed = j_.floors.size() > 2;
        static constexpr std::array<const char*, 4> kIron{"waxed_oxidized_cut_copper", "light_gray_concrete", "gray_concrete", "granite"};
        const BlockId roof = j_.id(slab(home ? kIron[j_.seed / 13 % kIron.size()] : dice(number) % 2 == 0 ? kIron[0] : kIron[1], true));
        const BlockId bars = j_.id("iron_bars"), floor = j_.id(l_.trim);
        const BlockId edge = home || l_.lace ? bars : j_.id(slab(board(number), true));
        const BlockId post = home || l_.lace ? j_.id("warped_fence") : bars;
        const int deep = home ? 2 : kVeranda, h = home ? l_.ground : kClear;
        for (int n = 1; n <= deep; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out);
            if (j_.field.street(x, z) < 0.5F) {
                return;
            }
            // Where the street climbs along the front, the roof ends before it is too low to walk under.
            constexpr int kHead = 3, kFree = 2;
            const int ground = ground_y(j_.tile, x, z) - j_.base;
            if (h - ground < kHead) {
                return;
            }
            j_.jut(x, h, z, home && storeyed ? floor : roof);
            if (home && storeyed) {
                j_.jut(x, j_.floors[2], z, roof);
            }
            if (n < deep) {
                continue;
            }
            if (h - 1 - ground >= kHead) {
                j_.jut(x, h - 1, z, edge);
            }
            // Posts leave two blocks to walk on either side of them.
            const double off = n * std::abs(s.nx * dx(s.out) + s.nz * dz(s.out));  // straight out from the wall
            const bool posted = s.i % 5 == 0 && (off > kFree + 0.95 || j_.field.street(x, z) > kFree + 0.8F);
            for (int y = ground + 1; posted && y < h; ++y) {
                j_.jut(x, y, z, post, true);
            }
            if (home && storeyed) {
                j_.jut(x, h + 1, z, bars);
                j_.jut(x, j_.floors[2] - 1, z, bars);
                for (int y = h + 1; posted && y < j_.floors[2]; ++y) {
                    j_.jut(x, y, z, post);
                }
            }
        }
        if (!home && s.i % 6 == 3 && h - 1 - ground_y(j_.tile, s.x + 2 * dx(s.out), s.z + 2 * dz(s.out)) + j_.base >= 3) {
            j_.jut(s.x + 2 * dx(s.out), h - 1, s.z + 2 * dz(s.out), j_.id("lantern[hanging=true,waterlogged=false]"), true);
        }
    }

    // One door for each shop, near its middle.
    void unit_doors() {
        std::vector<std::pair<int, const WallSpot*>> best;
        const auto off = [&](const WallSpot& s) { return std::abs(j_.axis.u(s.x, s.z) - (unit(s) + 0.5) * kUnit); };
        for (const WallSpot& s : j_.shape.walls) {
            if (s.face != j_.front || !j_.near_region(s.x, s.z, 9) || !can_enter(j_, s) || off(s) > 2 || steps_to_street(j_, s) == 0) {
                continue;
            }
            const auto found = std::ranges::find(best, unit(s), &std::pair<int, const WallSpot*>::first);
            if (found == best.end()) {
                best.emplace_back(unit(s), &s);
            } else if (off(s) < off(*found->second)) {
                found->second = &s;
            }
        }
        for (const auto& [number, s] : best) {
            enter(*s, dice(number) % 2 == 0 ? "dark_oak" : "spruce");
            if (const std::string* name = name_of_unit(number)) {
                name_plate(*s, *name);
            }
        }
    }

    void name_plate(const WallSpot& beside, const std::string& name) {
        for (const WallSpot& s : j_.shape.walls) {
            const int x = s.x + dx(s.out), z = s.z + dz(s.out), y = j_.base + 3;
            if (s.face != beside.face || std::abs(s.i - beside.i) != 1 || s.out != beside.out || !j_.mine(x, z) || j_.field.owner(x, z) != -1 || ground_y(j_.tile, x, z) >= y - 1) {
                continue;
            }
            j_.world.set(x, y, z, j_.id("oak_wall_sign[facing=" + std::string(name_of(s.out)) + ",waterlogged=false]"));
            j_.world.set(s.x, y, s.z, j_.id(l_.trim));  // a sign wants something solid behind it
            j_.world.write_on(x, y, z, sign_of(name));
            if (j_.signs != nullptr) {
                j_.signs->push_back({x, y, z, name});
            }
            return;
        }
    }

    // A door in the wall, with steps to it from the footpath, or down from it inside if the street lies higher.
    void enter(const WallSpot& s, const std::string& wood) {
        if (!can_enter(j_, s)) {
            return;
        }
        const int ox = s.x + dx(s.out), oz = s.z + dz(s.out);
        const int outside = ground_y(j_.tile, ox, oz) - j_.base;
        if (outside > j_.floors[1] - 3 || outside < -kMostSteps) {
            return;
        }
        // Steps go down into the footpath only where two blocks of it stay free; elsewhere they lie behind a lower door.
        constexpr float kFootpathFree = 2.5F;
        bool room = true;
        for (int n = 1; n <= -outside + 1 && outside < 0; ++n) {
            room = room && j_.field.street(s.x + n * dx(s.out), s.z + n * dz(s.out)) > kFootpathFree;
        }
        for (int n = 1; n <= -outside + 1 && !room; ++n) {
            if (!j_.shape.inner(s.x - n * dx(s.out), s.z - n * dz(s.out))) {
                return;
            }
        }
        const int sill = room ? std::max(0, outside) : outside;
        World& w = j_.world;
        const auto column = [&](int x, int z, int low, int high, BlockId block) {
            for (int h = low; h <= high; ++h) {
                w.set(x, j_.base + h, z, block);
            }
        };
        const BlockId stone = j_.id(l_.plinth);
        w.set(s.x, j_.base + sill, s.z, stone);
        w.set(s.x, j_.base + sill + 1, s.z, j_.id(door(wood, opposite(s.out), false)));
        w.set(s.x, j_.base + sill + 2, s.z, j_.id(door(wood, opposite(s.out), true)));
        const BlockId down = j_.id(stair(l_.step, s.out)), floor = j_.id(l_.floor);
        for (int n = 1; n <= sill && j_.shape.inner(s.x - n * dx(s.out), s.z - n * dz(s.out)); ++n) {
            const int x = s.x - n * dx(s.out), z = s.z - n * dz(s.out);
            column(x, z, 1, sill - n, floor);
            w.set(x, j_.base + sill - n + 1, z, down);
            column(x, z, sill - n + 2, std::min(j_.floors[1] - 1, sill + 3), air);
        }
        const BlockId up = j_.id(stair(l_.step, opposite(s.out)));
        for (int n = 1; n <= -outside + 1 && !room; ++n) {
            const int x = s.x - n * dx(s.out), z = s.z - n * dz(s.out), h = std::min(0, outside + n);
            w.set(x, j_.base + h - 1, z, stone);
            w.set(x, j_.base + h, z, n <= -outside ? up : floor);
            column(x, z, h + 1, h + 3, air);
        }
        for (int n = 1; n <= -outside + 2 && room; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out), ground = ground_y(j_.tile, x, z) - j_.base;
            const int h = 1 - n;  // the first step is level with the floor
            if (h <= ground || j_.field.owner(x, z) != -1) {
                break;
            }
            column(x, z, ground, h - 1, stone);
            w.set(x, j_.base + h, z, n == 1 ? stone : up);
            column(x, z, h + 1, h + 3, air);
        }
        if (l_.style == Style::weatherboard || l_.style == Style::brick_house) {
            const BlockId roof = j_.id(l_.roof_slab + "[type=bottom,waterlogged=false]");
            for (int across = -1; across <= 1; ++across) {
                for (int n = 1; n <= 2; ++n) {
                    j_.jut(s.x + n * dx(s.out) + across * dx(turn(s.out, 1)), sill + 3, s.z + n * dz(s.out) + across * dz(turn(s.out, 1)), roof);
                }
            }
        }
    }

    Job& j_;
    const Look& l_;
};

}  // namespace

bool can_enter(const Job& j, const WallSpot& s) {
    const int ox = s.x + dx(s.out), oz = s.z + dz(s.out);
    return j.shape.inner(s.x - dx(s.out), s.z - dz(s.out)) && j.field.owner(ox, oz) == -1 && j.shape.cell(ox, oz) == Cell::outside;
}

int street_beyond(const Job& job, const WallSpot& s) { return steps_to_street(job, s); }

void Job::jut(int x, int h, int z, BlockId block, bool low) const {
    if (!mine(x, z) || shape.cell(x, z) != Cell::outside) {
        return;
    }
    const int y = base + h, other = field.owner(x, z), ground = ground_y(tile, x, z);
    if (y <= ground || (other != -1 && y <= ground + static_cast<int>(std::lround(tile.buildings[static_cast<std::size_t>(other)].height)) + 1)) {
        return;
    }
    // Trams and trucks need room over the carriageway; people need it at its edge.
    if (field.street(x, z) < 0 ? y < ground + 6 : !low && field.street(x, z) < 1.5F && y < ground + 3) {
        return;
    }
    world.set(x, y, z, block);
}

int Job::starts_at(int x, int z) const {
    const int below = field.owner(x, z) == index ? field.under(x, z) : -1;
    if (below == -1 || tile.buildings[static_cast<std::size_t>(below)].from >= static_cast<float>(high)) {
        return lowest;
    }
    return std::max(lowest, static_cast<int>(std::lround(tile.buildings[static_cast<std::size_t>(below)].height)));
}

void build_walls(Job& job) { Walls(job).build(); }
void build_ground_front(Job& job) { Front(job).build(); }

::SignText sign_of(std::string_view name, Dye ink) {
    ::SignText text;
    text.front.ink = ink;
    constexpr std::size_t kWide = 15;
    std::size_t line = 0;
    auto& lines = text.front.lines;
    while (!name.empty()) {
        const std::size_t end = std::min(name.find(' '), name.size());
        std::size_t cut = std::min(end, kWide);
        while (cut > 0 && cut < name.size() && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) {
            --cut;  // never through the middle of a letter
        }
        const std::string word(name.substr(0, cut));
        if (!lines[line].empty() && lines[line].size() + 1 + word.size() > kWide && ++line == lines.size()) {
            break;
        }
        lines[line] += (lines[line].empty() ? "" : " ") + word;
        name.remove_prefix(std::min(end + 1, name.size()));
    }
    return text;
}

}  // namespace real::built
