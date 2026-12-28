#include "country/country.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "aussie/area.hpp"
#include "aussie/bush.hpp"
#include "aussie/homes.hpp"
#include "aussie/plants.hpp"
#include "aussie/suburb.hpp"
#include "building/house.hpp"
#include "building/style.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "country/relief.hpp"
#include "country/resort.hpp"
#include "country/resort_build.hpp"
#include "country/roads.hpp"
#include "country/groundwork.hpp"
#include "country/sites.hpp"
#include "country/surface.hpp"
#include "country/wild.hpp"
#include "detail/nature.hpp"

namespace {

constexpr float kClearOfFreeway = 11;
constexpr int kTreeRoom = 4;  // trees keep this far from a road's edge

class Country {
public:
    Country(World& world, const Atlas& atlas)
        : w_(world), atlas_(atlas), rx_(world.x0() / region_size), rz_(world.z0() / region_size), seed_(stream_seed(atlas.seed(), "country")),
          rng_(hash_at(seed_, rx_, 0, rz_)), coast_(find_coast(atlas, rx_, rz_)), roads_(lay_out_roads(atlas, rx_, rz_, coast_)),
          weather_(weather_of(atlas, world.x0(), world.z0())) {}

    void build() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                height_(x, z) = static_cast<float>(std::clamp(atlas_.ground(w_.x0() + x + 0.5, w_.z0() + z + 0.5), bottom_y + 3.0, top_y - 30.0));
            }
        }
        level_sites();
        for (const Resort& resort : coast_.resorts) {
            level_resort(resort, height_, used_);
        }
        if (coast_.lighthouse) {
            level_lighthouse(*coast_.lighthouse, w_.x0(), w_.z0(), height_, used_);
        }
        const Map<float> planned = height_;
        shape_land(height_, roads_);
        // The bank of a road higher up must not bury a resort: there the slope ends in a wall.
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (used_(x, z) != 0 && !near_road(x, z, 3)) {
                    height_(x, z) = planned(x, z);
                }
            }
        }
        claim_sites();
        // Places with a fixed position come first, then the village fills in around them.
        plan_service_area(works_);
        plan_stations(works_);
        plan_capital_gate(works_);
        if (const auto village = atlas_.village(rx_, rz_); !village || !aussie::here(village->x, village->z)) {
            plan_village(works_);
        }
        plan_sights(works_);
        plan_village_fuel(works_);
        choose_lots();
        choose_fields();
        const FreeColumn is_free = [this](int x, int z) { return used_(x, z) == 0 && !near_road(x, z, kTreeRoom); };
        const std::vector<Oasis> oases = dig_oases(w_, atlas_, weather_, height_, is_free);
        const std::vector<aussie::Pond> ponds = australian_ ? aussie::dig_ponds(w_, atlas_, height_, is_free) : std::vector<aussie::Pond>{};
        lay_ground(w_, atlas_, weather_, height_, used_);
        if (australian_) {
            aussie::dress_ground(w_, height_, used_, ponds);
        }
        build_roads(w_, atlas_, height_, roads_);
        for (const auto& work : works_.later) {
            work();
        }
        for (const Lot& lot : lots_) {
            house(lot);
        }
        for (const Lot& garden : gardens_) {
            plant_garden(garden);
        }
        for (const Lot& field : fields_) {
            plant_field(field);
        }
        for (const Site& site : sites_) {
            build_site(w_, atlas_, site);
        }
        for (const Lot& lot : homes_) {
            australian_home(lot);
        }
        for (const Resort& resort : coast_.resorts) {
            build_resort(w_, resort);
        }
        if (coast_.lighthouse) {
            build_lighthouse(w_, *coast_.lighthouse);
        }
        fill_oases(w_, oases, seed_);
        furnish_shore(w_, atlas_, weather_, height_, used_);
        const Rng wild(rng_.bits());
        if (australian_) {
            aussie::grow_bush(w_, atlas_, height_, used_, is_free, roads_.roads);
            grow_wild(w_, atlas_, weather_, height_, aussie::keep_european_plants_out(w_, used_),
                      [&](int x, int z) { return is_free(x, z) && !aussie::here(w_.x0() + x, w_.z0() + z); }, wild);
        } else {
            grow_wild(w_, atlas_, weather_, height_, used_, is_free, wild);
        }
        furnish_sea(w_, atlas_, weather_, height_, used_);
        make_it_last(w_);
        let_it_snow(w_, atlas_, weather_);
        settle_plants(w_);
        connect_blocks(w_);
    }

