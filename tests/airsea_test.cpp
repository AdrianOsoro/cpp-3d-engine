// Airports, airfields and seaports: everything one should be able to walk to can be walked to, runways and empty stands
// and berths are really free, and nothing but the drive to the road leaves the site.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "country/airport_plan.hpp"
#include "country/airsea.hpp"
#include "country/seaport_plan.hpp"
#include "country/vessels.hpp"
#include "validate/validate.hpp"

using namespace airsea;

namespace {

constexpr std::array kKinds{SiteKind::airport, SiteKind::airfield, SiteKind::seaport};

// Bare land in the shape the site expects, without the roads, houses and trees of a real region.
void lay_land(World& world, const Atlas& atlas, const Site& site) {
    const BlockId stone = world.id("stone"), grass = world.id("grass_block[snowy=false]"), water = world.id("water[level=0]");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const bool level = !site.by_sea && x >= site.x0 && x <= site.x1 && z >= site.z0 && z <= site.z1;
            const int top = level ? site.ground : static_cast<int>(atlas.ground(x + 0.5, z + 0.5));
            for (int y = bottom_y; y < std::max(top, sea_level + 1); ++y) {
                world.set(x, y, z, y < top ? stone : water);
            }
            world.set(x, top, z, top > sea_level ? grass : stone);
        }
    }
}

struct Case {
    Site site;
    std::unique_ptr<World> world;
    std::unique_ptr<Walker> walker;
    Lie lie;
    int missed = 0;

    void start(double lx, int y, double lz) { walker->explore_from(x(lx, lz), site.ground + y, z(lx, lz)); }
    int x(double lx, double lz) const { return static_cast<int>(std::floor(lie.world_x(lx, lz))); }
    int z(double lx, double lz) const { return static_cast<int>(std::floor(lie.world_z(lx, lz))); }
    // Can someone stand with their feet at this height, within a block or two of this place?
    void expect(std::string_view what, int lx, int y, int lz, int spread = 1) {
        for (int a = -spread; a <= spread; ++a) {
            for (int b = -spread; b <= spread; ++b) {
                if (walker->reached(x(lx + a, lz + b), site.ground + y, z(lx + a, lz + b))) {
                    return;
                }
            }
        }
        std::println("  cannot reach {} at {} {} {} (local {} {} {})", what, x(lx, lz), site.ground + y, z(lx, lz), lx, y, lz);
        ++missed;
    }
};

std::unique_ptr<World> build(const Atlas& atlas, const Site& site, bool with_site) {
    const auto region = [](int v) { return static_cast<int>(std::floor(static_cast<double>(v) / region_size)); };
    auto world = std::make_unique<World>(region(site.x0), region(site.z0));
    lay_land(*world, atlas, site);
    if (with_site) {
        build_site(*world, atlas, site);
    }
    return world;
}

void airport_can_be_walked(Case& c) {
    c.start(kTerminalX + 12, 1, kLaneFrom + 2);
    c.expect("the check-in hall", kTerminalX + 40, 1, kTerminalZ + 4);
    c.expect("the baggage reclaim", kTerminalX + 90, 1, kTerminalZ + 19);
    c.expect("the baggage sorting hall", kTerminalX + 20, 1, kTerminalZ + 19);
    c.expect("the toilets", kTerminalX + 119, 1, kTerminalZ + 14);
    c.expect("the lounge", kTerminalX + 70, kUpperFloor + 1, kTerminalZ + 19);
    c.expect("the viewing floor", kTerminalX + 50, 12, kTerminalZ + 18);
    c.expect("the control tower's glass room", kTowerX + 4, kTowerTop + 1, kTowerZ + 1);
    c.expect("the fire crew's room", kFireX + 10, 6, kFireZ + 5);
    c.expect("the apron", 120, 1, 80);
    c.expect("the freighter's hold", kFreighterX, size_of(Aircraft::freighter).floor + 1, kNoseLine + 24);
    for (const StandPlan& stand : kStands) {
        const AircraftSize size = size_of(stand.kind);
        if (stand.taken) {
            c.expect("a cabin's front", stand.x, size.floor + 1, kNoseLine + size.door_x);
            c.expect("a cabin's back", stand.x, size.floor + 1, kNoseLine + size.length - (stand.kind == Aircraft::wide_airliner ? 22 : 17));
            c.expect("a flight deck", stand.x, size.floor + 1, kNoseLine + 5);
        }
        if (stand.bridge) {
            c.expect("a jet bridge", stand.x - 8, kUpperFloor + 1, kNoseLine);
        }
    }
}

