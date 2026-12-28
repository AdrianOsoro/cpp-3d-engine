// A small airfield for people who fly for fun: a grass or short paved strip, hangars, a clubhouse, gliders and light
// aircraft, and a balloon on its rope. This file also answers where runways, stands and berths of all sites lie.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>

#include "country/airport_plan.hpp"
#include "country/airsea.hpp"
#include "country/airsea_kit.hpp"
#include "country/seaport_plan.hpp"
#include "country/vessels.hpp"

namespace airsea {

namespace {

constexpr int kStrip = 90, kStripHalf = 7, kStripEnd = 10;  // the strip's middle line, half its width, and its distance from the ends
constexpr int kParkZ = 44;                                  // where light aircraft stand with their noses
constexpr std::array kLightStands{StandPlan{96, Aircraft::propeller_high, true, false}, StandPlan{118, Aircraft::propeller_low, true, false},
                                  StandPlan{140, Aircraft::propeller_high, false, false}};
constexpr int kGrassPark = 26;

bool is_paved(const Site& site) { return site.seed / 32 % 3 == 0; }

class Airfield {
public:
    Airfield(World& world, const Atlas& atlas, const Site& site)
        : w_(world), atlas_(atlas), site_(site), lie_(lie_of(site)), d_(draft_of(world, site, lie_)), rng_(site.seed),
          climate_(atlas.climate((site.x0 + site.x1) / 2.0, (site.z0 + site.z1) / 2.0)), end_(lie_.length - 1), grass_(turf(world, climate_)) {
        gate_ = lie_.front_is_end ? 0 : std::clamp(static_cast<int>(local_x(lie_, site.road_x, site.road_z)), 12, end_ - 12);
    }

    void build() {
        d_.box(0, 0, 0, end_, 0, lie_.depth - 1, grass_);
        strip();
        ways();
        clubhouse(d_.part(40, 0, 10));
        const std::string_view colour = site_.seed / 4 % 2 == 0 ? "red" : "blue";
        for (int i = 0; i < 3; ++i) {
            hangar(d_.part(84 + i * 26, 0, 9), colour, i);
        }
        for (const StandPlan& stand : kLightStands) {
            if (stand.taken) {
                build_aircraft(d_.part(stand.x, 0, kParkZ, Dir::south, Dir::west), stand.kind, airline_livery(site_.seed / 8 + static_cast<std::uint64_t>(stand.x)));
            }
            d_.box(stand.x - 1, 0, kParkZ - 2, stand.x + 1, 0, kParkZ - 2, "white_concrete");
        }
        // Gliders wait beside the strip, one wing tip on the ground, and a cable winch at its far end.
        for (int i = 0; i < 3; ++i) {
            build_aircraft(d_.part(28 + i * 27, 0, 66 + i % 2 * 2, Dir::east, Dir::south), Aircraft::glider, airline_livery(site_.seed / 16 + static_cast<std::uint64_t>(i)));
        }
        van(d_.part(end_ - 12, 0, kStrip - kStripHalf - 6), "yellow", true);
        windsock(d_.part(end_ / 2 + 12, 0, kStrip - kStripHalf - 4));
        balloon(d_.part(148, 0, 68));
        surroundings();
        const bool end = lie_.front_is_end;
        const int x = end ? 0 : gate_, z = end ? kGrassPark : 0;
        lay_drive(w_, atlas_, site_, d_.wx(x, z), d_.wz(x, z), d_.turned(end ? Dir::west : Dir::north), 2.5);
    }

private:
    void strip() {
        const bool paved = is_paved(site_);
        const Mix asphalt = d_.mix({{"gray_concrete", 6}, {"cyan_terracotta", 2}, {"andesite", 1}});
        const Mix mown = climate_ == Climate::mild ? d_.mix({{"moss_block", 1}}) : climate_ == Climate::dry ? d_.mix({{"smooth_sandstone", 4}, {"coarse_dirt", 1}}) : d_.mix({{"packed_ice", 1}, {"snow_block", 3}});
        const Mix light = climate_ == Climate::mild ? d_.mix({{"grass_block[snowy=false]", 1}}) : mown;
        for (int x = kStripEnd; x <= end_ - kStripEnd; ++x) {
            for (int z = kStrip - kStripHalf; z <= kStrip + kStripHalf; ++z) {
                d_.put(x, 0, z, paved ? asphalt : x / 8 % 2 == 0 ? mown : light);  // stripes left by the mower
            }
            if (paved && x % 12 < 6 && x > 34 && x < end_ - 34) {
                d_.put(x, 0, kStrip, "white_concrete");
            }
            // White boards mark the edges.
            if (x % 14 == 0) {
                for (const int z : {kStrip - kStripHalf - 1, kStrip + kStripHalf + 1}) {
                    d_.put(x, 1, z, "white_concrete_slab[type=bottom]");
                    d_.put(x + 1, 1, z, "red_concrete_slab[type=bottom]");
                }
            }
        }
        for (const bool far : {false, true}) {
            for (int i = 1; i <= 5; ++i) {
                for (int z = kStrip - 5; z <= kStrip + 5; z += 2) {
                    d_.put(far ? end_ - kStripEnd - i : kStripEnd + i, 0, z, "white_concrete");
                }
            }
            const Dir flight = far ? opposite(lie_.along) : lie_.along;
            const std::string_view number = flight == Dir::north ? "36" : flight == Dir::east ? "09" : flight == Dir::south ? "18" : "27";
            const Draft at = far ? d_.part(end_ - kStripEnd - 13, 0, kStrip + 3, Dir::north, Dir::east) : d_.part(kStripEnd + 13, 0, kStrip - 3, Dir::south, Dir::west);
            at.write(0, 0, 0, number, "white_concrete");
        }
    }

