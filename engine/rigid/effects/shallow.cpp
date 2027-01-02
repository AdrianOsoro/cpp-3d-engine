#include "engine/rigid/effects/shallow.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace engine::rigid {

namespace {

constexpr float kKeeps = 0.9999f;   // of its water a column gives at most so much: far more than rounding can add
constexpr float kFar = 0.6f;        // of a column, in one part of a step: waves and flow together. From 0.7 on waves that run slantwise would grow
constexpr int kMostParts = 64;      // no wave is so fast; only numbers that are none

// As plain choices between two numbers the compiler turns them into steps for sixteen columns at once; std::max takes references and is not.
template <typename Number>
inline Number more_of(Number a, Number b) { return a > b ? a : b; }
template <typename Number>
inline Number less_of(Number a, Number b) { return a < b ? a : b; }

std::int32_t units_of(float metres, float units) {
    if (!(std::abs(metres) <= ShallowWater::kHighest)) {
        throw std::invalid_argument("shallow water: a height is more than 120 m from the corner");
    }
    return static_cast<std::int32_t>(metres * units + (metres < 0 ? -0.5f : 0.5f));
}

// What flows through the side between two columns in one part, if no one has to go short: units of height.
inline float wanted(float speed, std::int32_t ground_a, std::int32_t ground_b, std::int32_t depth_a, std::int32_t depth_b, std::int32_t level_a, std::int32_t level_b, float by) {
    const bool from_a = speed > 0;
    const std::int32_t over = (from_a ? level_a : level_b) - more_of(ground_a, ground_b), open = less_of(from_a ? depth_a : depth_b, over);
    return static_cast<float>(more_of(open, 0)) * speed * by;
}

struct Pushed {
    float gravity_by, unit, per_cell, rub_by, most;
};
// The new speed through a side. `came`: what flowed into the half columns on both sides of it, times how much faster than here it was; `in`: how much that was.
inline float speeded(float speed, float across, float came, float in, std::int32_t ground_a, std::int32_t ground_b, std::int32_t depth_a, std::int32_t depth_b, std::int32_t level_a, std::int32_t level_b, const Pushed& p) {
    const float deep = 0.5f * (static_cast<float>(depth_a) + static_cast<float>(depth_b));
    const float carried = speed + came / more_of(more_of(deep, in), 1.0f);
    // The water's own slope pushes; where the ground falls away under it, so steeply that the lower water does not reach up to its foot, it slides down the
    // ground: g sin(a) cos(a), and not ever faster the steeper that is.
    const std::int32_t high = more_of(ground_a, ground_b), upper = more_of(level_a, level_b), lower = less_of(level_a, level_b);
    const float head = static_cast<float>(upper - more_of(lower, high)) * p.unit, drop = static_cast<float>(more_of(high - lower, 0)) * p.unit, steep = drop * p.per_cell;
    const float push = (head + drop / (1 + steep * steep)) * p.gravity_by;
    const float pushed = carried + (level_a > level_b ? push : -push);
    const float a = std::abs(carried), b = std::abs(across), flows = 0.96f * more_of(a, b) + 0.4f * less_of(a, b);  // the length of both, to 1 in 25
    const float slowed = pushed / (1 + p.rub_by * flows / more_of(deep * p.unit, 1e-6f));
    const float now = less_of(more_of(slowed, -p.most), p.most);
    const std::int32_t has = now > 0 ? depth_a : depth_b, flows_over = upper > high ? has : 0;
    return flows_over > 0 ? now : 0.0f;
}

}  // namespace

ShallowWater::ShallowWater(const ShallowSetup& setup, std::span<const float> ground) : setup_(setup) {
    if (setup.wide < 1 || setup.deep < 1 || setup.wide > 4096 || setup.deep > 4096 || !(setup.cell > 0) || !(setup.gravity > 0) || !(setup.density > 0) || !(setup.rub >= 0)) {
        throw std::invalid_argument("shallow water: a number that makes no sense");
    }
    if (ground.size() != static_cast<std::size_t>(setup.wide) * static_cast<std::size_t>(setup.deep)) {
        throw std::invalid_argument("shallow water: not one height of the ground for each column");
    }
    line_ = static_cast<std::size_t>(setup.wide) + 2;
    const std::size_t all = line_ * (static_cast<std::size_t>(setup.deep) + 2);
    ground_.assign(all, kWall);
    for (std::vector<Units>* units : {&depth_, &lifted_, &lifts_, &goes_east_, &goes_south_}) {
        units->assign(all, 0);
    }
    for (std::vector<float>* speeds : {&east_, &south_, &east_next_, &south_next_, &wants_east_, &wants_south_, &gives_}) {
        speeds->assign(all, 0);
    }
    row_fastest_.assign(static_cast<std::size_t>(setup.deep), 0);
    for (int z = 0; z < setup.deep; ++z) {
        for (int x = 0; x < setup.wide; ++x) {
            ground_[at(x, z)] = units_of(ground[static_cast<std::size_t>(z) * static_cast<std::size_t>(setup.wide) + static_cast<std::size_t>(x)], kUnits);
        }
    }
    level_ = ground_;
}

