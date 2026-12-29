#include "engine/voxel/light.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <memory>
#include <utility>

// How it works. First every column of sections is walked from the top down: each cell gets one byte that says which of its
// sides are blocked, and the light that falls straight down is found 32 cells at a time. Then rounds follow. In each one a
// section first looks at the outermost cells of its neighbours, and then spreads what came in through its own cells. It ends
// when nothing comes in any more. Light only ever grows, up to the one state in which every cell has what its neighbours give
// it, so neither the order nor the number of threads can change the result.

namespace engine {

namespace {

constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
constexpr std::array<int, 6> kIndexSteps{1, -1, 1024, -1024, 32, -32};
enum Channel : std::uint8_t { kSky, kLamp, kChannels };

using Row = std::uint32_t;                                               // a bit for each cell along x
using Rows = std::array<Row, std::size_t{kSectionEdge} * kSectionEdge>;  // y << 5 | z
constexpr std::size_t row_index(int y, int z) { return static_cast<std::size_t>(y << 5 | z); }

struct Seed {
    std::uint16_t cell;
    std::uint8_t level;
    Channel channel;
};
struct SeedRow {
    std::uint16_t row;
    Row bits;
};

struct Work {
    // Closed: no light gets in. Bright: nothing but air under the open sky. Both need no memory; only the rest is worked on.
    enum class Kind : std::uint8_t { closed, bright, mixed };
    struct Memory {
        std::array<std::uint8_t, kSectionCells> passage;  // the lower byte of LookTable::passage()
        std::array<std::array<std::uint8_t, kSectionCells>, kChannels> level;
        std::array<Rows, 3> free;  // not stopped along that axis
        Rows outside;
        std::array<bool, kChannels> any{};
    };
    Kind kind = Kind::closed;
    bool changed = false, changes = false;  // in the round before, and in this one
    std::unique_ptr<Memory> memory;
    std::vector<Seed> seeds;
    std::vector<SeedRow> seed_rows;  // for `outside`

    std::uint8_t passage(std::size_t cell) const { return kind == Kind::mixed ? memory->passage[cell] : kind == Kind::bright ? std::uint8_t{0} : std::uint8_t{LookTable::kAllSides}; }
    int level(Channel channel, std::size_t cell) const { return kind == Kind::mixed ? memory->level[channel][cell] : kind == Kind::bright && channel == kSky ? kFullLight : 0; }
    bool has(Channel channel) const { return kind == Kind::mixed ? memory->any[channel] : kind == Kind::bright && channel == kSky; }
    Row outside(std::size_t row) const { return kind == Kind::mixed ? memory->outside[row] : kind == Kind::bright ? ~Row{0} : 0; }
    Row free(int axis, std::size_t row) const { return kind == Kind::mixed ? memory->free[static_cast<std::size_t>(axis)][row] : kind == Kind::bright ? ~Row{0} : 0; }

    void allocate() {
        memory = std::make_unique<Memory>();
        const bool bright = kind == Kind::bright;
        memory->level[kSky].fill(bright ? kFullLight : 0);
        memory->any = {bright, false};
        for (Rows& rows : memory->free) {
            rows.fill(~Row{0});
        }
        memory->outside.fill(bright ? ~Row{0} : 0);
        kind = Kind::mixed;
    }
};

// Light goes out through a blocked side only from a cell that is blocked all round: nothing can have got in there, so it is
// a solid lamp's own.
bool leaves(unsigned passage, std::size_t side) { return (passage >> side & 1) == 0 || (passage & LookTable::kAllSides) == LookTable::kAllSides; }

std::size_t edge_cell(Side side, bool ours, int a, int b) {
    const int far = is_positive(side) == ours ? kSectionEdge - 1 : 0;
    return axis_of(side) == 0 ? cell_index(far, a, b) : axis_of(side) == 1 ? cell_index(b, far, a) : cell_index(b, a, far);
}

class Lighting {
public:
    Lighting(const LookTable& looks, const SectionAt& cells, Box3 box, int top, Jobs& jobs, const LightStart& start)
        : looks_(looks), cells_(cells), box_(box), all_{box.low - Int3{1, 1, 1}, box.count + Int3{2, 2, 2}}, top_(top), jobs_(jobs), start_(start), works_(all_.size()) {}

