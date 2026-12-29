#include "engine/physics/bodies.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace engine {

namespace {

constexpr Grains kLongestPiece = kGrains / 2;  // of a move; short pieces keep a slanting way close to a straight line
constexpr Grains kNearWayOut = 3 * kGrains;    // a body in a wall is let out to any side within this,
constexpr Grains kFarWayOut = 256 * kGrains;   // and otherwise only upwards, up to the open sky

constexpr Grains kLittleWay = kGrains / 6;     // some steps of someone who walks

constexpr std::size_t at(int axis) { return static_cast<std::size_t>(axis); }
constexpr int cell_of(Grains place) { return static_cast<int>(place >> kGrainBits); }       // of a lower edge
constexpr int last_cell_of(Grains place) { return static_cast<int>((place - 1) >> kGrainBits); }  // of an upper one
constexpr Grains corner_of(int cell) { return Grains{cell} << kGrainBits; }

// Calls visit(low, high) for each solid box in one cell.
template <typename Visit>
void each_solid(Ground& ground, Int3 cell, Visit visit) {
    const CellId id = ground.at(cell);
    if (!ground.solids->stops(id)) {
        return;
    }
    const Spot corner{corner_of(cell.x), corner_of(cell.y), corner_of(cell.z)};
    for (const SolidBox& box : ground.solids->boxes(id)) {
        visit(Spot{corner[0] + box.low[0], corner[1] + box.low[1], corner[2] + box.low[2]},
              Spot{corner[0] + box.high[0], corner[1] + box.high[1], corner[2] + box.high[2]});
    }
}

// Calls visit(low, high) for each solid box that shares space with `box`. Touching is not sharing.
template <typename Visit>
void each_overlap(Ground& ground, const Span3& box, Visit visit) {
    for (int y = cell_of(box.low[1]); y <= last_cell_of(box.high[1]); ++y) {
        for (int z = cell_of(box.low[2]); z <= last_cell_of(box.high[2]); ++z) {
            for (int x = cell_of(box.low[0]); x <= last_cell_of(box.high[0]); ++x) {
                each_solid(ground, {x, y, z}, [&](const Spot& low, const Spot& high) {
                    bool shares = true;
                    for (std::size_t i = 0; i < 3; ++i) {
                        shares = shares && low[i] < box.high[i] && high[i] > box.low[i];
                    }
                    if (shares) {
                        visit(low, high);
                    }
                });
            }
        }
    }
}

struct WayOut {
    int axis = 1;
    Grains distance = 0;
};

// The shortest straight way to a free place. Upwards wins if two are equally short: nobody should sink into a cellar.
std::optional<WayOut> way_out(Ground& ground, const Span3& box) {
    std::optional<WayOut> best;
    const auto attempt = [&](int axis, int sign, Grains most) {
        Span3 moved = box;
        Grains gone = 0;
        while (gone < most) {
            // Each box in the way has to be passed whole, so the furthest edge is the least that is needed.
            Grains needed = 0;
            each_overlap(ground, moved, [&](const Spot& low, const Spot& high) {
                needed = std::max(needed, sign > 0 ? high[at(axis)] - moved.low[at(axis)] : moved.high[at(axis)] - low[at(axis)]);
            });
            if (needed == 0) {
                best = WayOut{axis, sign * gone};
                return;
            }
            gone += needed;
            moved.shift(axis, sign * needed);
        }
    };
    const auto shortest = [&] { return best ? std::abs(best->distance) : kNearWayOut; };
    attempt(1, 1, kNearWayOut);
    for (const int axis : {0, 2, 1}) {
        attempt(axis, -1, shortest());
        if (axis != 1) {
            attempt(axis, 1, shortest());
        }
    }
    if (!best) {
        attempt(1, 1, kFarWayOut);
    }
    return best;
}

bool touches_unknown(Ground& ground, const Span3& box) {
    for (int y = cell_of(box.low[1]); y <= last_cell_of(box.high[1]); ++y) {
        for (int z = cell_of(box.low[2]); z <= last_cell_of(box.high[2]); ++z) {
            for (int x = cell_of(box.low[0]); x <= last_cell_of(box.high[0]); ++x) {
                if (ground.at({x, y, z}) == kUnknown) {
                    return true;
                }
            }
        }
    }
    return false;
}

// As sweep(), but no further than the room of this step.
Grains sweep_in_room(Ground& ground, const Span3& box, int axis, Grains distance) {
    const Grains gone = sweep(ground, box, axis, distance);
    if (!ground.room) {
        return gone;
    }
    return gone > 0 ? std::clamp<Grains>(ground.room->high[at(axis)] - box.high[at(axis)], 0, gone) : std::clamp<Grains>(ground.room->low[at(axis)] - box.low[at(axis)], gone, 0);
}

// Whether the two share any of the plane, seen from above.
bool lies_over(const Span3& box, const Span3& floor) {
    return box.low[0] < floor.high[0] && box.high[0] > floor.low[0] && box.low[2] < floor.high[2] && box.high[2] > floor.low[2];
}

bool knows_around(const Ground& ground, const Body& body) { return body.around.revision == ground.cells.revision() && body.around.open.holds(body.box()); }

// Nothing solid, no water and no ladder in all of the cells that this box touches, and nothing solid in the box itself.
bool is_open(Ground& ground, const Span3& box) {
    for (int y = cell_of(box.low[1]); y <= last_cell_of(box.high[1]); ++y) {
        for (int z = cell_of(box.low[2]); z <= last_cell_of(box.high[2]); ++z) {
            for (int x = cell_of(box.low[0]); x <= last_cell_of(box.high[0]); ++x) {
                if (const Feel feel = ground.solids->feel(ground.at({x, y, z})); feel == Feel::liquid || feel == Feel::climbable) {
                    return false;
                }
            }
        }
    }
    return is_free(ground, box);
}

// All of the cells that it stands in, from its soles up, or if something is in them at least a little way round it. And what it
// stands on. If it stands right at a wall it knows nothing, and every way has to be looked at by itself.
void look_around(Ground& ground, Body& body) {
    body.around.revision = 0;
    if (!body.on_ground) {
        return;  // it will be somewhere else at once
    }
    const Span3 box = body.box();
    Span3 open = box, cells = box;
    for (const std::size_t axis : {std::size_t{0}, std::size_t{2}}) {
        cells.low[axis] = corner_of(cell_of(box.low[axis]));
        cells.high[axis] = corner_of(last_cell_of(box.high[axis]) + 1);
        open.low[axis] = std::max(cells.low[axis], box.low[axis] - kLittleWay);
        open.high[axis] = std::min(cells.high[axis], box.high[axis] + kLittleWay);
    }
    if (is_open(ground, cells)) {
        open = cells;
    } else if (!is_open(ground, open)) {
        return;
    }
    // The largest piece of floor under it: over that it can go on the longest.
    Grains most = 0;
    Span3 under = box;
    under.high[1] = box.low[1];
    under.low[1] = box.low[1] - 1;
    each_overlap(ground, under, [&](const Spot& low, const Spot& high) {
        const auto shared = [&](std::size_t axis) { return std::min(high[axis], box.high[axis]) - std::max(low[axis], box.low[axis]); };
        if (high[1] == box.low[1] && shared(0) * shared(2) > most) {
            most = shared(0) * shared(2);
            body.around.floor = {low, high};
        }
    });
    if (most > 0) {
        body.around.open = open;
        body.around.revision = ground.cells.revision();
    }
}

// A body on its way through one step.
class Move {
public:
    // `around`: what is known about the cells round the body, or nullptr.
    Move(Ground& ground, const Body& body, const Around* around)
        : on_ground(body.on_ground && body.velocity.y <= 0), ground_(ground), box_(body.box()), step_(body.step), keeps_to_edges_(body.keeps_to_edges), around_(around) {}

