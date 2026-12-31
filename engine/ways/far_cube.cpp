#include "engine/ways/far_cube.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace engine {

namespace {
constexpr int kPiece = 8;                   // cells: of a border that is open all along, one place in each so many is enough
constexpr std::size_t kMostKnown = 256;     // beginnings; who starts a way in it stands anywhere
constexpr std::size_t kMeasureCosts = 32;   // measuring from one place takes about as long as finding the steps of so many
constexpr std::size_t kDearest = 256;       // metres: no step costs more, because it has to fit into 16 bits
constexpr std::uint32_t kNever = UINT32_MAX;
constexpr std::uint32_t kHeightMask = (1U << 21) - 1;

// The four straight directions, by the step in x and z. A step over a corner is never needed to leave a cube: where one can go across, one can go round.
std::optional<std::uint8_t> direction_of(int x, int z) {
    if ((x == 0) == (z == 0)) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(z == 0 ? (x > 0 ? 1 : 0) : (z > 0 ? 3 : 2));
}
int along(const Standing& at, std::uint8_t direction) { return direction < 2 ? at.z : at.x; }

}  // namespace

std::uint32_t FarCube::packed(const Standing& at) const {
    const auto height = static_cast<std::uint32_t>(at.feet - (place_.y << (kGrainBits + kBits)));
    return static_cast<std::uint32_t>(at.x & (kEdge - 1)) << 26 | static_cast<std::uint32_t>(at.z & (kEdge - 1)) << 21 | (height & kHeightMask);
}

std::uint16_t FarCube::find(const Standing& at) const {
    if (columns_.empty()) {
        return kNone;
    }
    const std::uint32_t wanted = packed(at);
    std::uint16_t place = columns_[column_of(wanted)];
    while (place != kNone && places_[place] != wanted) {
        place = below_[place];
    }
    return place;
}

std::uint16_t FarCube::find_or_add(const Standing& at) {
    const std::uint16_t found = find(at);
    if (found != kNone || places_.size() == kNone) {
        return found;
    }
    const std::uint32_t place = packed(at);
    std::uint16_t& first = columns_[column_of(place)];
    places_.push_back(place), below_.push_back(first);
    return first = static_cast<std::uint16_t>(places_.size() - 1);
}

void FarCube::explore(CellSteps& steps, std::uint16_t from) {
    const std::uint32_t place = places_[from];
    const Standing at{place_.x * kEdge + static_cast<std::int32_t>(place >> 26), place_.z * kEdge + static_cast<std::int32_t>(place >> 21 & (kEdge - 1)),
                      place_.y * (1 << (kGrainBits + kBits)) + static_cast<std::int32_t>(place & kHeightMask)};
    std::array<Link, 8>& links = links_.emplace_back();
    std::size_t count = 0;
    for (const CellSteps::Step& step : steps.from(at)) {
        // At least a metre each, which measure() relies on.
        const auto costs = static_cast<std::uint16_t>(std::clamp(std::lround(step.costs * static_cast<float>(kMetre)), long{kMetre}, long{UINT16_MAX}));
        if (of(step.to) == place_) {
            if (const std::uint16_t to = find_or_add(step.to); to != kNone) {
                links[count++] = {to, costs};
            }
        } else if (const auto direction = direction_of(step.to.x - at.x, step.to.z - at.z)) {
            crossings_.push_back({from, costs, *direction, step.to});
        }
    }
}

// Where the border can be crossed side by side, and one gets from each of these steps to the next on both of its sides, all of them lead to the same. So
// one stands for its neighbours, and no way is lost.
void FarCube::choose_exits(CellSteps& steps) {
    exits_.clear();
    const auto before = [](const Exit& a, const Exit& b) { return a.from != b.from ? a.from < b.from : a.direction < b.direction; };
    std::ranges::sort(crossings_, before);
    const auto linked = [&](std::uint16_t a, std::uint16_t b) { return std::ranges::any_of(links_[a], [&](const Link& link) { return link.to == b; }); };
    const auto leads = [&](const Standing& a, const Standing& b) { return std::ranges::any_of(steps.from(a), [&](const CellSteps::Step& step) { return step.to == b; }); };

    std::vector<std::uint16_t> next(crossings_.size(), kNone);
    std::vector<bool> first(crossings_.size(), true);
    for (std::size_t i = 0; i < crossings_.size(); ++i) {
        const Exit& one = crossings_[i];
        for (const Link& link : links_[one.from]) {
            if (link.to == kNone) {
                break;
            }
            const auto other = std::ranges::lower_bound(crossings_, Exit{link.to, 0, one.direction, {}}, before);
            if (other == crossings_.end() || other->from != link.to || other->direction != one.direction || of(other->to) != of(one.to)) {
                continue;
            }
            const bool beside = along(other->to, one.direction) == along(one.to, one.direction) + 1 && (one.direction < 2 ? other->to.x == one.to.x : other->to.z == one.to.z);
            const auto j = static_cast<std::size_t>(other - crossings_.begin());
            if (beside && first[j] && linked(other->from, one.from) && leads(one.to, other->to) && leads(other->to, one.to)) {
                next[i] = static_cast<std::uint16_t>(j), first[j] = false;
                break;
            }
        }
    }
    std::vector<std::size_t> piece;
    const auto end_piece = [&] {
        if (!piece.empty()) {
            exits_.push_back(crossings_[piece[piece.size() / 2]]);
            piece.clear();
        }
    };
    for (std::size_t i = 0; i < crossings_.size(); ++i) {
        if (!first[i]) {
            continue;
        }
        for (std::size_t at = i; at != kNone; at = next[at]) {
            if ((along(crossings_[at].to, crossings_[at].direction) & (kPiece - 1)) == 0) {
                end_piece();
            }
            piece.push_back(at);
        }
        end_piece();
    }
}

