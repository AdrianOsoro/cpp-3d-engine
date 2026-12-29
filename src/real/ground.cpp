#include "real/ground.hpp"

#include <array>
#include <limits>

#include "real/lanes.hpp"

namespace real {

namespace {

constexpr float kFootpath = 5;      // kerb, grass and paving together
constexpr float kBankSlope = 0.6f;  // how steeply a green bank rises from the water
constexpr float kBank = 14;
constexpr float kShore = 1.6f;      // columns this near to water touch it

float raise_of(const Survey& s, const Near& near) { return s.courses[static_cast<std::size_t>(near.course)].at(near.s).raise; }

// The level of the water nearest to this column; the higher one of two.
float water_near(const Survey& s, int x, int z) {
    const int reach = static_cast<int>(std::ceil(s.to_water.at(x, z)));
    float best = 1e6f, level = 0;
    for (int dz = -reach; dz <= reach; ++dz) {
        for (int dx = -reach; dx <= reach; ++dx) {
            if (s.water.has(x + dx, z + dz) && !std::isnan(s.water.at(x + dx, z + dz))) {
                const float d = std::hypot(static_cast<float>(dx), static_cast<float>(dz)), here = s.water.at(x + dx, z + dz);
                if (reach <= 2) {
                    level = best > 1e5f ? here : std::max(level, here);
                    best = 0;
                } else if (d < best) {
                    best = d;
                    level = here;
                }
            }
        }
    }
    return level;
}

Cover cover_at(const Survey& s, const Storey& ground, int x, int z) {
    const Near *road = ground.find(Sort::road, x, z), *lane = ground.find(Sort::lane, x, z), *path = ground.find(Sort::path, x, z);
    const Near *tram = ground.find(Sort::tram, x, z), *train = ground.find(Sort::train, x, z);
    const float beyond = s.beyond_road.at(x, z);
    // The verge of a road that dives below a bridge may reach under the ramp to it. The ramp goes on to the deck, and a wall holds it.
    constexpr float kAbove = 2.5f, kVerge = 1.5f;
    if (tram != nullptr && tram->out <= 0 && road != nullptr && road->out > -kVerge && raise_of(s, *tram) > raise_of(s, *road) + kAbove) {
        return Cover::tram;
    }
    if (road != nullptr && beyond <= 0) {
        return Cover::road;
    }
    if (s.island.at(x, z) != 0) {
        return Cover::island;
    }
    const bool on_lane = lane != nullptr && lane->out <= 0;
    if (train != nullptr && train->out <= 0) {
        return on_lane ? Cover::lane : Cover::train;
    }
    // Tracks in the road have no kerb between them and the lanes.
    if (tram != nullptr && tram->out <= 1.2f && s.courses[static_cast<std::size_t>(tram->course)].at(tram->s).in_road && !(path != nullptr && path->out <= 0)) {
        return Cover::tram;
    }
    const float skirt = road != nullptr ? skirt_of(s.courses[static_cast<std::size_t>(road->course)], road->side) : 0;
    if (beyond <= std::min(skirt, 1.5f)) {
        return on_lane ? Cover::lane : Cover::kerb;  // a dropped kerb for driveways
    }
    if (tram != nullptr && tram->out <= 0) {
        return path != nullptr && path->out <= 0 ? Cover::path : Cover::tram;
    }
    // The footpath goes on across the mouths of lanes and driveways, as it does in Melbourne.
    if (beyond <= skirt && s.built.at(x, z) == 0) {
        const Course& course = s.courses[static_cast<std::size_t>(road->course)];
        constexpr float kGrass = 3;
        const bool grass = quiet_street(*course.way) && beyond <= kGrass && !on_lane && !(path != nullptr && path->out <= 0) && course.mouth_at(road->s) == nullptr;
        return grass ? Cover::strip : Cover::footpath;
    }
    if (!std::isnan(s.water.at(x, z))) {
        return Cover::water;
    }
    if (on_lane) {
        return Cover::lane;
    }
    if (path != nullptr && path->out <= 0) {
        return Cover::path;
    }
    if (s.built.at(x, z) != 0) {
        return Cover::building;
    }
    constexpr float kFrontage = 12, kBeside = 3;  // up to the shops' doors
    if (in_city(x, z) && s.area.at(x, z) < 0 && ((road != nullptr && beyond < kFrontage) || (lane != nullptr && lane->out < kBeside))) {
        return Cover::footpath;
    }
    return Cover::green;
}

// The highest that a bank may be here: it begins gently at the water and then climbs a block at a time, as people can.
float bank_at(const Survey& s, int x, int z) {
    constexpr float kClimb = 1, kHighBank = kPad - 1;  // further away the neighbour region may know of water that this one does not
    const float off = s.to_water.at(x, z);
    if (off >= kHighBank) {
        return std::numeric_limits<float>::infinity();
    }
    return water_near(s, x, z) + std::max(0.f, std::min(off, kBank) - 1) * kBankSlope + std::max(0.f, off - kBank) * kClimb;
}

}  // namespace

bool in_city(int x, int z) {
    // The Hoddle grid and what grew round it: Docklands, Southbank, Carlton's edge.
    constexpr double kMiddleX = -350, kMiddleZ = -350, kReach = 1700;
    return std::hypot(x - kMiddleX, z - kMiddleZ) < kReach;
}

bool quiet_street(const Way& way) { return way.kind == WayKind::residential && way.width < 9; }

float skirt_of(const Course& course, float side) {
    const Way& way = *course.way;
    if (is_motorway(way)) {
        return 0;
    }
    return (side < 0 ? way.footpath_left : way.footpath_right) ? kFootpath : 1.5f;
}

Paver paver(World& world, std::string_view full, std::string_view slab) {
    const std::string half = slab.empty() ? std::string(full) + "_slab" : std::string(slab);
    return {world.id(full), half == "none" ? air : world.id(half + "[type=bottom,waterlogged=false]")};
}

void pave(World& world, int x, int z, int halves, const Paver& what) {
    const int y = kSea + Ground::floor_half(halves);
    world.set(x, y, z, what.full);
    if ((halves & 1) != 0 && what.slab != air) {
        world.set(x, y + 1, z, what.slab);
    }
}

Ground shape_ground(const Survey& s) {
    Ground g;
    g.survey = &s;
    g.cover = Field<Cover>(s.x0, s.z0, kPad, Cover::green);
    g.top = Field<std::int16_t>(s.x0, s.z0, kPad, 0);
    const Storey& ground = s.storeys.at(0);
    for (int z = g.top.z0(); z < g.top.z0() + g.top.side(); ++z) {
        for (int x = g.top.x0(); x < g.top.x0() + g.top.side(); ++x) {
            const Cover cover = cover_at(s, ground, x, z);
            g.cover.at(x, z) = cover;
            const Near *road = ground.find(Sort::road, x, z), *train = ground.find(Sort::train, x, z);
            const auto own = [&](Sort sort) {
                const Near* near = ground.find(sort, x, z);
                return near == nullptr ? 0.f : raise_of(s, *near);
            };
            float level = s.land.at(x, z);
            int sunk = 0;
            switch (cover) {
                case Cover::road:
                    level += raise_of(s, *road);
                    sunk = kKerbHalves;
                    break;
                case Cover::kerb:
                case Cover::strip:
                case Cover::island: level += own(Sort::road); break;
                case Cover::lane: level += own(Sort::lane); break;
                case Cover::path: {
                    level += own(Sort::path);
                    // A path along a river lies in its bank, or it would stand there like a wall; on its way to a bridge it climbs out.
                    constexpr float kClimbOut = 0.5f;
                    const Near* path = ground.find(Sort::path, x, z);
                    const Course& c = s.courses[static_cast<std::size_t>(path->course)];
                    float to_deck = 1e6f;
                    if (c.flat_start) {
                        to_deck = path->s;
                    }
                    if (c.flat_end) {
                        to_deck = std::min(to_deck, c.length() - path->s);
                    }
                    level = std::min(level, std::max(bank_at(s, x, z), level - to_deck * kClimbOut));
                    break;
                }
                case Cover::tram: {
                    const Near* tram = ground.find(Sort::tram, x, z);
                    level += raise_of(s, *tram);
                    sunk = s.courses[static_cast<std::size_t>(tram->course)].at(tram->s).in_road ? kKerbHalves : 0;
                    break;
                }
                case Cover::train: level += own(Sort::train); break;
                case Cover::water: level = s.water.at(x, z); break;
                case Cover::green:
                case Cover::footpath:
                case Cover::building: {
                    // Ramps have banks; cuttings have walls.
                    float bank = 0;
                    const auto lean = [&](const Near* near, float flat) {
                        if (near == nullptr) {
                            return;
                        }
                        constexpr float kFall = 0.8f;
                        const float raise = raise_of(s, *near), off = near->out - flat;
                        if (off <= 0) {
                            bank = raise;
                        } else if (raise > 0) {
                            bank = std::max(bank, raise - off * kFall);
                        }
                    };
                    lean(train, 1);
                    lean(road, road == nullptr ? 0 : std::max(1.f, skirt_of(s.courses[static_cast<std::size_t>(road->course)], road->side)));
                    level += bank;
                    if (cover == Cover::green) {
                        level = std::min(level, bank_at(s, x, z));
                    }
                }
            }
            int halves = half_blocks(level) - sunk;
            if (cover != Cover::water && s.to_water.at(x, z) < kShore) {
                // Nothing beside the water may lie lower than it, or it would run out.
                halves = std::max(halves, 2 * static_cast<int>(std::lround(water_near(s, x, z))));
            }
            if (cover == Cover::green || cover == Cover::strip || cover == Cover::island || cover == Cover::building) {
                halves = 2 * Ground::floor_half(halves);
            }
            // Where feet cross the rails of a street, the paving lies level with them, or trams would drive against its edge.
            if (cover == Cover::path || cover == Cover::footpath || cover == Cover::kerb) {
                constexpr float kWheels = 1.5f;
                const Near* tram = ground.find(Sort::tram, x, z);
                if (tram != nullptr && std::abs(tram->side) <= kWheels && tram->out <= 0 && s.courses[static_cast<std::size_t>(tram->course)].at(tram->s).in_road) {
                    halves = half_blocks(s.land.at(x, z) + raise_of(s, *tram)) - kKerbHalves;
                }
            }
            g.top.at(x, z) = static_cast<std::int16_t>(halves);
        }
    }
    return g;
}

void lay_land(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    const BlockId bedrock = world.id("bedrock"), stone = world.id("stone"), dirt = world.id("dirt"), water = world.id("water[level=0]"), weir = world.id("mossy_cobblestone");
    const Mix bluestone = world.mix({{"deepslate_bricks", 5}, {"polished_deepslate", 2}, {"deepslate_tiles", 1}});
    const Mix wall = world.mix({{"stone_bricks", 5}, {"andesite", 1}}), mud = world.mix({{"mud", 2}, {"clay", 1}, {"dirt", 2}});
    const BlockId tiles = world.id("light_blue_concrete");
    const auto height = [&](int x, int z) { return kSea + Ground::floor_half(g.top.at(x, z)); };
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const Cover cover = g.cover.at(x, z);
            const int top = height(x, z);
            world.set(x, world.bottom(), z, bedrock);
            if (cover == Cover::water) {
                const AreaKind kind = s.tile->areas[static_cast<std::size_t>(std::max<int>(0, s.area.at(x, z)))].kind;
                const bool pool = kind == AreaKind::swimming_pool;
                constexpr int kSeaBed = 9, kRiverBed = 6;
                const int deep = pool ? 2 : std::min(kind == AreaKind::sea ? kSeaBed : kRiverBed, 1 + static_cast<int>(s.from_shore.at(x, z) * 0.55f));
                for (int y = world.bottom() + 1; y <= top - deep; ++y) {
                    world.set(x, y, z, pool ? tiles : y > top - deep - 2 ? mud.at(x, y, z) : stone);
                }
                for (int y = top - deep + 1; y <= top; ++y) {
                    world.set(x, y, z, water);
                }
                continue;
            }
            int lowest = top;
            for (const Dir d : all_dirs) {
                lowest = std::min(lowest, height(x + dx(d), z + dz(d)));
            }
            const bool quay = s.to_water.at(x, z) < kShore && cover != Cover::green;
            const int face = quay ? lowest - 6 : top - lowest >= 3 ? lowest : top;
            const Mix& facing = in_city(x, z) ? bluestone : wall;
            for (int y = world.bottom() + 1; y <= top; ++y) {
                world.set(x, y, z, y >= face && face < top ? facing.at(x, y, z) : y > top - 4 ? dirt : stone);
            }
        }
    }
    // A river comes down in steps, and each step is held by a row of stones, so that nothing flows.
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (g.cover.at(x, z) != Cover::water) {
                continue;
            }
            const int top = height(x, z);
            int lowest = top;
            for (const Dir d : all_dirs) {
                if (g.cover.at(x + dx(d), z + dz(d)) == Cover::water) {
                    lowest = std::min(lowest, height(x + dx(d), z + dz(d)));
                }
            }
            for (int y = lowest; lowest < top && y <= top; ++y) {
                world.set(x, y, z, weir);
            }
        }
    }
}

}  // namespace real
