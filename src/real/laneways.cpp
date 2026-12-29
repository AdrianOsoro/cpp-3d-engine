#include "real/laneways.hpp"

#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "core/connect.hpp"
#include "real/house_field.hpp"
#include "real/streets.hpp"

namespace real::laneways {

namespace {

struct Character {
    std::string_view name;
    bool paint = false, cafes = false;
    int painted_up_to = 5;  // blocks above the ground
};
constexpr std::array kLanes{
    Character{"Hosier Lane", true, false, 7}, Character{"Rutledge Lane", true, false, 7},  Character{"AC/DC Lane", true, false, 5},
    Character{"Duckboard Place", true, false, 5}, Character{"Croft Alley", true, false, 5}, Character{"Union Lane", true, false, 6},
    Character{"Presgrave Place", true, false, 3}, Character{"Caledonian Lane", true, false, 4}, Character{"Centre Place", true, true, 3},
    Character{"Degraves Street", false, true},    Character{"Degraves Place", false, false},    Character{"Block Place", false, true},
    Character{"Hardware Lane", false, true},      Character{"Hardware Street", false, true},
};
const Character* character_of(const Way& way) {
    for (const Character& c : kLanes) {
        if (way.name == c.name) {
            return &c;
        }
    }
    return nullptr;
}

constexpr int kBeside = 4;  // how far a wall may stand from the edge of the lane

class Dresser {
public:
    Dresser(World& world, const Ground& g) : world_(world), g_(g), s_(*g.survey), houses_(houses_of(s_)) {
        for (const std::string_view name : {"polished_tuff", "polished_tuff", "tuff_bricks", "andesite"}) {
            setts_[count_++] = paver(world, name, name == "tuff_bricks" ? "tuff_brick_slab" : std::string(name) + "_slab");
        }
        drain_ = paver(world, "polished_deepslate", "polished_deepslate_slab");
    }

    void go() {
        for (int z = world_.z0(); z < world_.z0() + region_size; ++z) {
            for (int x = world_.x0(); x < world_.x0() + region_size; ++x) {
                const Near* near = lane_at(x, z);
                if (near == nullptr || near->out > kBeside) {
                    continue;
                }
                const Course& c = s_.courses[static_cast<std::size_t>(near->course)];
                const Character* kind = character_of(*c.way);
                if (kind == nullptr || c.storey != 0) {
                    continue;
                }
                const Cover cover = houses_.at(x, z) != 0 && near->out > 0 ? Cover::building : g_.cover.at(x, z);
                // Up to the walls all is paved; grass shows only where the map knows no surface.
                const bool gap = cover == Cover::green && s_.area.at(x, z) < 0;
                if (gap || (near->out <= 0 && (cover == Cover::lane || cover == Cover::path || cover == Cover::footpath))) {
                    pave(world_, x, z, g_.top.at(x, z), std::abs(near->side) <= slant(c.ahead(near->s)) && !gap ? drain_ : setts_[hash_at(kSeed, x, 0, z) % count_]);
                }
                if (cover != Cover::building && cover != Cover::water) {
                    beside_walls(x, z, *near, c, *kind);
                }
            }
        }
        for (const Way& way : s_.tile->ways) {
            if (way.name.ends_with(" Arcade") && way.points.size() > 1) {
                entrance(way, way.points.front(), way.points.back());
                entrance(way, way.points.back(), way.points.front());
            }
        }
    }

private:
    static constexpr std::uint64_t kSeed = 0x1a9e;

    bool house(int x, int z) const { return houses_.has(x, z) && houses_.at(x, z) != 0; }

