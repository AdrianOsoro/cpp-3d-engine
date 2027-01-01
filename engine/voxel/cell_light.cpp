#include "engine/voxel/cell_light.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr int kGivesShift = 6;  // in a Way, above the six sides
constexpr std::size_t kNumbers = 0x10000;  // as many as a CellId can be

constexpr unsigned bit(Side side) { return 1U << index_of(side); }

// The pairs of sides that an edge of a cell lies between.
constexpr std::array<std::array<std::size_t, 2>, 12> kSlants{{{0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {2, 4}, {2, 5}, {3, 4}, {3, 5}}};

bool is_power_of_two(int n) { return n > 0 && std::has_single_bit(static_cast<unsigned>(n)); }

}  // namespace

CellLight::CellLight(std::shared_ptr<const LookTable> looks, Int3 sections)
    : size_(sections), work_(std::make_unique<Work>()) {
    if (!is_power_of_two(sections.x) || !is_power_of_two(sections.y) || !is_power_of_two(sections.z)) {
        throw std::invalid_argument("the box for the light of cells needs a power of two on each side");
    }
    const std::size_t count = static_cast<std::size_t>(sections.x) * static_cast<std::size_t>(sections.y) * static_cast<std::size_t>(sections.z);
    ways_.assign(count * kSectionCells, kClosed);
    levels_.assign(count * kSectionCells, 0);
    changed_.assign(count, 1);
    beyond_.resize(count);
    find_beyond();
    use(std::move(looks));
}

void CellLight::use(std::shared_ptr<const LookTable> looks) {
    if (looks == looks_) {
        return;
    }
    looks_ = std::move(looks);
    way_of_.resize(kNumbers);
    for (std::size_t i = 0; i < kNumbers; ++i) {
        const auto id = static_cast<CellId>(i);
        way_of_[i] = id == kUnknown ? kClosed : static_cast<Way>((looks_->traits(id) >> 8 & kClosed) | looks_->light(id) << kGivesShift);
    }
}

void CellLight::find_beyond() {
    const Int3 last = low_ + size_ - Int3{1, 1, 1};
    for (int y = low_.y; y <= last.y; ++y) {
        for (int z = low_.z; z <= last.z; ++z) {
            for (int x = low_.x; x <= last.x; ++x) {
                const Int3 s{x, y, z}, from = s * kSectionEdge, to = from + Int3{1, 1, 1} * (kSectionEdge - 1);
                const auto up = [&](bool inside, Int3 step) { return inside ? index(to + step) - index(to) : 0; };
                const auto down = [&](bool inside, Int3 step) { return inside ? index(from - step) - index(from) : 0; };
                beyond_[section_at(s)] = {up(x < last.x, {1, 0, 0}), down(x > low_.x, {1, 0, 0}), up(y < last.y, {0, 1, 0}), down(y > low_.y, {0, 1, 0}), up(z < last.z, {0, 0, 1}), down(z > low_.z, {0, 0, 1})};
            }
        }
    }
}

bool CellLight::contains(Int3 s) const {
    const Int3 in = s - low_;
    return in.x >= 0 && in.y >= 0 && in.z >= 0 && in.x < size_.x && in.y < size_.y && in.z < size_.z;
}

std::size_t CellLight::section_at(Int3 s) const { return static_cast<std::size_t>(((s.y & (size_.y - 1)) * size_.z + (s.z & (size_.z - 1))) * size_.x + (s.x & (size_.x - 1))); }

std::uint32_t CellLight::index(Int3 cell) const {
    constexpr int kInside = kSectionEdge - 1;
    return static_cast<std::uint32_t>(section_at(floor_div(cell, kSectionEdge)) * kSectionCells + cell_index(cell.x & kInside, cell.y & kInside, cell.z & kInside));
}

CellLight::Levels CellLight::level(Int3 cell) const { return contains(floor_div(cell, kSectionEdge)) ? levels_[index(cell)] : Levels{0}; }