void airfield_can_be_walked(Case& c) {
    c.start(60, 1, 32);
    c.expect("the clubhouse", 40 + 11, 1, 10 + 6);
    c.expect("the lookout", 40 + 26, 10, 10 + 4);
    c.expect("a hangar", 84 + 5, 1, 9 + 8);
    c.expect("the strip", 90, 1, 90);
}

void seaport_can_be_walked(Case& c, const HarbourPlan& plan) {
    c.start(30, 1, 12);
    const VesselSize cargo = size_of(Vessel::container_ship, plan.longer);
    const int deck = cargo.deck + kWater + 1, ship_z = plan.quay + 2 + cargo.half_beam, house = plan.ship_x + cargo.length - static_cast<int>(cargo.length * 0.27);
    const int storeys = plan.longer ? 5 : 4;
    c.expect("the cargo ship's deck", house - 1, deck, ship_z);
    c.expect("its forecastle", plan.ship_x + 9, deck + 2, ship_z);
    c.expect("its stern", plan.ship_x + cargo.length - 4, deck, ship_z - 3, 2);
    c.expect("its bridge", house + 4, deck + 4 * storeys, ship_z + 1);
    c.expect("its engine room", house + 2, kWater - cargo.draught + 2, ship_z - 1);
    c.expect("a crane's boom", plan.ship_x + kFirstCrane - 4, kCraneBeam + 2, plan.quay + 12);
    c.expect("the lighthouse's gallery", c.lie.length - 20, kLighthouseTop + 1, c.lie.depth - 7 - 4);
    c.expect("the customs house's top floor", plan.customs_x + 5, 11, plan.customs_z + 5);
    c.expect("the jetty", plan.jetty_wide ? plan.boats_x : plan.boats_x + 1, 1, plan.quay + 22);
    c.expect("a fishing boat", plan.jetty_wide ? plan.boats_x - 4 : plan.boats_x - 3, 0, plan.quay + 10, 2);
    if (plan.ferry_x > 0) {
        const VesselSize ferry = size_of(Vessel::ferry);
        const auto along = [&](int from_bow) { return plan.quay + 1 + ferry.length - from_bow; };
        c.expect("the ferry's car deck", plan.ferry_x, 1, along(30), 2);
        c.expect("its lounge", plan.ferry_x, 6, along(24));
        c.expect("its open deck", plan.ferry_x, 10, along(26));
        c.expect("its bridge", plan.ferry_x + 3, 10, along(9));
        c.expect("its engine room", plan.ferry_x, kWater - ferry.draught + 2, along(12));
    }
}

bool is(const World& world, BlockId id, std::string_view name) { return world.state(id).starts_with(std::string("minecraft:") + std::string(name)); }