    // Where the map's line through an arcade comes out of the house: a frame of pale stone with the name over it, lamps on
    // both sides and black and white tiles before it. Doors and shop windows stay.
    void entrance(const Way& way, Metres end, Metres from) {
        const double long_ = distance(end, from);
        if (long_ < 0.1) {
            return;
        }
        const Metres ahead{(end.x - from.x) / long_, (end.z - from.z) / long_};
        constexpr int kSeek = 5, kHalf = 2, kHigh = 4;
        const Dir out = std::abs(ahead.x) > std::abs(ahead.z) ? (ahead.x > 0 ? Dir::east : Dir::west) : (ahead.z > 0 ? Dir::south : Dir::north);
        int x = column(end.x), z = column(end.z);
        if (house(x, z)) {
            for (int k = 0; k < kSeek && house(x, z); ++k) {
                x += dx(out), z += dz(out);
            }
        } else {
            for (int k = 0; k < kSeek && !house(x - dx(out), z - dz(out)); ++k) {
                x -= dx(out), z -= dz(out);
            }
        }
        if (house(x, z) || !house(x - dx(out), z - dz(out)) || !g_.cover.has(x, z)) {
            return;  // it ends inside, or far from any wall
        }
        const Dir side = turn(out, 1);
        const int y = g_.y_on(x, z);
        for (int a = -kHalf; a <= kHalf; ++a) {
            // The house stands at an angle to the blocks, so each column of the front lies a little before or behind the next.
            int fx = x + a * dx(side), fz = z + a * dz(side);
            for (int k = 0; k < 3 && house(fx, fz); ++k) {
                fx += dx(out), fz += dz(out);
            }
            for (int k = 0; k < 3 && !house(fx - dx(out), fz - dz(out)); ++k) {
                fx -= dx(out), fz -= dz(out);
            }
            const int wx = fx - dx(out), wz = fz - dz(out);
            if (!house(wx, wz) || house(fx, fz)) {
                continue;
            }
            const bool pillar = std::abs(a) == kHalf;
            for (int h = pillar ? 0 : kHigh; h <= kHigh + 1; ++h) {
                world_.set(wx, y + h, wz, world_.id(pillar && h < kHigh ? "quartz_pillar[axis=y]" : h == kHigh + 1 ? "chiseled_quartz_block" : "smooth_quartz"));
            }
            if (pillar) {
                put(fx, y + kHigh, fz, "polished_blackstone_slab[type=bottom,waterlogged=false]");
                put(fx, y + kHigh - 1, fz, "lantern[hanging=true,waterlogged=false]");
            } else if (a == 0 && world_.inside(fx, y + kHigh, fz)) {
                world_.set(fx, y + kHigh, fz, world_.id("dark_oak_wall_sign[facing=" + std::string(name_of(out)) + ",waterlogged=false]"));
                ::SignText text;
                text.front.ink = Dye::yellow;
                text.front.glowing = true;
                const std::size_t gap = way.name.rfind(' ');
                text.front.lines[1] = way.name.substr(0, gap);
                text.front.lines[2] = way.name.substr(gap + 1);
                world_.write_on(fx, y + kHigh, fz, text);
            }
            const Cover cover = g_.cover.at(fx, fz);
            if (!pillar && (cover == Cover::footpath || cover == Cover::path) && world_.get(fx, y, fz) == air) {
                world_.set(fx, y - 1, fz, world_.id((fx + fz) % 2 == 0 ? "polished_deepslate" : "smooth_quartz"));
            }
        }
    }

    const Near* lane_at(int x, int z) const {
        const Storey& ground = s_.storeys.at(0);
        const Near* lane = ground.find(Sort::lane, x, z);
        const Near* path = ground.find(Sort::path, x, z);
        const auto known = [&](const Near* n) { return n != nullptr && n->course >= 0 && character_of(*s_.courses[static_cast<std::size_t>(n->course)].way) != nullptr; };
        if (known(lane) && known(path)) {
            return lane->out < path->out ? lane : path;
        }
        return known(lane) ? lane : known(path) ? path : nullptr;
    }
    std::string_view name_at(int x, int y, int z) const {
        std::string_view name = world_.state(world_.get(x, y, z));
        name.remove_prefix(name.find(':') + 1);
        return name;
    }
    bool wall_at(int x, int y, int z) const {
        const BlockId there = world_.get(x, y, z);
        const std::string_view name = name_at(x, y, z);
        return there != air && is_sturdy(world_.state(there)) && !name.contains("glass") && !name.contains("lantern") && !name.contains("light");
    }
    void put(int x, int y, int z, std::string_view block) {
        if (world_.get(x, y, z) == air) {
            world_.set(x, y, z, world_.id(block));
        }
    }