std::array<std::uint32_t, 6> CellLight::steps_from(std::uint32_t cell) const {
    constexpr std::uint32_t kLast = kSectionEdge - 1, kX = 1, kZ = kSectionEdge, kY = kSectionEdge * kSectionEdge;  // as cell_index() lays them
    const std::array<std::uint32_t, 6>& beyond = beyond_[cell / kSectionCells];
    const std::uint32_t x = cell & kLast, y = cell / kY & kLast, z = cell / kZ & kLast;
    return {x < kLast ? kX : beyond[0], x > 0 ? 0 - kX : beyond[1], y < kLast ? kY : beyond[2], y > 0 ? 0 - kY : beyond[3], z < kLast ? kZ : beyond[4], z > 0 ? 0 - kZ : beyond[5]};
}

// What a cell has without its neighbours.
int CellLight::own(std::uint32_t cell, Channel channel) const {
    if (channel == kGlow) {
        return (ways_[cell] >> kGivesShift) * kStep;
    }
    return steps_from(cell)[index_of(Side::up)] == 0 && (ways_[cell] & bit(Side::up)) == 0 ? kMost : 0;
}

void CellLight::set(std::uint32_t cell, Channel channel, int level) {
    levels_[cell] = static_cast<Levels>((levels_[cell] & ~(kLevel << channel)) | level << channel);
    changed_[cell / kSectionCells] = 1;
}

// All light of a cell goes, and with it later what it gave to others; what is left round it may come in again.
void CellLight::lose(std::uint32_t cell) {
    for (const Channel channel : {kGlow, kSky}) {
        gone_[channel / 8].push_back({cell, levels_[cell] >> channel & kLevel});
        set(cell, channel, 0);
    }
}

bool CellLight::move(Int3 low) {
    if (low == low_) {
        return true;
    }
    if (low.y != low_.y) {  // the sky begins elsewhere
        std::ranges::fill(ways_, kClosed);
        std::ranges::fill(levels_, Levels{0});
        std::ranges::fill(changed_, std::uint8_t{1});
        for (std::vector<Gone>& gone : gone_) {
            gone.clear();
        }
        fresh_.clear();
        low_ = low;
        find_beyond();
        return false;
    }
    // What leaves has lit what stays only through its outermost cells, so those lose their light as usual and all others are just wiped.
    const Int3 cells = size_ * kSectionEdge, from = low_ * kSectionEdge, to = from + cells, keep_from = low * kSectionEdge, keep_to = keep_from + cells;
    const auto stays = [&](int x, int z) { return x >= std::max(from.x, keep_from.x) && x < std::min(to.x, keep_to.x) && z >= std::max(from.z, keep_from.z) && z < std::min(to.z, keep_to.z); };
    for (int z = from.z; z < to.z; ++z) {
        for (int x = from.x; x < to.x; ++x) {
            if (stays(x, z)) {
                x = std::min(to.x, keep_to.x) - 1;  // on to the next that leaves
                continue;
            }
            bool beside = false;
            for (int i = 0; i < 9 && !beside; ++i) {
                beside = stays(x + i % 3 - 1, z + i / 3 - 1);
            }
            for (int y = from.y; beside && y < to.y; ++y) {
                if (const std::uint32_t cell = index({x, y, z}); levels_[cell] != 0) {
                    lose(cell);
                }
            }
        }
    }
    const Int3 last = low_ + size_ - Int3{1, 1, 1};
    for (int z = low_.z; z <= last.z; ++z) {
        for (int x = low_.x; x <= last.x; ++x) {
            if (stays(x * kSectionEdge, z * kSectionEdge)) {
                continue;
            }
            for (int y = low_.y; y <= last.y; ++y) {
                const std::size_t section = section_at({x, y, z});
                std::fill_n(ways_.begin() + static_cast<std::ptrdiff_t>(section * kSectionCells), kSectionCells, kClosed);
                std::fill_n(levels_.begin() + static_cast<std::ptrdiff_t>(section * kSectionCells), kSectionCells, Levels{0});
                changed_[section] = 1;
            }
        }
    }
    spread();  // before the box moves: a cell knows its neighbours only by where the box is
    low_ = low;
    find_beyond();
    return true;
}

