// Everybody the generator gives a place can really be there, and the streets have enough of them.
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <tuple>

#include "check.hpp"
#include "country/region.hpp"
#include "detail/survey.hpp"

namespace {

using namespace jobs;

constexpr int kSeed = 1;

std::unique_ptr<World> made(int region_x, int region_z) {
    const Atlas atlas(kSeed);
    auto world = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, kSeed);
    return world;
}

int column(double v) { return static_cast<int>(std::floor(v)); }

bool same(const Post& a, const Post& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.yaw == b.yaw && a.role == b.role && a.doing == b.doing && a.hours == b.hours && a.scene == b.scene && a.place == b.place &&
           a.to_x == b.to_x && a.to_z == b.to_z;
}

void hours_wrap() {
    CHECK(hours::shop.open(12) && !hours::shop.open(7.9) && !hours::shop.open(20));
    CHECK(hours::tavern.open(23) && hours::tavern.open(0.5) && !hours::tavern.open(1) && !hours::tavern.open(9));
    CHECK(hours::always.open(0) && hours::always.open(23.99));
}

int near(const Posts& posts, double x, double z, double reach, double hour) {
    return static_cast<int>(std::ranges::count_if(posts.all(), [&](const Post& p) { return p.hours.open(hour) && std::hypot(p.x - x, p.z - z) < reach; }));
}

void people_fit(int region_x, int region_z) {
    const auto world = made(region_x, region_z);
    const Posts& posts = world->posts();
    const Survey survey(*world);
    std::set<std::tuple<int, int, int>> bodies;
    int in_walls = 0, floating = 0, together = 0, bad_walks = 0, bad_queues = 0;
    std::map<std::string, int> roles;
    std::map<int, std::set<int>> queues;
    for (const Post& p : posts.all()) {
        ++roles[std::string(name_of(p.role))];
        const int x = column(p.x), z = column(p.z);
        CHECK(world->inside(x, column(p.y), z));
        const auto solid = static_cast<std::uint16_t>(Survey::kLow | Survey::kHigh);
        if (p.doing == Doing::sits || p.doing == Doing::lies) {
            floating += survey.is(x, column(p.y - 0.01), z, solid) ? 0 : 1;
            in_walls += survey.is(x, column(p.y - 0.01) + 1, z, solid) ? 1 : 0;
        } else if (!survey.can_stand(x, Survey::half_of(p.y), z)) {
            if (in_walls + floating < 5) {
                std::println("  {} at {} {} {} stands in {} on {}", name_of(p.role), x, p.y, z, world->state(world->get(x, column(p.y), z)), world->state(world->get(x, column(p.y) - 1, z)));
            }
            ++in_walls;
        }
        together += bodies.insert({x, column(p.y / 2), z}).second ? 0 : 1;
        if (p.doing == Doing::walks) {
            const double length = std::hypot(p.to_x - p.x, p.to_z - p.z);
            for (double t = 0; t < length; t += 0.5) {
                bad_walks += survey.can_stand(column(p.x + (p.to_x - p.x) * t / length), Survey::half_of(p.y), column(p.z + (p.to_z - p.z) * t / length)) ? 0 : 1;
            }
        }
        if (p.doing == Doing::queues && p.scene != 0) {
            bad_queues += queues[p.scene].insert(p.place).second ? 0 : 1;
        }
    }
    for (const auto& [scene, places] : queues) {
        bad_queues += *places.rbegin() + 1 == static_cast<int>(places.size()) ? 0 : 1;
    }
    std::print("region {},{}: {} posts, {} dropped, {} wares:", region_x, region_z, posts.all().size(), posts.dropped, posts.wares().size());
    for (const auto& [role, count] : roles) {
        std::print(" {} {},", count, role);
    }
    std::println("");
    CHECK(in_walls == 0);
    CHECK(floating == 0);
    CHECK(together == 0);
    CHECK(bad_walks == 0);
    CHECK(bad_queues == 0);

    const auto again = made(region_x, region_z);
    CHECK(std::ranges::equal(posts.all(), again->posts().all(), same));
    CHECK(posts.wares().size() == again->posts().wares().size());
    CHECK(posts.street == again->posts().street);
}

void crowds() {
    const Atlas atlas(kSeed);
    const auto capital = made(0, 0);
    std::println("market: {} posts open at noon within 48 blocks, {} at 3 in the night", near(capital->posts(), 240, 322, 48, 12), near(capital->posts(), 240, 322, 48, 3));
    CHECK(near(capital->posts(), 240, 322, 48, 12) >= 100);
    CHECK(near(capital->posts(), 240, 322, 48, 3) < 25);
    const auto city = made(2, 0);
    CHECK(atlas.city(2, 0).has_value());
    for (const auto& [x, z] : {std::pair{269, 269}, {256, 200}, {198, 262}, {330, 326}, {134, 390}}) {
        std::println("city street {} {}: {} posts at noon within 48 blocks, {} in the evening, {} at 3 in the night", x, z, near(city->posts(), city->x0() + x, z, 48, 12),
                     near(city->posts(), city->x0() + x, z, 48, 20.5), near(city->posts(), city->x0() + x, z, 48, 3));
        CHECK(near(city->posts(), city->x0() + x, z, 48, 12) >= (std::abs(x - 256) < 80 ? 100 : 30));
    }
}

}  // namespace

int main() {
    hours_wrap();
    people_fit(0, 0);
    people_fit(1, 0);
    people_fit(2, 0);
    crowds();
}