    void ways() {
        const Mix path = d_.mix({{"gravel", 4}, {"andesite", 1}, {"cobblestone", 1}});
        const Mix apron = is_paved(site_) ? d_.mix({{"smooth_stone", 3}, {"andesite", 1}}) : d_.mix({{"gravel", 3}, {"coarse_dirt", 1}, {"andesite", 1}});
        d_.box(lie_.front_is_end ? 0 : 10, 0, kGrassPark - 1, end_ - 12, 0, kGrassPark + 1, path);
        if (!lie_.front_is_end) {
            d_.box(gate_ - 1, 0, 0, gate_ + 1, 0, kGrassPark, path);
        }
        d_.box(80, 0, kGrassPark + 2, 162, 0, 40, apron);
        d_.box(48, 0, kGrassPark + 2, 50, 0, 60, path);
        // Cars on the grass, noses to the fence.
        for (int x = 12; x < 34; x += 5) {
            if (std::abs(x + 1 - gate_) > 5 && rng_.chance(0.75)) {
                car(d_.part(x, 0, kGrassPark - 3, Dir::north, Dir::east), rng_.bits());
            }
        }
        car(d_.part(66, 0, kGrassPark - 3, Dir::north, Dir::east), rng_.bits());
    }

    // Timber with a veranda towards the strip, a bar, armchairs by the stove, and a lookout on the roof.
    void clubhouse(const Draft& h) const {
        constexpr int kRight = 20, kFront = 10, kTop = 5;
        h.box(0, 0, 0, kRight, 0, kFront, "spruce_planks");
        for (int x = 0; x <= kRight; ++x) {
            for (int z = 0; z <= kFront; ++z) {
                const bool end = x == 0 || x == kRight, side = z == 0 || z == kFront;
                if (!end && !side) {
                    continue;
                }
                const int along = side ? x : z;
                const bool post = along % 5 == 0;
                for (int y = 1; y < kTop; ++y) {
                    h.put(x, y, z, post ? "stripped_spruce_log[axis=y]" : y == 1 ? "cobblestone" : y <= 3 && along % 5 != 1 && along % 5 != 4 ? "glass_pane" : "white_terracotta");
                }
            }
        }
        // The roof overhangs on all sides and slopes to front and back.
        for (int x = -2; x <= kRight + 2; ++x) {
            for (int z = -2; z <= kFront + 5; ++z) {
                const int from_eaves = std::min(z + 2, kFront + 5 - z), half = from_eaves;
                h.put(x, kTop + half / 2, z, half % 2 == 0 ? "dark_oak_slab[type=bottom]" : "dark_oak_slab[type=top]");
                if ((x == 0 || x == kRight) && z >= 0 && z <= kFront) {
                    h.box(x, kTop, z, x, kTop - 1 + half / 2, z, "spruce_planks");
                }
            }
        }
        for (int x = 0; x <= kRight; x += 5) {
            h.box(x, 1, kFront + 4, x, kTop - 1, kFront + 4, "spruce_fence");
            h.put(x, kTop, kFront + 4, "spruce_planks");
        }
        h.box(-1, 0, kFront + 1, kRight + 1, 0, kFront + 4, "oak_planks");
        h.clear(10, 1, kFront, 11, 2, kFront);
        h.door(10, 1, kFront, "spruce_door", Dir::north);
        h.door(11, 1, kFront, "spruce_door", Dir::north, true);
        h.door(3, 1, 0, "spruce_door", Dir::south);
        for (const int x : {2, 5, 15, 18}) {
            h.put(x, 1, kFront + 2, "spruce_stairs[facing=west,half=bottom]");
            h.put(x + 1, 1, kFront + 2, "spruce_slab[type=top]");
        }
        // Inside.
        h.box(14, 1, 3, 18, 1, 3, "dark_oak_planks");
        h.put(15, 2, 3, "potted_fern");
        h.box(14, 1, 1, 18, 1, 1, "barrel[facing=south,open=false]");
        h.box(15, 2, 1, 17, 2, 1, "bookshelf");
        for (int x = 14; x <= 18; x += 2) {
            h.put(x, 1, 4, "spruce_fence");
        }
        h.box(7, 1, 1, 9, 3, 1, "bricks");
        h.put(8, 1, 1, "campfire[facing=south,lit=true,signal_fire=false,waterlogged=false]");
        h.put(8, 2, 1, "brick_slab[type=top]");
        h.box(8, 3, 1, 8, kTop + 4, 1, "bricks");
        h.put(6, 1, 4, "red_wool_stairs[facing=west,half=bottom]");
        h.put(10, 1, 4, "red_wool_stairs[facing=east,half=bottom]");
        h.put(8, 1, 5, "red_wool_stairs[facing=south,half=bottom]");
        h.put(2, 1, 6, "cartography_table");
        h.put(1, 1, 7, "bookshelf");
        h.put(1, 1, 8, "bookshelf");
        for (const int x : {5, 15}) {
            h.put(x, kTop, 5, "lantern[hanging=true,waterlogged=false]");
            h.box(x, kTop + 1, 5, x, kTop + 2, 5, "iron_chain[axis=y]");
        }
        // The lookout stands beside the house.
        for (const int x : {kRight + 4, kRight + 8}) {
            for (const int z : {2, 6}) {
                h.box(x, 1, z, x, 8, z, "spruce_log[axis=y]");
            }
        }
        h.box(kRight + 3, 9, 1, kRight + 9, 9, 7, "spruce_planks");
        h.walls(kRight + 3, 10, 1, kRight + 9, 10, 7, "spruce_fence");
        h.box(kRight + 4, 10, 2, kRight + 8, 12, 6, "white_concrete");
        h.walls(kRight + 4, 11, 2, kRight + 8, 12, 6, "glass");
        h.clear(kRight + 5, 10, 3, kRight + 7, 12, 5);
        h.clear(kRight + 7, 10, 6, kRight + 7, 11, 6);
        h.box(kRight + 3, 13, 1, kRight + 9, 13, 7, "red_concrete_slab[type=bottom]");
        h.put(kRight + 5, 10, 3, "lectern[facing=south,has_book=false,powered=false]");
        h.box(kRight + 7, 1, 7, kRight + 7, 8, 7, "spruce_planks");
        for (int y = 1; y <= 9; ++y) {
            h.put(kRight + 7, y, 8, "ladder[facing=south,waterlogged=false]");
        }
        h.box(kRight + 6, 9, 8, kRight + 6, 9, 8, "spruce_planks");
        h.put(kRight + 7, 10, 7, air);
        h.put(kRight + 7, 9, 7, "spruce_planks");
    }

