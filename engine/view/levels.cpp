#include "engine/view/levels.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace engine {

namespace {

constexpr Int3 corner_of(int i) { return {i & 1, i >> 2, i >> 1 & 1}; }  // the same order as the cells in halve()

}  // namespace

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

Levels::Levels(const Region& region, const LookTable& near, const LookTable& far, Jobs& jobs) {
    levels_[0].box = region.box();
    levels_[0].sections = region.sections;
    mesh_all(levels_[0], near, region.low.y, jobs);
    for (int i = 1; i < kLevels; ++i) {
        const Level& fine = levels_[static_cast<std::size_t>(i - 1)];
        Level& coarse = levels_[static_cast<std::size_t>(i)];
        coarse.box.low = floor_div(fine.box.low, 2);
        coarse.box.count = ceil_div(fine.box.low + fine.box.count, 2) - coarse.box.low;
        coarse.sections.resize(coarse.box.size());
        jobs.for_each(coarse.box.size(), [&](std::size_t at) {
            thread_local Cells small, large;
            bool all_empty = true;
            large.fill(kEmpty);
            for (int part = 0; part < 8; ++part) {
                const Int3 child = coarse.box.place(at) * 2 + corner_of(part);
                const bool below = child.y < fine.box.low.y;
                if (!fine.box.contains(child) && !below) {
                    continue;  // above the region is nothing but sky
                }
                const PackedSection beneath(kUnknown);
                const PackedSection& from = below ? beneath : fine.sections[fine.box.index(child)];
                if (from.same_everywhere() && from.everywhere() == kEmpty) {
                    continue;
                }
                all_empty = false;
                from.unpack(small);
                halve(far, small, corner_of(part), large);
            }
            if (!all_empty) {
                coarse.sections[at] = PackedSection::pack(large);
            }
        });
        mesh_all(coarse, far, floor_div(region.low.y, 1 << i), jobs);
        for (std::size_t at = 0; at < coarse.box.size(); ++at) {
            for (int part = 0; part < 8; ++part) {
                const Int3 child = coarse.box.place(at) * 2 + corner_of(part);
                if (fine.box.contains(child)) {
                    coarse.something[at] |= fine.something[fine.box.index(child)];
                }
            }
        }
    }
}

// `bottom` is the lowest cell of the region. Below it nothing is known, so that no underside of the world is drawn.
void Levels::mesh_all(Level& level, const LookTable& looks, int bottom, Jobs& jobs) {
    const std::size_t count = level.box.size();
    std::vector<Borders> borders(count);
    const auto unpack = [&](std::size_t at, Cells& cells) {
        level.sections[at].unpack(cells);
        const int unknown = bottom - level.box.place(at).y * kSectionEdge;
        if (unknown > 0) {
            std::fill_n(cells.begin(), std::min(kSectionCells, cell_index(0, std::min(unknown, kSectionEdge), 0)), kUnknown);
        }
    };
    jobs.for_each(count, [&](std::size_t at) {
        thread_local Cells cells;
        if (!level.sections[at].same_everywhere()) {
            unpack(at, cells);
        }
        borders[at] = Borders::of(level.sections[at], cells);
    });
    level.meshes.resize(count);
    level.something.assign(count, 0);
    const Borders sky = Borders::of(PackedSection(kEmpty), Cells{});
    jobs.for_each(count, [&](std::size_t at) {
        if (level.sections[at].same_everywhere() && (looks.traits(level.sections[at].everywhere()) == 0 || level.sections[at].everywhere() == kUnknown)) {
            return;
        }
        thread_local Cells cells;
        thread_local Mesher mesher;
        unpack(at, cells);
        const Int3 here = level.box.place(at);
        std::array<const Borders*, 6> neighbours{};
        constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
        for (const Side side : kSides) {
            const Int3 there = here + kSteps[index_of(side)];
            neighbours[index_of(side)] = level.box.contains(there) ? &borders[level.box.index(there)] : side == Side::up ? &sky : nullptr;
        }
        level.meshes[at] = mesher.build(looks, cells, neighbours);
        level.something[at] = level.meshes[at].empty() ? 0 : 1;
    });
}

void choose_sections(const Levels& levels, const Camera& camera, const ChooseRules& rules, std::vector<Chosen>& chosen) {
    chosen.clear();
    const auto visit = [&](const auto& self, int i, Int3 section) -> void {
        const Levels::Level& level = levels.level(i);
        if (!level.box.contains(section) || level.something[level.box.index(section)] == 0) {
            return;
        }
        const double size = kSectionEdge << i;
        const Place corner{section.x * size, section.y * size, section.z * size};
        const Vec3 low = corner - camera.eye, high = Place{corner.x + size, corner.y + size, corner.z + size} - camera.eye;
        if (rules.leave_out_unseen && !camera.sees(low, high)) {
            return;
        }
        const auto gap = [](float a, float b) { return std::max({a, -b, 0.0F}); };
        const float distance = std::hypot(gap(low.x, high.x), gap(low.y, high.y), gap(low.z, high.z));
        if (i > 0 && distance < rules.full_detail * (1 << (i - 1))) {
            for (int part = 0; part < 8; ++part) {
                self(self, i - 1, section * 2 + corner_of(part));
            }
            return;
        }
        if (!level.meshes[level.box.index(section)].empty()) {
            chosen.push_back({i, section, 0, distance});
        }
    };
    const Box3& top = levels.level(kLevels - 1).box;
    for (std::size_t at = 0; at < top.size(); ++at) {
        visit(visit, kLevels - 1, top.place(at));
    }

    // Look up each neighbour in a sorted list. One that is out of view or empty counts as missing: the skirt is then drawn
    // for nothing, which harms no one.
    const auto by_place = [](const Chosen& c) { return std::tuple(c.level, c.section); };
    std::ranges::sort(chosen, {}, by_place);
    constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    for (Chosen& one : chosen) {
        for (std::size_t side = 0; side < 6; ++side) {
            const std::tuple wanted(one.level, one.section + kSteps[side]);
            const bool beside = std::ranges::binary_search(chosen, wanted, {}, by_place);
            one.skirts |= static_cast<std::uint8_t>(beside ? 0U : 1U << side);
        }
    }
    std::ranges::sort(chosen, {}, [](const Chosen& c) { return std::tuple(c.distance, c.level, c.section); });
}

}  // namespace engine
