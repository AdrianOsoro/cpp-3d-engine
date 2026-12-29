#include "real/bush/bush.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "real/bush/growth.hpp"
#include "real/streets.hpp"

namespace real::bush {

namespace {

constexpr int kGarden = 14;        // blocks from a house: up to here gardens and yards are others' work
constexpr int kReach = 11;         // no crown is wider
constexpr std::string_view kOpenBush = "open bush";  // the tiles' word for a reserve that the map does not describe further

int cell_of(int v, int size) { return static_cast<int>(std::floor(static_cast<double>(v) / size)); }

struct Share {
    Growth what;
    double weight;
};
// What stands in one layer of the bush: how full its squares are, and with what.
struct Layer {
    double chance = 0;
    std::array<Share, 5> shares{};

    std::optional<Growth> pick(double factor, Rng& rng) const {
        if (!rng.chance(chance * factor)) {
            return std::nullopt;
        }
        double total = 0;
        for (const Share& share : shares) {
            total += share.weight;
        }
        double at = rng.unit() * total;
        for (const Share& share : shares) {
            at -= share.weight;
            if (at < 0) {
                return share.what;
            }
        }
        return shares.front().what;
    }
};
struct Stand {
    Layer trees, under;
};
using enum Growth;
// In the order of Landscape. Trees have squares of kTreeCell blocks, what grows under them kUnderCell.
constexpr int kTreeCell = 8, kUnderCell = 5;
constexpr std::array<Stand, kLandscapes> kStands{{
    /* mallee */ {{0.03, {{{she_oak, 1}}}}, {0.55, {{{mallee, 9}, {shrub, 3}, {dead_gum, 0.15}}}}},
    /* wheat plain */ {{0.34, {{{ironbark, 3}, {she_oak, 1}, {ghost_gum, 0.5}}}}, {0.07, {{{shrub, 3}, {mallee, 1}}}}},
    /* box-ironbark */ {{0.8, {{{ironbark, 7}, {ghost_gum, 1.6}, {dead_gum, 0.3}}}}, {0.16, {{{shrub, 5}, {wattle, 1}}}}},
    /* red gum */ {{0.29, {{{red_gum, 9}, {dead_gum, 0.7}}}}, {0.025, {{{shrub, 2}, {dead_gum, 0.6}, {wattle, 0.4}}}}},
    /* volcanic plain */ {{0.14, {{{red_gum, 3}, {she_oak, 3}, {blue_gum, 1}}}}, {0.05, {{{boulder, 3}, {shrub, 1}, {wattle, 0.5}}}}},
    /* grassy woodland */ {{0.4, {{{blue_gum, 4}, {red_gum, 3}, {ghost_gum, 1}, {she_oak, 1}, {dead_gum, 0.3}}}}, {0.1, {{{shrub, 4}, {wattle, 1.5}, {banksia, 0.5}, {boulder, 0.3}}}}},
    /* foothill forest */ {{0.72, {{{blue_gum, 6}, {ironbark, 2}, {ghost_gum, 0.6}, {dead_gum, 0.2}}}}, {0.26, {{{shrub, 7}, {wattle, 1}, {grass_tree, 1.2}, {tree_fern, 0.8}, {boulder, 0.4}}}}},
    /* mountain ash */ {{0.52, {{{ash, 10}, {dead_gum, 0.2}}}}, {0.55, {{{tree_fern, 8}, {shrub, 4}, {wattle, 0.35}}}}},
    /* alpine ash */ {{0.75, {{{ash, 10}, {dead_gum, 0.4}}}}, {0.18, {{{shrub, 6}, {wattle, 0.5}, {tree_fern, 0.6}, {boulder, 1}}}}},
    /* snow gum */ {{0, {{{snow_gum, 1}}}}, {0.42, {{{snow_gum, 9}, {shrub, 4}, {dead_gum, 0.7}, {boulder, 0.8}}}}},
    /* alpine */ {{0, {{{boulder, 1}}}}, {0.035, {{{shrub, 3}, {boulder, 2}}}}},
    /* coast heath */ {{0.05, {{{she_oak, 2}, {ghost_gum, 1}}}}, {0.42, {{{tea_tree, 6}, {banksia, 3}, {shrub, 5}, {grass_tree, 1.2}, {she_oak, 0.4}}}}},
}};

const Stand& stand_of(Landscape landscape) { return kStands[static_cast<std::size_t>(landscape)]; }
// Low country without trees by nature, or with small ones that also stand where the map draws nothing.
bool grows_everywhere(Landscape l) { return l == Landscape::alpine || l == Landscape::snow_gum || l == Landscape::coast_heath || l == Landscape::mallee; }

}  // namespace

void raise_cliffs(Survey& s) {
    bool any = false;
    for (const int x : {s.x0 - kMargin, s.x0 + region_size + kMargin}) {
        for (const int z : {s.z0 - kMargin, s.z0 + region_size + kMargin}) {
            any = any || steep_coast(x, z);
        }
    }
    if (!any) {
        return;
    }
    // The land at the edge takes the height that it has kBack blocks further in, always counted over dry ground, so that no
    // stack borrows the height of the shore. All of this lies within the tile's margin and comes out the same from both sides.
    constexpr int kBack = 26, kAround = kMargin - 4, kBesidePath = 4, kBesideRoad = 14, kBesideBeach = 7;  // a road brings its kerb, footpath and banks
    enum : std::uint8_t { dry, wet, beach, path, road };
    Field<std::uint8_t> what(s.x0, s.z0, kAround, dry);
    for (const Area& area : s.tile->areas) {
        const bool sand = area.kind == AreaKind::beach || area.kind == AreaKind::sand;
        if (is_water(area.kind) || sand) {
            fill_outline(area.outline, s.x0, s.z0, kAround, [&](int x, int z) { what.at(x, z) = sand ? beach : wet; });
        }
    }
    for (const Building& building : s.tile->buildings) {
        fill_outline(building.outline, s.x0, s.z0, kAround, [&](int x, int z) { what.at(x, z) = path; });
    }
    for (const Way& way : s.tile->ways) {
        const std::uint8_t kind = sort_of(way) == Sort::path ? path : road;
        for (std::size_t i = 1; i < way.points.size(); ++i) {
            const Metres a = way.points[i - 1], b = way.points[i];
            const double long_way = distance(a, b);
            for (double at = 0; at <= long_way; at += 1) {
                const int x = column(std::lerp(a.x, b.x, at / std::max(1.0, long_way))), z = column(std::lerp(a.z, b.z, at / std::max(1.0, long_way)));
                if (what.has(x, z) && what.at(x, z) != wet && what.at(x, z) != beach && what.at(x, z) < kind) {
                    what.at(x, z) = kind;
                }
            }
        }
    }
    Field<std::uint8_t> marked(s.x0, s.z0, kAround, 0);
    const auto near_to = [&](std::uint8_t kind) {
        std::ranges::transform(what.cells(), marked.cells().begin(), [kind](std::uint8_t v) { return static_cast<std::uint8_t>(v == kind); });
        return distance_to(marked);
    };
    const Field<float> to_sea = near_to(wet), to_beach = near_to(beach), to_path = near_to(path), to_road = near_to(road);
    Field<float> high(s.x0, s.z0, kAround, -1000), next = high;
    const auto each = [&](auto&& act) {
        for (int z = high.z0() + 1; z < high.z0() + high.side() - 1; ++z) {
            for (int x = high.x0() + 1; x < high.x0() + high.side() - 1; ++x) {
                act(x, z);
            }
        }
    };
    each([&](int x, int z) { high.at(x, z) = what.at(x, z) == wet || what.at(x, z) == beach ? -1000 : s.land.at(x, z); });
    for (int step = 0; step < kBack; ++step) {
        each([&](int x, int z) {
            float best = high.at(x, z);
            if (best > -999) {
                for (const Dir d : all_dirs) {
                    best = std::max(best, high.at(x + dx(d), z + dz(d)));
                }
            }
            next.at(x, z) = best;
        });
        std::swap(high, next);
    }
    each([&](int x, int z) {
        if (what.at(x, z) == dry && high.at(x, z) > -999) {
            const float part = std::clamp(std::min({to_path.at(x, z) - kBesidePath, to_road.at(x, z) - kBesideRoad, to_beach.at(x, z) - kBesideBeach}) / 5, 0.f, 1.f);
            s.land.at(x, z) = std::lerp(s.land.at(x, z), high.at(x, z), part * static_cast<float>(steepness(x, z)));
        } else if (what.at(x, z) == beach) {
            // The heights of the map blur a cove into a ramp. Its sand lies flat at the foot of the cliffs, and climbs only at the
            // back, where the gully or the stairs come down. Further from the water than kFar both regions of a border can't know it.
            constexpr float kFlat = 22, kFar = 34, kRise = 0.07F, kLowest = 0.6F;
            const float from_sea = to_sea.at(x, z), part = std::clamp((kFar - from_sea) / (kFar - kFlat), 0.f, 1.f) * std::clamp((to_road.at(x, z) - kBesidePath) / 5, 0.f, 1.f);
            const float low = std::min(s.land.at(x, z), kLowest + from_sea * kRise);
            s.land.at(x, z) = std::lerp(s.land.at(x, z), low, part * static_cast<float>(steepness(x, z)));
        }
    });
}

Bush::Bush(const Ground& ground)
    : g_(ground), s_(*ground.survey), landscapes_(s_.x0 - kPad, s_.z0 - kPad, s_.x0 + region_size + kPad, s_.z0 + region_size + kPad), kind_(s_.x0, s_.z0, kPad, 0), house_(distance_to(s_.built)),
      rock_(rock_at(s_.x0 + region_size / 2.0, s_.z0 + region_size / 2.0)), stone_(s_.x0, s_.z0, kPad, 0) {
    for (const Spot& spot : s_.tile->spots) {
        constexpr double kSame = 25;
        const bool stands = std::ranges::any_of(s_.tile->buildings, [&](const Building& b) { return !b.outline.outer.empty() && distance(b.outline.outer.front(), spot.at) < kSame; });
        if (spot.detail == "wilderness_hut" && !stands) {
            huts_.push_back(spot.at);
        }
    }
    for (int z = kind_.z0(); z < kind_.z0() + kind_.side(); ++z) {
        for (int x = kind_.x0(); x < kind_.x0() + kind_.side(); ++x) {
            if (land_at(x, z) != Land::none) {
                kind_.at(x, z) = static_cast<std::uint8_t>(static_cast<int>(landscapes_.at(x, z, s_.land.at(x, z))) + 1);
            }
        }
    }
    for (int z = kind_.z0(); z < kind_.z0() + kind_.side(); ++z) {
        for (int x = kind_.x0(); x < kind_.x0() + kind_.side(); ++x) {
            stone_.at(x, z) = static_cast<std::uint8_t>(stone_at(x, z, rock_));
        }
    }
}

Bush::Land Bush::land_at(int x, int z) const {
    if (g_.cover.at(x, z) != Cover::green || in_city(x, z)) {
        return Land::none;
    }
    const float house = house_.at(x, z);
    const int index = s_.area.at(x, z);
    if (index < 0) {
        return house > kGarden ? Land::open : Land::none;
    }
    constexpr float kFromWall = 3;
    if (house < kFromWall) {
        return Land::none;
    }
    const Area& area = s_.tile->areas[static_cast<std::size_t>(index)];
    switch (area.kind) {
        case AreaKind::forest: return area.name.contains("lantation") || area.name.contains("Pine") || area.sport == "pine" ? Land::pines : Land::woods;
        case AreaKind::scrub: return area.sport == kOpenBush ? Land::bush : Land::scrub;
        case AreaKind::heath: return Land::scrub;
        case AreaKind::wetland: return Land::wet;
        case AreaKind::beach:
        case AreaKind::sand: return Land::sand;
        case AreaKind::bare_rock: return Land::rock;
        case AreaKind::snowfield: return Land::open;
        case AreaKind::farmland: return house > kGarden ? Land::field : Land::none;
        default: return Land::none;
    }
}

void Bush::lay(World& world) const {
    faces(world);
    surface(world);
    rocks(world, RockFace(world, rock_));
    weather_cliffs(world);
    lava_columns(world);
    sea_floor(world);
    rock_platforms(world);
    pink_lakes(world);
    waterfalls(world);
    paddock_walls(world);
}

// The sea and the rain have worked on the cliffs: gullies run down them, soft beds stand back, corners have fallen away and
// lie as blocks at the foot.
void Bush::weather_cliffs(World& world) const {
    const RockFace face(world, rock_);
    constexpr int kLowest = 10, kFoot = 3;
    constexpr float kDeepest = 9;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const float off = s_.to_water.at(x, z);
            const int top = kSea + Ground::floor_half(g_.top.at(x, z));
            if (off > kDeepest || top < kSea + kLowest || !wild(x, z) || !steep_coast(x, z)) {
                continue;
            }
            for (int y = kSea + kFoot; y <= top + 2; ++y) {
                const double up = static_cast<double>(y - kSea) / top, gully = noise2(0xb50, x / 5.5, z / 5.5), crag = noise3(0xb51, x / 8.0, y / 11.0, z / 8.0);
                const double gone = 0.6 + (gully - 0.42) * 8 * (0.35 + 0.65 * up) + (crag - 0.5) * 5 + (face.soft(x, std::min(y, top), z) ? 1.1 : 0);
                if (off < gone) {
                    world.set(x, y, z, air);
                } else if (y < top) {
                    world.set(x, y, z, face.at(x, y, z));
                }
            }
        }
    }
}