void runways_stands_and_berths_are_free(const Atlas& atlas, const Case& c) {
    const World& w = *c.world;
    if (const auto line = runway_of(c.site)) {
        const double length = std::hypot(line->x1 - line->x0, line->z1 - line->z0), ux = (line->x1 - line->x0) / length, uz = (line->z1 - line->z0) / length;
        for (double at = 0; at <= length; at += 1) {
            for (int out = -line->half_width; out <= line->half_width; ++out) {
                const int x = static_cast<int>(std::floor(line->x0 + ux * at - uz * out)), z = static_cast<int>(std::floor(line->z0 + uz * at + ux * out));
                CHECK(w.get(x, line->y, z) != air);
                for (int y = 1; y < 20; ++y) {
                    CHECK(w.get(x, line->y + y, z) == air);
                }
            }
        }
    }
    int free_stands = 0;
    for (const AircraftStand& stand : stands_of(c.site)) {
        if (stand.taken) {
            continue;
        }
        ++free_stands;
        const AircraftSize size = size_of(stand.largest);
        for (int back = 0; back < size.length; ++back) {
            for (int out = -size.half_span; out <= size.half_span; ++out) {
                const Dir away = opposite(stand.nose), side = turn(away, 1);
                const int x = static_cast<int>(std::floor(stand.x)) + dx(away) * back + dx(side) * out, z = static_cast<int>(std::floor(stand.z)) + dz(away) * back + dz(side) * out;
                // In front of the wings only the hull's own width has to be free: the bridge stands beside it.
                if (std::abs(out) <= 4 || back > size.length / 3) {
                    CHECK(w.get(x, stand.y, z) != air && w.get(x, stand.y + 1, z) == air && w.get(x, stand.y + 6, z) == air);
                }
            }
        }
    }
    CHECK(c.site.kind == SiteKind::seaport || free_stands >= 1);
    int free_berths = 0;
    const auto clear_water = [&](const ShipBerth& berth) {
        const int x0 = static_cast<int>(std::floor(std::min(berth.x0, berth.x1))), x1 = static_cast<int>(std::floor(std::max(berth.x0, berth.x1)));
        const int z0 = static_cast<int>(std::floor(std::min(berth.z0, berth.z1))), z1 = static_cast<int>(std::floor(std::max(berth.z0, berth.z1)));
        const bool along_x = x1 - x0 > z1 - z0;
        for (int z = z0 - (along_x ? berth.half_width : 0); z <= z1 + (along_x ? berth.half_width : 0); ++z) {
            for (int x = x0 - (along_x ? 0 : berth.half_width); x <= x1 + (along_x ? 0 : berth.half_width); ++x) {
                if (!is(w, w.get(x, sea_level, z), "water") || !is(w, w.get(x, sea_level - 1, z), "water") || w.get(x, sea_level + 1, z) != air) {
                    std::println("the empty berth is not free at {} {}: {} {} {}", x, z, w.state(w.get(x, sea_level - 1, z)), w.state(w.get(x, sea_level, z)), w.state(w.get(x, sea_level + 1, z)));
                }
                CHECK(is(w, w.get(x, sea_level, z), "water") && is(w, w.get(x, sea_level - 1, z), "water") && w.get(x, sea_level + 1, z) == air);
            }
        }
    };
    for (const ShipBerth& berth : berths_of(atlas, c.site)) {
        if (!berth.taken) {
            ++free_berths;
            clear_water(berth);
        }
    }
    CHECK(c.site.kind != SiteKind::seaport || free_berths >= 1);
}

// The drive is made of these; crowns of trees may also reach over the fence.
bool may_be_outside(const World& world, BlockId id) {
    static const std::set<std::string> kDrive{"air", "polished_deepslate", "gray_concrete", "deepslate_tiles", "andesite", "cobblestone", "polished_andesite", "stone",
                                              "polished_deepslate_slab", "andesite_slab", "white_concrete", "grass_block"};
    const BlockState state(world.state(id));
    return kDrive.contains(state.name) || state.ends_with("_leaves");
}