    // Sheet metal with a low round roof; one stands open with work going on inside.
    void hangar(const Draft& h, std::string_view colour, int number) const {
        constexpr int kRight = 20, kFront = 16;
        const auto roof = [](int x) {
            const double off = (x - kRight / 2.0) / (kRight / 2.0 + 1);
            return static_cast<int>(std::lround(2 * (4.5 + 5.5 * std::sqrt(std::max(0.0, 1 - off * off)))));
        };
        const std::string paint = std::format("{}_concrete", colour);
        const bool open = number != 2;
        h.box(0, 0, 0, kRight, 0, kFront, "smooth_stone");
        for (int x = 0; x <= kRight; ++x) {
            const int top = roof(x);
            for (int z = 0; z <= kFront; ++z) {
                const bool side = x == 0 || x == kRight, back = z == 0, front = z == kFront;
                h.put(x, top / 2, z, top % 2 == 0 ? "light_gray_concrete_slab[type=bottom]" : z % 4 == 0 ? "smooth_stone" : "light_gray_concrete");
                if (top % 2 == 0) {
                    h.put(x, top / 2 - 1, z, z % 4 == 0 ? "smooth_stone" : "light_gray_concrete");
                }
                if (side || back || front) {
                    for (int y = 1; y < top / 2; ++y) {
                        const bool gate = front && x > 1 && x < kRight - 1 && y < 7;
                        const bool window = !front && y == 4 && (side ? z : x) % 4 != 0;
                        if (!(gate && open)) {
                            h.put(x, y, z, gate ? (x % 4 == 2 ? "white_concrete" : paint) : front ? "white_concrete" : window ? "light_blue_stained_glass" : y == 1 ? "stone_bricks" : (side ? z : x) % 4 == 0 ? "white_concrete" : paint);
                        }
                    }
                }
            }
        }
        for (const int x : {5, 15}) {
            h.put(x, roof(x) / 2 - 2, 8, "sea_lantern");
            h.put_if_air(x, roof(x) / 2 - 1, 8, "iron_chain[axis=y]");
        }
        for (int z = 2; z < kFront - 2; z += 2) {
            h.put(1, 1, z, z % 4 == 0 ? "crafting_table" : "barrel[facing=up,open=false]");
        }
        h.clear(17, 1, 0, 17, 2, 0);
        if (number == 0) {
            build_aircraft(h.part(kRight / 2, 0, 2, Dir::south, Dir::west), Aircraft::propeller_low, airline_livery(site_.seed / 64));
            h.put(kRight / 2 + 4, 1, 3, "red_concrete");
            h.put(kRight / 2 + 4, 2, 3, "red_concrete_slab[type=bottom]");
        } else if (number == 1) {
            // Only the frame of an aircraft that someone builds in the evenings.
            for (int z = 3; z < 13; ++z) {
                h.put(kRight / 2, 1, z, z % 3 == 0 ? "spruce_fence" : "air");
                h.put(kRight / 2, 2, z, "stripped_birch_log[axis=z]");
                if (z < 8) {
                    h.put(kRight / 2, 3, z, "birch_fence");
                }
            }
            for (int out = -6; out <= 6; ++out) {
                h.put(kRight / 2 + out, 3, 6, out % 2 == 0 ? "birch_planks" : "birch_fence");
            }
            h.box(16, 1, 4, 18, 1, 4, "birch_planks");
            h.put(17, 2, 4, "white_wool");
        }
    }