void CellLight::put(Int3 s, const PackedSection* cells) {
    if (!contains(s)) {
        return;
    }
    const std::size_t section = section_at(s);
    const auto first = static_cast<std::uint32_t>(section * kSectionCells);
    changed_[section] = 1;
    const bool mixed = cells != nullptr && !cells->same_everywhere();
    if (mixed) {
        cells->unpack(work_->cells);
    }
    unsigned light = 0, opens = 0;
    for (const Levels level : std::span(levels_).subspan(first, kSectionCells)) {
        light |= level;
    }
    const bool dark = light == 0;
    std::array<Way, kSectionEdge> now;
    now.fill(cells == nullptr ? kClosed : way_of_[cells->everywhere()]);
    for (std::uint32_t row = 0; row < kSectionCells; row += kSectionEdge) {
        Way* const ways = ways_.data() + first + row;
        unsigned differs = 0, gives = 0;
        for (std::size_t x = 0; x < now.size(); ++x) {
            now[x] = mixed ? way_of_[work_->cells[row + x]] : now[x];
            differs |= static_cast<unsigned>(now[x] ^ ways[x]);
            gives |= now[x] >> kGivesShift;
            opens |= static_cast<unsigned>(~now[x]) & kClosed;
        }
        for (std::uint32_t x = 0; differs != 0 && (!dark || gives != 0) && x < now.size(); ++x) {
            if (ways[x] != now[x] && (!dark || now[x] >> kGivesShift != 0)) {
                lose(first + row + x);
            }
        }
        std::ranges::copy(now, ways);
    }
    // Where all was dark, as in everything that has just been loaded, light can come only from outside, or from the cells themselves.
    if (dark && opens != 0 && !std::ranges::contains(fresh_, s)) {
        fresh_.push_back(s);
    }
}

void CellLight::change(Int3 at, CellId now) {
    if (!contains(floor_div(at, kSectionEdge))) {
        return;
    }
    const std::uint32_t cell = index(at);
    if (const Way way = way_of_[now]; ways_[cell] != way) {
        ways_[cell] = way;
        lose(cell);
    }
}

// Whatever had less light than a cell that lost its own may have had it from there, so it loses it too. Where light is left beside
// the dark it is from elsewhere, and flows back.
void CellLight::take_away(Channel channel) {
    std::vector<Gone>& gone = gone_[channel / 8];
    auto& gives = gives_[channel / 8];
    for (std::size_t i = 0; i < gone.size(); ++i) {
        const Gone from = gone[i];
        const auto take = [&](std::uint32_t other, bool below) {
            const int level = level_at(other, channel);
            if (level == 0) {
                return;
            }
            const bool fell = channel == kSky && below && from.level == kMost;
            if (level < from.level || (fell && level == kMost)) {
                gone.push_back({other, level});
                set(other, channel, 0);
            } else {
                gives[static_cast<std::size_t>(level)].push_back(other);
            }
        };
        const std::array<std::uint32_t, 6> steps = steps_from(from.cell);
        for (std::size_t s = 0; s < 6; ++s) {
            if (steps[s] != 0) {
                take(from.cell + steps[s], s == index_of(Side::down));
            }
        }
        for (const auto& [a, b] : kSlants) {
            if (steps[a] != 0 && steps[b] != 0) {
                take(from.cell + steps[a] + steps[b], false);
            }
        }
    }
    for (const Gone& from : gone) {
        if (const int level = own(from.cell, channel); level > level_at(from.cell, channel)) {
            set(from.cell, channel, level);
            gives[static_cast<std::size_t>(level)].push_back(from.cell);
        }
    }
    gone.clear();
}

