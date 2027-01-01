#include "engine/rigid/breaking/stress.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "engine/base/trig.hpp"

namespace engine::rigid {

namespace {

constexpr double kSideways = 0.4;        // how stiff a material is against shearing, as a share of how stiff it is against pulling: 1 / (2 + 2 * 0.25)
constexpr std::size_t kOpened = 6;       // seams that may open until the equations are split again: until then the old ones still help. More, and the rounds that correct them cost more than that
constexpr std::uint32_t kNone = UINT32_MAX;

struct Double3 {
    double x, y, z;
};
Double3 first(const std::array<double, 6>& s) { return {s[0], s[1], s[2]}; }
Double3 second(const std::array<double, 6>& s) { return {s[3], s[4], s[5]}; }
Double3 cross(Double3 a, Vec3 b) {
    const double x = static_cast<double>(b.x), y = static_cast<double>(b.y), z = static_cast<double>(b.z);
    return {a.y * z - a.z * y, a.z * x - a.x * z, a.x * y - a.y * x};
}
double dot(Double3 a, Vec3 b) { return a.x * static_cast<double>(b.x) + a.y * static_cast<double>(b.y) + a.z * static_cast<double>(b.z); }
Double3 operator+(Double3 a, Double3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Double3 operator-(Double3 a, Double3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Double3 times(Vec3 a, double by) { return {static_cast<double>(a.x) * by, static_cast<double>(a.y) * by, static_cast<double>(a.z) * by}; }
double dot(const std::vector<std::array<double, 6>>& a, const std::vector<std::array<double, 6>>& b) {
    double all = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        for (std::size_t k = 0; k < 6; ++k) {
            all += a[i][k] * b[i][k];
        }
    }
    return all;
}

}  // namespace

Stress::Stress(std::vector<Vec3> pieces, std::vector<std::uint8_t> held, const std::vector<Seam>& seams) : pieces_(std::move(pieces)), held_(std::move(held)), moves_(pieces_.size()) {
    held_.resize(pieces_.size());
    for (const Seam& s : seams) {
        const float wide = length(s.wide), high = length(s.high);
        if (s.one >= pieces_.size() || s.two >= pieces_.size() || s.one == s.two || !(wide > 0) || !(high > 0)) {
            throw std::invalid_argument("a seam needs two pieces and an area");
        }
        Joined j{.one = s.one, .two = s.two, .along = {}, .wide = s.wide * (1 / wide), .high = s.high * (1 / high), .arm_one = s.at - pieces_[s.one], .arm_two = s.at - pieces_[s.two], .half_wide = wide, .half_high = high};
        const Vec3 across = engine::unit(engine::cross(j.wide, j.high));
        const Vec3 way = pieces_[s.two] - pieces_[s.one];
        j.along = engine::dot(across, way) < 0 ? across * -1 : across;
        // As long as the way from middle to middle: the bit of a beam that it stands for. What is held does not give.
        const auto gives = [&](std::uint32_t piece, Vec3 arm) { return held_[piece] != 0 ? 0.0f : std::abs(engine::dot(j.along, arm)); };
        const double w = static_cast<double>(wide), h = static_cast<double>(high), area = 4 * w * h;
        const double longish = std::max(static_cast<double>(gives(s.one, j.arm_one) + gives(s.two, j.arm_two)), std::min(w, h) / 2);
        const double about_wide = area * h * h / 3, about_high = area * w * w / 3;
        j.stiff = {area / longish, kSideways * area / longish, kSideways * area / longish, kSideways * (about_wide + about_high) / longish, about_wide / longish, about_high / longish};
        seams_.push_back(j);
    }
}

void Stress::open(std::size_t seam) {
    if (!seams_[seam].open) {
        seams_[seam].open = true;
        ++opened_;
    }
}

// How far the two sides of a seam are off each other when the pieces move and turn so.
Six Stress::strained(const Joined& s, Vec3 arm_one, Vec3 arm_two, const Six& one, const Six& two) {
    const Double3 apart = first(two) + cross(second(two), arm_two) - first(one) - cross(second(one), arm_one), turned = second(two) - second(one);
    return {dot(apart, s.along), dot(apart, s.wide), dot(apart, s.high), dot(turned, s.along), dot(turned, s.wide), dot(turned, s.high)};
}

// Adds what a seam that is so strained asks of its two pieces.
void Stress::add_push(const Joined& s, Vec3 arm_one, Vec3 arm_two, const Six& by, Six* one, Six* two) {
    const Double3 force = times(s.along, by[0]) + times(s.wide, by[1]) + times(s.high, by[2]), turning = times(s.along, by[3]) + times(s.wide, by[4]) + times(s.high, by[5]);
    const auto add = [&](Six* to, Vec3 arm, double sign) {
        if (to != nullptr) {
            const Double3 c = cross(force, arm);  // arm x force = -(force x arm)
            const Six all{force.x, force.y, force.z, turning.x - c.x, turning.y - c.y, turning.z - c.z};
            for (std::size_t k = 0; k < 6; ++k) {
                (*to)[k] += sign * all[k];
            }
        }
    };
    add(one, arm_one, -1), add(two, arm_two, 1);
}

void Stress::add_stiffness(const Joined& s, Vec3 arm_one, Vec3 arm_two, Table* one, Table* two, Table* mixed) {
    for (std::size_t k = 0; k < 6; ++k) {
        Six unit{};
        unit[k] = 1;
        for (const bool second_moves : {false, true}) {
            Six by = second_moves ? strained(s, arm_one, arm_two, {}, unit) : strained(s, arm_one, arm_two, unit, {});
            for (std::size_t i = 0; i < 6; ++i) {
                by[i] *= s.stiff[i];
            }
            Six on_one{}, on_two{};
            add_push(s, arm_one, arm_two, by, &on_one, &on_two);
            for (std::size_t i = 0; i < 6; ++i) {
                if (!second_moves && one != nullptr) {
                    (*one)[i * 6 + k] += on_one[i];
                }
                if (second_moves && two != nullptr) {
                    (*two)[i * 6 + k] += on_two[i];
                }
                if (second_moves && mixed != nullptr) {
                    (*mixed)[i * 6 + k] += on_one[i];
                }
            }
        }
    }
}

// What the seams do to the pieces, split up once. Of something that nothing holds, one piece counts as held: its loads cancel out, so nobody has to.
void Stress::prepare() {
    opened_ = 0, ready_ = true;
    if (std::ranges::none_of(held_, [](std::uint8_t h) { return h != 0; })) {
        held_[0] = 2;
    }
    std::vector<std::uint32_t> name(pieces_.size(), kNone);
    free_.clear();
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
        if (held_[i] == 0) {
            name[i] = static_cast<std::uint32_t>(free_.size());
            free_.push_back(i);
        }
    }
    std::vector<Table> own(free_.size());
    std::vector<BlockSolver::Between> between;
    for (const Joined& s : seams_) {
        const std::uint32_t one = name[s.one], two = name[s.two];
        if (!s.open && (one != kNone || two != kNone)) {
            Table both{};
            add_stiffness(s, s.arm_one, s.arm_two, one != kNone ? &own[one] : nullptr, two != kNone ? &own[two] : nullptr, &both);
            if (one != kNone && two != kNone) {
                between.push_back({one, two, both});
            }
        }
    }
    solver_.factor(own, between);
}

void Stress::apply(const std::vector<Six>& moves, std::vector<Six>& out) const {
    out.assign(moves.size(), {});
    for (const Joined& s : seams_) {
        if (!s.open) {
            Six by = strained(s, s.arm_one, s.arm_two, moves[s.one], moves[s.two]);
            for (std::size_t i = 0; i < 6; ++i) {
                by[i] *= s.stiff[i];
            }
            add_push(s, s.arm_one, s.arm_two, by, held_[s.one] == 0 ? &out[s.one] : nullptr, held_[s.two] == 0 ? &out[s.two] : nullptr);
        }
    }
}

// The moves that would take away `rest`, if no seam had opened since the last prepare().
void Stress::ease(const std::vector<Six>& rest, std::vector<Six>& out) {
    some_.clear();
    for (const std::uint32_t i : free_) {
        some_.push_back(rest[i]);
    }
    solver_.solve(some_);
    out.assign(rest.size(), {});
    for (std::size_t k = 0; k < free_.size(); ++k) {
        out[free_[k]] = some_[k];
    }
}

int Stress::balance(std::span<const Load> loads, float rest, int most) {
    if (!ready_ || opened_ > kOpened) {
        prepare();
    }
    std::vector<Six> wanted(pieces_.size());
    double all = 0;
    for (std::size_t i = 0; i < pieces_.size(); ++i) {
        if (held_[i] == 0) {
            const Vec3 f = loads[i].force, t = loads[i].turning;
            wanted[i] = {static_cast<double>(f.x), static_cast<double>(f.y), static_cast<double>(f.z), static_cast<double>(t.x), static_cast<double>(t.y), static_cast<double>(t.z)};
            all += static_cast<double>(engine::dot(f, f));
        }
    }
    left_over_ = 0;
    if (all == 0) {
        std::ranges::fill(moves_, Six{});
        return 0;
    }
    const auto left = [&] {
        double sum = 0;
        for (const Six& r : rest_) {
            sum += r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
        }
        return std::sqrt(sum / all);
    };
    apply(moves_, pushed_);
    rest_ = wanted;
    for (std::size_t i = 0; i < rest_.size(); ++i) {
        for (std::size_t k = 0; k < 6; ++k) {
            rest_[i][k] -= pushed_[i][k];
        }
    }
    int round = 0;
    double before = 0;
    for (left_over_ = static_cast<float>(left()); left_over_ > rest && round < most; ++round) {
        ease(rest_, eased_);
        const double now = dot(rest_, eased_);
        if (round == 0) {
            way_ = eased_;
        } else {
            const double keep = now / before;
            for (std::size_t i = 0; i < way_.size(); ++i) {
                for (std::size_t k = 0; k < 6; ++k) {
                    way_[i][k] = eased_[i][k] + keep * way_[i][k];
                }
            }
        }
        before = now;
        apply(way_, pushed_);
        const double against = dot(way_, pushed_);
        if (!(against > 0)) {
            break;
        }
        const double by = now / against;
        for (std::size_t i = 0; i < way_.size(); ++i) {
            for (std::size_t k = 0; k < 6; ++k) {
                moves_[i][k] += by * way_[i][k];
                rest_[i][k] -= by * pushed_[i][k];
            }
        }
        left_over_ = static_cast<float>(left());
    }
    return round;
}

Strain Stress::strain(std::size_t seam) const {
    const Joined& s = seams_[seam];
    if (s.open) {
        return {};
    }
    Six by = strained(s, s.arm_one, s.arm_two, moves_[s.one], moves_[s.two]);
    for (std::size_t i = 0; i < 6; ++i) {
        by[i] *= s.stiff[i];
    }
    const double w = static_cast<double>(s.half_wide), h = static_cast<double>(s.half_high), area = 4 * w * h;
    const double even = by[0] / area, bent = std::abs(by[4]) * 3 / (area * h) + std::abs(by[5]) * 3 / (area * w);
    // Sideways a seam bears half as much again in its middle as on the average.
    const double sideways = 1.5 * trig::hypot(by[1], by[2]) / area + std::abs(by[3]) * 3 * trig::hypot(w, h) / (area * (w * w + h * h));
    return {static_cast<float>(even + bent), static_cast<float>(bent - even), static_cast<float>(sideways)};
}

}  // namespace engine::rigid