// From one place to all others. Each step costs a metre or more, so whatever is in the bucket of this metre cannot become nearer through another place in
// it: a list for each metre does what a heap does elsewhere, and nothing is ever sorted.
void FarCube::measure(std::uint16_t from, Desk& desk) const {
    desk.far.assign(places_.size(), kNever);
    desk.far[from] = 0;
    std::size_t waiting = 1;
    for (std::size_t metre = 0; waiting > 0; ++metre) {
        if (desk.buckets.size() <= metre + kDearest) {
            desk.buckets.resize(metre + 2 * kDearest);
        }
        if (metre == 0) {
            desk.buckets[0].assign(1, from);
        }
        waiting -= desk.buckets[metre].size();
        for (const std::uint16_t place : desk.buckets[metre]) {
            const std::uint32_t so_far = desk.far[place];
            if (so_far / kMetre != metre) {
                continue;  // it was found nearer since
            }
            for (const Link& link : links_[place]) {
                if (link.to == kNone) {
                    break;
                }
                const std::uint32_t costs = so_far + link.costs;
                if (costs < desk.far[link.to]) {
                    desk.far[link.to] = costs;
                    desk.buckets[costs / kMetre].push_back(link.to);
                    ++waiting;
                }
            }
        }
        desk.buckets[metre].clear();
    }
}

std::size_t FarCube::learn(Ground& ground, const Legs& legs, const Standing& from, std::size_t places, Desk& desk) {
    CellSteps steps(ground, legs);
    if (columns_.empty()) {
        columns_.assign(std::size_t{kEdge} * kEdge, kNone);
        for (const Standing& begin : begins_) {
            find_or_add(begin);
        }
    }
    std::size_t looked_at = 0;
    while (true) {
        for (; explored_ < places_.size() && looked_at < places; ++explored_, ++looked_at) {
            explore(steps, static_cast<std::uint16_t>(explored_));
        }
        if (explored_ < places_.size()) {
            return std::max<std::size_t>(looked_at, 1);
        }
        if (find(from) != kNone) {
            break;
        }
        begins_.push_back(from);  // nobody got there from where it was entered before
        done_ = false;
        known_.clear(), edges_.clear();
        if (find_or_add(from) == kNone) {
            throw std::length_error("more places to stand in a cube than can be counted");
        }
    }
    if (!done_) {
        choose_exits(steps);
        done_ = true;
    }
    if (known_.contains(from)) {
        return looked_at;
    }
    if (known_.size() == kMostKnown) {
        known_.clear(), edges_.clear();
    }
    measure(find(from), desk);
    Part part{static_cast<std::uint32_t>(edges_.size()), 0};
    for (const Exit& exit : exits_) {
        if (desk.far[exit.from] != kNever) {
            edges_.push_back({exit.to, static_cast<float>(desk.far[exit.from] + exit.costs) / static_cast<float>(kMetre)});
            ++part.count;
        }
    }
    known_.emplace(from, part);
    return looked_at + kMeasureCosts;
}

std::optional<std::span<const FarCube::Edge>> FarCube::edges(const Standing& from) const {
    const auto found = known_.find(from);
    if (found == known_.end()) {
        return std::nullopt;
    }
    return std::span(edges_).subspan(found->second.first, found->second.count);
}

std::optional<float> FarCube::between(const Standing& from, const Standing& to, Desk& desk) const {
    const std::uint16_t begin = find(from), end = find(to);
    if (begin == kNone || end == kNone) {
        return std::nullopt;
    }
    measure(begin, desk);
    return desk.far[end] == kNever ? std::nullopt : std::optional(static_cast<float>(desk.far[end]) / static_cast<float>(kMetre));
}

void FarCube::forget_steps() {
    places_ = {}, below_ = {}, links_ = {}, columns_ = {}, crossings_ = {};
    explored_ = 0;
    done_ = false;
}

std::size_t FarCube::bytes() const {
    const auto of = [](const auto& list) { return list.capacity() * sizeof(list[0]); };
    return sizeof(*this) + of(begins_) + of(edges_) + of(exits_) + of(places_) + of(below_) + of(links_) + of(columns_) + of(crossings_) + known_.size() * (sizeof(Standing) + sizeof(Part) + 2 * sizeof(void*));
}

}  // namespace engine
