// What a cube of 32 x 32 x 32 cells means to someone on a long way: where one can leave it, and how far it is from where one came in to each of those
// places. Its own steps are found once, only where somebody gets to, and from then on such a question costs microseconds.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "engine/ways/cell_steps.hpp"

namespace engine {

class FarCube {
public:
    static constexpr int kBits = 5, kEdge = 1 << kBits;  // cells; as wide as a section, so that a change of one spoils few of them

    struct Edge {
        Standing to;  // just outside, in the next cube
        float costs = 0;
    };
    // Memory for the searches in a cube, which whoever makes many of them keeps.
    struct Desk {
        std::vector<std::uint32_t> far;                   // to each place, in parts of a metre
        std::vector<std::vector<std::uint16_t>> buckets;  // places by whole metres
    };

    explicit FarCube(Int3 place) : place_(place) {}
    static Int3 of(const Standing& at) { return {at.x >> kBits, at.feet >> (kGrainBits + kBits), at.z >> kBits}; }

    // Makes the edges from here known, or a part of that: it looks at no more than about `places` cells. Returns at how many it did.
    std::size_t learn(Ground& ground, const Legs& legs, const Standing& from, std::size_t places, Desk& desk);
    // Nothing if it has to learn them first. Valid until it learns more.
    std::optional<std::span<const Edge>> edges(const Standing& from) const;
    // How far it is from one place in it to another without leaving it. Nothing if there is no such way. Only while it has its steps.
    std::optional<float> between(const Standing& from, const Standing& to, Desk& desk) const;

    bool has_steps() const { return done_; }
    void forget_steps();  // they are most of its memory, and can be found again
    std::size_t bytes() const;

private:
    static constexpr std::uint16_t kNone = UINT16_MAX;
    static constexpr std::uint32_t kMetre = 256;  // parts of a metre in which costs are counted here
    struct Link {
        std::uint16_t to = kNone, costs = 0;
    };
    struct Exit {
        std::uint16_t from, costs;
        std::uint8_t direction;  // west, east, north, south
        Standing to;
    };
    struct Part {
        std::uint32_t first, count;
    };

    static std::size_t column_of(std::uint32_t place) { return place >> 21; }
    std::uint32_t packed(const Standing& at) const;
    std::uint16_t find(const Standing& at) const;
    std::uint16_t find_or_add(const Standing& at);  // kNone if it is full: 65,535 places, four times what fits between floors a body high
    void explore(CellSteps& steps, std::uint16_t from);
    void choose_exits(CellSteps& steps);
    void measure(std::uint16_t from, Desk& desk) const;

    Int3 place_;
    std::vector<Standing> begins_;  // from where it was explored, so that it can be done again
    std::vector<Edge> edges_;
    std::unordered_map<Standing, Part, StandingHash> known_;  // which of the edges begin here
    std::vector<Exit> exits_;                                 // one for each stretch of the border that one can cross

    // Its steps. A place is packed into 32 bits: 5 for x, 5 for z, 21 for the height in grains.
    std::vector<std::uint32_t> places_;
    std::vector<std::uint16_t> below_;           // the next place in the same column
    std::vector<std::array<Link, 8>> links_;     // the first without an end is the last
    std::vector<std::uint16_t> columns_;         // the first place in each
    std::vector<Exit> crossings_;                // every step over the border
    std::size_t explored_ = 0;                   // so many places have their links
    bool done_ = false;                          // all of them, and the exits are chosen
};

}  // namespace engine
