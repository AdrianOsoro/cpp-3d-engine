#include "engine/view/soft_look.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr std::uint32_t kNone = ~0U;

struct Edge {
    std::uint32_t middle = 0;                   // the new point on it
    std::array<std::uint32_t, 2> across{kNone, kNone};  // the third corners of the triangles on both sides
};
using Edges = std::map<std::pair<std::uint32_t, std::uint32_t>, Edge>;  // in order, so that every run makes the same surface

}  // namespace

// Three points become six: each edge gets one, and each old one moves a little towards its neighbours.
std::vector<std::uint32_t> SoftLook::refine(std::span<const std::uint32_t> triangles, std::vector<Vec3>& rest) {
    const std::size_t points = rest.size();
    Edges edges;
    std::vector<std::vector<std::uint32_t>> near(points), rim(points);
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const std::size_t first = i - i % 3;
        const std::uint32_t a = triangles[i], b = triangles[first + (i + 1) % 3], c = triangles[first + (i + 2) % 3];
        Edge& edge = edges[std::minmax(a, b)];
        edge.across[edge.across[0] == kNone ? 0 : 1] = c;
    }
    auto next = static_cast<std::uint32_t>(points);
    for (auto& [ends, edge] : edges) {
        edge.middle = next++;
        near[ends.first].push_back(ends.second), near[ends.second].push_back(ends.first);
        if (edge.across[1] == kNone) {
            rim[ends.first].push_back(ends.second), rim[ends.second].push_back(ends.first);
        }
    }
    Level level;
    const auto mix = [&](std::initializer_list<Part> parts) {
        level.mixes.push_back({static_cast<std::uint32_t>(level.parts.size()), static_cast<std::uint32_t>(parts.size())});
        level.parts.insert(level.parts.end(), parts);
    };
    for (std::uint32_t i = 0; i < points; ++i) {
        // Where the rim turns sharply the cloth has a corner, and that stays one.
        const bool goes_on = rim[i].size() == 2 && dot(unit(rest[rim[i][0]] - rest[i]), unit(rest[rim[i][1]] - rest[i])) < -0.7F;
        if (goes_on) {
            mix({{i, 0.75F}, {rim[i][0], 0.125F}, {rim[i][1], 0.125F}});
        } else if (!rim[i].empty() || near[i].empty()) {
            mix({{i, 1}});
        } else {
            const auto many = static_cast<float>(near[i].size());
            const float lean = 0.375F + 0.25F * std::cos(2 * std::numbers::pi_v<float> / many), share = (0.625F - lean * lean) / many;
            mix({{i, 1 - many * share}});
            for (const std::uint32_t other : near[i]) {
                level.parts.push_back({other, share});
                ++level.mixes.back().count;
            }
        }
    }
    for (const auto& [ends, edge] : edges) {
        if (edge.across[1] == kNone) {
            mix({{ends.first, 0.5F}, {ends.second, 0.5F}});
        } else {
            mix({{ends.first, 0.375F}, {ends.second, 0.375F}, {edge.across[0], 0.125F}, {edge.across[1], 0.125F}});
        }
    }
    std::vector<std::uint32_t> finer;
    for (std::size_t i = 0; i < triangles.size(); i += 3) {
        const std::uint32_t a = triangles[i], b = triangles[i + 1], c = triangles[i + 2];
        const std::uint32_t ab = edges[std::minmax(a, b)].middle, bc = edges[std::minmax(b, c)].middle, ca = edges[std::minmax(c, a)].middle;
        finer.insert(finer.end(), {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca});
    }
    mix_points(level, rest, next_);
    std::swap(rest, next_);
    levels_.push_back(std::move(level));
    return finer;
}

void SoftLook::mix_points(const Level& level, const std::vector<Vec3>& from, std::vector<Vec3>& to) {
    to.clear();
    for (const Mix& mix : level.mixes) {
        Vec3 at;
        for (std::uint32_t i = mix.first; i < mix.first + mix.count; ++i) {
            at = at + from[level.parts[i].point] * level.parts[i].share;
        }
        to.push_back(at);
    }
}

