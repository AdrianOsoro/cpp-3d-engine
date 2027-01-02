// In which order the instances of a snapshot are drawn: those that the card can draw with one call lie side by side.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/render/ids.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/render/surface_material.hpp"

namespace engine {

// What decides which program of the card draws it, and into which of its pictures. Runs are sorted by these first, the upper ones counting most: so what
// one sees through comes last, after all that may stand behind it.
struct DrawNeeds {
    bool clear = false;  // one sees through it
    bool holed = false;  // parts of it are not there, as its picture says
    bool bent = false;   // it has bones
    bool moves = false;  // it has an id, so the card wants to know where it was
    bool only_shadow = false, no_shadow = false, surrounds = false;  // as in Instance
    bool stays = false;  // see Instance::stays; never what is bent
    ViewMask shown_to = kEveryView;  // as in Instance. It counts after the others, so that each run is for the same views
    friend bool operator==(const DrawNeeds&, const DrawNeeds&) = default;
};

struct DrawRun {
    DrawNeeds needs;
    MaterialId material{};
    MeshId mesh{};
    std::uint32_t first = 0, count = 0;  // in DrawOrder::instances
    std::uint64_t stays = 0;  // not 0: as ShapeGroup::stays. Another number when one of them comes, goes or gets another Instance::stays
};

// Kept from picture to picture, for its memory.
struct DrawOrder {
    std::vector<std::uint32_t> instances;  // numbers of instances in the snapshot, each once
    std::vector<DrawRun> runs;             // one after another, all of `instances`
    bool by_place = false;                 // where things are had a say in it, for some have no id, or the same one: it may be another order as soon as they move

    struct Record {
        std::uint64_t key = 0;
        std::uint32_t instance = 0;
    };
    struct Work {  // of order() alone
        std::vector<std::uint8_t> needs;
        std::vector<std::uint64_t> who;
        std::vector<std::vector<std::uint64_t>> words;
        std::vector<Record> records, other;
    } work;
};

// Sorts by key, digit by digit; what has the same one stays in the order it had. `other`: room to work in.
void sort_by_key(std::vector<DrawOrder::Record>& records, std::vector<DrawOrder::Record>& other);

// Sorted by needs, material, mesh, id and part. What is equal in all of these (nobody has an id, or a game gave one twice) is sorted by what else there is
// to know of it: place, turn, size, `stays`, bones. So two that are still equal are the same in everything, and in whichever order a game adds its things,
// the same are drawn after the same, on every computer. Both of a pair with one id are drawn; they only cannot both know where they were.
// A material that is not in `materials` counts as plain, and the log tells.
void order(const Snapshot& snapshot, const SurfaceMaterials& materials, DrawOrder& into);

}  // namespace engine
