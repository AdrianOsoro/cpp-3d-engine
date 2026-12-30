// Solves the equations of many small things that are tied to a few neighbours each: six numbers for each of them, a push and a turning.
// The table of all of them is symmetric and mostly empty. It is split into a triangle and its mirror image (Cholesky, here as L D L^T), and who has
// the fewest neighbours goes first, so that few of the empty places are filled ("minimum degree").
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace engine::rigid {

using Six = std::array<double, 6>;
using Table = std::array<double, 36>;  // row by row

class BlockSolver {
public:
    struct Between {               // what `two` does to `one`; what `one` does to `two` is its mirror image
        std::uint32_t one, two;
        Table table;
    };
    // `own`: what each does to itself. Several entries for the same two add up.
    void factor(std::span<const Table> own, std::span<const Between> between);
    void solve(std::vector<Six>& x) const;  // in place
    std::size_t size() const { return first_.empty() ? 0 : first_.size() - 1; }
    std::size_t filled() const { return tables_.size(); }

private:
    void find_order(std::size_t count, std::span<const Between> between);

    std::vector<std::uint32_t> order_, place_;  // who comes when, and when who comes
    std::vector<std::uint32_t> first_, row_;    // of each column: where its rows begin in row_; all of them come later than the column
    std::vector<Table> tables_;                 // of each of these rows
    std::vector<Table> middle_;                 // the inverse of what stands on the diagonal
};

}  // namespace engine::rigid
