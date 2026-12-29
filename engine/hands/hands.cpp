#include "engine/hands/hands.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

namespace engine {

namespace {

bool stands_in(const SolidTable& solids, const Change& change, const Span3& body) {
    if (!solids.stops(change.after)) {
        return false;
    }
    const Spot corner{Grains{change.cell.x} * kGrains, Grains{change.cell.y} * kGrains, Grains{change.cell.z} * kGrains};
    return std::ranges::any_of(solids.boxes(change.after), [&](const SolidBox& box) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (corner[axis] + box.low[axis] >= body.high[axis] || corner[axis] + box.high[axis] <= body.low[axis]) {
                return false;
            }
        }
        return true;
    });
}

// Puts what is in the hand where it goes, in the form that fits there. Nothing in `deed` if it cannot go there.
void place(Ground& ground, const HandTable& table, const Seen& seen, CellId held, float yaw, const Body& own, std::span<const Body> others, Deed& deed) {
    const HandKind& kind = table.kind(held);
    const Int3 at = table.kind(seen.id).gives_way ? seen.cell : seen.cell + step_of(seen.side);
    const double height = seen.at.y - std::floor(seen.at.y);
    const auto quarters = static_cast<int>(std::lround(static_cast<double>(yaw) / (std::numbers::pi / 2)));
    const Placing placing{seen.side, static_cast<std::size_t>(quarters & 3), seen.side == Side::down || (seen.side != Side::up && height > 0.5)};
    const CellId id = kind.forms == HandKind::kNone ? held : table.forms[kind.forms][index_of(placing)];
    const CellId there = ground.cells.at(at);
    if (id >= table.kinds.size() || !table.kind(there).gives_way) {
        return;
    }
    const HandKind& placed = table.kind(id);
    if (placed.rests && !ground.solids->stops(ground.cells.at(at + step_of(placed.rests_on)))) {
        return;
    }
    Deed wanted{{.cell = at, .after = id, .before = there}};
    if (placed.other != Int3{}) {
        const CellId beside = ground.cells.at(at + placed.other);
        if (!table.kind(beside).gives_way) {
            return;
        }
        wanted.push_back({.cell = at + placed.other, .after = placed.other_id, .before = beside});
    }
    const auto in_the_way = [&](const Body& body) {
        const Span3 box = body.box();
        return std::ranges::any_of(wanted, [&](const Change& change) { return stands_in(*ground.solids, change, box); });
    };
    if (!in_the_way(own) && std::ranges::none_of(others, in_the_way)) {
        deed = std::move(wanted);
    }
}

void pick(const HandTable& table, Hands& hands, CellId id) {
    const CellId held = table.kind(id).held;
    if (held == kUnknown) {
        return;
    }
    if (const auto found = std::ranges::find(hands.row, held); found != hands.row.end()) {
        hands.slot = static_cast<std::size_t>(found - hands.row.begin());
    } else {
        hands.row[hands.slot] = held;
    }
}

}  // namespace

HandNumbers numbers_of(const Hands& hands) {
    HandNumbers out{};
    std::ranges::copy(hands.row, out.begin());
    const std::array<std::uint32_t, 7> rest{static_cast<std::uint32_t>(hands.slot), std::bit_cast<std::uint32_t>(hands.struck), static_cast<std::uint32_t>(hands.striking.x),
                                            static_cast<std::uint32_t>(hands.striking.y), static_cast<std::uint32_t>(hands.striking.z), std::bit_cast<std::uint32_t>(hands.wait),
                                            (hands.used ? 1U : 0U) | (hands.picked ? 2U : 0U)};
    std::ranges::copy(rest, out.begin() + kRow);
    return out;
}

Outline outline_of(const SolidTable& solids, const Seen& seen) {
    std::array<std::int32_t, 3> low{}, high{};
    low.fill(static_cast<std::int32_t>(kGrains));
    for (const SolidBox& box : solids.boxes(seen.id)) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], box.low[axis]);
            high[axis] = std::max(high[axis], box.high[axis]);
        }
    }
    const auto corner = [&](const std::array<std::int32_t, 3>& in) {
        constexpr auto kOne = static_cast<double>(kGrains);
        return Place{seen.cell.x + in[0] / kOne, seen.cell.y + in[1] / kOne, seen.cell.z + in[2] / kOne};
    };
    return {corner(low), corner(high)};
}

void step_hands(Ground& ground, const HandTable& table, Hands& hands, const Walker& walker, std::span<const Body> others, const Wishes& wishes, const Reach& reach,
                float seconds, Deed& deed) {
    deed.clear();
    constexpr int kSlots = static_cast<int>(kRow);
    if (wishes.slot >= 0 && wishes.slot < kSlots) {
        hands.slot = static_cast<std::size_t>(wishes.slot);
    }
    hands.slot = static_cast<std::size_t>((static_cast<int>(hands.slot) + wishes.scroll % kSlots + kSlots) % kSlots);

    const Eye eye = walker.eye();
    hands.seen = look_along(ground, eye.at, eye.forward(), reach.far);
    if (hands.seen && hands.seen->id == kUnknown) {
        hands.seen.reset();  // the edge of the loaded land is nothing that one could touch
    }
    const bool new_use = wishes.use && !hands.used, new_pick = wishes.pick && !hands.picked;
    hands.used = wishes.use;
    hands.picked = wishes.pick;
    hands.wait = wishes.use ? std::max(hands.wait - seconds, 0.0F) : 0;

    const bool strikes = wishes.strike && hands.seen && !table.kind(hands.seen->id).stays;
    if (!strikes || hands.striking != hands.seen->cell) {
        hands.struck = 0;
    }
    if (!hands.seen) {
        return;
    }
    if (new_pick) {
        pick(table, hands, hands.seen->id);
    }
    if (strikes) {
        hands.striking = hands.seen->cell;
        const float part = seconds / reach.strike;
        hands.struck += part;
        if (hands.struck > 1 - part / 2) {  // at the nearest step, whatever the fractions add up to
            hands.struck = 0;
            deed.push_back({.cell = hands.seen->cell, .after = kEmpty, .before = hands.seen->id});
        }
        return;  // one hand at a time
    }
    if (const CellId used = table.kind(hands.seen->id).used; new_use && !walker.crouching && used != kUnknown) {
        deed.push_back({.cell = hands.seen->cell, .after = used, .before = hands.seen->id});
        hands.wait = 1e9F;  // one click opens; held on, the button neither shuts it again nor builds
        return;
    }
    if (wishes.use && hands.wait < seconds / 2 && hands.row[hands.slot] != kUnknown) {
        place(ground, table, *hands.seen, hands.row[hands.slot], walker.yaw, walker.body, others, deed);
        hands.wait = reach.place_again;
    }
}

}  // namespace engine
