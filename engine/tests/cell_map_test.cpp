// Single cells from packed sections must be what unpacking says, over all borders.
#include "engine/voxel/cell_map.hpp"

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

void same_as_unpacked(const Cells& cells) {
    const PackedSection packed = PackedSection::pack(cells);
    const SectionReader reader(packed);
    for (std::size_t i = 0; i < kSectionCells; ++i) {
        CHECK(reader.at(i) == cells[i]);
    }
    for (const std::size_t step : {std::size_t{1}, std::size_t{31}, std::size_t{700}}) {
        CellsInOrder in_order(packed);
        for (std::size_t i = 0; i < kSectionCells; i += step) {
            CHECK(in_order.at(i) == cells[i] && in_order.at(i) == cells[i]);
        }
    }
    const Borders all = Borders::of(packed, cells);
    for (const Side side : kSides) {
        const Borders one = Borders::of_side(packed, side);
        for (int v = 0; v < kSectionEdge; ++v) {
            for (int u = 0; u < kSectionEdge; ++u) {
                CHECK(one.at(side, u, v) == all.at(side, u, v));
            }
        }
    }
}

void every_kind_of_section() {
    Dice dice;
    Cells cells{};
    same_as_unpacked(cells);
    cells.fill(kUnknown);
    same_as_unpacked(cells);
    // Few kinds to very many, mixed: a grid of 1, 2, 4, 8 and 16 bits.
    for (const std::uint32_t kinds : {2U, 4U, 7U, 200U, 30000U}) {
        for (CellId& cell : cells) {
            cell = static_cast<CellId>(dice.next(kinds));
        }
        same_as_unpacked(cells);
    }
    // Runs, with few kinds and with more than 256 of them; lengths about the marks' distance and the longest run.
    for (const std::uint32_t kinds : {3U, 2000U}) {
        for (const std::uint32_t longest : {40U, 128U, 129U, 300U, 5000U}) {
            for (std::size_t i = 0; i < kSectionCells;) {
                const auto kind = static_cast<CellId>(dice.next(kinds));
                for (std::uint32_t left = 1 + dice.next(longest); left > 0 && i < kSectionCells; --left) {
                    cells[i++] = kind;
                }
            }
            same_as_unpacked(cells);
        }
    }
    cells.fill(5);
    cells.back() = 6;  // the last run is one cell
    same_as_unpacked(cells);
}

void over_borders() {
    // Two regions side by side, of different heights, left of zero.
    Dice dice;
    const auto filled = [&](Box3 box) {
        std::vector<PackedSection> sections;
        for (std::size_t i = 0; i < box.size(); ++i) {
            Cells cells;
            for (CellId& cell : cells) {
                cell = static_cast<CellId>(dice.next(9));
            }
            sections.push_back(i % 3 == 0 ? PackedSection(static_cast<CellId>(i)) : PackedSection::pack(cells));
        }
        return sections;
    };
    const Box3 west{{-2, -1, -1}, {2, 3, 2}}, east{{0, 0, -1}, {1, 2, 2}};
    const std::vector<PackedSection> in_west = filled(west), in_east = filled(east);
    CellMap map;
    map.add(west, in_west);
    map.add(east, in_east);
    std::vector<Cells> plain_west(west.size()), plain_east(east.size());
    for (std::size_t i = 0; i < west.size(); ++i) {
        in_west[i].unpack(plain_west[i]);
    }
    for (std::size_t i = 0; i < east.size(); ++i) {
        in_east[i].unpack(plain_east[i]);
    }
    const auto expected = [&](Int3 p) {
        const Int3 section = floor_div(p, kSectionEdge), in = p - section * kSectionEdge;
        for (const auto& [box, plain] : {std::pair{&west, &plain_west}, std::pair{&east, &plain_east}}) {
            if (box->contains(section)) {
                return (*plain)[box->index(section)][cell_index(in.x, in.y, in.z)];
            }
            if (box->contains({section.x, box->low.y, section.z}) && section.y > box->low.y) {
                return kEmpty;  // over what is loaded there is only air
            }
        }
        return kUnknown;
    };
    CellReader reader(map);
    for (int i = 0; i < 300000; ++i) {
        const Int3 p{static_cast<int>(dice.next(160)) - 96, static_cast<int>(dice.next(200)) - 64, static_cast<int>(dice.next(128)) - 64};
        CHECK(reader.at(p) == expected(p));
    }

    const PackedSection seven(7);
    CHECK(map.replace({-1, 0, 0}, seven) && CellReader(map).at({-1, 31, 5}) == 7);
    CHECK(!map.replace({5, 0, 0}, seven) && !map.replace({-1, -2, 0}, seven));
    CHECK(map.replace({-1, 4, 0}, seven));  // someone builds high: the column grows, with air in between
    CHECK(CellReader(map).at({-1, 4 * 32, 5}) == 7 && CellReader(map).at({-1, 3 * 32, 5}) == kEmpty && CellReader(map).at({-1, 5 * 32, 5}) == kEmpty && CellReader(map).at({-1, 5, 5}) == 7);
    map.remove(west);
    CHECK(CellReader(map).at({-1, 0, 0}) == kUnknown && CellReader(map).at({0, 0, 0}) == expected({0, 0, 0}));
    CHECK(throws<std::invalid_argument>([&] { map.add(west, in_east); }));
}

}  // namespace

int main() {
    every_kind_of_section();
    over_borders();
}