    // A free column of the lane with a house on one of its sides.
    void beside_walls(int x, int z, const Near& near, const Course& c, const Character& kind) {
        const Metres ahead = c.ahead(near.s);
        const bool along_x = std::abs(ahead.x) > std::abs(ahead.z);
        const int y = g_.y_on(x, z);
        for (const Dir d : all_dirs) {
            const int wx = x + dx(d), wz = z + dz(d);
            if (!houses_.has(wx, wz) || houses_.at(wx, wz) == 0 || !world_.inside(wx, y, wz)) {
                continue;
            }
            const int step = along_x ? x : z;  // counts along the wall
            if (kind.paint) {
                paint(wx, y, wz, step, d, kind.painted_up_to);
            }
            // The rest goes by the side of the lane only, not into niches.
            if (along_x == (d == Dir::east || d == Dir::west)) {
                continue;
            }
            const bool solid = wall_at(wx, y, wz) || name_at(wx, y, wz).contains("glass");
            const bool door = !solid || name_at(wx, y, wz).contains("door");
            const bool roadway = near.out <= 0 && c.way->kind != WayKind::pedestrian;
            furnish(x, y, z, step, d, along_x, kind, door, roadway);
        }
    }

    // Pieces side by side, each with a ground, big round letters of no alphabet, their outline, and drips.
    void paint(int x, int y, int z, int step, Dir side, int up_to) {
        static constexpr std::array<std::string_view, 12> kInk{"magenta_concrete", "cyan_concrete", "yellow_concrete", "orange_concrete", "lime_concrete", "purple_concrete",
                                                              "light_blue_concrete", "red_concrete", "pink_concrete", "blue_concrete", "white_concrete", "green_concrete"};
        constexpr int kPiece = 9, kHigh = 5;  // where the paint climbs so high it covers old windows too
        const int piece = column(static_cast<double>(step) / kPiece), row = static_cast<int>(side);
        const std::uint64_t h = hash_at(kSeed, piece, row, 1);
        const std::size_t ground = h % kInk.size(), letters = (ground + 1 + h / 16 % (kInk.size() - 1)) % kInk.size();
        const int top = up_to - static_cast<int>(h / 256 % 3);
        for (int k = 0; k <= top; ++k) {
            if (!wall_at(x, y + k, z) && !(up_to > kHigh && name_at(x, y + k, z).ends_with("_glass"))) {
                continue;
            }
            const double shape = noise3(h, step * 0.3, k * 0.36, row * 9.0);
            std::string_view ink = kInk[ground];
            if (shape > 0.56) {
                ink = kInk[letters];
            } else if (shape > 0.5) {
                ink = "black_concrete";
            } else if (shape < 0.3) {
                ink = kInk[(letters + 3) % kInk.size()];
            }
            if (k == top && unit_at(h, step, 7, row) < 0.4) {
                continue;  // an uneven upper edge
            }
            world_.set(x, y + k, z, world_.id(ink));
        }
    }