// Under the open sky whole rows are as bright as can be, and no light has to be carried there cell by cell. The sections above have to
// have theirs already.
void CellLight::let_sky_fall(Int3 s) {
    constexpr std::size_t kLayer = std::size_t{kSectionEdge} * kSectionEdge;
    const std::size_t first = index(s * kSectionEdge);
    for (std::size_t y = kSectionEdge; y-- > 0;) {
        const std::size_t layer = first + y * kLayer;
        const std::uint32_t up = steps_from(static_cast<std::uint32_t>(layer))[index_of(Side::up)], above = static_cast<std::uint32_t>(layer) + up;
        const Way *const ways = ways_.data() + layer, *const ways_above = ways_.data() + above;
        const Levels* const levels_above = levels_.data() + above;
        std::array<Levels, kLayer> lit;
        unsigned any = 0;
        for (std::size_t i = 0; i < kLayer; ++i) {
            const bool falls = up == 0 || (levels_above[i] >> kSky == kMost && (ways_above[i] & bit(Side::down)) == 0);
            lit[i] = static_cast<Levels>(falls && (ways[i] & bit(Side::up)) == 0 ? kMost << kSky : 0);
            any |= lit[i];
        }
        if (any == 0) {
            return;
        }
        Levels* const levels = levels_.data() + layer;
        for (std::size_t i = 0; i < kLayer; ++i) {
            levels[i] = lit[i] != 0 ? static_cast<Levels>(lit[i] | (levels[i] & kLevel)) : levels[i];
        }
    }
}

// Lays a section and the cells right round it side by side, for find_givers(). False if there is no light of this kind.
bool CellLight::look_round(Int3 s, Channel channel) {
    constexpr std::uint32_t kNone = ~0U;
    const std::uint32_t first = index(s * kSectionEdge);
    const std::uint32_t last = steps_from(first + kSectionEdge - 1)[index_of(Side::east)], west = work_->west = steps_from(first)[index_of(Side::west)], east = work_->east = last == 0 ? 0 : last + kSectionEdge - 1;
    // From 0 and kEdge - 1 one has to step out of the section.
    const auto onward = [&](std::uint32_t from, std::uint32_t at, Side before, Side behind) {
        if (from == kNone || (at > 0 && at < Brick::kEdge - 1)) {
            return from;
        }
        const std::uint32_t step = steps_from(from)[index_of(at == 0 ? before : behind)];
        return step == 0 ? kNone : from + step;
    };
    unsigned any = 0;
    for (std::uint32_t y = 0; y < Brick::kEdge; ++y) {
        for (std::uint32_t z = 0; z < Brick::kEdge; ++z) {
            const auto inside = [](std::uint32_t at) { return static_cast<int>(std::clamp<std::uint32_t>(at, 1, kSectionEdge) - 1); };
            const std::uint32_t layer = onward(first + static_cast<std::uint32_t>(cell_index(0, inside(y), inside(z))), y, Side::down, Side::up), row = onward(layer, z, Side::north, Side::south);
            work_->rows[y][z] = row;
            std::uint8_t *const own = work_->has.row(y, z), *const wants = work_->takes.row(y, z);
            const auto note = [&](std::size_t x, std::uint32_t cell, std::size_t count) {
                const Levels* const levels = levels_.data() + cell;
                const Way* const ways = ways_.data() + cell;
                for (std::size_t i = 0; i < count; ++i) {
                    own[x + i] = static_cast<std::uint8_t>(levels[i] >> channel & kLevel);
                }
                for (std::size_t i = 0; i < count; ++i) {
                    wants[x + i] = static_cast<std::uint8_t>((ways[i] & kClosed) == kClosed ? std::uint16_t{kTakesNone} : static_cast<std::uint16_t>(levels[i] >> channel & kLevel));
                    any |= own[x + i];
                }
            };
            std::fill_n(own, Brick::kEdge, std::uint8_t{0});
            std::fill_n(wants, Brick::kEdge, kTakesNone);
            if (row == kNone) {
                continue;
            }
            note(1, row, kSectionEdge);
            if (west != 0) {
                note(0, row + west, 1);
            }
            if (east != 0) {
                note(kSectionEdge + 1, row + east, 1);
            }
        }
    }
    return any != 0;
}

