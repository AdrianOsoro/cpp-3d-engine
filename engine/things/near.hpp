// Who is near: all things within r of a place, quickly. The ground is cut into squares, and the things are sorted by the
// square they stand in, so that a question reads only the squares it touches. Sorting anew in each step is cheaper than
// keeping lists up to date, because almost everything moves.
//
// The squares repeat: a grid of 256 x 256 squares lies over the world again and again, like tiles. So the world may be as
// wide as it likes, and neighbours lie together in memory. What is far away but in the same square is noticed by its distance.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"

namespace engine {

class NearGrid {
public:
    struct Entry {
        Place at;
        Thing thing;
    };

    // The best square is about as wide as the usual question reaches.
    explicit NearGrid(double square = 8) : square_(square) {}

    // Takes the places of all things that have a Pose and these other kinds. Until the next call the grid keeps these
    // places, wherever the things go: so while systems move them, all see the same.
    template <typename... Also>
    void rebuild(Things& things, Jobs& jobs) {
        rebuild<Also...>(things, jobs, [](const auto&...) {});
    }
    // Calls note(std::span<const Thing>, std::span<const Also>...) for each block as well, from any thread, for whoever has to look
    // at all of them anyway.
    template <typename... Also, typename Note>
    void rebuild(Things& things, Jobs& jobs, Note&& note) {
        unsorted_.resize(things.count<Pose, Also...>());
        things.each_block<const Pose, const Also...>(jobs, [&](std::size_t first, std::span<const Thing> who, std::span<const Pose> poses, std::span<const Also>... also) {
            for (std::size_t i = 0; i < who.size(); ++i) {
                unsorted_[first + i] = {poses[i].at, who[i]};
            }
            note(who, also...);
        });
        sort(jobs);
    }
    void rebuild(std::span<const Entry> entries, Jobs& jobs) {
        unsorted_.assign(entries.begin(), entries.end());
        sort(jobs);
    }

    // Calls visit(const Entry&, double squared distance) for everything at most r away, always in the same order. Any
    // number of threads may ask at once.
    template <typename Visit>
    void each_within(Place middle, double r, Visit&& visit) const {
        each_about(middle, r, [&](const Entry& entry) {
            const double x = entry.at.x - middle.x, y = entry.at.y - middle.y, z = entry.at.z - middle.z;
            const double squared = x * x + y * y + z * z;
            if (squared <= r * r) {
                visit(entry, squared);
            }
        });
    }
    // Quicker, for whoever looks more closely anyway: visit(const Entry&) for everything at most r away along x and along z, at any
    // height, and for some that are further away.
    template <typename Visit>
    void each_about(Place middle, double r, Visit&& visit) const {
        if (!(r >= 0) || sorted_.empty() || !is_sane(middle.x) || !is_sane(middle.z) || !is_sane(r)) {
            return;
        }
        const Range xs = squares(middle.x - r, middle.x + r), zs = squares(middle.z - r, middle.z + r);
        for (std::size_t i = 0; i < zs.count; ++i) {
            const std::size_t row = ((zs.first + i) & (side_ - 1)) * side_;
            // A run along x that leaves the grid on the right goes on from the left.
            const std::size_t straight = std::min(xs.count, side_ - xs.first);
            scan(row + xs.first, straight, visit);
            scan(row, xs.count - straight, visit);
        }
    }

    // The nearest thing at most r away for which wanted(Thing) is true, or the Thing that means nothing. Of several equally
    // near it is always the same one.
    template <typename Wanted>
    Thing nearest(Place middle, double r, Wanted&& wanted) const {
        Thing best;
        double least = 0;
        each_within(middle, r, [&](const Entry& entry, double squared) {
            if ((best == Thing{} || squared < least) && wanted(entry.thing)) {
                best = entry.thing;
                least = squared;
            }
        });
        return best;
    }

    std::size_t size() const { return sorted_.size(); }

private:
    struct Range {
        std::size_t first, count;  // squares of the grid
    };
    // Beyond this a double no longer tells squares apart; also keeps out what is not a number.
    static bool is_sane(double v) { return std::abs(v) < 1e12; }
    std::int64_t square_of(double v) const { return is_sane(v) ? static_cast<std::int64_t>(std::floor(v / square_)) : 0; }
    std::size_t in_grid(double v) const { return static_cast<std::size_t>(square_of(v)) & (side_ - 1); }
    Range squares(double low, double high) const {
        const std::int64_t first = square_of(low), last = square_of(high);
        const auto count = static_cast<std::uint64_t>(last - first) + 1;
        return count >= side_ ? Range{0, side_} : Range{static_cast<std::size_t>(first) & (side_ - 1), count};
    }
    template <typename Visit>
    void scan(std::size_t square, std::size_t count, Visit& visit) const {
        for (std::uint32_t i = starts_[square]; i < starts_[square + count]; ++i) {
            visit(sorted_[i]);
        }
    }
    void sort(Jobs& jobs);

    double square_;
    std::size_t side_ = 1;                // squares along one side of the grid, a power of two
    std::vector<Entry> unsorted_, by_row_, sorted_;
    std::vector<std::uint32_t> starts_;   // where each square begins in sorted_, and the end
    std::vector<std::uint32_t> row_starts_;  // and where each row of squares does
    std::vector<std::uint32_t> counts_;   // for each block of things and each row of squares
};

}  // namespace engine
