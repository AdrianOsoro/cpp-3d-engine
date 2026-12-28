#include "country/country.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "building/house.hpp"
#include "building/style.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "country/lines.hpp"
#include "country/roads.hpp"
#include "country/sites.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kTreeSpacing = 6;
constexpr int kEdge = 5;  // trees keep this far from the border, so none is cut in half

class Country {
public:
    Country(World& world, const Atlas& atlas)
        : w_(world), atlas_(atlas), rx_(world.x0() / region_size), rz_(world.z0() / region_size), seed_(stream_seed(atlas.seed(), "country")),
          rng_(hash_at(seed_, rx_, 0, rz_)), roads_(lay_out_roads(atlas, rx_, rz_)) {}

    void build() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                height_(x, z) = static_cast<float>(std::clamp(atlas_.ground(w_.x0() + x + 0.5, w_.z0() + z + 0.5), bottom_y + 3.0, top_y - 30.0));
                climate_(x, z) = atlas_.climate(w_.x0() + x, w_.z0() + z);
            }
        }
        level_sites();
        shape_land(height_, roads_);
        claim_sites();
        claim_lines();
        choose_lots();
        choose_fields();
        ground();
        build_roads(w_, height_, roads_);
        for (const Lot& lot : lots_) {
            house(lot);
        }
        for (const Lot& field : fields_) {
            plant_field(field);
        }
        for (const Site& site : sites_) {
            build_site(w_, atlas_, site);
        }
        power_and_signals();
        green();
        settle_plants(w_);
        connect_blocks(w_);
    }