void ShallowWater::fill(float level) {
    const Units up_to = units_of(level, kUnits);
    for (int z = 0; z < setup_.deep; ++z) {
        for (int x = 0; x < setup_.wide; ++x) {
            const std::size_t i = at(x, z);
            depth_[i] = std::max(depth_[i], up_to - ground_[i] - lifted_[i]);
        }
    }
}
void ShallowWater::set_depth(int x, int z, float depth) { depth_[at(x, z)] = std::max(units_of(depth, kUnits), 0); }
void ShallowWater::set_ground(int x, int z, float height) { ground_[at(x, z)] = units_of(height, kUnits); }
void ShallowWater::push(int x, int z, Vec3 faster) {
    const std::size_t i = at(x, z);
    const auto half = [&](float& side, std::size_t beyond, float more) { side += ground_[beyond] == kWall ? 0 : more / 2; };
    half(east_[i], i + 1, faster.x), half(east_[i - 1], i - 1, faster.x);
    half(south_[i], i + line_, faster.z), half(south_[i - line_], i - line_, faster.z);
}

Vec3 ShallowWater::flow(int x, int z) const {
    const std::size_t i = at(x, z);
    return {(east_[i - 1] + east_[i]) / 2, 0, (south_[i - line_] + south_[i]) / 2};
}
double ShallowWater::volume() const {
    std::int64_t all = 0;
    for (const Units u : depth_) {
        all += u;
    }
    return static_cast<double>(all) / static_cast<double>(kUnits) * static_cast<double>(setup_.cell) * static_cast<double>(setup_.cell);
}