    std::vector<PackedSection> run() {
        jobs_.for_each(static_cast<std::size_t>(all_.count.x) * static_cast<std::size_t>(all_.count.z), [&](std::size_t i) {
            const int x = static_cast<int>(i) % all_.count.x, z = static_cast<int>(i) / all_.count.x;
            fall(all_.low.x + x, all_.low.z + z);
        });
        for (bool goes_on = true; goes_on;) {
            jobs_.for_each(works_.size(), [&](std::size_t i) { look_around(i); });
            jobs_.for_each(works_.size(), [&](std::size_t i) { take_in(works_[i]); });
            goes_on = false;
            for (Work& work : works_) {
                work.changed = std::exchange(work.changes, false);
                goes_on = goes_on || work.changed;
            }
        }
        std::vector<PackedSection> out(box_.size());
        jobs_.for_each(out.size(), [&](std::size_t i) { out[i] = finish(box_.place(i)); });
        return out;
    }

private:
    // One column of sections, from the sky down.
    void fall(int x, int z) {
        static const PackedSection sky(kEmpty);
        thread_local Cells cells;
        thread_local std::vector<Seed> lamps;
        std::array<Row, kSectionEdge> beam;  // for each z: where the light still falls
        beam.fill(~Row{0});
        for (int y = std::max(top_, all_.low.y + all_.count.y) - 1; y >= all_.low.y; --y) {
            const Int3 place{x, y, z};
            const PackedSection& section = y >= top_ ? sky : cells_(place);
            Work* const work = all_.contains(place) ? &works_[all_.index(place)] : nullptr;
            if (section.same_everywhere()) {
                const std::uint16_t passage = looks_.passage(section.everywhere());
                if ((passage & LookTable::kAllSides) == LookTable::kAllSides && LookTable::lamp(passage) == 0) {
                    beam.fill(0);
                    continue;
                }
                const bool all_bright = std::ranges::all_of(beam, [](Row row) { return row == ~Row{0}; }) && !starts_with_lamps(place);
                if (passage == 0 && (work == nullptr || all_bright)) {
                    if (work != nullptr) {
                        work->kind = Work::Kind::bright;
                        work->changed = true;
                    }
                    continue;
                }
            }
            section.unpack(cells);
            if (work != nullptr) {
                work->allocate();
                work->changed = true;
            }
            lamps.clear();
            fall_through(cells, beam, work, lamps);
            if (work != nullptr) {
                begin(*work, lamps, place);
            }
        }
    }

    bool starts_with_lamps(Int3 place) const {
        if (!start_.light || !all_.contains(place)) {
            return false;
        }
        const PackedSection& light = start_.light(place);
        return !light.same_everywhere() || lamp_of(light.everywhere()) != 0;
    }

    void fall_through(const Cells& cells, std::array<Row, kSectionEdge>& beam, Work* work, std::vector<Seed>& lamps) const {
        for (int y = kSectionEdge - 1; y >= 0; --y) {
            for (int z = 0; z < kSectionEdge; ++z) {
                const CellId* const row = cells.data() + cell_index(0, y, z);
                Row let_in = 0, let_out = 0;
                std::array<Row, 3> free{};
                for (int x = 0; x < kSectionEdge;) {
                    int end = x + 1;
                    while (end < kSectionEdge && row[end] == row[x]) {
                        ++end;
                    }
                    const std::uint16_t passage = looks_.passage(row[x]);
                    const Row bits = (end - x == kSectionEdge ? ~Row{0} : (Row{1} << (end - x)) - 1) << x;
                    let_in |= (passage & LookTable::blocks_light(Side::up)) == 0 && LookTable::dims(passage) == 0 ? bits : 0;
                    let_out |= (passage & LookTable::blocks_light(Side::down)) == 0 ? bits : 0;
                    for (int axis = 0; axis < 3; ++axis) {
                        free[static_cast<std::size_t>(axis)] |= (passage & LookTable::stops(axis)) == 0 ? bits : 0;
                    }
                    if (work != nullptr) {
                        std::fill_n(work->memory->passage.data() + cell_index(x, y, z), end - x, static_cast<std::uint8_t>(passage & 0xff));
                        for (int i = x; LookTable::lamp(passage) > 0 && i < end; ++i) {
                            lamps.push_back({static_cast<std::uint16_t>(cell_index(i, y, z)), static_cast<std::uint8_t>(LookTable::lamp(passage)), kLamp});
                        }
                    }
                    x = end;
                }
                Row& falls = beam[static_cast<std::size_t>(z)];
                falls &= let_in;
                if (work != nullptr) {
                    const std::size_t at = row_index(y, z);
                    work->memory->outside[at] = falls;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        work->memory->free[axis][at] = free[axis];
                    }
                }
                falls &= let_out;
            }
        }
    }