// Notes who in a fresh section and right round it may give light to a neighbour. In open air all are as bright as each other and nobody
// does, so most rows need no more than this look at many cells at once.
void CellLight::find_givers(Int3 s, Channel channel) {
    if (!look_round(s, channel)) {
        return;
    }
    Brick& takes = work_->takes;
    auto& gives = gives_[channel / 8];
    for (std::uint32_t y = 0; y < Brick::kEdge; ++y) {
        for (std::uint32_t z = 0; z < Brick::kEdge; ++z) {
            const std::uint8_t* const own = work_->has.row(y, z);
            const auto least = [](std::uint8_t a, std::uint8_t b) { return a < b ? a : b; };
            const std::uint8_t *const here = takes.row(y, z), *const up = takes.row(y + 1, z), *const down = takes.row(y - 1, z), *const south = takes.row(y, z + 1), *const north = takes.row(y, z - 1);
            const std::uint8_t *const up_south = takes.row(y + 1, z + 1), *const up_north = takes.row(y + 1, z - 1), *const down_south = takes.row(y - 1, z + 1), *const down_north = takes.row(y - 1, z - 1);
            std::array<std::uint8_t, Brick::kAtOnce> gives_some;
            std::uint8_t some = 0;
            for (std::ptrdiff_t x = 0; x < static_cast<std::ptrdiff_t>(gives_some.size()); ++x) {
                const std::uint8_t straight = least(least(least(here[x - 1], here[x + 1]), least(up[x], down[x])), least(south[x], north[x]));
                const std::uint8_t beside_x = least(least(least(up[x - 1], up[x + 1]), least(down[x - 1], down[x + 1])), least(least(south[x - 1], south[x + 1]), least(north[x - 1], north[x + 1])));
                const std::uint8_t slant = least(beside_x, least(least(up_south[x], up_north[x]), least(down_south[x], down_north[x])));
                const std::uint8_t most = own[x], falls = most == kMost && down[x] < kMost ? 1 : 0;
                const std::uint8_t gives_straight = straight + kStep < most ? 1 : 0, gives_slant = slant + kSlant < most ? 1 : 0;
                gives_some[static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(falls | gives_straight | gives_slant);
                some |= gives_some[static_cast<std::size_t>(x)];
            }
            for (std::uint32_t x = 0; some != 0 && x < Brick::kEdge; ++x) {
                if (gives_some[x] != 0) {
                    gives[own[x]].push_back(work_->rows[y][z] + (x == 0 ? work_->west : x > kSectionEdge ? work_->east : x - 1));
                }
            }
        }
    }
}

// From the brightest to the darkest, so that each cell gets its level once and for all.
void CellLight::give(Channel channel) {
    auto& gives = gives_[channel / 8];
    for (int level = kMost; level > 0; --level) {
        std::vector<std::uint32_t>& now = gives[static_cast<std::size_t>(level)];
        for (std::size_t i = 0; i < now.size(); ++i) {
            const std::uint32_t cell = now[i];
            if (level_at(cell, channel) != level) {
                continue;  // it has lost it since, or has more
            }
            // Most neighbours have as much already, so that is asked first, and only then whether light passes: both ways, and past one of
            // the two cells between if it goes aslant. What glows does so on all its sides, even if it is solid.
            const Way own = channel == kGlow && ways_[cell] >> kGivesShift != 0 ? Way{0} : ways_[cell];
            const std::array<std::uint32_t, 6> steps = steps_from(cell);
            const auto passes = [&](std::size_t s) { return (own >> s & 1) == 0 && (ways_[cell + steps[s]] >> (s ^ 1) & 1) == 0; };
            const auto raise = [&](std::uint32_t other, int arrives) {
                set(other, channel, arrives);
                gives[static_cast<std::size_t>(arrives)].push_back(other);
            };
            for (std::size_t s = 0; s < 6; ++s) {
                const int arrives = channel == kSky && s == index_of(Side::down) && level == kMost ? kMost : level - kStep;
                if (steps[s] != 0 && arrives > level_at(cell + steps[s], channel) && passes(s)) {
                    raise(cell + steps[s], arrives);
                }
            }
            for (const auto& [a, b] : kSlants) {
                const std::uint32_t other = cell + steps[a] + steps[b];
                if (steps[a] == 0 || steps[b] == 0 || level - kSlant <= level_at(other, channel)) {
                    continue;
                }
                const auto by = [&](std::size_t first, std::size_t then) { return passes(first) && (ways_[cell + steps[first]] >> then & 1) == 0 && (ways_[other] >> (then ^ 1) & 1) == 0; };
                if (by(a, b) || by(b, a)) {
                    raise(other, level - kSlant);
                }
            }
        }
        now.clear();
    }
}

void CellLight::spread() {
    std::ranges::sort(fresh_, std::ranges::greater{}, &Int3::y);
    for (const Channel channel : {kGlow, kSky}) {
        take_away(channel);
        if (channel == kSky) {
            std::ranges::for_each(fresh_, [this](Int3 s) { let_sky_fall(s); });
        }
        std::ranges::for_each(fresh_, [&](Int3 s) { find_givers(s, channel); });
        give(channel);
    }
    fresh_.clear();
}

bool CellLight::has_whole_sky(Int3 s) const {
    const std::size_t first = section_at(s) * kSectionCells;
    unsigned others = 0;
    for (std::size_t i = first; i < first + kSectionCells; ++i) {
        others |= static_cast<unsigned>(levels_[i] ^ kMost << kSky) | static_cast<unsigned>((ways_[i] & kClosed) == kClosed ? 1 : 0);
    }
    return others == 0;
}

void CellLight::write(Int3 s, std::array<std::uint8_t, 4 * kSectionCells>& texels) const {
    const std::size_t first = index(s * kSectionEdge);
    std::uint8_t* next = texels.data();
    for (int z = 0; z < kSectionEdge; ++z) {
        for (int y = 0; y < kSectionEdge; ++y, next += std::ptrdiff_t{4} * kSectionEdge) {
            const std::size_t row = first + cell_index(0, y, z);
            const Way* const ways = ways_.data() + row;
            const Levels* const levels = levels_.data() + row;
            std::array<std::uint16_t, kSectionEdge> light, open;  // two bytes each
            for (std::size_t x = 0; x < light.size(); ++x) {
                const auto byte = [](int level) { return static_cast<std::uint16_t>(static_cast<std::uint16_t>(level * 255 + kMost / 2) / kMost); };
                open[x] = (ways[x] & kClosed) != kClosed ? 0xffff : 0;
                light[x] = static_cast<std::uint16_t>((byte(levels[x] >> kSky) | byte(levels[x] & kLevel) << 8) & open[x]);
            }
            for (std::size_t x = 0; x < light.size(); ++x) {
                next[4 * x] = static_cast<std::uint8_t>(light[x] & 0xff);
                next[4 * x + 1] = static_cast<std::uint8_t>(light[x] >> 8);
                next[4 * x + 2] = static_cast<std::uint8_t>(open[x] & 0xff);
                next[4 * x + 3] = 0;
            }
        }
    }
}

void CellLight::take_changed(std::vector<Int3>& sections) {
    sections.clear();
    for (int y = 0; y < size_.y; ++y) {
        for (int z = 0; z < size_.z; ++z) {
            for (int x = 0; x < size_.x; ++x) {
                const Int3 s = low_ + Int3{x, y, z};
                std::uint8_t& changed = changed_[section_at(s)];
                if (changed != 0) {
                    sections.push_back(s);
                    changed = 0;
                }
            }
        }
    }
}

}  // namespace engine
