#include "engine/voxel/cell_light.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace engine {

namespace {

constexpr int kGivesShift = 6;  // in a Way, above the six sides

// Where the next cell lies on each side, as in Side.
constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

constexpr unsigned bit(Side side) { return 1U << index_of(side); }

bool is_power_of_two(int n) { return n > 0 && std::has_single_bit(static_cast<unsigned>(n)); }

}  // namespace

CellLight::CellLight(const LookTable& looks, Int3 sections)
    : looks_(std::make_shared<const LookTable>(looks)), size_(sections), cells_(sections * kSectionEdge), z_shift_(std::countr_zero(static_cast<unsigned>(cells_.x))),
      y_shift_(z_shift_ + std::countr_zero(static_cast<unsigned>(cells_.z))), work_(std::make_unique<Cells>()) {
    if (!is_power_of_two(sections.x) || !is_power_of_two(sections.y) || !is_power_of_two(sections.z)) {
        throw std::invalid_argument("the box for the light of cells needs a power of two on each side");
    }
    const std::size_t count = static_cast<std::size_t>(cells_.y) << y_shift_;
    ways_.assign(count, kClosed);
    levels_.assign(count, 0);
    changed_.assign(count / kSectionCells, 1);
}

bool CellLight::contains(Int3 s) const {
    const Int3 in = s - low_;
    return in.x >= 0 && in.y >= 0 && in.z >= 0 && in.x < size_.x && in.y < size_.y && in.z < size_.z;
}

std::uint32_t CellLight::index(Int3 cell) const {
    return static_cast<std::uint32_t>(cell.y & (cells_.y - 1)) << y_shift_ | static_cast<std::uint32_t>(cell.z & (cells_.z - 1)) << z_shift_ | static_cast<std::uint32_t>(cell.x & (cells_.x - 1));
}
Int3 CellLight::place(std::uint32_t index) const {
    const Int3 at{static_cast<int>(index) & (cells_.x - 1), static_cast<int>(index >> y_shift_), static_cast<int>(index >> z_shift_) & (cells_.z - 1)}, from = low_ * kSectionEdge;
    return {(at.x - from.x) & (cells_.x - 1), (at.y - from.y) & (cells_.y - 1), (at.z - from.z) & (cells_.z - 1)};
}
std::uint8_t CellLight::level(Int3 cell) const { return contains(floor_div(cell, kSectionEdge)) ? levels_[index(cell)] : std::uint8_t{0}; }

// The next cell on that side, if it is in the box. `at` is place(cell).
bool CellLight::beside(Int3 at, Side side, std::uint32_t& other) const {
    const Int3 next = at + kSteps[index_of(side)];
    if (next.x < 0 || next.y < 0 || next.z < 0 || next.x >= cells_.x || next.y >= cells_.y || next.z >= cells_.z) {
        return false;
    }
    other = index(next + low_ * kSectionEdge);
    return true;
}

CellLight::Way CellLight::way_of(CellId id) const {
    if (id == kUnknown) {
        return kClosed;
    }
    return static_cast<Way>((looks_->traits(id) >> 8 & kClosed) | looks_->light(id) << kGivesShift);
}

// What a cell has without its neighbours.
int CellLight::own(std::uint32_t cell, Int3 at, Channel channel) const {
    if (channel == kGlow) {
        return ways_[cell] >> kGivesShift;
    }
    return at.y == cells_.y - 1 && (ways_[cell] & bit(Side::up)) == 0 ? kMost : 0;
}

void CellLight::set(std::uint32_t cell, Channel channel, int level) {
    levels_[cell] = static_cast<std::uint8_t>((levels_[cell] & ~(15 << channel)) | level << channel);
    changed_[section_at({static_cast<int>(cell) & (cells_.x - 1), static_cast<int>(cell >> y_shift_), static_cast<int>(cell >> z_shift_) & (cells_.z - 1)})] = 1;
}

std::size_t CellLight::section_at(Int3 cell) const {
    const Int3 s = floor_div(cell, kSectionEdge);
    return static_cast<std::size_t>(((s.y & (size_.y - 1)) * size_.z + (s.z & (size_.z - 1))) * size_.x + (s.x & (size_.x - 1)));
}

// All light of a cell goes, and with it later what it gave to others; what is left round it may come in again.
void CellLight::lose(std::uint32_t cell) {
    for (const Channel channel : {kGlow, kSky}) {
        gone_[channel / 4].push_back({cell, levels_[cell] >> channel & 15});
        set(cell, channel, 0);
    }
}

bool CellLight::move(Int3 low) {
    if (low == low_) {
        return true;
    }
    if (low.y != low_.y) {  // the sky begins elsewhere
        std::ranges::fill(ways_, kClosed);
        std::ranges::fill(levels_, std::uint8_t{0});
        std::ranges::fill(changed_, std::uint8_t{1});
        for (std::vector<Gone>& gone : gone_) {
            gone.clear();
        }
        low_ = low;
        return false;
    }
    const Int3 last = low_ + size_ - Int3{1, 1, 1};
    for (int y = low_.y; y <= last.y; ++y) {
        for (int z = low_.z; z <= last.z; ++z) {
            for (int x = low_.x; x <= last.x; ++x) {
                if (x < low.x || z < low.z || x >= low.x + size_.x || z >= low.z + size_.z) {
                    put({x, y, z}, nullptr);
                }
            }
        }
    }
    spread();  // before the box moves: a cell knows its neighbours only by where the box is
    low_ = low;
    return true;
}

