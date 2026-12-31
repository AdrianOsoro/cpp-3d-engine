#include "engine/ways/cell_steps.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

constexpr Grains kHalf = kGrains / 2;
constexpr double kApart = 0.2;  // metres between the places that a straight line is tried at: much less than a body is wide

float metres(std::int64_t grains) { return static_cast<float>(grains) / static_cast<float>(kGrains); }

}  // namespace

Place place_of(const Standing& at) { return place_of(Spot{at.x * kGrains + kHalf, at.feet, at.z * kGrains + kHalf}); }

Standing cell_of(Place feet) {
    const Spot spot = spot_of(feet);
    return {static_cast<std::int32_t>(spot[0] >> kGrainBits), static_cast<std::int32_t>(spot[2] >> kGrainBits), static_cast<std::int32_t>(spot[1])};
}

float least_between(const Standing& a, const Standing& b) {
    const auto x = static_cast<float>(std::abs(a.x - b.x)), z = static_cast<float>(std::abs(a.z - b.z));
    return std::max(x, z) + (std::numbers::sqrt2_v<float> - 1) * std::min(x, z);
}

Span3 CellSteps::box(const Standing& at) const {
    const Grains x = at.x * kGrains + kHalf, z = at.z * kGrains + kHalf;
    return {{x - legs_.half_width, at.feet, z - legs_.half_width}, {x + legs_.half_width, Grains{at.feet} + legs_.height, z + legs_.half_width}};
}

// Down to the floor. Land that is not loaded stops bodies, but it is no floor for a plan.
std::optional<Standing> CellSteps::settle(const Standing& above, std::int32_t farthest) {
    const Grains down = sweep(ground_, box(above), 1, -Grains{farthest} - 1);
    if (-down > farthest) {
        return std::nullopt;
    }
    const Standing at{above.x, above.z, static_cast<std::int32_t>(above.feet + down)};
    if (ground_.at({at.x, (at.feet - 1) >> kGrainBits, at.z}) == kUnknown) {
        return std::nullopt;
    }
    return at;
}

// What a step costs besides its length. False if it ends in deep water.
bool CellSteps::finish(const Standing& from, Step& step) {
    if (step.how == StepKind::jump) {
        step.costs += legs_.jump_costs;
    } else if (step.how == StepKind::fall) {
        step.costs += legs_.fall_costs * metres(from.feet - step.to.feet);
    }
    if (ground_.solids->feel(ground_.at({step.to.x, step.to.feet >> kGrainBits, step.to.z})) != Feel::liquid) {
        return true;
    }
    Body body;
    body.at = {step.to.x * kGrains + kHalf, step.to.feet, step.to.z * kGrains + kHalf};
    body.half_width = legs_.half_width, body.height = legs_.height;
    step.costs += legs_.wade_costs;
    return look_round(ground_, body).under_water <= legs_.deepest;
}

// To the next cell as a body walks: a little on, over the edge that is there, down the edge that is there, and again. So stairs, which are two edges in
// one cell, are walked and not jumped.
std::optional<std::int32_t> CellSteps::walk(const Standing& at, int along, int by) {
    constexpr int kParts = 4;
    Span3 body = box(at);
    for (int part = 0; part < kParts; ++part) {
        Grains rest = by * kGrains / kParts;
        rest -= move(body, along, rest);
        if (rest != 0) {
            move(body, 1, legs_.step);
            if (move(body, along, rest) != rest) {
                return std::nullopt;
            }
        }
        const Grains deepest = rest != 0 ? 2 * Grains{legs_.step} : legs_.step;
        const Grains down = sweep(ground_, body, 1, -deepest - 1);
        if (-down > deepest) {
            return std::nullopt;  // that would be a fall
        }
        body.shift(1, down);
    }
    return static_cast<std::int32_t>(body.low[1]);
}

Grains CellSteps::move(Span3& body, int axis, Grains by) {
    const Grains way = sweep(ground_, body, axis, by);
    body.shift(axis, way);
    return way;
}

std::optional<CellSteps::Step> CellSteps::one(const Standing& at, int along, int by) {
    const std::int32_t x = at.x + (along == 0 ? by : 0), z = at.z + (along == 2 ? by : 0);
    const auto end = [&](std::optional<Standing> to, StepKind how) -> std::optional<Step> {
        if (!to) {
            return std::nullopt;
        }
        Step step{*to, 1, how};
        return finish(at, step) ? std::optional(step) : std::nullopt;
    };
    const bool level = sweep(ground_, box(at), along, by * kGrains) == by * kGrains;
    if (level) {  // nearly always, and then this is enough
        if (const std::optional<Standing> to = settle({x, z, at.feet}, legs_.step)) {
            return end(to, StepKind::walk);
        }
    }
    if (const std::optional<std::int32_t> feet = walk(at, along, by)) {
        return end(settle({x, z, *feet}, 0), StepKind::walk);
    }
    if (level) {
        return end(settle({x, z, at.feet}, legs_.farthest_fall), StepKind::fall);
    }
    Span3 body = box(at);
    const auto up = static_cast<std::int32_t>(move(body, 1, legs_.jump));
    if (up <= legs_.step || move(body, along, by * kGrains) != by * kGrains) {
        return std::nullopt;
    }
    return end(settle({x, z, at.feet + up}, up + legs_.farthest_fall), StepKind::jump);
}