void Bush::surface(World& world) const {
    const auto id = [&](std::string_view name) { return world.id(name); };
    const BlockId grass = id("grass_block[snowy=false]"), coarse = id("coarse_dirt"), podzol = id("podzol[snowy=false]"), mud = id("mud"), sand = id("sand"), sandstone = id("sandstone"), red_sand = id("red_sand"),
                  red_stone = id("red_sandstone"), dirt = id("dirt"), packed = id("packed_mud"), tilled = id("farmland[moisture=0]"), wheat = id("wheat[age=7]");
    const BlockId short_grass = id("short_grass"), fern = id("fern"), dry = id("short_dry_grass"), tall_dry = id("tall_dry_grass"), dead = id("dead_bush"), low_bush = id("bush"), moss = id("moss_carpet"),
                  litter = id("leaf_litter[facing=north,segment_amount=3]"), litter2 = id("leaf_litter[facing=west,segment_amount=4]"), wild_flowers = id("wildflowers[facing=north,flower_amount=3]");
    const BlockId tall_low = id("tall_grass[half=lower]"), tall_high = id("tall_grass[half=upper]"), fern_low = id("large_fern[half=lower]"), fern_high = id("large_fern[half=upper]");
    const auto leaves = [&](std::string_view kind) { return id(std::string(kind) + "_leaves[distance=7,persistent=true,waterlogged=false]"); };
    const std::array heath{leaves("azalea"), leaves("spruce"), leaves("pale_oak"), leaves("dark_oak"), leaves("birch"), leaves("acacia")};
    const RockFace granite(world, Rock::granite), limestone(world, Rock::limestone), layered(world, Rock::sandstone), lava(world, Rock::basalt), shale(world, Rock::shale), native(world, rock_);
    const auto face_of = [&](Rock what) -> const RockFace& { return what == rock_ ? native : what == Rock::granite ? granite : what == Rock::limestone ? limestone : what == Rock::sandstone ? layered : what == Rock::basalt ? lava : shale; };
    const Rock rock = rock_;

    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (!wild(x, z)) {
                continue;
            }
            const Land land = land_at(x, z);
            const Landscape landscape = landscape_of(x, z);
            const int y = kSea + Ground::floor_half(g_.top.at(x, z));
            const double c = unit_at(0xb05, x, 0, z), patch = noise2(0xb06, x / 9.0, z / 9.0), wide = noise2(0xb07, x / 37.0, z / 37.0), odd = unit_at(0xb08, x, 0, z);
            const bool wooded = land == Land::woods || land == Land::bush;
            BlockId top = grass, above = air, higher = air;
            constexpr float kSandy = 14;  // metres: blown sand lies no higher
            // Each step takes its share of the columns, one after the other.
            double from = 0;
            const auto share = [&](double part, BlockId what, BlockId second = air) {
                if (above == air && c >= from && c < from + part) {
                    above = what, higher = second;
                }
                from += part;
            };
            const auto low_heath = [&](double part) {
                const std::size_t kind = hash_at(0xb09, column(x / 6.0 + patch * 2), 0, column(z / 6.0 + patch)) % heath.size();
                share(part, heath[kind], odd < 0.3 ? heath[kind] : air);
            };
            if (land == Land::sand) {
                top = sand;
                // Marram holds the dunes behind the open beach.
                constexpr float kDunes = 22;
                if (s_.to_water.at(x, z) > kDunes && landscape != Landscape::mallee) {
                    share(0.12 + 0.3 * patch, dry);
                    share(0.05, tall_dry);
                }
            } else if (land == Land::rock) {
                top = face_of(rock).at(x, y, z);
                if (patch + (odd - 0.5) * 0.25 > 0.56) {
                    top = odd < 0.15 ? coarse : grass;
                    if (wide > 0.5) {
                        low_heath(0.3);
                    }
                    share(0.2, dry), share(0.25, short_grass);
                }
            } else if (land == Land::pines) {
                top = podzol;
                share(0.12, litter), share(0.02, fern);
            } else if (land == Land::wet) {
                top = patch > 0.52 ? mud : grass;
                share(0.3, tall_low, tall_high);
                share(0.25, short_grass);
                share(0.04, low_bush);
            } else if (land == Land::field || (land == Land::open && landscape == Landscape::wheat_plain && house_.at(x, z) > 40)) {
                // Paddocks: wheat, its stubble or bare fallow on the dry plains, pasture elsewhere.
                const bool grain = landscape == Landscape::wheat_plain || landscape == Landscape::mallee;
                const Paddock paddock = paddock_at(x, z);
                const double year = paddock.to_edge < 2 ? 1 : unit_at(0xb0a, paddock.x, 1, paddock.z);  // the headland stays grass
                if (grain && year < 0.5) {
                    top = tilled, above = wheat;
                } else if (grain && year < 0.72) {
                    top = coarse;
                    above = (landscape == Landscape::mallee ? z : x) % 2 == 0 && c < 0.85 ? dry : air;
                } else if (grain && year < 0.85) {
                    top = landscape == Landscape::mallee && patch > 0.4 ? red_sand : coarse;
                } else {
                    const double green = std::clamp((landscapes_.climate(x, z).rain - 450.0) / 450, 0.0, 1.0);
                    share(0.5 * green * (0.5 + patch), short_grass);
                    share(0.45 * (1 - green) * (0.5 + patch), dry);
                    share(0.04, tall_dry);
                }
            } else {
                switch (landscape) {
                    case Landscape::mallee:
                        top = wide > 0.34 ? red_sand : patch > 0.6 ? packed : coarse;
                        share(0.13, dry), share(0.03, tall_dry), share(0.035, dead), share(wooded ? 0.05 : 0.01, litter);
                        break;
                    case Landscape::wheat_plain:
                        top = patch > 0.62 ? coarse : grass;
                        share(0.3, dry), share(0.08, tall_dry), share(0.01, dead);
                        break;
                    case Landscape::box_ironbark:
                        // Stony ground with thin tussocks; bare clay only in patches.
                        top = patch > 0.66 ? packed : patch > 0.36 || odd < 0.2 ? coarse : grass;
                        share(wooded ? 0.13 : 0.03, litter), share(0.08, litter2), share(0.24, dry), share(0.03, tall_dry), share(0.02, dead), share(0.012, wild_flowers);
                        break;
                    case Landscape::red_gum:
                        top = patch > 0.82 ? mud : patch > 0.56 ? coarse : grass;
                        share(wooded ? 0.13 : 0.02, litter), share(0.05, litter2), share(0.13, dry), share(0.12, short_grass), share(0.04, tall_low, tall_high);
                        break;
                    case Landscape::volcanic_plain:
                        top = patch > 0.8 ? lava.at(x, y, z) : grass;
                        share(0.25, dry), share(0.2, short_grass), share(0.05, tall_dry);
                        break;
                    case Landscape::grassy_woodland:
                        top = wooded && patch > 0.6 ? coarse : grass;
                        share(0.2, short_grass), share(0.13, dry), share(0.03, tall_low, tall_high), share(wooded ? 0.07 : 0, litter), share(0.008, wild_flowers);
                        break;
                    case Landscape::foothill_forest:
                        top = !wooded ? grass : patch > 0.58 ? podzol : patch < 0.25 ? coarse : grass;
                        share(wooded ? 0.2 : 0.05, fern), share(wooded ? 0.05 : 0.01, fern_low, fern_high), share(0.15, short_grass), share(wooded ? 0.07 : 0, litter);
                        break;
                    case Landscape::mountain_ash:
                        top = !wooded ? grass : patch > 0.36 ? podzol : wide > 0.5 ? coarse : grass;
                        share(wooded ? 0.22 : 0.05, fern), share(wooded ? 0.11 : 0.01, fern_low, fern_high), share(wooded ? 0.1 : 0, moss), share(0.07, short_grass), share(wooded ? 0.12 : 0, litter);
                        break;
                    case Landscape::alpine_ash:
                        top = wooded && patch > 0.55 ? podzol : grass;
                        share(0.3, short_grass), share(0.08, fern), share(wooded ? 0.12 : 0, litter);
                        break;
                    case Landscape::snow_gum:
                        top = patch + (odd - 0.5) * 0.3 > 0.8 ? shale.at(x, y, z) : patch < 0.2 ? coarse : grass;
                        share(0.32, short_grass), share(0.1, dry), share(0.05, wild_flowers), share(0.03, low_bush);
                        if (wide > 0.5) {
                            low_heath(0.12);
                        }
                        break;
                    case Landscape::alpine:
                        top = patch + (odd - 0.5) * 0.3 > 0.78 ? shale.at(x, y, z) : patch < 0.2 ? coarse : grass;
                        // Tussocks of snow grass, and heath in clumps that keep to themselves.
                        if (wide > 0.6) {
                            low_heath(0.4);
                        }
                        share(0.4, short_grass), share(0.22, dry), share(0.012, wild_flowers);
                        break;
                    case Landscape::coast_heath:
                        top = patch > 0.7 && s_.land.at(x, z) < kSandy && !steep_coast(x, z) ? sand : patch < 0.2 || patch > 0.78 ? coarse : grass;
                        if (land != Land::open || wide > 0.4) {
                            low_heath(land == Land::open ? 0.16 : 0.34 * (0.3 + wide));
                        }
                        share(0.15, short_grass), share(0.13, dry), share(0.03, low_bush), share(0.015, wild_flowers);
                        break;
                }
            }
            const bool living = top == grass || top == podzol || top == coarse || top == mud || top == tilled;
            const bool sandy = top == sand || top == red_sand || top == packed;
            const bool dry_plant = above == dry || above == tall_dry || above == dead;
            world.set(x, y, z, top);
            if (top == sand || top == red_sand) {
                world.set(x, y - 1, z, top == sand ? sandstone : red_stone);  // never loose over a hollow
            } else if (living && top != tilled && world.get(x, y - 1, z) == air) {
                world.set(x, y - 1, z, dirt);
            }
            const bool can = living || (sandy && top != packed && dry_plant);
            world.set(x, y + 1, z, can ? above : air);
            world.set(x, y + 2, z, can && above != air ? higher : air);
        }
    }
}

