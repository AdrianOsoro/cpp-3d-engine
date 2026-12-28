// Prints the fingerprint of regions, one line each, so that builds can be compared: fingerprints THREADS X,Z...
// More threads must not change anything, and neither may other compiler options (see scripts/check-all.sh).
#include <atomic>
#include <cstdint>
#include <memory>
#include <print>
#include <string_view>
#include <thread>
#include <vector>

#include "app/numbers.hpp"
#include "app/region_build.hpp"
#include "country/region.hpp"

int main(int argc, char** argv) {
    if (argc < 3) {
        std::println(stderr, "usage: fingerprints THREADS X,Z...");
        return 2;
    }
    constexpr std::uint64_t kSeed = 1;
    constexpr int kMostThreads = 64, kFarthest = 58'000;
    const std::vector<std::string_view> regions(argv + 2, argv + argc);
    std::vector<std::uint64_t> found(regions.size());
    std::atomic<std::size_t> next = 0;
    const auto work = [&] {
        // One for each thread, because it remembers what it was asked. The regions reach it in another order each time,
        // which must not matter either: exploring asks in the order the player happens to travel.
        const Atlas atlas(kSeed);
        for (std::size_t i = next++; i < regions.size(); i = next++) {
            const auto at = read_numbers("a region", regions[i], 2, -kFarthest, kFarthest);
            const auto world = std::make_unique<World>(at[0], at[1]);
            generate_region(*world, atlas, kSeed);
            found[i] = fingerprint(*world);
        }
    };
    {
        std::vector<std::jthread> threads;
        for (int i = read_number("THREADS", argv[1], 1, kMostThreads); i > 0; --i) {
            threads.emplace_back(work);
        }
    }
    for (std::size_t i = 0; i < regions.size(); ++i) {
        std::println("{} {:016x}", regions[i], found[i]);
    }
}
