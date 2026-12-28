// Works, power lines and dams: they keep to their own ground, agree across borders, and can be walked.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <print>
#include <tuple>

#include "check.hpp"
#include "country/industry_kit.hpp"
#include "country/lines.hpp"
#include "validate/validate.hpp"

using namespace industry;

namespace {

constexpr std::array kKinds{SiteKind::power_station, SiteKind::wind_farm, SiteKind::solar_farm, SiteKind::quarry,
                            SiteKind::factory,       SiteKind::warehouses, SiteKind::sawmill,   SiteKind::oil_works};
constexpr std::array kNames{"power station", "wind farm", "solar farm", "quarry", "factory", "warehouses", "sawmill", "oil works"};

std::vector<Vec3> build(World& world, const Site& site) {
    switch (site.kind) {
        case SiteKind::power_station: return build_power_station(world, site);
        case SiteKind::wind_farm: return build_wind_farm(world, site);
        case SiteKind::solar_farm: return build_solar_farm(world, site);
        case SiteKind::quarry: return build_quarry(world, site);
        case SiteKind::factory: return build_factory(world, site);
        case SiteKind::warehouses: return build_warehouses(world, site);
        case SiteKind::sawmill: return build_sawmill(world, site);
        default: return build_oil_works(world, site);
    }
}

bool reached_near(const Walker& walker, const Vec3& at) {
    for (int dy = -1; dy <= 1; ++dy) {
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                if (walker.reached(at.x + a, at.y + dy, at.z + b)) {
                    return true;
                }
            }
        }
    }
    return false;
}

// On flat ground, so that anything outside the site is easy to see.
int check_site(const Site& site, std::string_view name) {
    const int rx = static_cast<int>(std::floor(site.x0 / static_cast<double>(region_size))), rz = static_cast<int>(std::floor(site.z0 / static_cast<double>(region_size)));
    const auto world = std::make_unique<World>(rx, rz);
    const BlockId stone = world->id("stone"), grass = world->id("grass_block[snowy=false]");
    world->box(world->x0(), bottom_y, world->z0(), world->x0() + region_size - 1, site.ground - 1, world->z0() + region_size - 1, Mix(stone));
    world->box(world->x0(), site.ground, world->z0(), world->x0() + region_size - 1, site.ground, world->z0() + region_size - 1, Mix(grass));
    const std::vector<Vec3> visits = build(*world, site);
    int outside = 0;
    for (int z = world->z0(); z < world->z0() + region_size; ++z) {
        for (int x = world->x0(); x < world->x0() + region_size; ++x) {
            if (x >= site.x0 && x <= site.x1 && z >= site.z0 && z <= site.z1) {
                continue;
            }
            for (int y = bottom_y; y < top_y; ++y) {
                const BlockId expected = y < site.ground ? stone : y == site.ground ? grass : air;
                if (world->get(x, y, z) != expected && ++outside <= 5) {
                    std::println("{}: {} outside, at {} {} {} (local {} {})", name, world->state(world->get(x, y, z)), x, y, z, x - site.x0, z - site.z0);
                }
            }
        }
    }
    Walker walker(*world);
    const SiteGate gate = gate_of(site);
    walker.explore_from(gate.x + 2 * dx(gate.out), site.ground + 1, gate.z + 2 * dz(gate.out));
    int missed = 0;
    for (std::size_t i = 0; i < visits.size(); ++i) {
        if (!reached_near(walker, visits[i])) {
            std::println("{} at {} {} (front {}): place {} at {} {} {} (local {} {} {}) cannot be reached", name, site.x0, site.z0, name_of(site.front), i, visits[i].x, visits[i].y,
                         visits[i].z, visits[i].x - site.x0, visits[i].y - site.ground, visits[i].z - site.z0);
            ++missed;
        }
    }
    CHECK(!visits.empty());
    return outside + missed;
}