void CellLight::put(Int3 s, const PackedSection* cells) {
    if (!contains(s)) {
        return;
    }
    if (cells != nullptr && !cells->same_everywhere()) {
        cells->unpack(*work_);
    }
    const Way everywhere = cells == nullptr ? kClosed : cells->same_everywhere() ? way_of(cells->everywhere()) : Way{0};
    const Int3 from = s * kSectionEdge;
    // Where all was dark, as in everything that has just been loaded, light can come only from outside, or from the cells themselves.
    bool dark = true;
    for (int y = 0; y < kSectionEdge && dark; ++y) {
        for (int z = 0; z < kSectionEdge && dark; ++z) {
            const auto row = levels_.begin() + index(from + Int3{0, y, z});
            dark = std::all_of(row, row + kSectionEdge, [](std::uint8_t level) { return level == 0; });
        }
    }
    const auto outside = [](int n) { return n == 0 || n == kSectionEdge - 1; };
    for (int y = 0; y < kSectionEdge; ++y) {
        for (int z = 0; z < kSectionEdge; ++z) {
            for (int x = 0; x < kSectionEdge; ++x) {
                const std::uint32_t cell = index(from + Int3{x, y, z});
                const Way now = cells == nullptr || cells->same_everywhere() ? everywhere : way_of((*work_)[cell_index(x, y, z)]);
                if (ways_[cell] != now) {
                    ways_[cell] = now;
                    if (!dark || now >> kGivesShift != 0 || outside(x) || outside(y) || outside(z)) {
                        lose(cell);
                    }
                }
            }
        }
    }
    changed_[section_at(from)] = 1;
}

void CellLight::change(Int3 at, CellId now) {
    if (!contains(floor_div(at, kSectionEdge))) {
        return;
    }
    const std::uint32_t cell = index(at);
    if (const Way way = way_of(now); ways_[cell] != way) {
        ways_[cell] = way;
        lose(cell);
    }
}

// Whatever had less light than a cell that lost its own may have had it from there, so it loses it too. Where light is left beside
// the dark it is from elsewhere, and flows back.
void CellLight::take_away(Channel channel) {
    std::vector<Gone>& gone = gone_[channel / 4];
    auto& gives = gives_[channel / 4];
    for (std::size_t i = 0; i < gone.size(); ++i) {
        const Gone from = gone[i];
        const Int3 at = place(from.cell);
        for (const Side side : kSides) {
            std::uint32_t other = 0;
            if (!beside(at, side, other)) {
                continue;
            }
            const int level = levels_[other] >> channel & 15;
            if (level == 0) {
                continue;
            }
            const bool fell = channel == kSky && side == Side::down && from.level == kMost;
            if (level < from.level || (fell && level == kMost)) {
                gone.push_back({other, level});
                set(other, channel, 0);
            } else {
                gives[static_cast<std::size_t>(level)].push_back(other);
            }
        }
    }
    for (const Gone& from : gone) {
        if (const int level = own(from.cell, place(from.cell), channel); level > (levels_[from.cell] >> channel & 15)) {
            set(from.cell, channel, level);
            gives[static_cast<std::size_t>(level)].push_back(from.cell);
        }
    }
    gone.clear();
}

// From the brightest to the darkest, so that each cell gets its level once and for all.
void CellLight::give(Channel channel) {
    auto& gives = gives_[channel / 4];
    for (int level = kMost; level > 0; --level) {
        std::vector<std::uint32_t>& now = gives[static_cast<std::size_t>(level)];
        for (std::size_t i = 0; i < now.size(); ++i) {
            const std::uint32_t cell = now[i];
            if ((levels_[cell] >> channel & 15) != level) {
                continue;  // it has lost it since, or has more
            }
            const Int3 at = place(cell);
            // What glows does so on all its sides, even if it is solid.
            const Way shut = channel == kGlow && ways_[cell] >> kGivesShift != 0 ? Way{0} : ways_[cell];
            for (const Side side : kSides) {
                std::uint32_t other = 0;
                if ((shut & bit(side)) != 0 || !beside(at, side, other) || (ways_[other] & bit(opposite(side))) != 0) {
                    continue;
                }
                const int arrives = channel == kSky && side == Side::down && level == kMost ? kMost : level - 1;
                if (arrives > (levels_[other] >> channel & 15)) {
                    set(other, channel, arrives);
                    gives[static_cast<std::size_t>(arrives)].push_back(other);
                }
            }
        }
        now.clear();
    }
}

void CellLight::spread() {
    for (const Channel channel : {kGlow, kSky}) {
        take_away(channel);
        give(channel);
    }
}

void CellLight::take_changed(std::vector<Int3>& sections) {
    sections.clear();
    for (int y = 0; y < size_.y; ++y) {
        for (int z = 0; z < size_.z; ++z) {
            for (int x = 0; x < size_.x; ++x) {
                const Int3 s = low_ + Int3{x, y, z};
                std::uint8_t& changed = changed_[section_at(s * kSectionEdge)];
                if (changed != 0) {
                    sections.push_back(s);
                    changed = 0;
                }
            }
        }
    }
}

}  // namespace engine
