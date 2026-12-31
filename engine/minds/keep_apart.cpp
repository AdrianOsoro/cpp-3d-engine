#include "engine/minds/keep_apart.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

#include "engine/base/profiler.hpp"

namespace engine {

namespace {

constexpr float kAlmostNothing = 1e-5F;
constexpr std::size_t kInOneJob = 32;

Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.z + b.z}; }
Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.z - b.z}; }
Vec2 operator*(Vec2 a, float by) { return {a.x * by, a.z * by}; }
float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.z * b.z; }
float turn(Vec2 a, Vec2 b) { return a.x * b.z - a.z * b.x; }  // above 0: b lies to the left of a
float length(Vec2 a) { return std::sqrt(dot(a, a)); }

// What one would do with somebody in the way: a little more to the left, and a very little in a direction of their own, always the same for one and
// different for neighbours in the list. If all did the same, a ring of people who want to its middle would stay shut for good.
Vec2 aside(Vec2 wished, float to_the_left, std::size_t who) {
    constexpr float kOwn = 0.07F;  // of the speed
    const float about = static_cast<float>((static_cast<std::uint32_t>(who) * 2654435761U) >> 16) / 65536 * 2 * std::numbers::pi_v<float>;
    const Vec2 own = Vec2{std::cos(about), std::sin(about)} * (kOwn * length(wished));
    return wished + Vec2{wished.z, -wished.x} * to_the_left + own;
}

// The speeds that are allowed lie to the left of it.
struct Border {
    Vec2 on, along;
};
bool allowed(const Border& border, Vec2 speed) { return turn(border.along, speed - border.on) >= 0; }

// What the two have to leave, where `first` is true for one of them: seen from `me`, the speeds against `other` that bring them together in time are a cone with a round tip.
Border border_with(const Passer& me, const Passer& other, const KeepApart& rules, float step_seconds, bool first) {
    const Vec2 apart{static_cast<float>(other.at.x - me.at.x), static_cast<float>(other.at.z - me.at.z)};
    const Vec2 speed = me.velocity - other.velocity;
    const float reach = me.radius + other.radius + rules.spare, far = dot(apart, apart);
    const bool touches = far <= reach * reach;
    const float per_second = 1 / (touches ? step_seconds : rules.seconds);  // who stand in each other get apart at once
    const Vec2 from_tip = speed - apart * per_second;
    const float along_axis = dot(from_tip, apart);
    Vec2 way, leaves;  // along the border, and by how much the speed has to change
    if (touches || (along_axis < 0 && along_axis * along_axis > reach * reach * dot(from_tip, from_tip))) {
        const float fast = length(from_tip);
        // Exactly in each other's middle, at the same speed: any way will do, as long as both do not take the same.
        const Vec2 out = fast > kAlmostNothing ? from_tip * (1 / fast) : Vec2{first ? -1.0F : 1.0F, 0};
        way = {out.z, -out.x};
        leaves = out * (reach * per_second - fast);
    } else {
        const float side = std::sqrt(far - reach * reach);
        way = turn(apart, from_tip) > 0 ? Vec2{apart.x * side - apart.z * reach, apart.x * reach + apart.z * side} * (1 / far)
                                       : Vec2{apart.x * side + apart.z * reach, apart.z * side - apart.x * reach} * (-1 / far);
        leaves = way * dot(speed, way) - speed;
    }
    return {me.velocity + leaves * (other.gives_way ? 0.5F : 1.0F), way};
}

// On one border: the speed nearest to the wished one, or farthest along it if `far_along`, that the borders before it and the greatest speed allow.
std::optional<Vec2> best_on(std::span<const Border> borders, std::size_t which, float fastest, Vec2 wished, bool far_along) {
    const Border& line = borders[which];
    const float middle = dot(line.on, line.along), inside = middle * middle + fastest * fastest - dot(line.on, line.on);
    if (inside < 0) {
        return std::nullopt;
    }
    float low = -middle - std::sqrt(inside), high = -middle + std::sqrt(inside);
    for (const Border& other : borders.first(which)) {
        const float lean = turn(line.along, other.along), off = turn(other.along, line.on - other.on);
        if (std::abs(lean) <= kAlmostNothing) {
            if (off < 0) {
                return std::nullopt;
            }
            continue;
        }
        const float at = off / lean;
        (lean >= 0 ? high : low) = lean >= 0 ? std::min(high, at) : std::max(low, at);
        if (low > high) {
            return std::nullopt;
        }
    }
    const float at = far_along ? (dot(wished, line.along) > 0 ? high : low) : std::clamp(dot(line.along, wished - line.on), low, high);
    return line.on + line.along * at;
}

