// Builds the regions that will be needed next on other threads, while one is being sent to the server.
#pragma once

#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include "core/world.hpp"

class Ahead {
public:
    using Region = std::pair<int, int>;
    using Maker = std::function<std::unique_ptr<World>(Region)>;

    // Every thread gets a maker of its own, because an Atlas remembers its answers and must not be shared. What a maker
    // returns may depend only on the region, so it does not matter which thread is quicker.
    // At most `most` regions exist here at once, being built or waiting; each takes about 130 MB.
    Ahead(int threads, std::size_t most, const std::function<Maker()>& new_maker);
    ~Ahead();
    Ahead(const Ahead&) = delete;
    Ahead& operator=(const Ahead&) = delete;

    // Says what is needed, most urgent first. Regions that are ready but no longer among the first few are dropped.
    void want(std::vector<Region> next);
    // Waits for a region that is among the first few wanted. Passes on what its maker threw.
    std::unique_ptr<World> take(Region region);
    std::size_t held() const;  // regions being built or waiting

private:
    struct Ready {
        std::unique_ptr<World> world;
        std::exception_ptr failure;
    };
    void work(const Maker& make);
    bool is_wanted(Region region) const;  // among the first `most_`
    const Region* next_to_make() const;

    const std::size_t most_;
    mutable std::mutex mutex_;  // guards everything below
    std::condition_variable changed_;
    bool stopping_ = false;
    std::vector<Region> wanted_;
    std::set<Region> making_;
    std::map<Region, Ready> ready_;
    std::vector<std::jthread> threads_;  // last, so that it ends before what it uses
};