private:
    int top(int x, int z) const { return static_cast<int>(height_(x, z)); }
    bool near_road(int x, int z, float margin) const {
        const RoadCell& a = roads_.freeway(x, z);
        const RoadCell& b = roads_.minor(x, z);
        const RoadCell& c = roads_.rail(x, z);
        return (c.point != nullptr && c.out < margin) || (a.point != nullptr && a.out < margin) || (b.point != nullptr && b.out < margin);
    }

    // Level, dry, free ground?
    bool fits(int x0, int z0, int x1, int z1, int y, int slope) const {
        if (x0 < 4 || z0 < 4 || x1 > region_size - 5 || z1 > region_size - 5) {
            return false;
        }
        for (int z = z0 - 1; z <= z1 + 1; ++z) {
            for (int x = x0 - 1; x <= x1 + 1; ++x) {
                const RoadCell& freeway = roads_.freeway(x, z);
                if (used_(x, z) || near_road(x, z, 1) || (freeway.point != nullptr && freeway.out < kClearOfFreeway) || std::abs(top(x, z) - y) > slope || top(x, z) <= sea_level) {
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
                }
            }
            if (site.kind == SiteKind::suburb) {
                aussie::shape_drives(w_, atlas_, site, height_, used_, [this](int x, int z) { return near_road(x, z, 1); });
            }
        }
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
            if (road->kind != RoadKind::paved && road->kind != RoadKind::dirt) {
                continue;
            }
            for (std::size_t i = 6; i < road->points.size() && lots_.size() + homes_.size() < kMostHouses; i += 3) {
                const RoadPoint& p = road->points[i];
                if (std::hypot(p.x - village->x, p.z - village->z) > kVillageRadius || p.carried != Carried::ground) {
                    continue;
                }
                for (const int side : {-1, 1}) {
                    const double nx = -p.along_z * side, nz = p.along_x * side;
                    const Dir away = std::abs(nx) > std::abs(nz) ? (nx > 0 ? Dir::east : Dir::west) : (nz > 0 ? Dir::south : Dir::north);
                    const bool australian = aussie::here(p.x, p.z);
                    const int width = australian ? aussie::kFrontage : rng_.pick(9, 14), depth = australian ? aussie::kLotDepth : rng_.pick(9, 13);
                    const double off = half_width_of(road->kind) + (australian ? 5 : 3);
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
                        if (australian) {
                            homes_.push_back(lot);
                            continue;
                        }
                        lots_.push_back(lot);
                        garden_behind(lot);
                    }
                }
            }
        }
    }

    // A fenced garden, if the ground behind the house is free.
    void garden_behind(const Lot& lot) {
        const int deep = rng_.pick(7, 11);
        Lot garden = lot;
        switch (opposite(lot.front)) {
            case Dir::north: garden.z1 = lot.z0 - 2; garden.z0 = garden.z1 - deep; break;
            case Dir::south: garden.z0 = lot.z1 + 2; garden.z1 = garden.z0 + deep; break;
            case Dir::west: garden.x1 = lot.x0 - 2; garden.x0 = garden.x1 - deep; break;
            case Dir::east: garden.x0 = lot.x1 + 2; garden.x1 = garden.x0 + deep; break;
        }
        // Its own claim reaches one block further, up to the house.
        const auto is_open = [&](int x, int z) {
            const bool by_house = x >= lot.x0 - 1 && x <= lot.x1 + 1 && z >= lot.z0 - 1 && z <= lot.z1 + 1;
            constexpr int kFromBorder = 5;
            return by_house || (x >= kFromBorder && z >= kFromBorder && x < region_size - kFromBorder && z < region_size - kFromBorder && !used_(x, z) &&
                                !near_road(x, z, 1) && std::abs(top(x, z) - lot.y) <= 3 && top(x, z) > sea_level);
        };
        bool free = true;
        for (int z = garden.z0 - 1; z <= garden.z1 + 1; ++z) {
            for (int x = garden.x0 - 1; x <= garden.x1 + 1; ++x) {
                free = free && is_open(x, z);
            }
        }
        if (free) {
            claim(garden, lot.y);
            gardens_.push_back(garden);
        }
    }

    void plant_garden(const Lot& garden) {
        static constexpr std::array kFences{"oak_fence", "spruce_fence", "birch_fence", "cobblestone_wall"};
        static constexpr std::array kBeds{"carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=7]"};
        static constexpr std::array kFlowers{"poppy", "oxeye_daisy", "cornflower", "red_tulip", "pink_tulip", "allium"};
        const BlockId fence = w_.id(rng_.of(kFences)), grass = w_.id("grass_block[snowy=false]");
        bool beds = rng_.chance(0.6);
        const bool tree = rng_.chance(0.6), bales = rng_.chance(0.3);
        constexpr int kLastRow = 6;  // further from the furrow the soil would dry out
        const int cx = (garden.x0 + garden.x1) / 2, cz = (garden.z0 + garden.z1) / 2;
        beds = beds && cx - 1 > garden.x0 + 2;  // too narrow for a furrow, and nothing would grow
        for (int z = garden.z0; z <= garden.z1; ++z) {
            for (int x = garden.x0; x <= garden.x1; ++x) {
                const int gx = w_.x0() + x, gz = w_.z0() + z, y = garden.y;
                w_.set(gx, y, gz, grass);
                const bool edge = x == garden.x0 || x == garden.x1 || z == garden.z0 || z == garden.z1;
                if (edge) {
                    // The side by the house stays open.
                    const bool open = (garden.front == Dir::north && z == garden.z0) || (garden.front == Dir::south && z == garden.z1) ||
                                      (garden.front == Dir::west && x == garden.x0) || (garden.front == Dir::east && x == garden.x1);
                    if (!open) {
                        w_.set(gx, y + 1, gz, fence);
                    }
                } else if (beds && x < cx - 1 && x <= garden.x0 + kLastRow && z > garden.z0 + 1 && z < garden.z1 - 1) {
                    // Rows of vegetables either side of a wet furrow.
                    const int row = x - garden.x0 - 1;
                    w_.set(gx, y, gz, w_.id(row == 1 ? "water[level=0]" : "farmland[moisture=7]"));
                    if (row != 1) {
                        w_.set(gx, y + 1, gz, w_.id(kBeds[static_cast<std::size_t>(row) % kBeds.size()]));
                    }
                } else if (unit_at(seed_, gx, 3, gz) < 0.22) {
                    w_.set(gx, y + 1, gz, w_.id(kFlowers[hash_at(seed_, gx, 4, gz) % kFlowers.size()]));
                }
            }
        }
        const int tx = w_.x0() + garden.x1 - 3, tz = w_.z0() + cz;
        if (tree) {
            w_.set(tx, garden.y + 1, tz, air);
            grow_tree(w_, tx, garden.y + 1, tz, rng_.chance(0.3) ? Tree::cherry : Tree::oak, Rng(rng_.bits()));
        }
        if (bales) {
            w_.set(w_.x0() + garden.x1 - 1, garden.y + 1, w_.z0() + garden.z1 - 1, w_.id("hay_block[axis=x]"));
            w_.set(w_.x0() + garden.x1 - 2, garden.y + 1, w_.z0() + garden.z1 - 1, w_.id("composter[level=4]"));
        }
    }

    // Fruit trees in rows on mown grass.
    void plant_orchard(const Lot& field) {
        const Tree kind = rng_.chance(0.35) ? Tree::cherry : Tree::oak;
        for (int z = field.z0 + 4; z <= field.z1 - 4; z += 7) {
            for (int x = field.x0 + 4; x <= field.x1 - 4; x += 7) {
                w_.set(w_.x0() + x, field.y + 1, w_.z0() + z, air);
                if (aussie::here(w_.x0() + x, w_.z0() + z)) {
                    aussie::grow(w_, w_.x0() + x, field.y + 1, w_.z0() + z, aussie::Plant::lemon_tree, Rng(rng_.bits()));
                } else {
                    grow_tree(w_, w_.x0() + x, field.y + 1, w_.z0() + z, kind, Rng(rng_.bits()));
                }
            }
        }
        w_.set(w_.x0() + field.x1 - 1, field.y + 1, w_.z0() + field.z1 - 1, w_.id("barrel[facing=up,open=false]"));
        w_.set(w_.x0() + field.x1 - 2, field.y + 1, w_.z0() + field.z1 - 1, w_.id("composter[level=2]"));
    }

    // Round stacks and loose bales on a cut meadow.
    void stack_hay(const Lot& field) {
        const BlockId bale = w_.id("hay_block[axis=y]"), post = w_.id("spruce_fence");
        for (int z = field.z0 + 4; z <= field.z1 - 4; z += 8) {
            for (int x = field.x0 + 4; x <= field.x1 - 4; x += 8) {
                const int gx = w_.x0() + x, gz = w_.z0() + z, tall = rng_.pick(3, 5);
                for (int h = 1; h <= tall; ++h) {
                    const double r = h == tall ? 0.5 : h == tall - 1 ? 1.2 : 1.9;
                    for (int a = -2; a <= 2; ++a) {
                        for (int b = -2; b <= 2; ++b) {
                            if (std::hypot(a, b) <= r) {
                                w_.set(gx + a, field.y + h, gz + b, bale);
                            }
                        }
                    }
                }
                w_.set(gx, field.y + tall + 1, gz, post);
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
                    if (cx > 0 && cz > 0 && cx < region_size && cz < region_size && weather_.warmth(cx, cz) > kColdFrom && weather_.warmth(cx, cz) < kDryFrom &&
                        fits(field.x0, field.z0, field.x1, field.z1, field.y, 2)) {
                        claim(field, field.y);
                        fields_.push_back(field);
                    }
                }
            }
        }
    }

    void australian_home(const Lot& lot) {
        static constexpr std::array kStyles{aussie::Style::weatherboard, aussie::Style::veneer, aussie::Style::weatherboard, aussie::Style::federation, aussie::Style::bungalow};
        const Dir ahead = opposite(lot.front), right = turn(ahead, 1);
        const int x = dx(ahead) + dx(right) > 0 ? lot.x0 : lot.x1, z = dz(ahead) + dz(right) > 0 ? lot.z0 : lot.z1;
        const Plot plot(w_, w_.x0() + x, lot.y, w_.z0() + z, ahead);
        w_.biomes.fill(lot.x0, lot.z0, lot.x1, lot.z1, biome::Kind::suburb);
        const bool flipped = rng_.chance(0.5);
        aussie::build_home(plot, rng_.of(kStyles), flipped, {}, Rng(rng_.bits()));
        // The driveway goes on to the road.
        const aussie::Side side(plot, aussie::kFrontage, flipped);
        for (int v = aussie::kDriveFrom; v <= aussie::kDriveTo; ++v) {
            for (int u = -1; u > -12; --u) {
                const int gx = plot.x(u, side.v(v)) - w_.x0(), gz = plot.z(u, side.v(v)) - w_.z0();
                if (!Map<int>::inside(gx, gz) || near_road(gx, gz, 0)) {
                    break;
                }
                w_.set(w_.x0() + gx, top(gx, gz), w_.z0() + gz, w_.id("light_gray_concrete"));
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
        const bool pasture = rng_.chance(0.5);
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
            // Not every meadow is grazed.
            if (const double use = rng_.unit(); use < 0.4) {
                plant_orchard(field);
            } else if (use < 0.65) {
                stack_hay(field);
            }
        } else {
            // A scarecrow.
            w_.set(cx, field.y + 1, cz, fence);
            w_.set(cx, field.y + 2, cz, w_.id("hay_block[axis=y]"));
            w_.set(cx, field.y + 3, cz, w_.id("carved_pumpkin[facing=south]"));
        }
    }

    World& w_;
    const Atlas& atlas_;
    int rx_, rz_;
    std::uint64_t seed_;
    Rng rng_;
    Coast coast_;
    RoadLayers roads_;
    Weather weather_;
    Map<float> height_;
    Map<unsigned char> used_;
    std::vector<Lot> lots_, gardens_, fields_;
    Groundwork works_{w_, atlas_, height_, used_, roads_};
    std::vector<Site> sites_;
    std::vector<Lot> homes_;  // Australian ones, garden and all
    bool australian_ = aussie::touches(w_.x0(), w_.z0());
};

}  // namespace

void generate_country(World& world, const Atlas& atlas) { Country(world, atlas).build(); }
