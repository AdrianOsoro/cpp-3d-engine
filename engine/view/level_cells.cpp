#include "engine/view/level_cells.hpp"

#include <algorithm>
#include <cstdlib>

#include "engine/voxel/cell_map.hpp"

namespace engine {

namespace {

constexpr Int3 corner_of(int i) { return {i & 1, i >> 2, i >> 1 & 1}; }  // the same order as the cells in halve()

bool draws_nothing(const LookTable& looks, const PackedSection& section) {
    return section.same_everywhere() && (section.everywhere() == kUnknown || looks.traits(section.everywhere()) == 0);
}
bool closed(const LookTable& looks, const PackedSection* section) {
    return section == nullptr || (section->same_everywhere() && (looks.traits(section->everywhere()) & LookTable::kClosed) != 0);
}

}  // namespace

const PackedSection& LevelCells::at(Int3 place) const {
    static const PackedSection sky(kEmpty), beyond(kUnknown);
    if (box.contains(place)) {
        return sections[box.index(place)];
    }
    const bool over = place.y >= box.low.y + box.count.y && box.contains({place.x, box.low.y, place.z});
    return over ? sky : beyond;
}

std::size_t LevelCells::bytes() const {
    std::size_t sum = sizeof(LevelCells) + sections.capacity() * sizeof(PackedSection);
    for (const PackedSection& section : sections) {
        sum += section.bytes().size();
    }
    return sum;
}

LevelCells finest_level(const Region& region) {
    LevelCells level{region.box(), region.sections};
    // What the lowest sections hold below the region is unknown, not empty, or the world's underside would be drawn.
    if (const int below = region.low.y - level.box.low.y * kSectionEdge; below > 0) {
        thread_local Cells cells;
        for (std::size_t i = 0; i < level.sections.size(); i += static_cast<std::size_t>(level.box.count.y)) {
            level.sections[i].unpack(cells);
            std::fill_n(cells.begin(), cell_index(0, below, 0), kUnknown);
            level.sections[i] = PackedSection::pack(cells);
        }
    }
    return level;
}

void halve(const LookTable& far, CellsView fine, Int3 corner, CellsSpan coarse) {
    constexpr int kHalf = kSectionEdge / 2;
    for (int y = 0; y < kHalf; ++y) {
        for (int z = 0; z < kHalf; ++z) {
            CellId* to = coarse.data() + cell_index(corner.x * kHalf, corner.y * kHalf + y, corner.z * kHalf + z);
            const std::array<const CellId*, 4> rows{fine.data() + cell_index(0, 2 * y, 2 * z), fine.data() + cell_index(0, 2 * y, 2 * z + 1),
                                                    fine.data() + cell_index(0, 2 * y + 1, 2 * z), fine.data() + cell_index(0, 2 * y + 1, 2 * z + 1)};
            for (int x = 0; x < kHalf; ++x) {
                std::array<CellId, 8> ids{};
                for (std::size_t i = 0; i < 8; ++i) {
                    ids[i] = rows[i >> 1][static_cast<std::size_t>(2 * x) + (i & 1)];
                }
                if (std::ranges::all_of(ids, [&](CellId id) { return id == ids[0]; })) {
                    to[x] = (far.traits(ids[0]) & LookTable::kClosed) != 0 ? ids[0] : kEmpty;
                    continue;
                }
                int filled = 0, best_votes = 0;
                CellId best = kEmpty;
                for (std::size_t i = 0; i < 8; ++i) {
                    if ((far.traits(ids[i]) & LookTable::kClosed) == 0) {
                        continue;
                    }
                    ++filled;
                    int votes = 0;
                    for (std::size_t j = 0; j < 8; ++j) {
                        votes += ids[j] == ids[i] ? (j >= 4 ? 2 : 1) : 0;
                    }
                    if (votes > best_votes) {
                        best_votes = votes;
                        best = ids[i];
                    }
                }
                to[x] = filled >= 4 ? best : kEmpty;
            }
        }
    }
}

Box3 coarser_box(const Box3& fine) {
    const Int3 low = floor_div(fine.low, 2);
    return {low, ceil_div(fine.low + fine.count, 2) - low};
}

PackedSection coarser_section(const LevelCells& fine, const LookTable& far, Int3 place) {
    thread_local Cells small, large;
    std::array<const PackedSection*, 8> parts{};
    for (int i = 0; i < 8; ++i) {
        parts[static_cast<std::size_t>(i)] = &fine.at(place * 2 + corner_of(i));
    }
    const PackedSection& first = *parts[0];
    if (std::ranges::all_of(parts, [&](const PackedSection* part) { return part->same_everywhere() && part->everywhere() == first.everywhere(); })) {
        return PackedSection((far.traits(first.everywhere()) & LookTable::kClosed) != 0 ? first.everywhere() : kEmpty);
    }
    for (int i = 0; i < 8; ++i) {
        parts[static_cast<std::size_t>(i)]->unpack(small);
        halve(far, small, corner_of(i), large);
    }
    return PackedSection::pack(large);
}

LevelCells coarser_level(const LevelCells& fine, const LookTable& far) {
    LevelCells coarse{coarser_box(fine.box), {}};
    coarse.sections.reserve(coarse.box.size());
    for (std::size_t i = 0; i < coarse.box.size(); ++i) {
        coarse.sections.push_back(coarser_section(fine, far, coarse.box.place(i)));
    }
    return coarse;
}

namespace {

// The cells of the 20 sections that touch this one only at an edge or a corner, as far as they touch it.
void take_rim(const SectionBlock& block, std::vector<RimCell>& rim) {
    rim.clear();
    for (std::size_t i = 0; i < kBlock; ++i) {
        const Int3 step = kBlockSteps[i];
        if (block[i] == nullptr || std::abs(step.x) + std::abs(step.y) + std::abs(step.z) < 2) {
            continue;
        }
        const SectionReader reader(*block[i]);
        const auto first = [](int way) { return way < 0 ? -1 : way > 0 ? kSectionEdge : 0; };
        const Int3 low{first(step.x), first(step.y), first(step.z)};
        const Int3 along{step.x == 0 ? 1 : 0, step.y == 0 ? 1 : 0, step.z == 0 ? 1 : 0};
        const int count = along == Int3{} ? 1 : kSectionEdge;
        for (int n = 0; n < count; ++n) {
            const Int3 p = low + along * n;
            constexpr int kLast = kSectionEdge - 1;
            rim.push_back({p, reader.at(cell_index(p.x & kLast, p.y & kLast, p.z & kLast))});
        }
    }
}

}  // namespace

Mesh mesh_section(const LookTable& looks, const SectionBlock& block) {
    const PackedSection& section = *block[kMiddle];
    std::array<const PackedSection*, 6> around{};
    for (std::size_t side = 0; side < 6; ++side) {
        const Int3 step = kSideSteps[side];
        around[side] = block[static_cast<std::size_t>((step.y + 1) * 9 + (step.z + 1) * 3 + step.x + 1)];
    }
    // Air, and rock with rock all round it: most sections.
    if (draws_nothing(looks, section) || (closed(looks, &section) && std::ranges::all_of(around, [&](const PackedSection* s) { return closed(looks, s); }))) {
        return {};
    }
    thread_local Cells cells;
    thread_local Mesher mesher;
    std::array<Borders, 6> borders;
    std::array<const Borders*, 6> beyond{};
    for (std::size_t side = 0; side < 6; ++side) {
        if (around[side] != nullptr) {
            around[side]->unpack(cells);
            borders[side] = Borders::of(*around[side], cells);
            beyond[side] = &borders[side];
        }
    }
    section.unpack(cells);
    thread_local std::vector<RimCell> rim;
    take_rim(block, rim);
    return mesher.build(looks, cells, beyond, rim);
}

}  // namespace engine