void Bush::faces(World& world) const {
    const Rock rock = rock_;
    const RockFace face(world, rock);
    const auto height = [&](int x, int z) { return kSea + Ground::floor_half(g_.top.at(x, z)); };
    constexpr int kFall = 3, kTurf = 2, kSplash = 2, kOverhang = 6;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (!wild(x, z)) {
                continue;
            }
            const int top = height(x, z);
            int lowest = top;
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                lowest = std::min(lowest, height(nx, nz) - (g_.cover.at(nx, nz) == Cover::water ? kSplash : 0));
            }
            if (top - lowest < kFall) {
                continue;
            }
            for (int y = lowest - 1; y <= top - (top - lowest > kOverhang ? kTurf : 1); ++y) {
                // Soft beds lie a block deeper than the hard ones, but never at the water, and the turf keeps its roof.
                const bool eaten = top - lowest > kOverhang && y > lowest + 3 && y < top - kTurf && face.soft(x, y, z);
                world.set(x, y, z, eaten ? air : face.at(x, y, z));
            }
        }
    }
    // What the soft beds lay open behind them is rock too, not earth.
    for (int z = world.z0() + 1; z < world.z0() + region_size - 1; ++z) {
        for (int x = world.x0() + 1; x < world.x0() + region_size - 1; ++x) {
            const int top = height(x, z);
            if (!wild(x, z)) {
                continue;
            }
            int lowest = top;
            for (int oz = -2; oz <= 2; ++oz) {
                for (int ox = -2; ox <= 2; ++ox) {
                    lowest = std::min(lowest, height(x + ox, z + oz));
                }
            }
            for (int y = lowest; top - lowest > kOverhang && y < top - kTurf; ++y) {
                if (world.get(x, y, z) != air) {
                    world.set(x, y, z, face.at(x, y, z));
                }
            }
        }
    }
}