// Across a corner only on the level, more or less, and only if nothing at all is in the square of the four cells: a body must not hang on the corner.
std::optional<CellSteps::Step> CellSteps::across(const Standing& at, int by_x, int by_z) {
    for (const std::int32_t lift : {0, legs_.step}) {
        Span3 body = box(at), whole = body;
        const Grains up = lift == 0 ? 0 : sweep(ground_, body, 1, lift);
        (by_x > 0 ? whole.high : whole.low)[0] += by_x * kGrains;
        (by_z > 0 ? whole.high : whole.low)[2] += by_z * kGrains;
        whole.shift(1, up);
        if (!is_free(ground_, whole)) {
            continue;
        }
        const Standing over{at.x + by_x, at.z + by_z, static_cast<std::int32_t>(at.feet + up)};
        const std::optional<Standing> to = settle(over, static_cast<std::int32_t>(up) + legs_.step);
        if (!to) {
            return std::nullopt;
        }
        Step step{*to, std::numbers::sqrt2_v<float>, StepKind::walk};
        return finish(at, step) ? std::optional(step) : std::nullopt;
    }
    return std::nullopt;
}

std::span<const CellSteps::Step> CellSteps::from(const Standing& at) {
    std::size_t count = 0;
    const auto add = [&](const std::optional<Step>& step) {
        if (step) {
            steps_[count++] = *step;
        }
        return step && step->how == StepKind::walk;
    };
    const bool west = add(one(at, 0, -1)), east = add(one(at, 0, 1)), north = add(one(at, 2, -1)), south = add(one(at, 2, 1));
    for (const int x : {-1, 1}) {
        for (const int z : {-1, 1}) {
            if ((x < 0 ? west : east) && (z < 0 ? north : south)) {
                add(across(at, x, z));
            }
        }
    }
    return {steps_.data(), count};
}

std::optional<Standing> CellSteps::standing(Place feet) {
    const Standing here = cell_of(feet);
    // First the cell itself, then the neighbour whose middle is nearest.
    std::array<std::pair<double, Standing>, 9> around{};
    std::size_t count = 0;
    for (int z = -1; z <= 1; ++z) {
        for (int x = -1; x <= 1; ++x) {
            const Standing at{here.x + x, here.z + z, here.feet};
            const Place middle = place_of(at);
            around[count++] = {x == 0 && z == 0 ? -1 : std::hypot(middle.x - feet.x, middle.z - feet.z), at};
        }
    }
    std::ranges::stable_sort(around, {}, [](const auto& one) { return one.first; });
    for (const auto& [away, at] : around) {
        for (const std::int32_t lift : {0, legs_.step}) {
            const Standing over{at.x, at.z, at.feet + lift};
            if (!is_free(ground_, box(over))) {
                continue;
            }
            const std::optional<Standing> found = settle(over, lift + legs_.step);
            Step step{found.value_or(over)};
            if (found && finish(over, step)) {
                return found;
            }
            break;
        }
    }
    return std::nullopt;
}

bool CellSteps::straight(Place from, Place to, std::int32_t spare) {
    const Grains wide = legs_.half_width + spare;
    const double x = to.x - from.x, z = to.z - from.z, far = std::hypot(x, z);
    const int parts = std::max(1, static_cast<int>(std::ceil(far / kApart)));
    Spot at = spot_of(from);
    const Grains goal = spot_of(to)[1];
    for (int i = 1; i <= parts; ++i) {
        const double share = static_cast<double>(i) / parts;
        const Spot under = spot_of({from.x + x * share, 0, from.z + z * share});
        at[0] = under[0], at[2] = under[2];
        Span3 body{{at[0] - wide, at[1], at[2] - wide}, {at[0] + wide, at[1] + legs_.height, at[2] + wide}};
        Grains up = 0;
        if (!is_free(ground_, body)) {
            up = legs_.step;
            body.shift(1, up);
            if (!is_free(ground_, body)) {
                return false;
            }
        }
        const Grains deepest = up + legs_.step, down = -sweep(ground_, body, 1, -deepest - 1);
        if (down > deepest) {
            return false;
        }
        at[1] += up - down;
        const auto cell = [](Grains grains) { return static_cast<int>(grains >> kGrainBits); };
        if (ground_.solids->feel(ground_.at({cell(at[0]), cell(at[1]), cell(at[2])})) == Feel::liquid || ground_.at({cell(at[0]), cell(at[1] - 1), cell(at[2])}) == kUnknown) {
            return false;
        }
    }
    return std::abs(at[1] - goal) <= legs_.step;
}

}  // namespace engine