    void go(const Spot& way) {
        const Grains longest = std::max({std::abs(way[0]), std::abs(way[1]), std::abs(way[2])});
        const Grains pieces = std::max<Grains>(1, (longest + kLongestPiece - 1) / kLongestPiece);
        const auto part = [&](std::size_t i, Grains piece) { return way[i] * (piece + 1) / pieces - way[i] * piece / pieces; };
        for (Grains piece = 0; piece < pieces; ++piece) {
            if (!on_ground) {
                fall(part(1, piece));
            }
            along(part(0, piece), part(2, piece));
        }
    }

    const Span3& box() const { return box_; }

    bool on_ground;
    bool hit_head = false, landed = false;
    std::array<bool, 3> blocked{};
    Grains stepped = 0;

private:
    void fall(Grains distance) {
        const Grains gone = sweep_in_room(ground_, box_, 1, distance);
        box_.shift(1, gone);
        if (gone != distance) {
            (distance < 0 ? landed : hit_head) = true;
            on_ground = distance < 0;
        }
    }

    // The longer way first: along a wall that is the way that is free.
    Span3 slide(Span3 box, Grains x, Grains z) {
        if (around_ != nullptr) {
            Span3 there = box;
            there.shift(0, x);
            there.shift(2, z);
            if (around_->open.holds(box) && around_->open.holds(there) && (!ground_.room || ground_.room->holds(there))) {
                return there;  // most steps: nothing is near
            }
        }
        const int first = std::abs(x) >= std::abs(z) ? 0 : 2;
        for (const int axis : {first, 2 - first}) {
            box.shift(axis, sweep_in_room(ground_, box, axis, axis == 0 ? x : z));
        }
        return box;
    }