void Bush::sea_floor(World& world) const {
    const BlockId water = world.id("water[level=0]"), sand = world.id("sand"), sandstone = world.id("sandstone"), stem = world.id("kelp_plant"), tip = world.id("kelp[age=25]"), grass = world.id("seagrass");
    const Rock rock = rock_;
    const RockFace face(world, rock);
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int index = s_.area.at(x, z);
            if (g_.cover.at(x, z) != Cover::water || index < 0 || s_.tile->areas[static_cast<std::size_t>(index)].kind != AreaKind::sea || in_city(x, z)) {
                continue;
            }
            const int top = kSea + Ground::floor_half(g_.top.at(x, z));
            int floor = top;
            while (floor > world.bottom() + 2 && world.get(x, floor, z) == water) {
                --floor;
            }
            const int deep = top - floor;
            if (deep == 0 || world.get(x, floor - 1, z) == air) {
                continue;
            }
            // Turned and frayed, so that no reef shows the squares that the noise is made of.
            const double fray = 9 * noise2(0xb25, x / 11.0, z / 11.0), reef = noise2(0xb20, (0.8 * x + 0.6 * z + fray) / 45, (0.8 * z - 0.6 * x + fray) / 45), c = unit_at(0xb21, x, 0, z);
            // The bay is sandy and quiet: low reefs lie well off its bathing beaches, and nothing on them reaches the surface.
            constexpr int kHeads = 32000;
            constexpr float kBathing = 45;
            const bool bay = z < kHeads, rocky = reef > (bay ? 0.68 : 0.56) && (!bay || s_.from_shore.at(x, z) > kBathing);
            world.set(x, floor, z, rocky ? face.at(x, floor, z) : sand);
            world.set(x, floor - 1, z, rocky ? face.at(x, floor - 1, z) : sandstone);
            constexpr float kKelp = 90, kSurf = 24;
            const float shore = s_.from_shore.at(x, z);
            constexpr float kFoot = 6;
            if (shore < kFoot && noise2(0xb23, x / 3.0, z / 3.0) > 0.66 + 0.04 * shore && steep_coast(x, z)) {
                // Fallen blocks at the foot of the cliffs, some of them awash.
                const int up = deep + (noise2(0xb24, x / 3.0, z / 3.0) > 0.6 ? 1 : 0);
                for (int h = 0; h <= up; ++h) {
                    world.set(x, floor + h, z, face.at(x, floor + h, z));
                }
            } else if (rocky && deep >= 5 && c < 0.12 && shore > kSurf && shore < kKelp) {
                const int tall = std::min(deep - 2, bay ? 2 : 2 + static_cast<int>(hash_at(0xb22, x, 0, z) % 7));
                for (int h = 1; h <= tall; ++h) {
                    world.set(x, floor + h, z, h == tall ? tip : stem);  // full-grown at 25, so it stays as it is
                }
            } else if (!rocky && reef < 0.36 && c < 0.3) {
                world.set(x, floor + 1, z, grass);
            }
        }
    }
}

