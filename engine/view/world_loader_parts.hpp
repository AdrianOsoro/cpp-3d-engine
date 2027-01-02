// The inside of WorldLoader, shared by the files world_loader*.cpp of this folder. Whoever uses the loader needs only world_loader.hpp.
//
//   world_loader.cpp           what happens in each frame, one step after another, and what others may ask about the land
//   world_loader_plan.cpp      which regions and columns are wanted, how urgently, and what is let go
//   world_loader_errands.cpp   asks for them: errands read regions and make meshes beside the frames
//   world_loader_arrivals.cpp  takes in what the errands have made, and hands the meshes to the painter
//   world_loader_memory.cpp    keeps to the memory allowed: less detail when it is full, more when there is room again
//   world_loader_kinds.cpp     how each kind of cell looks and what it is to a body, for all names known so far
//   world_loader_changes.cpp   someone has changed the land: its meshes are made anew, urgently
//   world_loader_settle.cpp    and a little later the coarser levels of that land
//   world_loader_choose.cpp    what to draw, and what throws shadows
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "engine/view/world_loader.hpp"

namespace engine {

inline constexpr int kCoarsest = kLevels - 1;
inline constexpr std::uint64_t kTryRemake = 60;  // frames until changed land that could not be drawn is tried again
inline constexpr std::uint64_t kTryAgain = 600;  // frames after a failure: the file may just have been in the hands of another

inline std::size_t bytes_of(const Mesh& mesh) { return mesh.vertices.size() * sizeof(Vertex) + mesh.shading.words().size_bytes() + sizeof(Mesh); }

inline int width_of(int level) { return kSectionEdge << level; }

// Cells are kept from one of these levels up, so that a region is read at most three times as one comes closer.
inline int kept_from(int needed) {
    constexpr std::array<int, kLevels + 1> kFrom{0, 1, 1, 3, 3, kLevels};
    return kFrom[static_cast<std::size_t>(needed)];
}

struct WorldLoader::Shared {
    std::mutex mutex;  // for the results, the count and `kinds`. Frames wait for it, so it is only ever held for a moment
    std::condition_variable all_done;
    std::vector<NewMeshes> meshes;
    std::vector<NewRegion> regions;
    std::vector<RemadePart> remade;
    std::vector<Settled> settled;
    std::shared_ptr<const Kinds> kinds;
    std::shared_ptr<const PatternLevels> patterns;  // until the painter gets them
    std::atomic<bool> patterns_begun = false;
    std::vector<std::string> problems;
    std::size_t under_way = 0, urgent_under_way = 0;
    bool closing = false;

    std::mutex kinds_mutex;  // held while new kinds are made, which can take seconds: never in a frame
    Names* names = nullptr;

    // At the end of an errand. Whoever waits for the last one may go as soon as the mutex is free.
    void one_done(std::size_t& count) {
        if (--count == 0) {
            all_done.notify_all();
        }
    }
    bool is_closing() {
        const std::scoped_lock lock(mutex);
        return closing;
    }
};

// These stand here and not in one of the files because they are asked for every column in every picture: so each file can have them built in.

// As seen from above. Columns are as high as the world, so height does not count.
inline double WorldLoader::distance(const Key& key, Place from) const {
    const double width = width_of(key.level), x = key.x * width, z = key.z * width;
    return std::hypot(std::max({x - from.x, from.x - (x + width), 0.0}), std::max({z - from.z, from.z - (z + width), 0.0}));
}

inline WorldLoader::Key WorldLoader::region_of(const Key& key) {
    const int columns = 1 << (kCoarsest - key.level);  // along one side of a region
    return {kCoarsest, floor_div(key.x, columns), floor_div(key.z, columns)};
}

inline std::array<WorldLoader::Key, 4> WorldLoader::children(const Key& key) {
    const int level = key.level - 1, x = 2 * key.x, z = 2 * key.z;
    return {{{level, x, z}, {level, x + 1, z}, {level, x, z + 1}, {level, x + 1, z + 1}}};
}

inline bool WorldLoader::splits(const Key& key, double distance, double spare) const {
    return key.level > 0 && distance < rules_.full_detail * state_.detail * (1 << (key.level - 1)) + spare;
}

// The regions whose cells a column's mesh depends on: its own, and those that it touches at a side or a corner.
template <typename Visit>
void WorldLoader::each_region_of(const Key& key, Visit visit) {
    const Key own = region_of(key);
    visit(own);
    std::array<Key, 9> seen{};
    std::size_t count = 0;
    for (int i = 0; i < 9; ++i) {
        const Key other = region_of({key.level, key.x + i % 3 - 1, key.z + i / 3 - 1});
        if (other != own && !std::ranges::contains(std::span(seen).first(count), other)) {
            seen[count++] = other;
            visit(other);
        }
    }
}

template <typename Visit>
void WorldLoader::each_root(Place middle, double reach, Visit visit) {
    const auto region = [](double v) { return static_cast<int>(std::floor(v / kRegionEdge)); };
    for (int z = region(middle.z - reach); z <= region(middle.z + reach); ++z) {
        for (int x = region(middle.x - reach); x <= region(middle.x + reach); ++x) {
            if (const Key key{kCoarsest, x, z}; distance(key, middle) < reach) {
                visit(key);
            }
        }
    }
}

}  // namespace engine
