#include "engine/view/level_cells.hpp"

#include <algorithm>

namespace engine {

namespace {

constexpr Int3 corner_of(int i) { return {i & 1, i >> 2, i >> 1 & 1}; }  // the same order as the cells in halve()

constexpr std::uint16_t kFilled = LookTable::kClosed | LookTable::kOtherCube;  // glass fills its cell, though one sees through

bool draws_nothing(const LookTable& looks, const PackedSection& section) {
    return section.same_everywhere() && (section.everywhere() == kUnknown || looks.traits(section.everywhere()) == 0);
}
bool closed(const LookTable& looks, const PackedSection& section) { return section.same_everywhere() && (looks.traits(section.everywhere()) & LookTable::kClosed) != 0; }

}  // namespace

const PackedSection& LevelCells::at(Int3 place) const {
    static const PackedSection sky(kEmpty), beyond(kUnknown);
    if (box.contains(place)) {
        return sections[box.index(place)];
    }
    const bool over = place.y >= box.low.y + box.count.y && box.contains({place.x, box.low.y, place.z});
    return over ? sky : beyond;
}

const PackedSection& LevelCells::light_at(Int3 place) const {
    static const PackedSection bright(kDaylight), dark(0);
    if (box.contains(place)) {
        return light[box.index(place)];
    }
    return at(place).everywhere() == kEmpty ? bright : dark;
}

std::size_t LevelCells::bytes() const {
    std::size_t sum = sizeof(LevelCells) + (sections.capacity() + light.capacity()) * sizeof(PackedSection);
    for (const auto* list : {&sections, &light}) {
        for (const PackedSection& section : *list) {
            sum += section.bytes().size();
        }
    }
    return sum;
}

LevelCells finest_level(const Region& region, const LookTable& looks, Jobs& jobs) {
    LevelCells level{region.box(), region.sections, {}};
    // What the lowest sections hold below the region is unknown, not empty, or the world's underside would be drawn.
    if (const int below = region.low.y - level.box.low.y * kSectionEdge; below > 0) {
        thread_local Cells cells;
        for (std::size_t i = 0; i < level.sections.size(); i += static_cast<std::size_t>(level.box.count.y)) {
            level.sections[i].unpack(cells);
            std::fill_n(cells.begin(), cell_index(0, below, 0), kUnknown);
            level.sections[i] = PackedSection::pack(cells);
        }
    }
    level.light = light_sections(looks, [&](Int3 p) -> const PackedSection& { return level.at(p); }, level.box, level.box.low.y + level.box.count.y, jobs);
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
                    to[x] = (far.traits(ids[0]) & kFilled) != 0 ? ids[0] : kEmpty;
                    continue;
                }
                int filled = 0, best_votes = 0;
                CellId best = kEmpty;
                for (std::size_t i = 0; i < 8; ++i) {
                    if ((far.traits(ids[i]) & kFilled) == 0) {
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

namespace {

PackedSection coarser_section(const LevelCells& fine, const LookTable& far, Int3 place) {
    thread_local Cells small, large;
    std::array<const PackedSection*, 8> parts{};
    for (int i = 0; i < 8; ++i) {
        parts[static_cast<std::size_t>(i)] = &fine.at(place * 2 + corner_of(i));
    }
    const PackedSection& first = *parts[0];
    if (std::ranges::all_of(parts, [&](const PackedSection* part) { return part->same_everywhere() && part->everywhere() == first.everywhere(); })) {
        return PackedSection((far.traits(first.everywhere()) & kFilled) != 0 ? first.everywhere() : kEmpty);
    }
    for (int i = 0; i < 8; ++i) {
        parts[static_cast<std::size_t>(i)]->unpack(small);
        halve(far, small, corner_of(i), large);
    }
    return PackedSection::pack(large);
}

PackedSection coarser_light(const LevelCells& fine, const LookTable& looks, Int3 place) {
    thread_local Cells cells, small, large;
    bool all_bright = true;
    for (int i = 0; i < 8; ++i) {
        const PackedSection& light = fine.light_at(place * 2 + corner_of(i));
        all_bright = all_bright && light.same_everywhere() && light.everywhere() == kDaylight;
    }
    if (all_bright) {
        return PackedSection(light_in_cell(kFullLight, 0, false));
    }
    for (int i = 0; i < 8; ++i) {
        fine.at(place * 2 + corner_of(i)).unpack(cells);
        fine.light_at(place * 2 + corner_of(i)).unpack(small);
        halve_light(looks, cells, small, corner_of(i), large);
    }
    return PackedSection::pack(large);
}

}  // namespace

LevelCells coarser_level(const LevelCells& fine, const LookTable& looks, const LookTable& far, Jobs& jobs) {
    LevelCells coarse{coarser_box(fine.box), {}, {}};
    coarse.sections.resize(coarse.box.size());
    coarse.light.resize(coarse.box.size());
    jobs.for_each(coarse.box.size(), [&](std::size_t i) {
        coarse.sections[i] = coarser_section(fine, far, coarse.box.place(i));
        coarse.light[i] = coarser_light(fine, looks, coarse.box.place(i));
    });
    coarse.light = mended_light(far, [&](Int3 p) -> const PackedSection& { return coarse.at(p); }, [&](Int3 p) -> const PackedSection& { return coarse.light_at(p); }, coarse.box,
                                coarse.box.low.y + coarse.box.count.y, 1, jobs);
    return coarse;
}

std::vector<PackedSection> mended_light(const LookTable& looks, const SectionAt& cells, const SectionAt& light, Box3 box, int top, int level, Jobs& jobs) {
    // At the coarser levels light would reach much too far, one for each cell of many metres. There only rooms matter.
    return light_sections(looks, cells, box, top, jobs, {light, level > 0});
}

Mesh mesh_section(const LookTable& looks, const SectionAt& cells, const SectionAt& light, Int3 place, int level) {
    const PackedSection& section = cells(place);
    // Air that all lies outside, and rock with rock all round it: most sections. A hall has open sides, even if it is empty.
    const PackedSection& own_light = light(place);
    const bool nothing_here = draws_nothing(looks, section) && (level > 0 || (own_light.same_everywhere() && is_outside(own_light.everywhere())));
    if (nothing_here || (closed(looks, section) && std::ranges::all_of(kSideSteps, [&](Int3 step) { return closed(looks, cells(place + step)); }))) {
        return {};
    }
    Neighbours around;
    for (int i = 0; i < 27; ++i) {
        const Int3 step{i % 3 - 1, i / 9 - 1, i / 3 % 3 - 1};
        around.cells[Neighbours::index(step)] = &cells(place + step);
        around.light[Neighbours::index(step)] = &light(place + step);
    }
    thread_local Mesher mesher;
    // From where coarse cells are seen, neither corners nor rooms can be made out.
    return mesher.build(looks, around, {level == 0, level == 0});
}

}  // namespace engine