void Bush::plant(World& world) const {
    const Rock rock = rock_;
    const BlockId earth = world.id("dirt");
    const auto clear = [&](int x, int z, int around) {
        for (int oz = -around; oz <= around; ++oz) {
            for (int ox = -around; ox <= around; ++ox) {
                const Cover cover = g_.cover.near(x + ox, z + oz);
                if (cover != Cover::green && cover != Cover::water) {
                    return false;
                }
            }
        }
        return true;
    };
    constexpr float kFromRoad = 6, kFromWater = 1.6f, kFromCliff = 9;
    // Nothing is cut off at the border: whatever reaches in from outside is grown here as well, in the same order.
    const auto scatter = [&](int cell, std::uint64_t seed, auto&& choose) {
        for (int cz = cell_of(s_.z0 - kReach, cell); cz <= cell_of(s_.z0 + region_size + kReach, cell); ++cz) {
            for (int cx = cell_of(s_.x0 - kReach, cell); cx <= cell_of(s_.x0 + region_size + kReach, cell); ++cx) {
                Rng rng(hash_at(seed, cx, 0, cz));
                const int x = cx * cell + rng.pick(0, cell - 1), z = cz * cell + rng.pick(0, cell - 1);
                if (!wild(x, z) || stone_.at(x, z) != 0 || at_hut(x, z) || s_.beyond_road.at(x, z) < kFromRoad || s_.to_water.at(x, z) < (s_.to_water.at(x, z) < kFromCliff && steep_coast(x, z) ? kFromCliff : kFromWater)) {
                    continue;
                }
                // The verges of freeways have plants of their own, and nothing may touch the wires over a tram.
                constexpr float kVerge = 24, kFromTram = 6;
                const Storey& ground = s_.storeys.at(0);
                const Near *road = ground.find(Sort::road, x, z), *tram = ground.find(Sort::tram, x, z);
                if ((road != nullptr && road->course >= 0 && road->out < kVerge && is_motorway(*s_.courses[static_cast<std::size_t>(road->course)].way)) || (tram != nullptr && tram->out < kFromTram)) {
                    continue;
                }
                constexpr float kWindy = 40;  // blocks from a sea cliff nothing stands higher than a shrub
                const bool windy = s_.to_water.near(x, z) < kWindy && steep_coast(x, z);
                const Landscape landscape = landscape_of(x, z);
                std::optional<Growth> what = choose(x, z, landscape, land_at(x, z), rng);
                if (windy && what && *what != Growth::boulder) {
                    what = Growth::shrub;
                }
                if (!what || house_.at(x, z) < static_cast<float>(room_of(*what)) || !clear(x, z, *what == Growth::boulder ? 4 : 2)) {
                    continue;
                }
                int y = 0;
                stand_on(world, g_, x, z, y);
                if (*what != Growth::boulder && *what != Growth::shrub) {
                    world.set(x, y - 1, z, earth);  // tilled earth would crumble under a trunk
                }
                world.set(x, y, z, air);
                world.set(x, y + 1, z, air);
                grow(world, x, y, z, *what, landscape, rock, rng);
            }
        }
    };
    scatter(kTreeCell, stream_seed(1, "bush trees"), [&](int x, int z, Landscape landscape, Land land, Rng& rng) -> std::optional<Growth> {
        double full = 0;
        switch (land) {
            case Land::woods: full = 1; break;
            case Land::bush: full = 0.75; break;
            case Land::scrub: full = 0.12; break;
            case Land::open: full = grows_everywhere(landscape) ? 0.5 : 0.07; break;
            case Land::field: full = 0.02; break;
            case Land::wet: full = landscape == Landscape::red_gum ? 0.4 : 0.05; break;
            default: break;
        }
        // Clearings and thickets.
        full *= 0.55 + 0.9 * noise2(0xb30, x / 60.0, z / 60.0);
        return stand_of(landscape).trees.pick(full, rng);
    });
    scatter(kUnderCell, stream_seed(1, "bush under trees"), [&](int x, int z, Landscape landscape, Land land, Rng& rng) -> std::optional<Growth> {
        double full = 0;
        switch (land) {
            case Land::woods:
            case Land::bush:
            case Land::scrub: full = 1; break;
            case Land::open: full = grows_everywhere(landscape) ? 0.45 : 0.12; break;
            case Land::wet: full = 0.1; break;
            case Land::field: full = landscape == Landscape::volcanic_plain ? 0.1 : 0; break;
            default: break;
        }
        full *= 0.4 + 1.2 * noise2(0xb31, x / 40.0, z / 40.0);
        if (landscape == Landscape::mountain_ash) {
            // Ferns crowd in the gullies.
            constexpr int kAside = 22;
            const float round = (s_.land.near(x - kAside, z) + s_.land.near(x + kAside, z) + s_.land.near(x, z - kAside) + s_.land.near(x, z + kAside)) / 4;
            full *= std::clamp(1.0 + (round - s_.land.at(x, z)) * 0.35, 0.5, 1.7);
        }
        return stand_of(landscape).under.pick(full, rng);
    });

    // Pines are planted in rows, and so are the cypresses along paddocks.
    constexpr int kRow = 6, kInRow = 4;
    scatter(1, 0, [&](int x, int z, Landscape landscape, Land land, Rng& rng) -> std::optional<Growth> {
        if (land == Land::pines) {
            const bool there = cell_of(x, kRow) * kRow == x && cell_of(z, kInRow) * kInRow == z && rng.chance(0.93);
            return there ? std::optional(Growth::pine) : std::nullopt;
        }
        // What the map leaves blank is grazing land on the lava plain, but bush or a park in the hills.
        if (land != Land::field && !(land == Land::open && landscape == Landscape::volcanic_plain)) {
            return std::nullopt;
        }
        const Paddock paddock = paddock_at(x, z);
        const bool there = paddock.to_edge < 1 && std::fmod(std::floor(paddock.along), kInRow) == 0 && border_of(paddock, landscape) == Border::cypress && rng.chance(0.95);
        return there ? std::optional(Growth::cypress) : std::nullopt;
    });
    snow_poles(world);
    mountain_huts(world);

    // Fallen trunks lie level on the ground, or they are not there.
    constexpr int kLogCell = 15, kLongest = 7;
    for (int cz = cell_of(s_.z0 - kReach, kLogCell); cz <= cell_of(s_.z0 + region_size + kReach, kLogCell); ++cz) {
        for (int cx = cell_of(s_.x0 - kReach, kLogCell); cx <= cell_of(s_.x0 + region_size + kReach, kLogCell); ++cx) {
            Rng rng(hash_at(0xb40, cx, 0, cz));
            const int x = cx * kLogCell + rng.pick(0, kLogCell - 1), z = cz * kLogCell + rng.pick(0, kLogCell - 1), length = rng.pick(4, kLongest);
            const bool along = rng.chance(0.5);
            const Land land = wild(x, z) ? land_at(x, z) : Land::none;
            if ((land != Land::woods && land != Land::bush) || !rng.chance(0.45)) {
                continue;
            }
            const Landscape landscape = landscape_of(x, z);
            const bool dark = landscape == Landscape::box_ironbark, mossy = landscape == Landscape::mountain_ash;
            const BlockId log = world.id(std::string(dark ? "dark_oak_log" : mossy ? "spruce_log" : "stripped_poplar_log") + (along ? "[axis=x]" : "[axis=z]")), moss = world.id("moss_carpet");
            int fits = 0;
            const auto at = [&](int i) { return std::pair{x + (along ? i : 0), z + (along ? 0 : i)}; };
            for (; fits < length; ++fits) {
                const auto [px, pz] = at(fits);
                if (!wild(px, pz) || stone_.at(px, pz) != 0 || g_.y_on(px, pz) != g_.y_on(x, z) || !clear(px, pz, 2)) {
                    break;
                }
            }
            for (int i = 0; fits >= 3 && i < fits; ++i) {
                const auto [px, pz] = at(i);
                const int y = g_.y_on(px, pz);
                world.set(px, y, pz, log);
                world.set(px, y + 1, pz, mossy && rng.chance(0.6) ? moss : air);
            }
        }
    }

    // A trunk or a stone may have taken the lower half of a fern or the soil from under one: what is left of it goes.
    std::vector<std::uint8_t> sort;  // 1: a plant that needs soil, 2: the upper half of one, 3: soil
    for (const std::string& state : world.palette().states()) {
        const bool low = state.contains("short_grass") || state.contains(":fern") || state.contains("tall_grass") || state.contains("large_fern") || state.contains(":bush") || state.contains("wildflowers") ||
                         state.contains("dry_grass") || state.contains("dead_bush") || state.contains(":wheat");
        const bool soil = state.contains("grass_block") || state.contains("dirt") || state.contains("podzol") || state.contains(":mud") || state.contains("sand") || state.contains("farmland");
        sort.push_back(low ? (state.contains("half=upper") ? 2 : 1) : soil ? 3 : 0);
    }
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (g_.cover.at(x, z) != Cover::green) {  // gardens too: paving came after their grass
                continue;
            }
            const int stone = stone_.at(x, z), y = stone == 0 ? g_.y_on(x, z) : kSea + Ground::floor_half(g_.top.at(x, z)) + stone + 1;
            const auto at = [&](int h) { return sort[world.get(x, y + h, z)]; };
            if (at(0) == 1 && at(-1) != 3) {
                world.set(x, y, z, air);
            }
            if (at(1) == 2 && at(0) != 1) {
                world.set(x, y + 1, z, air);
            }
        }
    }
}

}  // namespace real::bush
