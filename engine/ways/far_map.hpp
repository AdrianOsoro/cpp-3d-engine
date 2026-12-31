// Ways over long distances: not from cell to cell but from cube to cube (far_cube.hpp). The map learns only the cubes that somebody's way leads to, keeps
// what it learned for all who come later, and forgets what the land's changes have made untrue. One for each kind of legs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/search.hpp"
#include "engine/ways/far_cube.hpp"

namespace engine {

class FarMap {
public:
    explicit FarMap(const Legs& legs, std::size_t most_with_steps = 256) : legs_(legs), most_with_steps_(most_with_steps) {}

    struct Wish {
        Standing from;
        bool steps = false;  // those of its cube too, because the way ends there
    };
    // Before anything else in a step of the world.
    void keep_up(const CellMap& map);
    // Learns some of what is wished for, about so many places' worth. Returns how many it was. The same on any number of threads.
    std::size_t learn(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::span<const Wish> wishes, std::size_t places);
    // While nobody learns, any number of threads may ask.
    const FarCube* cube(Int3 place) const {
        const auto found = cubes_.find(place);
        return found == cubes_.end() ? nullptr : &found->second.cube;
    }
    bool knows(const Wish& wish) const;

    const Legs& legs() const { return legs_; }
    std::size_t cubes() const { return cubes_.size(); }
    std::size_t bytes() const;

private:
    struct PlaceHash {
        std::size_t operator()(Int3 at) const {
            const std::uint64_t all = (std::uint64_t{static_cast<std::uint32_t>(at.x)} << 32 | static_cast<std::uint32_t>(at.z)) * 0x9e3779b97f4a7c15;
            return (all ^ all >> 29 ^ static_cast<std::uint32_t>(at.y)) * 0xbf58476d1ce4e5b9;
        }
    };
    struct Kept {
        FarCube cube;
        std::uint64_t used = 0;  // the step in which somebody last learned something here
    };

    Legs legs_;
    std::size_t most_with_steps_;
    std::unordered_map<Int3, Kept, PlaceHash> cubes_;
    std::unordered_map<Int3, std::uint64_t, PlaceHash> columns_;  // of the land on which the cubes rest: its revision when they were learned
    std::vector<FarCube::Desk> desks_;
    std::uint64_t revision_ = 0, step_ = 0;
};

// One search over such a map. When it comes to a place that the map does not know it stops, says so, and goes on when the map has learned it.
class FarFinder {
public:
    enum class State : std::uint8_t { searching, waits, there, nowhere };

    void begin(const Standing& from, const Standing& to, bool can_end);
    // Looks at no more than so many places. Returns at how many.
    std::size_t go_on(const FarMap& map, std::size_t places);
    State state() const { return state_; }
    const FarMap::Wish& wish() const { return wish_; }  // when it waits
    std::size_t looked_at() const { return search_.looked_at(); }

    struct Leg {
        Standing to;
        float costs = 0;  // from the start
    };
    // The way up to now: to the end, or to what came nearest to it.
    std::vector<Leg> way() const;

private:
    float guess(const Standing& at) const;

    Search<Standing, StandingHash> search_;
    Standing to_;
    bool can_end_ = false;
    State state_ = State::nowhere;
    FarMap::Wish wish_;
    FarCube::Desk desk_;
};

}  // namespace engine
