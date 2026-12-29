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

bool fills_its_cell(const SolidTable& solids, CellId id) {
    constexpr auto kEdge = static_cast<std::int32_t>(kGrains);
    return id != kUnknown && solids.stops(id) && std::ranges::any_of(solids.boxes(id), [](const SolidBox& box) {
        return box.low == std::array<std::int32_t, 3>{} && box.high == std::array{kEdge, kEdge, kEdge};
    });
}

struct Neighbour {
    Int3 at;
    CellId id = kUnknown;
};

// The door at a place if `door` could be its other wing: it looks the same way and has no partner yet.
std::optional<Neighbour> lone_door(Ground& ground, const HandTable& table, Int3 at, const HandKind& door) {
    const auto is_like = [&](const HandKind& other) { return other.rehung != kUnknown && other.quarter == door.quarter && other.other == door.other; };
    const CellId id = ground.cells.at(at);
    const HandKind& there = table.kind(id);
    if (!is_like(there)) {
        return std::nullopt;
    }
    const HandKind& partner = table.kind(ground.cells.at(at + step_of(kQuarters[(door.quarter + (there.hangs_right ? 3U : 1U)) % 4])));
    return is_like(partner) && partner.hangs_right != there.hangs_right ? std::nullopt : std::optional(Neighbour{at, id});
}

// A door hangs so that two beside each other open away from one another; else where a wall can hold it; else where one aims.
// `turned` is the neighbour that has to hang on its other side for that.
CellId hang(Ground& ground, const HandTable& table, Int3 at, CellId id, Place aim, std::optional<Neighbour>& turned) {
    const HandKind& door = table.kind(id);
    const Int3 to_right = step_of(kQuarters[(door.quarter + 1U) % 4]), right = at + to_right, left = at - to_right;
    bool on_right = false;
    if (const auto beside = lone_door(ground, table, left, door)) {
        on_right = true;
        turned = table.kind(beside->id).hangs_right ? beside : std::nullopt;
    } else if (const auto other = lone_door(ground, table, right, door)) {
        turned = table.kind(other->id).hangs_right ? std::nullopt : other;
    } else {
        const auto walls = [&](Int3 cell) { return (fills_its_cell(*ground.solids, ground.cells.at(cell)) ? 1 : 0) + (fills_its_cell(*ground.solids, ground.cells.at(cell + door.other)) ? 1 : 0); };
        const int more = walls(right) - walls(left);
        const double beyond_middle = (aim.x - at.x - 0.5) * to_right.x + (aim.z - at.z - 0.5) * to_right.z;
        on_right = more != 0 ? more > 0 : beyond_middle > 0;
    }
    return on_right == door.hangs_right ? id : door.rehung;
}

// Puts what is in the hand where it goes, in the form that fits there. Nothing in `deed` if it cannot go there.
void place(Ground& ground, const HandTable& table, const Seen& seen, CellId held, float yaw, const Body& own, std::span<const Body> others, Deed& deed) {
    const HandKind& kind = table.kind(held);
    const auto can_double = [&](CellId there) { return table.kind(there).doubled != kUnknown && table.kind(there).held == held; };
    const bool into_seen = table.kind(seen.id).gives_way || (can_double(seen.id) && seen.side == table.kind(seen.id).open_side);
    const Int3 at = into_seen ? seen.cell : seen.cell + step_of(seen.side);
    const double height = seen.at.y - std::floor(seen.at.y);
    const auto quarters = static_cast<int>(std::lround(static_cast<double>(yaw) / (std::numbers::pi / 2)));
    const Placing placing{seen.side, static_cast<std::size_t>(quarters & 3), seen.side == Side::down || (seen.side != Side::up && height > 0.5)};
    const CellId there = ground.cells.at(at);
    CellId id = kind.forms == HandKind::kNone ? held : table.forms[kind.forms][index_of(placing)];
    if (can_double(there)) {
        id = table.kind(there).doubled;
    } else if (id >= table.kinds.size() || !table.kind(there).gives_way) {
        return;
    }
    std::optional<Neighbour> turned;
    if (table.kind(id).rehung != kUnknown) {
        id = hang(ground, table, at, id, seen.at, turned);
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
    if (turned) {
        const HandKind& old = table.kind(turned->id);
        wanted.push_back({.cell = turned->at, .after = old.rehung, .before = turned->id});
        if (ground.cells.at(turned->at + old.other) == old.other_id) {
            wanted.push_back({.cell = turned->at + old.other, .after = table.kind(old.rehung).other_id, .before = old.other_id});
        }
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