    static void windsock(const Draft& at) {
        for (int y = 1; y <= 6; ++y) {
            at.put(0, y, 0, y == 1 ? "cobblestone_wall" : "spruce_fence");
        }
        for (int i = 1; i <= 4; ++i) {
            at.put(i, 6, 0, i % 2 == 1 ? "orange_wool" : "white_wool");
        }
    }

    // It floats on a rope, so nothing about it has to move.
    void balloon(const Draft& at) const {
        static constexpr std::array kColours{"red", "yellow", "blue", "white", "orange", "lime"};
        constexpr int kBasket = 9, kMiddle = 22;
        const auto shift = static_cast<std::size_t>(site_.seed % kColours.size());
        for (int y = kMiddle - 9; y <= kMiddle + 8; ++y) {
            const double t = (y - kMiddle) / 8.5;
            const double radius = t >= 0 ? 7.6 * std::sqrt(std::max(0.0, 1 - t * t * 0.95)) : 7.6 - 5.4 * std::pow(-t, 1.7);
            for (int a = -8; a <= 8; ++a) {
                for (int b = -8; b <= 8; ++b) {
                    const double away = std::hypot(a, b);
                    if (away > radius || (away < radius - 1.6 && y < kMiddle + 7)) {
                        continue;
                    }
                    const double turned = std::atan2(b, a) / 6.2832 * 12 + 12;
                    at.put(a, y, b, std::format("{}_wool", kColours[(static_cast<std::size_t>(turned) + shift) % 3 + shift % 3]));
                }
            }
        }
        at.box(-1, kBasket, -1, 1, kBasket, 1, "spruce_planks");
        at.walls(-1, kBasket + 1, -1, 1, kBasket + 1, 1, "stripped_spruce_wood[axis=x]");
        at.put(0, kBasket + 3, 0, "waxed_copper_block");
        for (const int a : {-1, 1}) {
            for (const int b : {-1, 1}) {
                at.box(a, kBasket + 2, b, a, kMiddle - 9, b, "iron_chain[axis=y]");
            }
        }
        at.box(-1, kBasket + 3, 0, 1, kBasket + 3, 0, "waxed_copper_block");
        for (int y = 1; y < kBasket; ++y) {
            at.put(0, y, 0, "iron_chain[axis=y]");
        }
        at.box(-1, 0, -1, 1, 0, 1, "smooth_stone");
        at.put(1, 1, 0, "polished_blackstone");
        at.box(-4, 1, -2, -3, 1, -1, "barrel[facing=up,open=false]");
    }