    // Sideways from here, up an edge if that brings it further.
    Span3 walk(const Span3& from, Grains x, Grains z) {
        const Span3 flat = slide(from, x, z);
        const auto gone = [&](const Span3& to) {
            const Grains dx = to.low[0] - from.low[0], dz = to.low[2] - from.low[2];
            return dx * dx + dz * dz;
        };
        if (step_ == 0 || !on_ground || gone(flat) == x * x + z * z) {
            return flat;
        }
        // No higher than the edges in the way: under a low roof there may be room for that, but not for a whole step.
        Span3 reached = from;
        for (const auto& [axis, way] : {std::pair{std::size_t{0}, x}, std::pair{std::size_t{2}, z}}) {
            (way < 0 ? reached.low : reached.high)[axis] += way;
        }
        Grains rise = 0;
        each_overlap(ground_, reached, [&](const Spot&, const Spot& top) {
            if (const Grains edge = top[1] - from.low[1]; edge <= step_) {
                rise = std::max(rise, edge);
            }
        });
        if (rise == 0) {
            return flat;
        }
        Span3 high = from;
        const Grains up = sweep_in_room(ground_, high, 1, rise);
        high.shift(1, up);
        high = slide(high, x, z);
        if (gone(high) <= gone(flat)) {
            return flat;
        }
        high.shift(1, sweep_in_room(ground_, high, 1, -up));
        return high;
    }

    // How far down the ground is, or nothing if it is further than a step.
    std::optional<Grains> ground_under(const Span3& box) {
        if (around_ != nullptr && box.low[1] == around_->floor.high[1] && lies_over(box, around_->floor)) {
            return 0;
        }
        const Grains reach = std::max<Grains>(step_, 1);
        const Grains gone = sweep_in_room(ground_, box, 1, -reach - 1);  // a grain more, to tell an edge just that deep from none
        return gone < -reach ? std::nullopt : std::optional(gone);
    }

    // The longest part of a way along one axis that still has ground under it.
    Span3 walk_to_edge(const Span3& from, int axis, Grains way) {
        const auto after = [&](Grains part) { return walk(from, axis == 0 ? part : 0, axis == 0 ? 0 : part); };
        if (const Span3 all = after(way); ground_under(all)) {
            return all;
        }
        Grains good = 0, bad = way;
        while (std::abs(bad - good) > 1) {
            const Grains middle = (good + bad) / 2;
            (ground_under(after(middle)) ? good : bad) = middle;
        }
        return after(good);
    }