// Waves run at the root of g times the depth, on top of the flow. For any r that root is at most (g depth / r + r) / 2, and with the root of the deepest
// column as r it is exact there, where it matters. So no root is asked for in each column: the compiler does not do many of those at once, for they may fail.
float ShallowWater::fastest(int z) const {
    const std::size_t first = at(0, z);
    const Units *const depth = depth_.data() + first, *const lifted = lifted_.data() + first;
    const float *const east = east_.data() + first, *const south = south_.data() + first;
    Units deepest = 0;
    for (int x = 0; x < setup_.wide; ++x) {
        deepest = more_of(deepest, depth[x] + lifted[x]);
    }
    if (deepest == 0) {
        return 0;
    }
    constexpr float kFine = 65536;  // whole numbers, because the largest of those is found in any order
    const float heavy = setup_.gravity / kUnits, root = std::sqrt(static_cast<float>(deepest) * heavy), by = heavy / (2 * root);
    std::int32_t most = 0;
    for (int x = 0; x < setup_.wide; ++x) {
        const float flows = more_of(std::abs(east[x]), std::abs(south[x])), now = static_cast<float>(depth[x] + lifted[x]) * by + root / 2 + flows;
        most = more_of(most, static_cast<std::int32_t>(less_of(now, 30'000.0f) * kFine));
    }
    return static_cast<float>(most + 1) / kFine;
}

void ShallowWater::want(int z, float by) {
    const std::size_t first = at(0, z), line = line_;
    const Units *const ground = ground_.data() + first, *const depth = depth_.data() + first, *const level = level_.data() + first;
    const float *const east = east_.data() + first, *const south = south_.data() + first;
    float *const __restrict wants_east = wants_east_.data() + first, *const __restrict wants_south = wants_south_.data() + first;
    for (std::size_t x = 0; x < line - 2; ++x) {
        wants_east[x] = wanted(east[x], ground[x], ground[x + 1], depth[x], depth[x + 1], level[x], level[x + 1], by);
        wants_south[x] = wanted(south[x], ground[x], ground[x + line], depth[x], depth[x + line], level[x], level[x + line], by);
    }
}

void ShallowWater::share(int z) {
    const std::size_t first = at(0, z), line = line_;
    const Units* const depth = depth_.data() + first;
    const float *const east = wants_east_.data() + first, *const south = wants_south_.data() + first, *const west = east - 1, *const north = south - line;
    float* const __restrict gives = gives_.data() + first;
    for (std::size_t x = 0; x < line - 2; ++x) {
        const float out = more_of(east[x], 0.0f) + more_of(-west[x], 0.0f) + more_of(south[x], 0.0f) + more_of(-north[x], 0.0f), has = kKeeps * static_cast<float>(depth[x]);
        gives[x] = out > has ? has / out : 1.0f;
    }
}

void ShallowWater::send(int z) {
    const std::size_t first = at(0, z), line = line_;
    const float *const east = wants_east_.data() + first, *const south = wants_south_.data() + first, *const gives = gives_.data() + first;
    Units *const __restrict goes_east = goes_east_.data() + first, *const __restrict goes_south = goes_south_.data() + first;
    for (std::size_t x = 0; x < line - 2; ++x) {
        goes_east[x] = static_cast<Units>(east[x] * (east[x] > 0 ? gives[x] : gives[x + 1]));  // towards 0, so never more than there is
        goes_south[x] = static_cast<Units>(south[x] * (south[x] > 0 ? gives[x] : gives[x + line]));
    }
}

void ShallowWater::arrive(int z) {
    const std::size_t first = at(0, z), line = line_;
    const Units *const goes_east = goes_east_.data() + first, *const goes_south = goes_south_.data() + first, *const comes_west = goes_east - 1, *const comes_north = goes_south - line;
    const Units *const ground = ground_.data() + first, *const lifted = lifted_.data() + first;
    Units *const __restrict depth = depth_.data() + first, *const __restrict level = level_.data() + first;
    for (std::size_t x = 0; x < line - 2; ++x) {
        depth[x] += comes_west[x] - goes_east[x] + comes_north[x] - goes_south[x];
        level[x] = ground[x] + depth[x] + lifted[x];
    }
}

void ShallowWater::speed_up(int z, float seconds) {
    const std::size_t first = at(0, z), line = line_;
    const Units *const ground = ground_.data() + first, *const depth = depth_.data() + first, *const level = level_.data() + first;
    const Units *const ge = goes_east_.data() + first, *const gs = goes_south_.data() + first;
    const float *const east = east_.data() + first, *const south = south_.data() + first;
    float *const __restrict next_east = east_next_.data() + first, *const __restrict next_south = south_next_.data() + first;
    const float per_cell = 1 / setup_.cell;
    const Pushed p{setup_.gravity * seconds * per_cell, 1 / kUnits, per_cell, setup_.rub * seconds, kFar * setup_.cell / seconds};
    const auto half = [](Units a, Units b) { return 0.5f * static_cast<float>(a + b); };
    const auto in = [](float flows) { return more_of(flows, 0.0f); };
    const Units *const gw = ge - 1, *const gn = gs - line;  // from the west and from the north
    const float *const east_w = east - 1, *const east_n = east - line, *const south_w = south - 1, *const south_n = south - line;
    for (std::size_t x = 0; x < line - 2; ++x) {
        {
            const float w = in(half(gw[x], ge[x])), e = in(-half(ge[x], ge[x + 1])), n = in(half(gn[x], gn[x + 1])), s = in(-half(gs[x], gs[x + 1])), u = east[x];
            const float came = w * (east_w[x] - u) + e * (east[x + 1] - u) + n * (east_n[x] - u) + s * (east[x + line] - u);
            const float across = 0.25f * (south[x] + south[x + 1] + south_n[x] + south_n[x + 1]);
            next_east[x] = speeded(u, across, came, w + e + n + s, ground[x], ground[x + 1], depth[x], depth[x + 1], level[x], level[x + 1], p);
        }
        {
            const float n = in(half(gn[x], gs[x])), s = in(-half(gs[x], gs[x + line])), w = in(half(gw[x], gw[x + line])), e = in(-half(ge[x], ge[x + line])), v = south[x];
            const float came = n * (south_n[x] - v) + s * (south[x + line] - v) + w * (south_w[x] - v) + e * (south[x + 1] - v);
            const float across = 0.25f * (east[x] + east_w[x] + east[x + line] + east_w[x + line]);
            next_south[x] = speeded(v, across, came, n + s + w + e, ground[x], ground[x + line], depth[x], depth[x + line], level[x], level[x + line], p);
        }
    }
}

void ShallowWater::step(float seconds, Jobs* jobs) {
    const auto each_row = [&](const auto& work) {
        const auto some = [&](std::size_t group) {
            const int from = static_cast<int>(group) * kRows, to = std::min(from + kRows, setup_.deep);
            for (int z = from; z < to; ++z) {
                work(z);
            }
        };
        const auto groups = static_cast<std::size_t>((setup_.deep + kRows - 1) / kRows);
        if (jobs != nullptr) {
            jobs->for_each(groups, some);
        } else {
            for (std::size_t i = 0; i < groups; ++i) {
                some(i);
            }
        }
    };
    each_row([&](int z) {
        for (std::size_t i = at(0, z), end = i + static_cast<std::size_t>(setup_.wide); i < end; ++i) {
            level_[i] = level_of(i);
        }
        row_fastest_[static_cast<std::size_t>(z)] = fastest(z);
    });
    const float fastest_now = *std::ranges::max_element(row_fastest_), needed = fastest_now * seconds / (kFar * setup_.cell);
    parts_ = needed < static_cast<float>(kMostParts) ? static_cast<int>(needed) + 1 : kMostParts;
    const float part = seconds / static_cast<float>(parts_), by = part / setup_.cell;
    for (int i = 0; i < parts_; ++i) {
        each_row([&](int z) { want(z, by); });
        each_row([&](int z) { share(z); });
        each_row([&](int z) { send(z); });
        each_row([&](int z) { arrive(z); });
        each_row([&](int z) { speed_up(z, part); });
        east_.swap(east_next_), south_.swap(south_next_);
    }
}

}  // namespace engine::rigid