    // The section's own light from above and from its lamps, spread within it. `outside` holds where light falls straight down.
    void begin(Work& work, const std::vector<Seed>& lamps, Int3 place) const {
        Work::Memory& m = *work.memory;
        const Rows beam = m.outside;
        m.outside.fill(0);  // so that spreading sees them as new
        thread_local std::vector<SeedRow> rows;
        rows.clear();
        if (start_.light) {
            take_start(m, place, rows);
        }
        for (int y = 0; y < kSectionEdge; ++y) {
            for (int z = 0; z < kSectionEdge; ++z) {
                if (const Row row = beam[row_index(y, z)]; row != 0) {
                    rows.push_back({static_cast<std::uint16_t>(row_index(y, z)), row});
                    if (!start_.light) {
                        begin_beam(m, beam, y, z);
                    }
                }
            }
        }
        if (!start_.light) {
            spread(work, kSky);
            for (const Seed& lamp : lamps) {
                plant(work, lamp);
            }
            spread(work, kLamp);
        }
        spread_outside(work, rows);
    }

    static void begin_beam(Work::Memory& m, const Rows& beam, int y, int z) {
        m.any[kSky] = true;
        // Only from the edge of a beam can light spread; within it all is bright already.
        const Row row = beam[row_index(y, z)];
        Row rim = ~(row << 1 | 1U) | ~(row >> 1 | 1U << 31);
        for (const auto& [ny, nz] : {std::pair{y - 1, z}, {y, z + 1}, {y, z - 1}}) {
            rim |= ny >= 0 && nz >= 0 && nz < kSectionEdge ? ~beam[row_index(ny, nz)] : 0;
        }
        for (Row left = row; left != 0; left &= left - 1) {
            const std::size_t cell = cell_index(std::countr_zero(left), y, z);
            m.level[kSky][cell] = kFullLight;
            if ((rim & left & (~left + 1)) != 0) {
                push(kFullLight, cell);
            }
        }
    }

    // Light that is known already has been spread within its section already. Only what neighbours add is new.
    void take_start(Work::Memory& m, Int3 place, std::vector<SeedRow>& rows) const {
        thread_local Cells light;
        start_.light(place).unpack(light);
        m.any = {true, true};
        for (std::size_t row = 0; row < m.outside.size(); ++row) {
            Row outside = 0;
            for (std::size_t x = 0; x < kSectionEdge; ++x) {
                const std::size_t cell = row << 5 | x;
                if ((m.passage[cell] & LookTable::kAllSides) != LookTable::kAllSides) {
                    m.level[kSky][cell] = static_cast<std::uint8_t>(sky_of(light[cell]));
                    m.level[kLamp][cell] = static_cast<std::uint8_t>(lamp_of(light[cell]));
                    outside |= is_outside(light[cell]) ? Row{1} << x : 0;
                }
            }
            if (outside != 0) {
                rows.push_back({static_cast<std::uint16_t>(row), outside});
            }
        }
    }

    using Buckets = std::array<std::vector<std::uint16_t>, kFullLight + 1>;
    static Buckets& buckets() {
        thread_local Buckets all;
        return all;
    }
    static void push(int level, std::size_t cell) { buckets()[static_cast<std::size_t>(level)].push_back(static_cast<std::uint16_t>(cell)); }

    static void plant(Work& work, const Seed& seed) {
        std::uint8_t& level = work.memory->level[seed.channel][seed.cell];
        if (seed.level > level) {
            level = seed.level;
            work.memory->any[seed.channel] = true;
            push(seed.level, seed.cell);
        }
    }