    void along(Grains x, Grains z) {
        const Span3 before = box_;
        if (x != 0 || z != 0) {
            Span3 to = walk(box_, x, z);
            if (keeps_to_edges_ && on_ground && !ground_under(to)) {
                to = walk_to_edge(walk_to_edge(box_, 0, x), 2, z);
            }
            blocked[0] = blocked[0] || to.low[0] - before.low[0] != x;
            blocked[2] = blocked[2] || to.low[2] - before.low[2] != z;
            box_ = to;
        }
        if (on_ground) {
            // Down a stair it keeps to the steps instead of dropping from one to the next.
            if (const auto down = ground_under(box_)) {
                box_.shift(1, *down);
            } else {
                on_ground = false;
            }
            stepped += box_.low[1] - before.low[1];
        }
    }

    Ground& ground_;
    Span3 box_;
    Grains step_;
    bool keeps_to_edges_;
    const Around* around_;
};

float limited(float speed, float most) {
    return speed >= -most && speed <= most ? speed : speed > most ? most : speed < -most ? -most : 0;  // 0 for what is no number
}

}  // namespace

Spot spot_of(Place place) {
    const auto grains = [](double metres) { return static_cast<Grains>(std::llround(metres * static_cast<double>(kGrains))); };
    return {grains(place.x), grains(place.y), grains(place.z)};
}

Place place_of(const Spot& spot) {
    const auto metres = [](Grains grains) { return static_cast<double>(grains) / static_cast<double>(kGrains); };
    return {metres(spot[0]), metres(spot[1]), metres(spot[2])};
}

bool is_free(Ground& ground, const Span3& box) {
    bool free = true;
    each_overlap(ground, box, [&](const Spot&, const Spot&) { free = false; });
    return free;
}

void touched_by(Ground& ground, const Span3& box, std::vector<Span3>& out) {
    out.clear();
    for (std::size_t axis = 0; axis < 3; ++axis) {
        Span3 wider = box;  // by one grain to both sides
        --wider.low[axis];
        ++wider.high[axis];
        each_overlap(ground, wider, [&](const Spot& low, const Spot& high) {
            if (high[axis] <= box.low[axis] || low[axis] >= box.high[axis]) {
                out.push_back({low, high});
            }
        });
    }
}

Grains sweep(Ground& ground, const Span3& box, int axis, Grains distance) {
    if (distance == 0) {
        return 0;
    }
    const std::size_t a = at(axis), b = (a + 1) % 3, c = (a + 2) % 3;
    const bool forward = distance > 0;
    const int first = forward ? cell_of(box.high[a]) : last_cell_of(box.low[a]);
    const int last = forward ? last_cell_of(box.high[a] + distance) : cell_of(box.low[a] + distance);
    const int b0 = cell_of(box.low[b]), b1 = last_cell_of(box.high[b]), c0 = cell_of(box.low[c]), c1 = last_cell_of(box.high[c]);
    Grains gone = distance;
    for (int i = first; forward ? i <= last : i >= last; i += forward ? 1 : -1) {
        for (int j = b0; j <= b1; ++j) {
            for (int k = c0; k <= c1; ++k) {
                std::array<int, 3> cell{};
                cell[a] = i;
                cell[b] = j;
                cell[c] = k;
                each_solid(ground, {cell[0], cell[1], cell[2]}, [&](const Spot& low, const Spot& high) {
                    if (low[b] >= box.high[b] || high[b] <= box.low[b] || low[c] >= box.high[c] || high[c] <= box.low[c]) {
                        return;
                    }
                    if (forward && low[a] >= box.high[a]) {
                        gone = std::min(gone, low[a] - box.high[a]);
                    } else if (!forward && high[a] <= box.low[a]) {
                        gone = std::max(gone, high[a] - box.low[a]);
                    }
                });
            }
        }
        if (gone != distance) {
            break;  // whatever lies in the cells behind is further away
        }
    }
    return gone;
}