void only_the_drive_leaves_the_site(const Atlas& atlas, const Case& c) {
    const auto before = build(atlas, c.site, false);
    int outside = 0;
    for (int z = c.world->z0(); z < c.world->z0() + region_size; ++z) {
        for (int x = c.world->x0(); x < c.world->x0() + region_size; ++x) {
            if (x >= c.site.x0 && x <= c.site.x1 && z >= c.site.z0 && z <= c.site.z1) {
                continue;
            }
            for (int y = bottom_y; y < top_y; ++y) {
                const BlockId now = c.world->get(x, y, z);
                if (now != air && c.world->state(now) == before->state(before->get(x, y, z))) {
                    continue;
                }
                if (now == air && before->get(x, y, z) == air) {
                    continue;
                }
                ++outside;
                if (!may_be_outside(*c.world, now)) {
                    std::println("{} at {} {} {} lies outside the site", c.world->state(now), x, y, z);
                }
                CHECK(may_be_outside(*c.world, now));
            }
        }
    }
    std::println("  {} blocks changed outside, all of the drive or of trees", outside);
}

void block_names_are_known_and_stay_as_they_are(const World& world) {
    static const std::set<std::string> kKnown = [] {
        std::set<std::string> names;
        std::ifstream file(PROJECT_DIR "/config/block_colours.txt");
        std::string name, rest;
        while (file >> name && std::getline(file, rest)) {
            names.insert(name);
        }
        return names;
    }();
    for (const std::string& text : world.palette().states()) {
        const BlockState state(text);
        if (state.name != "air" && !kKnown.contains(state.name)) {
            std::println("unknown block {}", state.name);
        }
        CHECK(state.name == "air" || kKnown.contains(state.name));
        CHECK(!state.name.contains("copper") || state.name.starts_with("waxed_"));
        CHECK(!state.name.contains("concrete_powder") && state.name != "redstone_lamp");
        CHECK(!state.ends_with("_leaves") || state.get("persistent") == "true" || state.get("distance", "7") != "7");
    }
}

bool same(const World& a, const World& b) {
    for (int z = a.z0(); z < a.z0() + region_size; ++z) {
        for (int x = a.x0(); x < a.x0() + region_size; ++x) {
            for (int y = bottom_y; y < top_y; ++y) {
                if (a.get(x, y, z) != b.get(x, y, z)) {
                    return false;
                }
            }
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    // With a number, only that kind of site is tested.
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    const Atlas atlas(1);
    // One site of each kind for every way it can lie: the road at its end or at its side, a long or a short shore.
    std::set<std::pair<SiteKind, bool>> seen;
    int missed = 0;
    for (int rz = -6; rz <= 6; ++rz) {
        for (int rx = -6; rx <= 6; ++rx) {
            for (const Site& site : sites_in(atlas, rx, rz, kKinds)) {
                const bool harbour = site.kind == SiteKind::seaport;
                const bool variant = harbour ? plan_harbour(atlas, site).longer : lie_of(site).front_is_end;
                if (!std::ranges::contains(kKinds, site.kind) || (only >= 0 && static_cast<int>(site.kind) != only) || !seen.emplace(site.kind, variant).second) {
                    continue;
                }
                std::println("kind {} variant {} in region {},{} at {} {} {}", static_cast<int>(site.kind), variant, rx, rz, site.x0, site.ground, site.z0);
                Case c{site, build(atlas, site, true), nullptr, harbour ? plan_harbour(atlas, site).lie : lie_of(site)};
                c.walker = std::make_unique<Walker>(*c.world);
                if (site.kind == SiteKind::airport) {
                    airport_can_be_walked(c);
                } else if (site.kind == SiteKind::airfield) {
                    airfield_can_be_walked(c);
                } else {
                    seaport_can_be_walked(c, plan_harbour(atlas, site));
                }
                missed += c.missed;
                std::fflush(stdout);
                runways_stands_and_berths_are_free(atlas, c);
                only_the_drive_leaves_the_site(atlas, c);
                block_names_are_known_and_stay_as_they_are(*c.world);
                CHECK(same(*c.world, *build(atlas, site, true)));
            }
        }
    }
    CHECK(seen.size() == (only >= 0 ? 2U : 6U));
    CHECK(missed == 0);
}
