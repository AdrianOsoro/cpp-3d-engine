// Finds out who belongs where in a region that has been built, by generating it once more on a thread of its own. That
// gives exactly the posts the builder's generator had in mind, and takes some seconds in which life goes on.
#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "core/posts.hpp"
#include "life/network.hpp"

class Census {
public:
    explicit Census(std::uint64_t seed);

    // The regions still wanted, the most urgent first. It works on one at a time.
    void want(std::vector<RegionKey> regions);
    struct Found {
        RegionKey region;
        std::shared_ptr<const jobs::Posts> posts;
    };
    std::vector<Found> take();

private:
    void work(const std::stop_token& stop, std::uint64_t seed);

    std::mutex mutex_;
    std::condition_variable_any changed_;
    std::vector<RegionKey> wanted_;
    std::vector<Found> found_;
    std::jthread worker_;  // last, so that it ends before the rest goes
};