Surroundings look_round(Ground& ground, const Body& body) {
    if (knows_around(ground, body)) {
        return {};
    }
    Surroundings around;
    const Int3 feet{cell_of(body.at[0]), cell_of(body.at[1]), cell_of(body.at[2])};
    const Grains top = body.at[1] + body.height;
    Grains wet = 0;
    for (Int3 cell = feet; cell.y <= last_cell_of(top); ++cell.y) {
        const CellId id = ground.at(cell);
        const Feel feel = ground.solids->feel(id);
        if (feel == Feel::liquid) {
            const bool more_above = ground.solids->feel(ground.at(cell + Int3{0, 1, 0})) == Feel::liquid;
            const Grains surface = corner_of(cell.y) + (more_above ? kGrains : Grains{ground.solids->liquid_top(id)});
            wet += std::max<Grains>(0, std::min(surface, top) - std::max(corner_of(cell.y), body.at[1]));
        }
        around.at_ladder = around.at_ladder || (feel == Feel::climbable && cell.y == feet.y);
    }
    around.under_water = static_cast<float>(wet) / static_cast<float>(body.height);
    return around;
}

void step_body(Ground& ground, Body& body, const Surroundings& around, const Nature& nature, float seconds) {
    body.stepped = 0;
    body.blocked = false;
    body.in_a_wall = false;
    if (!knows_around(ground, body)) {
        look_around(ground, body);
    }
    const bool open = body.around.revision != 0;
    if (const Span3 box = body.box(); !open && !is_free(ground, box)) {
        body.velocity = {};
        body.on_ground = false;
        body.in_a_wall = true;
        // Where land is not loaded yet, one waits for it. A way out might lead anywhere.
        if (!touches_unknown(ground, box)) {
            if (const auto out = way_out(ground, box)) {
                const Grains most = grains_of(static_cast<double>(nature.way_out * seconds));
                Span3 moved = box;
                moved.shift(out->axis, std::clamp(out->distance, -most, most));
                if (!ground.room || ground.room->holds(moved)) {
                    body.at[at(out->axis)] += moved.low[at(out->axis)] - box.low[at(out->axis)];
                }
            }
        }
        return;
    }
    Vec3& v = body.velocity;
    const float wet = around.under_water;
    v.y -= nature.gravity * body.weight * (1 - wet / nature.floats_at) * seconds;
    if (wet > 0) {
        const float kept = std::exp(-nature.water_drag * wet * seconds);
        v.y *= kept;
        if (!body.steered) {
            v.x *= kept;
            v.z *= kept;
        }
    }
    if (body.on_ground && !body.steered) {
        const float kept = std::exp(-nature.ground_drag * seconds);
        v.x *= kept;
        v.z *= kept;
    }
    v = {limited(v.x, nature.fastest), std::max(limited(v.y, nature.fastest), body.weight > 0 ? -std::max(nature.fastest_fall, 0.0F) : -nature.fastest), limited(v.z, nature.fastest)};

    const auto way = [&](float speed) { return static_cast<Grains>(std::llround(static_cast<double>(speed) * static_cast<double>(seconds) * static_cast<double>(kGrains))); };
    Move move(ground, body, open ? &body.around : nullptr);
    move.go({way(v.x), way(v.y), way(v.z)});
    body.at = {move.box().low[0] + body.half_width, move.box().low[1], move.box().low[2] + body.half_width};
    body.on_ground = move.on_ground;
    body.blocked = move.blocked[0] || move.blocked[2];
    body.stepped = static_cast<std::int32_t>(move.stepped);
    v.x = move.blocked[0] ? 0 : v.x;
    v.z = move.blocked[2] ? 0 : v.z;
    v.y = move.on_ground || move.landed || move.hit_head ? 0 : v.y;
}

void step_bodies(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::span<Body> bodies, const Nature& nature, float seconds) {
    jobs.for_each((bodies.size() + kBodiesInAJob - 1) / kBodiesInAJob, [&](std::size_t group) {
        Ground ground(map, solids);
        const std::size_t first = group * kBodiesInAJob;
        for (Body& body : bodies.subspan(first, std::min(kBodiesInAJob, bodies.size() - first))) {
            step_body(ground, body, look_round(ground, body), nature, seconds);
        }
    });
}

}  // namespace engine