// Goes through the borders one after another; `speed` stays the best one so far. Gives the first border that leaves nothing, or their number.
std::size_t best(std::span<const Border> borders, float fastest, Vec2 wished, bool far_along, Vec2& speed) {
    const float fast = length(wished);
    speed = far_along ? wished * fastest : fast > fastest ? wished * (fastest / fast) : wished;
    for (std::size_t i = 0; i < borders.size(); ++i) {
        if (allowed(borders[i], speed)) {
            continue;
        }
        const std::optional<Vec2> on_it = best_on(borders, i, fastest, wished, far_along);
        if (!on_it) {
            return i;
        }
        speed = *on_it;
    }
    return borders.size();
}

// In a throng nothing may be left that is allowed. Then the speed that breaks the worst border as little as possible.
void least_bad(std::span<const Border> borders, std::size_t from, float fastest, Vec2& speed, std::vector<Border>& between) {
    float worst = 0;
    for (std::size_t i = from; i < borders.size(); ++i) {
        const Border& line = borders[i];
        if (turn(line.along, line.on - speed) <= worst) {
            continue;
        }
        between.clear();
        for (const Border& other : borders.first(i)) {
            const float lean = turn(line.along, other.along);
            Border both;
            if (std::abs(lean) <= kAlmostNothing) {
                if (dot(line.along, other.along) > 0) {
                    continue;
                }
                both.on = (line.on + other.on) * 0.5F;
            } else {
                both.on = line.on + line.along * (turn(other.along, line.on - other.on) / lean);
            }
            const Vec2 way = other.along - line.along;
            const float size = length(way);
            if (size <= kAlmostNothing) {
                continue;
            }
            both.along = way * (1 / size);
            between.push_back(both);
        }
        const Vec2 before = speed;
        if (best(between, fastest, {-line.along.z, line.along.x}, true, speed) < between.size()) {
            speed = before;  // only by rounding
        }
        worst = turn(line.along, line.on - speed);
    }
}

// Who is near whom: all of them in order of the square they stand in.
class Squares {
public:
    Squares(std::span<const Passer> all, float edge) : all_(all), edge_(edge) {
        for (std::uint32_t i = 0; i < all.size(); ++i) {
            in_order_.push_back({square(all[i].at.x, 0), square(all[i].at.z, 0), i});
        }
        std::ranges::sort(in_order_);
    }
    template <typename Use>
    void around(const Place& at, Use&& use) const {
        for (int x = -1; x <= 1; ++x) {
            const std::int64_t column = square(at.x, x);
            const auto first = std::ranges::lower_bound(in_order_, Entry{column, square(at.z, -1), 0});
            for (auto it = first; it != in_order_.end() && it->x == column && it->z <= square(at.z, 1); ++it) {
                use(it->who);
            }
        }
    }

private:
    struct Entry {
        std::int64_t x, z;
        std::uint32_t who;
        friend auto operator<=>(const Entry&, const Entry&) = default;
    };
    std::int64_t square(double at, int next) const { return static_cast<std::int64_t>(std::floor(at / static_cast<double>(edge_))) + next; }
    std::span<const Passer> all_;
    float edge_;
    std::vector<Entry> in_order_;
};

}  // namespace

void keep_apart(std::span<const Passer> all, const KeepApart& rules, float step_seconds, Jobs& jobs, std::vector<Vec2>& out) {
    const Timed timed("keep apart");
    out.assign(all.size(), {});
    const Squares squares(all, rules.looks);
    jobs.for_each((all.size() + kInOneJob - 1) / kInOneJob, [&](std::size_t job) {
        std::vector<std::pair<float, std::uint32_t>> near;
        std::vector<Border> borders, between;
        for (std::size_t i = job * kInOneJob; i < std::min(all.size(), (job + 1) * kInOneJob); ++i) {
            const Passer& me = all[i];
            if (!me.gives_way) {
                out[i] = me.wished;
                continue;
            }
            near.clear(), borders.clear();
            squares.around(me.at, [&](std::uint32_t other) {
                const Vec3 apart = all[other].at - me.at;
                const float far = apart.x * apart.x + apart.z * apart.z;
                const bool can_meet = apart.y < me.height && -apart.y < all[other].height;  // not on two floors
                if (other != i && can_meet && far < rules.looks * rules.looks) {
                    near.push_back({far, other});
                }
            });
            std::ranges::sort(near);
            near.resize(std::min(near.size(), rules.most));
            for (const auto& [far, other] : near) {
                borders.push_back(border_with(me, all[other], rules, step_seconds, i < other));
            }
            const bool in_the_way = std::ranges::any_of(borders, [&](const Border& border) { return !allowed(border, me.wished); });
            const Vec2 wished = in_the_way ? aside(me.wished, rules.to_the_left, i) : me.wished;
            const std::size_t failed = best(borders, me.fastest, wished, false, out[i]);
            if (failed < borders.size()) {
                least_bad(borders, failed, me.fastest, out[i], between);
            }
        }
    });
}

}  // namespace engine