void check_sites() {
    const Atlas atlas(1);
    std::map<SiteKind, int> done;
    int problems = 0;
    constexpr int kEach = 3;  // quarries differ most from each other
    for (int rz = -3; rz <= 3; ++rz) {
        for (int rx = -3; rx <= 3; ++rx) {
            for (const Site& site : sites_in(atlas, rx, rz, kKinds)) {
                if (done[site.kind]++ < (site.kind == SiteKind::quarry ? 3 * kEach : kEach)) {
                    problems += check_site(site, kNames[static_cast<std::size_t>(std::ranges::find(kKinds, site.kind) - kKinds.begin())]);
                }
            }
        }
    }
    for (const SiteKind kind : kKinds) {
        CHECK(done[kind] > 0);
    }
    CHECK(problems == 0);
}

bool same(const Line& a, const Line& b) {
    return a.posts.size() == b.posts.size() && std::ranges::equal(a.posts, b.posts, [](const Post& p, const Post& q) {
               return p.kind == q.kind && p.x == q.x && p.z == q.z && p.foot == q.foot && p.height == q.height && p.arm_x == q.arm_x && p.arm_z == q.arm_z;
           });
}

// Two regions, worked out apart from each other, must know the same lines wherever both are touched.
void check_lines() {
    const Atlas one(1), two(1);
    int crossing = 0, high = 0, poles = 0;
    for (int rz = -2; rz <= 2; ++rz) {
        for (int rx = -2; rx <= 2; ++rx) {
            const auto here = Lines(one).in(rx, rz);
            for (const auto& line : here) {
                ++(line->posts.front().kind == PostKind::pole ? poles : high);
                for (std::size_t i = 0; i < line->posts.size(); ++i) {
                    const Post& post = line->posts[i];
                    if (post.foot < sea_level || post.foot + post.height >= top_y - 1) {
                        std::println("post of kind {} at {} {}: foot {}, height {}", static_cast<int>(post.kind), post.x, post.z, post.foot, post.height);
                    }
                    CHECK(post.foot >= sea_level && post.foot + post.height < top_y - 1);
                    if (post.kind == PostKind::pole) {
                        continue;
                    }
                    const int px = static_cast<int>(std::floor(post.x / 512.0)), pz = static_cast<int>(std::floor(post.z / 512.0));
                    CHECK(!one.city(px, pz) && !(px == 0 && pz == 0));
                    if (post.kind == PostKind::pylon) {
                        for (const auto& road : one.roads(px, pz)) {
                            for (const RoadPoint& p : road->points) {
                                CHECK(std::hypot(p.x - post.x, p.z - post.z) > half_width_of(road->kind) + 3);
                            }
                        }
                    }
                }
            }
            for (const auto& [ox, oz] : {std::pair{1, 0}, std::pair{0, 1}}) {
                const int nx = rx + ox, nz = rz + oz;
                if ((nx == 0 && nz == 0) || one.city(nx, nz) || (rx == 0 && rz == 0) || one.city(rx, rz)) {
                    continue;
                }
                const auto there = Lines(two).in(nx, nz);
                const auto touches = [](const Line& line, int x, int z) {
                    return line.x1 >= x * region_size && line.x0 < (x + 1) * region_size && line.z1 >= z * region_size && line.z0 < (z + 1) * region_size;
                };
                for (const auto& [mine, others, ax, az] : {std::tuple{&here, &there, nx, nz}, std::tuple{&there, &here, rx, rz}}) {
                    for (const auto& line : *mine) {
                        if (touches(*line, ax, az)) {
                            ++crossing;
                            CHECK(std::ranges::any_of(*others, [&](const auto& other) { return same(*line, *other); }));
                        }
                    }
                }
            }
        }
    }
    std::println("{} high-voltage lines and {} rows of poles seen; {} times both sides of a border agreed", high, poles, crossing);
    CHECK(high > 0 && poles > 0 && crossing > 0);
}

