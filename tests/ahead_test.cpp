// Building ahead must give exactly the regions that building one by one gives, and never hold more than it may.
#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#include "app/ahead.hpp"
#include "app/region_build.hpp"
#include "check.hpp"
#include "country/region.hpp"

namespace {

using Region = Ahead::Region;
constexpr int kSeed = 1;

std::unique_ptr<World> made_alone(Region r) {
    auto world = std::make_unique<World>(r.first, r.second);
    generate_region(*world, Atlas(kSeed), kSeed);
    return world;
}

void same_regions_as_one_by_one() {
    const std::vector<Region> order{{1, 0}, {2, 0}, {1, 1}};
    std::vector<std::uint64_t> alone;
    for (const Region& r : order) {
        alone.push_back(fingerprint(*made_alone(r)));
    }
    Ahead ahead(3, 3, [] {
        return [atlas = std::make_shared<Atlas>(kSeed)](Region r) {
            auto world = std::make_unique<World>(r.first, r.second);
            generate_region(*world, *atlas, kSeed);
            return world;
        };
    });
    ahead.want(order);
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto world = ahead.take(order[i]);
        CHECK(world->x0() == order[i].first * region_size && world->z0() == order[i].second * region_size);
        CHECK(fingerprint(*world) == alone[i]);
    }
}

void keeps_within_its_limit() {
    constexpr std::size_t kMost = 2;
    std::atomic<Ahead*> self = nullptr;
    std::atomic<std::size_t> most = 0;
    const auto maker = [&] {
        return [&](Region r) -> std::unique_ptr<World> {
            for (std::size_t now = self.load()->held(), seen = most; now > seen && !most.compare_exchange_weak(seen, now);) {
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(r.first % 3));
            if (r.second == 7) {
                throw std::runtime_error("cannot build this one");
            }
            return nullptr;  // only the number of regions matters here
        };
    };
    Ahead ahead(4, kMost, maker);
    self = &ahead;
    for (int i = 0; i < 60; ++i) {
        ahead.want({{i, 0}, {i + 1, 0}, {i + 2, 0}});
        CHECK(ahead.take({i, 0}) == nullptr);
        if (i % 5 == 0) {
            // The player turns round: what was made for the old direction is dropped.
            ahead.want({{100 + i, 0}});
            CHECK(ahead.take({100 + i, 0}) == nullptr);
        }
        CHECK(ahead.held() <= kMost);
    }
    CHECK(most >= 1 && most <= kMost);
    CHECK(throws<std::logic_error>([&] { ahead.take({-5, -5}); }));
    ahead.want({{3, 7}});
    CHECK(throws<std::runtime_error>([&] { ahead.take({3, 7}); }));
}

}  // namespace

int main() {
    same_regions_as_one_by_one();
    keeps_within_its_limit();
}
