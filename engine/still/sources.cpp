#include "engine/still/sources.hpp"

#include <algorithm>
#include <numbers>
#include <numeric>

#include "engine/still/colours.hpp"

namespace engine::still {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

Vec3 low_of(Vec3 a, Vec3 b) { return least(a, b); }
Vec3 high_of(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
float part_of(Vec3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

}  // namespace

void Sources::clear() { *this = {}; }

void Sources::add(const Ball& ball) {
    if (is_dark(ball.light)) {
        return;
    }
    sources_.push_back({.is_ball = true, .number = static_cast<std::uint32_t>(balls_.size())});
    balls_.push_back(ball);
    has_balls_ = true;
}
void Sources::add(const Glowing& triangle) {
    sources_.push_back({.is_ball = false, .number = static_cast<std::uint32_t>(triangles_.size())});
    triangles_.push_back(triangle);
}

Sources::Node Sources::node_of(std::uint32_t source) const {
    Node node;
    node.source = source;
    if (const Source& it = sources_[source]; it.is_ball) {
        const Ball& ball = balls_[it.number];
        const Vec3 round = kWhole * ball.radius;
        node.low = ball.at - round, node.high = ball.at + round;
        node.power = mean(ball.light) * ball.radius * ball.radius * kPi, node.has_balls = true;
    } else {
        const Glowing& one = triangles_[it.number];
        node.low = low_of(one.corner[0], low_of(one.corner[1], one.corner[2])), node.high = high_of(one.corner[0], high_of(one.corner[1], one.corner[2]));
        node.power = std::max(mean(one.light), 1e-6F) * length(cross(one.corner[1] - one.corner[0], one.corner[2] - one.corner[0])) / 2;
    }
    return node;
}

void Sources::finish() {
    nodes_.clear();
    if (sources_.empty()) {
        return;
    }
    std::vector<std::uint32_t> order(sources_.size());
    std::iota(order.begin(), order.end(), 0U);
    nodes_.reserve(2 * order.size());
    nodes_.emplace_back();
    split(0, order);
}

// Into halves of as many each, across the longest way: so the tree is never deeper than 32, however they lie.
void Sources::split(std::uint32_t number, std::span<std::uint32_t> own) {
    const std::uint32_t above = nodes_[number].above;
    if (own.size() == 1) {
        nodes_[number] = node_of(own[0]), nodes_[number].above = above;
        sources_[own[0]].leaf = number;
        return;
    }
    const auto middle = [&](std::uint32_t source) { const Node one = node_of(source); return one.low + one.high; };
    Vec3 low = middle(own[0]), high = low;
    for (const std::uint32_t one : own) {
        low = low_of(low, middle(one)), high = high_of(high, middle(one));
    }
    const Vec3 wide = high - low;
    const int axis = wide.x >= wide.y && wide.x >= wide.z ? 0 : wide.y >= wide.z ? 1 : 2;
    const auto half = own.size() / 2;
    std::ranges::nth_element(own, own.begin() + static_cast<std::ptrdiff_t>(half), [&](std::uint32_t a, std::uint32_t b) {
        const float at_a = part_of(middle(a), axis), at_b = part_of(middle(b), axis);
        return at_a != at_b ? at_a < at_b : a < b;
    });
    const auto below = static_cast<std::uint32_t>(nodes_.size());
    nodes_.resize(nodes_.size() + 2);
    nodes_[below].above = nodes_[below + 1].above = number;
    split(below, own.first(half));
    split(below + 1, own.subspan(half));
    const Node &a = nodes_[below], &b = nodes_[below + 1];
    nodes_[number] = {.low = low_of(a.low, b.low), .high = high_of(a.high, b.high), .power = a.power + b.power, .below = below, .above = above, .has_balls = a.has_balls || b.has_balls};
}

float Sources::weight(const Node& node, Vec3 from, Vec3 normal) {
    const Vec3 to_low = node.low - from, to_high = node.high - from;
    if (normal != Vec3{} && std::max(to_low.x * normal.x, to_high.x * normal.x) + std::max(to_low.y * normal.y, to_high.y * normal.y) + std::max(to_low.z * normal.z, to_high.z * normal.z) <= 0) {
        return 0;
    }
    const Vec3 middle = (to_low + to_high) * 0.5F, half = (node.high - node.low) * 0.5F;
    return node.power / std::max({dot(middle, middle), dot(half, half), 1e-6F});
}

Sources::Picked Sources::pick(Vec3 from, Vec3 normal, float which) const {
    if (nodes_.empty() || weight(nodes_[0], from, normal) <= 0) {
        return {};
    }
    std::uint32_t at = 0;
    float chance = 1;
    while (nodes_[at].below != 0) {
        const float left = weight(nodes_[nodes_[at].below], from, normal), right = weight(nodes_[nodes_[at].below + 1], from, normal);
        if (left + right <= 0) {
            return {};
        }
        const float part = left / (left + right);
        if (which < part) {
            which = std::min(which / part, 0x1.fffffep-1F), chance *= part, at = nodes_[at].below;
        } else {
            which = std::min((which - part) / (1 - part), 0x1.fffffep-1F), chance *= 1 - part, at = nodes_[at].below + 1;
        }
    }
    return {nodes_[at].source, chance};
}

float Sources::chance_of(std::uint32_t source, Vec3 from, Vec3 normal) const {
    if (weight(nodes_[0], from, normal) <= 0) {
        return 0;
    }
    float chance = 1;
    for (std::uint32_t at = sources_[source].leaf; at != 0; at = nodes_[at].above) {
        const std::uint32_t first = nodes_[nodes_[at].above].below;
        const float left = weight(nodes_[first], from, normal), right = weight(nodes_[first + 1], from, normal);
        if (left + right <= 0) {
            return 0;
        }
        const float part = left / (left + right);
        chance *= at == first ? part : 1 - part;
    }
    return chance;
}

namespace {

// How much of all directions a ball fills, as 1 - the cosine at its rim. Above 1: one stands in it.
float filled(const Ball& ball, Vec3 to_it) {
    const float part = ball.radius * ball.radius / std::max(dot(to_it, to_it), 1e-12F);
    return part >= 1 ? 2 : part / (1 + std::sqrt(1 - part));
}

}  // namespace

Vec3 Sources::light_of_ball(std::uint32_t source, Vec3 from) const {
    const Ball& ball = balls_[sources_[source].number];
    if (ball.reach <= 0) {
        return ball.light;
    }
    const Vec3 to_it = ball.at - from;
    const float part = dot(to_it, to_it) / (ball.reach * ball.reach), window = std::max(1 - part * part, 0.0F);
    return ball.light * (window * window);
}

Sources::Towards Sources::towards(std::uint32_t source, Vec3 from, std::array<float, 2> where) const {
    if (sources_[source].is_ball) {
        const Ball& ball = balls_[sources_[source].number];
        const Vec3 to_it = ball.at - from;
        const float wide = filled(ball, to_it), less = wide * where[0], c = 1 - less, s = std::sqrt(std::max(less * (2 - less), 0.0F)), round = 2 * kPi * where[1];
        const float away = length(to_it);
        const Vec3 ahead = away > 0 ? to_it * (1 / away) : Vec3{0, 1, 0}, right = unit(cross(std::abs(ahead.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, ahead)), up = cross(ahead, right);
        Towards out{.way = unit(right * (s * std::cos(round)) + up * (s * std::sin(round)) + ahead * c), .chance = 1 / (2 * kPi * wide), .light = light_of_ball(source, from)};
        if (wide < 2) {
            const float beside = away * s;
            out.far = std::max(away * c - std::sqrt(std::max(ball.radius * ball.radius - beside * beside, 0.0F)), 0.0F);
        }
        return out;
    }
    const Glowing& one = triangles_[sources_[source].number];
    const float root = std::sqrt(where[0]), second = root * (1 - where[1]), third = root * where[1];
    const Vec3 side = one.corner[1] - one.corner[0], other = one.corner[2] - one.corner[0], to_it = one.corner[0] + side * second + other * third - from;
    const float far = length(to_it);
    if (far <= 0) {
        return {};
    }
    Towards out{.way = to_it * (1 / far), .far = far, .light = {}, .on = {second, third}};
    out.chance = chance_towards(source, from, out.way, far);
    return out;
}

float Sources::chance_towards(std::uint32_t source, Vec3 from, Vec3 way, float far) const {
    if (sources_[source].is_ball) {
        const Ball& ball = balls_[sources_[source].number];
        return 1 / (2 * kPi * filled(ball, ball.at - from));
    }
    const Glowing& one = triangles_[sources_[source].number];
    const Vec3 across = cross(one.corner[1] - one.corner[0], one.corner[2] - one.corner[0]);  // twice as long as the triangle is large
    const float turned = -dot(across, way) / 2, size = one.both_sides ? std::abs(turned) : turned;
    return size > 0 ? far * far / size : 0;
}

bool Sources::meets(const Node& node, Vec3 from, Vec3 way, float most) {
    float in = 0, out = most;
    for (int axis = 0; axis < 3; ++axis) {
        const float at = part_of(from, axis), goes = part_of(way, axis), low = part_of(node.low, axis), high = part_of(node.high, axis);
        if (std::abs(goes) < 1e-12F) {
            if (at < low || at > high) {
                return false;
            }
            continue;
        }
        const float a = (low - at) / goes, b = (high - at) / goes;
        in = std::max(in, std::min(a, b)), out = std::min(out, std::max(a, b) * 1.000001F);
    }
    return in <= out;
}

bool Sources::meets(const Ball& ball, Vec3 from, Vec3 way, float most, float& far) {
    const Vec3 to_it = ball.at - from;
    if (dot(to_it, to_it) <= ball.radius * ball.radius) {
        far = 0;
        return true;
    }
    const float nearest = dot(to_it, way);
    const Vec3 beside = to_it - way * nearest;
    const float left = ball.radius * ball.radius - dot(beside, beside);
    if (nearest <= 0 || left <= 0) {
        return false;
    }
    far = nearest - std::sqrt(left);
    return far < most;
}

}  // namespace engine::still