SoftLook::SoftLook(std::span<const std::uint32_t> skin, std::span<const Vec3> points, SoftLookRules rules) : rules_(std::move(rules)) {
    if (skin.empty() || skin.size() % 3 != 0 || std::ranges::any_of(skin, [&](std::uint32_t p) { return p >= points.size(); }) || (!rules_.texture.empty() && rules_.texture.size() != points.size()) || rules_.finer < 0) {
        throw std::invalid_argument("the skin of a soft body does not fit its points");
    }
    // Only the points of the skin are smoothed, not those inside.
    std::vector<std::uint32_t> number(points.size(), kNone);
    for (const std::uint32_t p : skin) {
        if (number[p] == kNone) {
            number[p] = static_cast<std::uint32_t>(used_.size());
            used_.push_back(p);
        }
        triangles_.push_back(number[p]);
    }
    std::size_t many = used_.size();
    std::vector<Vec3> rest;
    rest.reserve(used_.size());
    for (const std::uint32_t p : used_) {
        rest.push_back(points[p]);
    }
    std::vector<std::array<float, 2>> texture(many);
    for (std::size_t i = 0; i < many && !rules_.texture.empty(); ++i) {
        texture[i] = rules_.texture[used_[i]];
    }
    for (int k = 0; k < rules_.finer; ++k) {
        triangles_ = refine(triangles_, rest);
        std::vector<std::array<float, 2>> finer;
        for (const Mix& mix : levels_.back().mixes) {
            std::array<float, 2> at{};
            for (std::uint32_t i = mix.first; i < mix.first + mix.count; ++i) {
                const Part& part = levels_.back().parts[i];
                at = {at[0] + texture[part.point][0] * part.share, at[1] + texture[part.point][1] * part.share};
            }
            finer.push_back(at);
        }
        texture = std::move(finer);
        many = texture.size();
    }
    const bool both = rules_.thick > 0;
    shape_.corners.resize(both ? 2 * many : many);
    for (std::size_t i = 0; i < shape_.corners.size(); ++i) {
        shape_.corners[i].texture = texture[i % many];
    }
    shape_.triangles = triangles_;
    if (both) {
        const auto back = static_cast<std::uint32_t>(many);
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> sides;
        for (std::size_t i = 0; i < triangles_.size(); i += 3) {
            const std::uint32_t a = triangles_[i], b = triangles_[i + 1], c = triangles_[i + 2];
            shape_.triangles.insert(shape_.triangles.end(), {back + a, back + c, back + b});
            ++sides[std::minmax(a, b)], ++sides[std::minmax(b, c)], ++sides[std::minmax(c, a)];
        }
        for (std::size_t i = 0; i < triangles_.size(); ++i) {
            const std::uint32_t a = triangles_[i], b = triangles_[i - i % 3 + (i + 1) % 3];
            if (sides[std::minmax(a, b)] == 1) {
                shape_.triangles.insert(shape_.triangles.end(), {a, back + a, back + b, a, back + b, b});
            }
        }
    }
    follow(points);
    must_fit(shape_);
}

void SoftLook::follow(std::span<const Vec3> points) {
    at_.clear();
    for (const std::uint32_t p : used_) {
        at_.push_back(points[p]);
    }
    for (const Level& level : levels_) {
        mix_points(level, at_, next_);
        std::swap(at_, next_);
    }
    const std::size_t many = at_.size();
    normal_.assign(many, {}), along_.assign(many, {});
    for (std::size_t i = 0; i < triangles_.size(); i += 3) {
        const std::uint32_t a = triangles_[i], b = triangles_[i + 1], c = triangles_[i + 2];
        const Vec3 one = at_[b] - at_[a], two = at_[c] - at_[a], out = cross(one, two);
        // The way in which the picture goes to the right.
        const auto &ta = shape_.corners[a].texture, &tb = shape_.corners[b].texture, &tc = shape_.corners[c].texture;
        const float turns = (tb[0] - ta[0]) * (tc[1] - ta[1]) - (tc[0] - ta[0]) * (tb[1] - ta[1]);
        const Vec3 along = (one * (tc[1] - ta[1]) - two * (tb[1] - ta[1])) * (turns < 0 ? -1.0F : 1.0F);
        for (const std::uint32_t p : {a, b, c}) {
            normal_[p] = normal_[p] + out, along_[p] = along_[p] + along;
        }
    }
    const auto of_length_1 = [](Vec3 v, Vec3 or_else) {
        const float long_ = std::sqrt(dot(v, v));
        return long_ > 1e-12F ? v * (1 / long_) : or_else;
    };
    for (std::size_t i = 0; i < many; ++i) {
        const Vec3 out = of_length_1(normal_[i], {0, 1, 0}), any = std::abs(out.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        const Vec3 along = of_length_1(along_[i] - out * dot(along_[i], out), unit(cross(any, out)));
        const auto put = [&](ShapeCorner& corner, Vec3 looks, float far, float hand) {
            corner.at = at_[i] + looks * far, corner.normal = looks, corner.along = {along.x, along.y, along.z, hand};
        };
        // Down the picture lies to the right of its along, as seen from in front.
        put(shape_.corners[i], out, rules_.skin + rules_.thick / 2, -1);
        if (rules_.thick > 0) {
            put(shape_.corners[many + i], out * -1, rules_.thick / 2 - rules_.skin, 1);
        }
    }
}

}  // namespace engine