    // From the brightest cells to the darkest, so that no cell is spread from twice.
    static void spread(Work& work, Channel channel) {
        std::uint8_t* const level = work.memory->level[channel].data();
        const std::uint8_t* const passage = work.memory->passage.data();
        for (int bright = kFullLight; bright > 0; --bright) {
            std::vector<std::uint16_t>& bucket = buckets()[static_cast<std::size_t>(bright)];
            for (std::size_t n = 0; bright > 1 && n < bucket.size(); ++n) {
                const std::size_t cell = bucket[n];
                if (level[cell] != bright) {
                    continue;
                }
                const unsigned from = passage[cell];
                const std::array<bool, 6> inside{(cell & 31) != 31, (cell & 31) != 0, cell >> 10 != 31, cell >> 10 != 0, (cell >> 5 & 31) != 31, (cell >> 5 & 31) != 0};
                for (std::size_t side = 0; side < 6; ++side) {
                    if (!inside[side] || !leaves(from, side)) {
                        continue;
                    }
                    const auto next = static_cast<std::size_t>(static_cast<int>(cell) + kIndexSteps[side]);
                    const int left = bright - 1 - LookTable::dims(passage[next]);
                    if ((passage[next] >> (side ^ 1) & 1) == 0 && left > level[next]) {
                        level[next] = static_cast<std::uint8_t>(left);
                        push(left, next);
                    }
                }
            }
            bucket.clear();
        }
    }

    static void spread_outside(Work& work, std::vector<SeedRow>& rows) {
        Work::Memory& m = *work.memory;
        while (!rows.empty()) {
            const auto [at, bits] = rows.back();
            rows.pop_back();
            Row fresh = bits & ~m.outside[at];
            if (fresh == 0) {
                continue;
            }
            // Along x as far as it is free; from a cell to the next only if neither is stopped.
            const Row along = m.free[0][at];
            for (Row before = 0; before != fresh;) {
                before = fresh;
                const Row goes = fresh & along;
                fresh |= (goes << 1 | goes >> 1) & along;
            }
            m.outside[at] |= fresh;
            const int y = at >> 5, z = at & 31;
            for (const auto& [ny, nz] : {std::pair{y + 1, z}, {y - 1, z}, {y, z + 1}, {y, z - 1}}) {
                if (ny < 0 || nz < 0 || ny >= kSectionEdge || nz >= kSectionEdge) {
                    continue;
                }
                const std::size_t axis = ny != y ? 1 : 2, next = row_index(ny, nz);
                if (const Row over = fresh & m.free[axis][at] & m.free[axis][next] & ~m.outside[next]; over != 0) {
                    rows.push_back({static_cast<std::uint16_t>(next), over});
                }
            }
        }
    }

    // Reads the neighbours and writes only its own seeds, while nobody spreads.
    void look_around(std::size_t i) {
        Work& work = works_[i];
        if (work.kind == Work::Kind::closed) {
            return;
        }
        const Int3 here = all_.place(i);
        for (const Side side : kSides) {
            const Int3 there = here + kSteps[index_of(side)];
            if (!all_.contains(there)) {
                continue;
            }
            const Work& other = works_[all_.index(there)];
            if (!other.changed || other.kind == Work::Kind::closed) {
                continue;
            }
            for (const Channel channel : {kSky, kLamp}) {
                if (!start_.only_outside && other.has(channel) && !(channel == kSky && work.kind == Work::Kind::bright)) {
                    see_light(work, other, side, channel);
                }
            }
            if (work.kind != Work::Kind::bright) {
                see_outside(work, other, side);
            }
        }
    }

    static void see_light(Work& work, const Work& other, Side side, Channel channel) {
        const std::size_t out = index_of(side);
        for (int a = 0; a < kSectionEdge; ++a) {
            for (int b = 0; b < kSectionEdge; ++b) {
                const std::size_t from = edge_cell(side, false, a, b);
                const int level = other.level(channel, from);
                if (level <= 1) {
                    continue;
                }
                const std::size_t cell = edge_cell(side, true, a, b);
                const unsigned passage = work.passage(cell);
                const int left = level - 1 - LookTable::dims(passage);
                if (left > work.level(channel, cell) && (passage >> out & 1) == 0 && leaves(other.passage(from), out ^ 1)) {
                    work.seeds.push_back({static_cast<std::uint16_t>(cell), static_cast<std::uint8_t>(left), channel});
                }
            }
        }
    }

