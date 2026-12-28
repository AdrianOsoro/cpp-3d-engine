#include "app/census.hpp"

#include <algorithm>
#include <map>
#include <print>
#include <utility>

#include "country/region.hpp"

Census::Census(std::uint64_t seed) : worker_([this, seed](const std::stop_token& stop) { work(stop, seed); }) {}

void Census::want(std::vector<RegionKey> regions) {
    {
        const std::scoped_lock lock(mutex_);
        wanted_ = std::move(regions);
    }
    changed_.notify_one();
}

std::vector<Census::Found> Census::take() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(found_, {});
}

void Census::work(const std::stop_token& stop, std::uint64_t seed) {
    const Atlas atlas(seed);
    // Kept for as long as the program runs: a region's posts are small, and players come back.
    std::map<RegionKey, std::shared_ptr<const jobs::Posts>> known;
    while (true) {
        RegionKey next;
        {
            std::unique_lock lock(mutex_);
            if (!changed_.wait(lock, stop, [&] { return !wanted_.empty(); })) {
                return;
            }
            next = wanted_.front();
            wanted_.erase(wanted_.begin());
        }
        auto& posts = known[next];
        if (posts == nullptr) {
            try {
                const auto world = std::make_unique<World>(next.first, next.second);
                generate_region(*world, atlas, seed);
                posts = std::make_shared<const jobs::Posts>(std::move(world->posts()));
            } catch (const std::exception& error) {
                std::println(stderr, "cannot tell who works in region {},{}: {}", next.first, next.second, error.what());
                posts = std::make_shared<const jobs::Posts>();
            }
        }
        const std::scoped_lock lock(mutex_);
        found_.push_back({next, posts});
    }
}