    void surroundings() {
        // A wooden fence round it all, trees near the road, grass left long away from the strip.
        const int far = lie_.depth - 1;
        const BlockId fence = d_.id("spruce_fence");
        for (int x = 0; x <= end_; ++x) {
            if (lie_.front_is_end || std::abs(x - gate_) > 3) {
                d_.put(x, 1, 0, fence);
            }
            d_.put(x, 1, far, fence);
        }
        for (int z = 1; z < far; ++z) {
            if (!lie_.front_is_end || std::abs(z - kGrassPark) > 3) {
                d_.put(0, 1, z, fence);
            }
            d_.put(end_, 1, z, fence);
        }
        for (int x = 5; x < end_ - 3; x += 9) {
            const int z = 4 + static_cast<int>(hash_at(site_.seed, x, 0, 1) % 3);
            const bool free = std::abs(x - gate_) > 6 && (x < 36 || x > 72) && (x < 80 || x > 162);
            if (free && d_.empty(x, 1, z)) {
                tree(d_, x, z, climate_, hash_at(site_.seed, x, 0, 2));
            }
        }
        if (climate_ != Climate::mild) {
            return;
        }
        const BlockId block = d_.id("grass_block[snowy=false]");
        for (int z = 1; z < far; ++z) {
            for (int x = 1; x < end_; ++x) {
                const bool mown = z > kGrassPark && z < kStrip + kStripHalf + 3;
                const bool stand = z > 40 && z < 60 && x > 84 && x < 154;
                if (stand || std::abs(z - kStrip) <= kStripHalf || d_.get(x, 0, z) != block || !d_.empty(x, 1, z)) {
                    continue;
                }
                const double roll = unit_at(site_.seed, x, 3, z);
                if (roll < (mown ? 0.03 : 0.3)) {
                    d_.put(x, 1, z, "short_grass");
                } else if (roll > 0.985) {
                    d_.put(x, 1, z, roll > 0.993 ? "poppy" : "oxeye_daisy");
                }
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    const Site& site_;
    Lie lie_;
    Draft d_;
    Rng rng_;
    Climate climate_;
    int end_;
    int gate_ = 0;
    Mix grass_;
};

RunwayLine line_on(const Site& site, int x0, int x1, int z, int half_width, bool paved) {
    const Lie lie = lie_of(site);
    return {lie.world_x(x0, z), lie.world_z(x0, z), lie.world_x(x1, z), lie.world_z(x1, z), site.ground, half_width, paved};
}

}  // namespace

}  // namespace airsea

using namespace airsea;

void build_airfield(World& world, const Atlas& atlas, const Site& site) { Airfield(world, atlas, site).build(); }

std::optional<RunwayLine> runway_of(const Site& site) {
    const int end = std::max(site.width(), site.depth()) - 1;
    if (site.kind == SiteKind::airport) {
        return line_on(site, kRunwayEnd, end - kRunwayEnd, kRunway, kRunwayHalf, true);
    }
    if (site.kind == SiteKind::airfield) {
        return line_on(site, kStripEnd, end - kStripEnd, kStrip, kStripHalf, is_paved(site));
    }
    return {};
}

std::optional<RunwayLine> taxiway_of(const Site& site) {
    if (site.kind != SiteKind::airport) {
        return {};
    }
    return line_on(site, 12, std::max(site.width(), site.depth()) - 13, kTaxiway, 3, true);
}

std::vector<AircraftStand> stands_of(const Site& site) {
    std::vector<AircraftStand> stands;
    const Lie lie = lie_of(site);
    const auto add = [&](const StandPlan& plan, int z) {
        stands.push_back({lie.world_x(plan.x, z), lie.world_z(plan.x, z), site.ground, opposite(lie.across), plan.kind, plan.taken});
    };
    if (site.kind == SiteKind::airport) {
        for (const StandPlan& plan : kStands) {
            add(plan, kNoseLine);
        }
    } else if (site.kind == SiteKind::airfield) {
        for (const StandPlan& plan : kLightStands) {
            add(plan, kParkZ);
        }
    }
    return stands;
}

std::vector<ShipBerth> berths_of(const Atlas& atlas, const Site& site) {
    if (site.kind != SiteKind::seaport) {
        return {};
    }
    const HarbourPlan plan = plan_harbour(atlas, site);
    const Lie& lie = plan.lie;
    const auto line = [&](double stern_x, double stern_z, double bow_x, double bow_z, int half, bool taken) {
        return ShipBerth{lie.world_x(stern_x, stern_z), lie.world_z(stern_x, stern_z), lie.world_x(bow_x, bow_z), lie.world_z(bow_x, bow_z), half, taken};
    };
    const VesselSize ferry = size_of(Vessel::ferry), cargo = size_of(Vessel::container_ship, plan.longer);
    std::vector<ShipBerth> berths{line(plan.free_ferry_x, plan.quay + 2, plan.free_ferry_x, plan.quay + 1 + ferry.length, ferry.half_beam, false)};
    if (plan.ferry_x > 0) {
        berths.push_back(line(plan.ferry_x, plan.quay + 2, plan.ferry_x, plan.quay + 1 + ferry.length, ferry.half_beam, true));
    }
    const int z = plan.quay + 2 + cargo.half_beam;
    berths.push_back(line(plan.ship_x + cargo.length - 1, z, plan.ship_x, z, cargo.half_beam, true));
    return berths;
}

std::optional<ShipBerth> fairway_of(const Atlas& atlas, const Site& site) {
    if (site.kind != SiteKind::seaport) {
        return {};
    }
    // Straight out from the empty ferry berth to the edge of the site.
    const HarbourPlan plan = plan_harbour(atlas, site);
    const Lie& lie = plan.lie;
    const double x = plan.free_ferry_x, from = plan.quay + 2 + size_of(Vessel::ferry).length, to = lie.depth - 1;
    return ShipBerth{lie.world_x(x, from), lie.world_z(x, from), lie.world_x(x, to), lie.world_z(x, to), size_of(Vessel::ferry).half_beam, false};
}