    void furnish(int x, int y, int z, int step, Dir wall, bool along_x, const Character& kind, bool door, bool roadway) {
        const Dir out = opposite(wall);
        const int wx = x + dx(wall), wz = z + dz(wall);
        const auto facing = [](Dir d) { return "[facing=" + std::string(name_of(d)); };
        // A lamp on a bracket, over the heads of all.
        constexpr int kLampEvery = 11, kLampHigh = 4;
        if (((step % kLampEvery) + kLampEvery) % kLampEvery == 3 && wall_at(wx, y + kLampHigh + 1, wz)) {
            put(x, y + kLampHigh + 1, z, "polished_blackstone_slab[type=bottom,waterlogged=false]");
            put(x, y + kLampHigh, z, "lantern[hanging=true,waterlogged=false]");
        }
        fire_stairs(x, y, z, step, wall);
        if (roadway || door) {
            return;
        }
        BlockId floor = world_.get(x, y - 1, z);
        if (floor == air) {
            return;
        }
        // Awnings and tables stand by the pieces of one house each.
        constexpr int kHouse = 12, kSet = 4;
        const int house = column(static_cast<double>(step) / kHouse);
        const std::uint64_t h = hash_at(kSeed ^ 2, house, static_cast<int>(wall), 0);
        if (kind.cafes && h % 4 != 0) {
            static constexpr std::array<std::string_view, 5> kCloth{"crimson_slab", "warped_slab", "dark_oak_slab", "birch_slab", "mangrove_slab"};
            constexpr int kAwning = 3;
            put(x, y + kAwning, z, std::string(kCloth[h / 8 % kCloth.size()]) + "[type=top,waterlogged=false]");
            int free = 0;  // to the other side: a tray and a pram must still get through
            for (int k = 1; k <= 3; ++k) {
                free += houses_.has(x + k * dx(out), z + k * dz(out)) && houses_.at(x + k * dx(out), z + k * dz(out)) == 0 ? 1 : 0;
            }
            if (free < 3) {
                return;
            }
            const Dir on = along_x ? Dir::east : Dir::south;
            switch (((step % kSet) + kSet) % kSet) {
                case 0: put(x, y, z, "dark_oak_stairs" + facing(opposite(on)) + ",half=bottom,shape=straight,waterlogged=false]"); break;
                case 1:
                    put(x, y, z, "iron_bars");
                    put(x, y + 1, z, "birch_pressure_plate[powered=false]");
                    break;
                case 2: put(x, y, z, "dark_oak_stairs" + facing(on) + ",half=bottom,shape=straight,waterlogged=false]"); break;
                default: break;
            }
        } else if (h / 32 % 3 == 0 && ((step % kHouse) + kHouse) % kHouse < 2) {
            put(x, y, z, "green_concrete");
            put(x, y + 1, z, "polished_blackstone_slab[type=bottom,waterlogged=false]");
        } else if (kind.paint && ((step % 9) + 9) % 9 == 5 && h / 64 % 2 == 0) {
            put(x, y, z, "barrel[facing=up,open=false]");
        }
    }

    // Three landings of iron on the wall of an old warehouse, with ladders between them that end above reach.
    void fire_stairs(int x, int y, int z, int step, Dir wall) {
        constexpr int kEvery = 38, kLong = 4, kFirst = 6, kStorey = 4, kLandings = 3;
        const int at = ((step % kEvery) + kEvery) % kEvery - 20;
        const int wx = x + dx(wall), wz = z + dz(wall);
        if (at < 0 || at >= kLong) {
            return;
        }
        for (int n = 0; n < kLandings; ++n) {
            const int level = y + kFirst + n * kStorey;
            if (world_.get(wx, level, wz) == air || world_.get(wx, level + 2, wz) == air) {
                return;  // the house is lower
            }
            put(x, level, z, "iron_trapdoor[facing=" + std::string(name_of(opposite(wall))) + ",half=top,open=false,powered=false,waterlogged=false]");
            if (at == 0 && n + 1 < kLandings && wall_at(wx, level + 1, wz) && wall_at(wx, level + 2, wz) && wall_at(wx, level + 3, wz)) {
                for (int k = 1; k < kStorey; ++k) {
                    put(x, level + k, z, "ladder[facing=" + std::string(name_of(opposite(wall))) + ",waterlogged=false]");
                }
            } else if (at == kLong - 1) {
                put(x, level + 1, z, "iron_bars");
            }
        }
    }

    World& world_;
    const Ground& g_;
    const Survey& s_;
    Field<std::uint8_t> houses_;
    std::array<Paver, 4> setts_;
    std::size_t count_ = 0;
    Paver drain_;
};

}  // namespace

void dress_laneways(World& world, const Ground& ground) { Dresser(world, ground).go(); }

}  // namespace real::laneways