private:
    int top(int x, int z) const { return static_cast<int>(height_(x, z)); }
    bool near_road(int x, int z, float margin) const {
        const RoadCell& a = roads_.freeway(x, z);
        const RoadCell& b = roads_.minor(x, z);
        return (a.point != nullptr && a.out < margin) || (b.point != nullptr && b.out < margin);
    }

    // Level, dry, free ground?
    bool fits(int x0, int z0, int x1, int z1, int y, int slope) const {
        if (x0 < 4 || z0 < 4 || x1 > region_size - 5 || z1 > region_size - 5) {
            return false;
        }
        for (int z = z0 - 1; z <= z1 + 1; ++z) {
            for (int x = x0 - 1; x <= x1 + 1; ++x) {
                if (used_(x, z) || near_road(x, z, 1) || std::abs(top(x, z) - y) > slope || top(x, z) <= sea_level) {
                    return false;
                }
            }
        }
        return true;
    }

    void claim(const Lot& lot, int y) {
        for (int z = lot.z0 - 1; z <= lot.z1 + 1; ++z) {
            for (int x = lot.x0 - 1; x <= lot.x1 + 1; ++x) {
                used_(x, z) = 1;
                height_(x, z) = static_cast<float>(y);
            }
        }
    }

    // Levels the land of every site, and slopes it gently into the land around.
    void level_sites() {
        constexpr int kApron = 24;
        sites_ = sites_in(atlas_, rx_, rz_);
        for (const Site& site : sites_) {
            if (site.by_sea) {
                continue;
            }
            for (int z = std::max(0, site.z0 - w_.z0() - kApron); z <= std::min(region_size - 1, site.z1 - w_.z0() + kApron); ++z) {
                for (int x = std::max(0, site.x0 - w_.x0() - kApron); x <= std::min(region_size - 1, site.x1 - w_.x0() + kApron); ++x) {
                    const int off = std::max({site.x0 - w_.x0() - x, x - (site.x1 - w_.x0()), site.z0 - w_.z0() - z, z - (site.z1 - w_.z0()), 0});
                    const auto share = static_cast<float>(smoothstep(0, 1, 1.0 - static_cast<double>(off) / (kApron + 1)));
                    height_(x, z) += (static_cast<float>(site.ground) - height_(x, z)) * share;
                }
            }
        }
    }

    // Nothing else is built or planted there. The builders of a site plant their own trees.
    void claim_sites() {
        for (const Site& site : sites_) {
            for (int z = site.z0 - w_.z0(); z <= site.z1 - w_.z0(); ++z) {
                for (int x = site.x0 - w_.x0(); x <= site.x1 - w_.x0(); ++x) {
                    used_(x, z) = 1;
                    if (!site.by_sea) {
                        height_(x, z) = static_cast<float>(site.ground);  // a road's bank may have reached in
                    }
                }
            }
        }
    }

    // Posts get their ground before houses and fields do.
    void claim_lines() {
        lines_ = Lines(atlas_).in(rx_, rz_);
        for (const auto& line : lines_) {
            for (const Post& post : line->posts) {
                const int half = footing_of(post), px = post.x - w_.x0(), pz = post.z - w_.z0();
                for (int z = std::max(0, pz - half); z <= std::min(region_size - 1, pz + half); ++z) {
                    for (int x = std::max(0, px - half); x <= std::min(region_size - 1, px + half); ++x) {
                        used_(x, z) = 1;
                        if (post.kind == PostKind::substation) {
                            height_(x, z) = static_cast<float>(post.foot);
                        }
                    }
                }
            }
        }
    }

    void power_and_signals() {
        for (const auto& line : lines_) {
            build_line(w_, *line);
            for (int z = std::max(0, line->z0 - w_.z0()); z <= std::min(region_size - 1, line->z1 - w_.z0()); ++z) {
                for (int x = std::max(0, line->x0 - w_.x0()); x <= std::min(region_size - 1, line->x1 - w_.x0()); ++x) {
                    if (under_wires(*line, w_.x0() + x, w_.z0() + z)) {
                        no_trees_(x, z) = 1;
                    }
                }
            }
        }
        const FreeLand land{
            [&](int x, int z, int half, int slope) {
                const int lx = x - w_.x0(), lz = z - w_.z0();
                return Map<int>::inside(lx, lz) && no_trees_(lx, lz) == 0 && fits(lx - half, lz - half, lx + half, lz + half, top(lx, lz), slope);
            },
            [&](int x, int z, int half) {
                for (int b = z - w_.z0() - half; b <= z - w_.z0() + half; ++b) {
                    for (int a = x - w_.x0() - half; a <= x - w_.x0() + half; ++a) {
                        no_trees_(a, b) = 1;
                    }
                }
            },
            [&](int x, int z) { return top(x - w_.x0(), z - w_.z0()); },
        };
        build_masts(w_, atlas_, land);
        build_water_tower(w_, atlas_, land);
    }

    // Walks along each small road near the village and puts houses on both sides, facing it.
    void choose_lots() {
        const auto village = atlas_.village(rx_, rz_);
        if (!village) {
            return;
        }
        constexpr double kVillageRadius = 105;
        constexpr std::size_t kMostHouses = 34;
        for (const auto& road : roads_.roads) {
            if (road->kind == RoadKind::freeway) {
                continue;
            }
            for (std::size_t i = 6; i < road->points.size() && lots_.size() < kMostHouses; i += 3) {
                const RoadPoint& p = road->points[i];
                if (std::hypot(p.x - village->x, p.z - village->z) > kVillageRadius || p.carried != Carried::ground) {
                    continue;
                }
                for (const int side : {-1, 1}) {
                    const double nx = -p.along_z * side, nz = p.along_x * side;
                    const Dir away = std::abs(nx) > std::abs(nz) ? (nx > 0 ? Dir::east : Dir::west) : (nz > 0 ? Dir::south : Dir::north);
                    const int width = rng_.pick(9, 14), depth = rng_.pick(9, 13);
                    const double off = half_width_of(road->kind) + 3;
                    const int fx = static_cast<int>(p.x - w_.x0() + nx * off), fz = static_cast<int>(p.z - w_.z0() + nz * off);
                    Lot lot{};
                    lot.front = opposite(away);
                    lot.district = rng_.chance(0.4) ? District::crafts : rng_.chance(0.5) ? District::slums : District::docks;
                    lot.y = static_cast<int>(p.height);
                    if (dx(away) != 0) {
                        lot.x0 = dx(away) > 0 ? fx : fx - depth + 1;
                        lot.x1 = lot.x0 + depth - 1;
                        lot.z0 = fz - width / 2;
                        lot.z1 = lot.z0 + width - 1;
                    } else {
                        lot.z0 = dz(away) > 0 ? fz : fz - depth + 1;
                        lot.z1 = lot.z0 + depth - 1;
                        lot.x0 = fx - width / 2;
                        lot.x1 = lot.x0 + width - 1;
                    }
                    if (fits(lot.x0, lot.z0, lot.x1, lot.z1, lot.y, 4)) {
                        claim(lot, lot.y);
                        lots_.push_back(lot);
                    }
                }
            }
        }
    }

    // Fields lie beside the dirt tracks, further out.
    void choose_fields() {
        for (const auto& road : roads_.roads) {
            if (road->kind != RoadKind::dirt && road->kind != RoadKind::paved) {
                continue;
            }
            for (std::size_t i = 20; i < road->points.size(); i += 14) {
                const RoadPoint& p = road->points[i];
                for (const int side : {-1, 1}) {
                    const int w = rng_.pick(14, 26), d = rng_.pick(14, 26);
                    const double off = half_width_of(road->kind) + 3 + std::max(w, d) * 0.72;
                    const int cx = static_cast<int>(p.x - w_.x0() - p.along_z * side * off), cz = static_cast<int>(p.z - w_.z0() + p.along_x * side * off);
                    const Lot field{cx - w / 2, cz - d / 2, cx + w / 2, cz + d / 2, static_cast<int>(p.height), Dir::north, District::slums};
                    if (cx > 0 && cz > 0 && cx < region_size && cz < region_size && climate_(cx, cz) != Climate::cold &&
                        fits(field.x0, field.z0, field.x1, field.z1, field.y, 2)) {
                        claim(field, field.y);
                        fields_.push_back(field);
                    }
                }
            }
        }
    }

    void ground() {
        const std::uint64_t noise = stream_seed(atlas_.seed(), "country ground");
        const BlockId bedrock = w_.id("bedrock"), stone = w_.id("stone"), dirt = w_.id("dirt"), snow = w_.id("snow_block"), sandstone = w_.id("sandstone");
        const BlockId water = w_.id("water[level=0]"), ice = w_.id("ice");
        const Mix soil = w_.mix({{"grass_block[snowy=false]", 14}, {"moss_block", 1}, {"coarse_dirt", 1}});
        const Mix cold_soil = w_.mix({{"snow_block", 9}, {"grass_block[snowy=false]", 1}, {"podzol[snowy=false]", 2}, {"coarse_dirt", 1}});
        const Mix sand = w_.mix({{"sand", 8}, {"smooth_sandstone", 1}});
        const Mix dry_soil = w_.mix({{"sand", 5}, {"red_sand", 3}, {"coarse_dirt", 1}, {"terracotta", 1}});
        const Mix sea_bed = w_.mix({{"sand", 5}, {"gravel", 2}, {"clay", 1}});
        const Mix rock = w_.mix({{"stone", 5}, {"andesite", 3}, {"tuff", 1}, {"cobblestone", 1}});
        const std::array bands{w_.id("terracotta"), w_.id("orange_terracotta"), w_.id("red_sandstone"), w_.id("yellow_terracotta"), w_.id("brown_terracotta"), w_.id("white_terracotta")};
        const Mix wall = w_.mix({{"cobblestone", 4}, {"stone_bricks", 2}, {"mossy_cobblestone", 1}, {"andesite", 1}});
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int gx = w_.x0() + x, gz = w_.z0() + z, y1 = top(x, z);
                int lowest = y1;
                for (const Dir d : all_dirs) {
                    if (Map<int>::inside(x + dx(d), z + dz(d))) {
                        lowest = std::min(lowest, top(x + dx(d), z + dz(d)));
                    }
                }
                const Climate climate = climate_(x, z);
                const bool steep = y1 - lowest > 2;
                for (int y = bottom_y; y <= y1; ++y) {
                    BlockId block = stone;
                    if (y == bottom_y) {
                        block = bedrock;
                    } else if (y >= lowest - 3) {
                        const double band = y / 3.0 + 1.5 * noise2(noise, gx / 40.0, gz / 40.0);
                        block = climate == Climate::dry ? bands[static_cast<std::size_t>(band) % bands.size()] : rock.at(gx, y, gz);
                    }
                    w_.set(gx, y, gz, block);
                }
                if (y1 < sea_level) {
                    for (int y = y1 - 2; y <= y1; ++y) {
                        w_.set(gx, y, gz, sea_bed.at(gx, y, gz));
                    }
                    for (int y = y1 + 1; y <= sea_level; ++y) {
                        w_.set(gx, y, gz, y == sea_level && climate == Climate::cold && noise2(noise ^ 5, gx / 24.0, gz / 24.0) > 0.45 ? ice : water);
                    }
                } else if (used_(x, z) && y1 - lowest >= 2) {
                    for (int y = lowest; y <= y1; ++y) {
                        w_.set(gx, y, gz, wall.at(gx, y, gz));
                    }
                } else if (y1 <= sea_level + 2) {
                    for (int y = y1 - 3; y <= y1; ++y) {
                        w_.set(gx, y, gz, y > y1 - 3 ? sand.at(gx, y, gz) : sandstone);
                    }
                } else if (!steep) {
                    for (int y = y1 - 3; y < y1; ++y) {
                        w_.set(gx, y, gz, climate == Climate::dry ? sandstone : dirt);
                    }
                    const bool high = y1 > 172 + 12 * noise2(noise ^ 3, gx / 20.0, gz / 20.0);
                    w_.set(gx, y1, gz, high ? snow : climate == Climate::dry ? dry_soil.at(gx, y1, gz) : climate == Climate::cold ? cold_soil.at(gx, y1, gz) : soil.at(gx, y1, gz));
                }
            }
        }
    }

    void house(const Lot& local) {
        Lot lot = local;
        lot.x0 += w_.x0();
        lot.x1 += w_.x0();
        lot.z0 += w_.z0();
        lot.z1 += w_.z0();
        const std::vector<Style> styles = styles_for(w_, lot.district, lot.width(), lot.depth());
        const auto choice = static_cast<std::size_t>(rng_.pick(0, static_cast<int>(styles.size()) - 1));
        build_house(w_, lot, styles[choice], Rng(rng_.bits()));
        // Gravel from the door out to the road.
        const int cx = (local.x0 + local.x1) / 2, cz = (local.z0 + local.z1) / 2;
        const int out = (dx(lot.front) != 0 ? (local.x1 - local.x0) : (local.z1 - local.z0)) / 2 + 1;
        const BlockId gravel = w_.id("gravel");
        for (int i = out; i < out + 5; ++i) {
            for (int side = -(lot.width() / 2); side <= lot.width() / 2; ++side) {
                const int x = cx + dx(lot.front) * i + dz(lot.front) * side, z = cz + dz(lot.front) * i + dx(lot.front) * side;
                if (Map<int>::inside(x, z) && !near_road(x, z, 0) && top(x, z) == lot.y && std::abs(side) < 3) {
                    w_.set(w_.x0() + x, lot.y, w_.z0() + z, gravel);
                }
            }
        }
    }

    void plant_field(const Lot& field) {
        static constexpr std::array kCrops{"wheat[age=7]", "carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=5]"};
        const BlockId soil = w_.id("farmland[moisture=7]"), water = w_.id("water[level=0]"), fence = w_.id("oak_fence");
        const bool pasture = rng_.chance(0.35);
        const BlockId crop = w_.id(rng_.of(kCrops));
        const BlockId grass = w_.id("grass_block[snowy=false]"), short_grass = w_.id("short_grass");
        for (int z = field.z0; z <= field.z1; ++z) {
            for (int x = field.x0; x <= field.x1; ++x) {
                const int gx = w_.x0() + x, gz = w_.z0() + z, y = field.y;
                const bool edge = x == field.x0 || x == field.x1 || z == field.z0 || z == field.z1;
                const bool gate = edge && (x == (field.x0 + field.x1) / 2);
                w_.set(gx, y, gz, grass);
                if (edge) {
                    w_.set(gx, y + 1, gz, gate ? w_.id("oak_fence_gate[facing=north,in_wall=false,open=false,powered=false]") : fence);
                } else if (pasture) {
                    if (unit_at(seed_, gx, 1, gz) < 0.3) {
                        w_.set(gx, y + 1, gz, short_grass);
                    }
                } else if ((x - field.x0) % 8 == 4 || (x == field.x1 - 1 && (x - field.x0) % 8 > 0 && (x - field.x0) % 8 < 4)) {
                    // A channel every 8 blocks, and one more at the end if the last rows would be too far from water.
                    w_.set(gx, y, gz, water);
                } else {
                    w_.set(gx, y, gz, soil);
                    w_.set(gx, y + 1, gz, crop);
                }
            }
        }
        const int cx = w_.x0() + field.x0 + 2, cz = w_.z0() + field.z0 + 2;
        if (pasture) {
            w_.set(cx, field.y + 1, cz, w_.id("water_cauldron[level=3]"));
            w_.set(cx + 1, field.y + 1, cz, w_.id("hay_block[axis=x]"));
        } else {
            // A scarecrow.
            w_.set(cx, field.y + 1, cz, fence);
            w_.set(cx, field.y + 2, cz, w_.id("hay_block[axis=y]"));
            w_.set(cx, field.y + 3, cz, w_.id("carved_pumpkin[facing=south]"));
        }
    }

    void green() {
        const std::uint64_t noise = stream_seed(atlas_.seed(), "country green");
        const BlockId grass_block = w_.id("grass_block[snowy=false]"), snow = w_.id("snow_block"), podzol = w_.id("podzol[snowy=false]"), moss = w_.id("moss_block");
        const BlockId sand = w_.id("sand"), red_sand = w_.id("red_sand");
        const BlockId cactus = w_.id("cactus[age=0]"), dead_bush = w_.id("dead_bush"), grass = w_.id("short_grass"), fern = w_.id("fern");
        static constexpr std::array kFlowers{"poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "pink_tulip", "red_tulip"};
        for (int gz = 0; gz < region_size; gz += kTreeSpacing) {
            for (int gx = 0; gx < region_size; gx += kTreeSpacing) {
                const int x = gx + rng_.pick(0, kTreeSpacing - 1), z = gz + rng_.pick(0, kTreeSpacing - 1);
                const double roll = rng_.unit();
                Rng own(rng_.bits());
                if (x < kEdge || z < kEdge || x >= region_size - kEdge || z >= region_size - kEdge || used_(x, z) || no_trees_(x, z) || near_road(x, z, 4)) {
                    continue;
                }
                const int wx = w_.x0() + x, wz = w_.z0() + z, y = top(x, z);
                const BlockId under = w_.get(wx, y, wz);
                if (w_.get(wx, y + 1, wz) != air || w_.get(wx, y + 7, wz) != air) {
                    continue;
                }
                const double wood = smoothstep(0.4, 0.62, fbm2(noise, wx / 85.0, wz / 85.0, 3));
                if (climate_(x, z) == Climate::dry) {
                    if ((under == sand || under == red_sand) && roll < 0.12) {
                        for (int k = 1; k <= own.pick(1, 3); ++k) {
                            w_.set(wx, y + k, wz, cactus);
                        }
                    }
                    continue;
                }
                if (roll < wood * 0.9 + 0.03 && (under == grass_block || under == snow || under == podzol || under == moss)) {
                    const bool cold = climate_(x, z) == Climate::cold || y > 125;
                    const Tree kind = cold ? (own.chance(0.6) ? Tree::spruce : Tree::pine) : own.chance(0.62) ? Tree::oak : own.chance(0.96) ? Tree::birch : Tree::cherry;
                    grow_tree(w_, wx, y + 1, wz, kind, own);
                }
            }
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int wx = w_.x0() + x, wz = w_.z0() + z, y = top(x, z);
                const BlockId under = w_.get(wx, y, wz);
                if (used_(x, z) || w_.get(wx, y + 1, wz) != air) {
                    continue;
                }
                const double roll = unit_at(noise, wx, y, wz);
                if (under == grass_block || under == podzol || under == moss) {
                    if (roll < 0.26) {
                        w_.set(wx, y + 1, wz, climate_(x, z) == Climate::cold ? fern : grass);
                    } else if (roll < 0.26 + 0.07 * noise2(noise ^ 1, wx / 11.0, wz / 11.0)) {
                        const auto kind = static_cast<std::size_t>(noise2(noise ^ 2, wx / 17.0, wz / 17.0) * 16) % kFlowers.size();
                        w_.set(wx, y + 1, wz, w_.id(kFlowers[kind]));
                    }
                } else if ((under == sand || under == red_sand) && climate_(x, z) == Climate::dry && roll < 0.02) {
                    w_.set(wx, y + 1, wz, dead_bush);
                }
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    int rx_, rz_;
    std::uint64_t seed_;
    Rng rng_;
    RoadLayers roads_;
    Map<float> height_;
    Map<Climate> climate_;
    Map<unsigned char> used_;
    std::vector<Lot> lots_, fields_;
    std::vector<Site> sites_;
    std::vector<std::shared_ptr<const Line>> lines_;
    Map<unsigned char> no_trees_;  // because of wires, masts and the like
};

}  // namespace

void generate_country(World& world, const Atlas& atlas) { Country(world, atlas).build(); }
