#include "engine/view/level_cells.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <ranges>
#include <utility>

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

// What eight cells of one kind become.
CellId coarser_cell(const LookTable& far, CellId id) { return (far.traits(id) & LookTable::kFillsFarCells) != 0 ? id : kEmpty; }

// Most rows lie wholly in air, in rock or in one wall. Looks at all of them without leaving early, which the compiler does in a few steps.
bool all_the_same(const std::array<const CellId*, 4>& rows) {
    unsigned differs = 0;
    for (const CellId* const row : rows) {
        for (int x = 0; x < kSectionEdge; ++x) {
            differs |= static_cast<unsigned>(row[x] ^ rows[0][0]);
        }
    }
    return differs == 0;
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

WaterTops::WaterTops(const LevelCells& finest, const LookTable& near) {
    thread_local Cells cells, over;
    const auto is_water = [&](CellId id) { return near.traits(id) != 0 && id != kUnknown && near.face_key(id, Side::up) >> 16 == static_cast<std::uint32_t>(Layer::water); };
    for (std::size_t i = 0; i < finest.sections.size(); ++i) {
        const PackedSection& section = finest.sections[i];
        if (section.same_everywhere() ? !is_water(section.everywhere()) : std::ranges::none_of(section.kinds(), is_water)) {
            continue;
        }
        const Int3 place = finest.box.place(i);
        section.unpack(cells);
        finest.at(place + Int3{0, 1, 0}).unpack(over);
        std::map<int, int> areas;
        for (int at = 0; at < static_cast<int>(kSectionCells); ++at) {
            const int x = at & 31, z = at >> 5 & 31, y = at >> 10;
            const CellId id = cells[static_cast<std::size_t>(at)];
            const CellId above = y + 1 < kSectionEdge ? cells[cell_index(x, y + 1, z)] : over[cell_index(x, 0, z)];
            if (is_water(id) && !(is_water(above) && near.body(above) == near.body(id))) {
                int top = near.faces(id).empty() ? kFine : 0;  // a whole cube has no faces of its own
                for (const ShapeFace& face : near.faces(id)) {
                    top = face.side == Side::up ? std::max(top, static_cast<int>(face.plane)) : top;
                }
                ++areas[(place.y * kSectionEdge + y) * kFine + top];
            }
        }
        for (const auto [top, area] : areas) {
            tops_.push_back({place.x, place.z, top, area});
        }
    }
    std::ranges::sort(tops_, {}, [](const Top& one) { return std::pair(one.x, one.z); });
}

std::optional<int> WaterTops::near(double x, double z, int top, int reach) const {
    const std::pair tile{static_cast<int>(std::floor(x / kSectionEdge)), static_cast<int>(std::floor(z / kSectionEdge))};
    std::optional<int> found;
    int largest = 0;
    for (const Top& one : std::ranges::equal_range(tops_, tile, {}, [](const Top& a) { return std::pair(a.x, a.z); })) {
        if (std::abs(one.top - top) <= reach && one.area > largest) {
            found = one.top;
            largest = one.area;
        }
    }
    return found;
}

void WaterTops::lay(Mesh& mesh, Int3 section, int level) const {
    if (level == 0 || tops_.empty()) {
        return;
    }
    const int cell = 1 << level;  // metres; a vertex counts in sixteenths of it, a top in sixteenths of a metre
    const std::size_t first = mesh.starts[static_cast<std::size_t>(Layer::water)], end = mesh.starts[static_cast<std::size_t>(Layer::water) + 1];
    for (std::size_t i = first; i < end; i += 4) {
        const std::span<Vertex> corners = std::span(mesh.vertices).subspan(i, 4);
        const auto [low, high] = std::ranges::minmax(corners | std::views::transform(&Vertex::y));
        if (corners[0].side() == Side::down) {
            continue;
        }
        const auto middle = [&](int a, int b, int corner) { return ((a + b) / 2.0 / kFine + corner * kSectionEdge) * cell; };
        const int bottom = section.y * kSectionEdge * kFine * cell;
        const std::optional<int> top = near(middle(corners[0].x(), corners[2].x(), section.x), middle(corners[0].z(), corners[2].z(), section.z), high * cell + bottom, kFine * cell);
        if (!top) {
            continue;
        }
        // Not down to its bed, or the two would lie in the same plane.
        const int y = std::clamp(static_cast<int>(std::lround(static_cast<double>(*top - bottom) / cell)), std::max(high - kFine, corners[0].side() == Side::up ? 0 : low) + 1, 0x3ff);
        for (Vertex& corner : corners) {
            if (corner.y() == high) {
                corner.place = (corner.place & ~(0x3ffU << 10)) | static_cast<std::uint32_t>(y) << 10;
            }
        }
    }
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
            if (all_the_same(rows)) {
                std::fill_n(to, kHalf, coarser_cell(far, rows[0][0]));
                continue;
            }
            for (int x = 0; x < kHalf; ++x) {
                std::array<CellId, 8> ids{};
                for (std::size_t i = 0; i < 8; ++i) {
                    ids[i] = rows[i >> 1][static_cast<std::size_t>(2 * x) + (i & 1)];
                }
                if (std::ranges::all_of(ids, [&](CellId id) { return id == ids[0]; })) {
                    to[x] = coarser_cell(far, ids[0]);
                    continue;
                }
                static constexpr std::array<std::uint16_t, 8> kCounts{1, 1, 1, 1, 2, 2, 2, 2};  // the upper ones are what one sees
                int filled = 0;
                std::uint16_t best_votes = 0;  // as wide as a cell, so that all eight are compared at once
                CellId best = kEmpty;
                for (std::size_t i = 0; i < 8; ++i) {
                    if ((far.traits(ids[i]) & LookTable::kFillsFarCells) == 0) {
                        continue;
                    }
                    ++filled;
                    std::uint16_t votes = 0;
                    for (std::size_t j = 0; j < 8; ++j) {
                        votes = static_cast<std::uint16_t>(votes + (ids[j] == ids[i] ? kCounts[j] : 0));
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
        return PackedSection(coarser_cell(far, first.everywhere()));
    }
    for (int i = 0; i < 8; ++i) {
        parts[static_cast<std::size_t>(i)]->unpack(small);
        halve(far, small, corner_of(i), large);
    }
    return PackedSection::pack(large);
}

LevelCells coarser_level(const LevelCells& fine, const LookTable& far) {
    LevelCells coarse{coarser_box(fine.box), {}, fine.waters};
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