// A made-up valley with a drop of 12 blocks in its river.
void check_dam() {
    const auto world = std::make_unique<World>(3, 3);
    const int cx = world->x0() + 250, cz = world->z0() + 250;
    constexpr int kHigh = 92, kLow = 80, kHalf = 11;
    const BlockId stone = world->id("stone"), water = world->id("water[level=0]");
    for (int z = cz - 70; z <= cz + 70; ++z) {
        for (int x = cx - 70; x <= cx + 70; ++x) {
            const int level = z < cz ? kHigh : kLow, out = std::abs(x - cx) - kHalf;
            const int land = out <= 0 ? level - 4 : level + 1 + out / 2;
            for (int y = bottom_y; y <= std::max(land, level); ++y) {
                world->set(x, y, z, y <= land ? stone : water);
            }
        }
    }
    const DamPlace place{cx, cz, Dir::south, kHalf, kHigh, kLow};
    build_dam(*world, place);
    Walker walker(*world);
    walker.explore_from(cx - kHalf - 8, kHigh + 4, cz - 2);
    CHECK(walker.reached(cx + kHalf + 8, kHigh + 4, cz - 2) || walker.reached(cx + kHalf + 8, kHigh + 4, cz - 3));
    // Every column of the wall is closed below the spillway, somewhere between the two levels of water.
    for (int x = cx - kHalf; x <= cx + kHalf; ++x) {
        for (int y = kLow - 3; y < kHigh; ++y) {
            bool closed = false;
            for (int z = cz - 14; z <= cz + 12; ++z) {
                const std::string& state = world->state(world->get(x, y, z));
                closed = closed || (state != "minecraft:air" && !state.contains("water"));
            }
            CHECK(closed);
        }
    }
}

// The tank holds its water, and the ladder leads to a gallery all the way round it.
void check_water_towers() {
    const Atlas atlas(1);
    constexpr int kGround = 90, kMost = 4;
    int built = 0;
    for (int rz = -3; rz <= 3; ++rz) {
        for (int rx = -3; rx <= 3 && built < kMost; ++rx) {
            if (!atlas.village(rx, rz)) {
                continue;
            }
            const auto world = std::make_unique<World>(rx, rz);
            const BlockId stone = world->id("stone");
            world->box(world->x0(), bottom_y, world->z0(), world->x0() + region_size - 1, kGround, world->z0() + region_size - 1, Mix(stone));
            int tx = 0, tz = 0;
            bool taken = false;
            const FreeLand land{
                [&](int x, int z, int half, int) { return world->inside(x - half, kGround, z - half) && world->inside(x + half, kGround, z + half); },
                [&](int x, int z, int) { tx = x; tz = z; taken = true; },
                [](int, int) { return kGround; },
            };
            build_water_tower(*world, atlas, land);
            if (!taken) {
                continue;
            }
            ++built;
            int water = 0, spills = 0, gallery = 0;
            for (int y = kGround + 1; y < top_y - 1; ++y) {
                for (int z = tz - 7; z <= tz + 7; ++z) {
                    for (int x = tx - 7; x <= tx + 7; ++x) {
                        if (world->state(world->get(x, y, z)).contains("water[")) {
                            ++water;
                            spills += world->get(x, y - 1, z) == air ? 1 : 0;
                            for (const Dir d : all_dirs) {
                                spills += world->get(x + dx(d), y, z + dz(d)) == air ? 1 : 0;
                            }
                            gallery = gallery == 0 ? y : gallery;  // the lowest water is level with the gallery
                        }
                    }
                }
            }
            CHECK(water > 0 && spills == 0);
            Walker walker(*world);
            walker.explore_from(tx, kGround + 1, tz - 10 < world->z0() ? tz + 10 : tz - 10);
            for (const Dir d : all_dirs) {
                CHECK(walker.reached(tx + 6 * dx(d), gallery, tz + 6 * dz(d)));
            }
        }
    }
    std::println("{} water towers hold their water", built);
    CHECK(built > 0);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    check_lines();
    check_dam();
    check_water_towers();
    check_sites();
}