    static void see_outside(Work& work, const Work& other, Side side) {
        const int axis = axis_of(side), ours = is_positive(side) ? kSectionEdge - 1 : 0, theirs = kSectionEdge - 1 - ours;
        for (int a = 0; a < kSectionEdge; ++a) {
            for (int b = 0; b < (axis == 0 ? kSectionEdge : 1); ++b) {
                const std::size_t to = axis == 0 ? row_index(a, b) : axis == 1 ? row_index(ours, a) : row_index(a, ours);
                const std::size_t from = axis == 0 ? to : axis == 1 ? row_index(theirs, a) : row_index(a, theirs);
                Row row = other.outside(from) & other.free(axis, from);
                if (axis == 0) {
                    row = (row >> theirs & 1) << ours;
                }
                if (row &= work.free(axis, to) & ~work.outside(to); row != 0) {
                    work.seed_rows.push_back({static_cast<std::uint16_t>(to), row});
                }
            }
        }
    }

    static void take_in(Work& work) {
        if (work.seeds.empty() && work.seed_rows.empty()) {
            return;
        }
        work.changes = true;
        if (work.kind == Work::Kind::bright) {
            work.allocate();
        }
        for (const Channel channel : {kSky, kLamp}) {
            for (const Seed& seed : work.seeds) {
                if (seed.channel == channel) {
                    plant(work, seed);
                }
            }
            spread(work, channel);
        }
        work.seeds.clear();
        spread_outside(work, work.seed_rows);
    }

    PackedSection finish(Int3 place) const {
        const Work& work = works_[all_.index(place)];
        if (work.kind != Work::Kind::mixed) {
            return PackedSection(work.kind == Work::Kind::bright ? kDaylight : std::uint16_t{0});
        }
        thread_local Cells out;
        const Work::Memory& m = *work.memory;
        std::uint16_t last = 0;
        for (std::size_t i = 0; i < kSectionCells; ++i) {
            // Where no light can be, the cell before is repeated: longer runs, fewer bytes.
            if ((m.passage[i] & LookTable::kAllSides) != LookTable::kAllSides) {
                last = light_in_cell(m.level[kSky][i], m.level[kLamp][i], (m.outside[i >> 5] >> (i & 31) & 1) != 0);
            }
            out[i] = last;
        }
        return PackedSection::pack(out);
    }

    const LookTable& looks_;
    const SectionAt& cells_;
    Box3 box_, all_;
    int top_;
    Jobs& jobs_;
    const LightStart& start_;
    std::vector<Work> works_;
};

}  // namespace

std::vector<PackedSection> light_sections(const LookTable& looks, const SectionAt& cells, Box3 box, int top, Jobs& jobs, const LightStart& start) {
    return Lighting(looks, cells, box, top, jobs, start).run();
}

void halve_light(const LookTable& looks, CellsView cells, CellsView light, Int3 corner, CellsSpan coarse) {
    constexpr int kHalf = kSectionEdge / 2;
    for (int y = 0; y < kHalf; ++y) {
        for (int z = 0; z < kHalf; ++z) {
            CellId* const to = coarse.data() + cell_index(corner.x * kHalf, corner.y * kHalf + y, corner.z * kHalf + z);
            std::fill_n(to, kHalf, CellId{0});
            for (int part = 0; part < 4; ++part) {
                const std::size_t from = cell_index(0, 2 * y + part / 2, 2 * z + part % 2);
                for (std::size_t x = 0; x < kSectionEdge; ++x) {
                    if ((looks.passage(cells[from + x]) & LookTable::kAllSides) != LookTable::kAllSides) {
                        CellId& best = to[x / 2];
                        const unsigned other = light[from + x];
                        best = light_in_cell(std::max(sky_of(best), sky_of(other)), std::max(lamp_of(best), lamp_of(other)), false);
                    }
                }
            }
        }
    }
}

}  // namespace engine
