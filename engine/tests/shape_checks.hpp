// Shapes for the tests of simpler.hpp, cache_order.hpp, packed_shape.hpp and clusters.hpp, also such as only a stranger would send, and what has to be true of any.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/shape.hpp"

// A net of `across` times `down` quads; at(u, v) says where each corner lies, u and v from 0 to 1.
inline engine::Shape net(int across, int down, const std::function<engine::ShapeCorner(float, float)>& at) {
    engine::Shape out;
    for (int y = 0; y <= down; ++y) {
        for (int x = 0; x <= across; ++x) {
            out.corners.push_back(at(static_cast<float>(x) / static_cast<float>(across), static_cast<float>(y) / static_cast<float>(down)));
        }
    }
    for (int y = 0; y < down; ++y) {
        for (int x = 0; x < across; ++x) {
            const auto a = static_cast<std::uint32_t>(y * (across + 1) + x), c = a + static_cast<std::uint32_t>(across) + 1;
            out.triangles.insert(out.triangles.end(), {a, a + 1, c + 1, a, c + 1, c});
        }
    }
    return out;
}
inline engine::ShapeCorner corner_at(engine::Vec3 at, engine::Vec3 normal = {0, 0, 1}, std::array<float, 2> texture = {}) { return {.at = at, .normal = normal, .texture = texture}; }

inline engine::Shape square(int parts) {  // one metre, looks to +z
    return net(parts, parts, [](float u, float v) { return corner_at({u, v, 0}, {0, 0, 1}, {u, v}); });
}
inline engine::Shape hills(int parts) {
    return net(parts, parts, [](float u, float v) {  // no sine, which computers may round each in its own way
        const float x = u * 8 - std::floor(u * 8) - 0.5F, y = v * 8 - std::floor(v * 8) - 0.5F;
        const float a = (0.25F - x * x), b = (0.25F - y * y);
        return corner_at({u * 10, v * 10, a * b * 8}, engine::unit({x * b * 12.8F, y * a * 12.8F, 1}), {u, v});
    });
}
inline void append(engine::Shape& to, const engine::Shape& what) {
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    to.corners.insert(to.corners.end(), what.corners.begin(), what.corners.end());
    std::ranges::for_each(what.triangles, [&](std::uint32_t one) { to.triangles.push_back(first + one); });
}
// Of one metre, every side with corners of its own, so all its edges are hard.
inline engine::Shape cube(int parts) {
    engine::Shape out;
    for (int side = 0; side < 6; ++side) {
        append(out, net(parts, parts, [&](float u, float v) {
            const float a = u - 0.5F, b = v - 0.5F;
            switch (side) {
                case 0: return corner_at({a, b, 0.5F}, {0, 0, 1}, {u, v});
                case 1: return corner_at({-a, b, -0.5F}, {0, 0, -1}, {u, v});
                case 2: return corner_at({0.5F, a, b}, {1, 0, 0}, {u, v});
                case 3: return corner_at({-0.5F, -a, b}, {-1, 0, 0}, {u, v});
                case 4: return corner_at({b, 0.5F, a}, {0, 1, 0}, {u, v});
                default: return corner_at({-b, -0.5F, a}, {0, -1, 0}, {u, v});
            }
        }));
    }
    return out;
}

// How often an edge is gone along one way and not back, by the places of its ends: 0 for a surface that is closed. Corners nearer than a
// hundred-thousandth of a metre are at one place, for a round thing closes only as well as floats can count.
inline std::size_t open_edges(const std::vector<const engine::Shape*>& shapes) {
    using At = std::array<float, 3>;
    std::map<At, At> places;  // in the order of x, so those near one are near it here
    for (const engine::Shape* const shape : shapes) {
        std::ranges::for_each(shape->corners, [&](const engine::ShapeCorner& one) { places.try_emplace(At{one.at.x, one.at.y, one.at.z}); });
    }
    for (auto one = places.begin(); one != places.end(); ++one) {
        constexpr float kNear = 1e-5F;
        one->second = one->first;
        for (auto before = one; before != places.begin() && one->first[0] - std::prev(before)->first[0] < kNear;) {
            --before;
            if (std::abs(one->first[1] - before->first[1]) < kNear && std::abs(one->first[2] - before->first[2]) < kNear) {
                one->second = before->second;
                break;
            }
        }
    }
    const auto place = [&](engine::Vec3 at) { return places.at({at.x, at.y, at.z}); };
    std::map<std::pair<At, At>, int> uses;
    for (const engine::Shape* const shape : shapes) {
        for (std::size_t i = 0; i < shape->triangles.size(); i += 3) {
            for (std::size_t k = 0; k < 3; ++k) {
                const At from = place(shape->corners[shape->triangles[i + k]].at), to = place(shape->corners[shape->triangles[i + (k + 1) % 3]].at);
                uses[from < to ? std::pair(from, to) : std::pair(to, from)] += from < to ? 1 : -1;
            }
        }
    }
    return static_cast<std::size_t>(std::ranges::count_if(uses, [](const auto& one) { return one.second != 0; }));
}
inline std::size_t turned_triangles(const engine::Shape& shape) {  // that look away from where their corners say that the surface looks
    std::size_t count = 0;
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const engine::ShapeCorner &a = shape.corners[shape.triangles[i]], &b = shape.corners[shape.triangles[i + 1]], &c = shape.corners[shape.triangles[i + 2]];
        count += dot(cross(b.at - a.at, c.at - a.at), a.normal + b.normal + c.normal) < 0 ? 1 : 0;
    }
    return count;
}
inline double area(const engine::Shape& shape) {
    double sum = 0;
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const engine::Vec3 a = shape.corners[shape.triangles[i]].at;
        sum += 0.5 * static_cast<double>(length(cross(shape.corners[shape.triangles[i + 1]].at - a, shape.corners[shape.triangles[i + 2]].at - a)));
    }
    return sum;
}

inline std::vector<std::pair<std::string, engine::Shape>> strange_shapes() {
    using namespace engine;
    std::vector<std::pair<std::string, Shape>> out;
    out.emplace_back("empty", Shape{});
    out.emplace_back("corners without triangles", Shape{.corners = std::vector<ShapeCorner>(5), .triangles = {}});
    out.emplace_back("one triangle", Shape{.corners = {corner_at({0, 0, 0}), corner_at({1, 0, 0}), corner_at({0, 1, 0})}, .triangles = {0, 1, 2}});
    out.emplace_back("all in one point", Shape{.corners = std::vector<ShapeCorner>(300), .triangles = [] {
                         std::vector<std::uint32_t> all(300);
                         for (std::uint32_t i = 0; i < 300; ++i) {
                             all[i] = i;
                         }
                         return all;
                     }()});
    out.emplace_back("lines", net(40, 3, [](float u, float) { return corner_at({u, 0, 0}); }));
    Shape doubled = square(12);
    for (std::size_t i = 0, end = doubled.triangles.size(); i < end; i += 3) {  // the same once more, and its other side
        const std::array<std::uint32_t, 3> t{doubled.triangles[i], doubled.triangles[i + 1], doubled.triangles[i + 2]};
        doubled.triangles.insert(doubled.triangles.end(), {t[1], t[2], t[0], t[2], t[1], t[0]});
    }
    out.emplace_back("every triangle three times", std::move(doubled));
    Shape alone;  // no triangle shares a corner with another
    const Shape from = hills(16);
    for (const std::uint32_t one : from.triangles) {
        alone.triangles.push_back(static_cast<std::uint32_t>(alone.corners.size()));
        alone.corners.push_back(from.corners[one]);
    }
    out.emplace_back("corners of its own for each triangle", std::move(alone));
    Shape book;  // many pages at one edge
    for (int page = 0; page < 60; ++page) {
        const float x = static_cast<float>(page % 8 - 4), z = static_cast<float>(page / 8 - 4);
        append(book, net(1, 6, [&](float u, float v) { return corner_at({u * x, v, u * z}); }));
    }
    out.emplace_back("an edge of sixty pages", std::move(book));
    Shape fan;
    fan.corners.push_back(corner_at({0, 0, 0}));
    constexpr std::uint32_t kBlades = kWatched ? 2'000 : 20'000;
    for (std::uint32_t i = 0; i < kBlades; ++i) {
        const float t = static_cast<float>(i) / kBlades * 8 - 4;
        fan.corners.push_back(corner_at({(1 - t * t) / (1 + t * t), 2 * t / (1 + t * t), 0}));
        if (i > 0) {
            fan.triangles.insert(fan.triangles.end(), {0, i, i + 1});
        }
    }
    out.emplace_back("a fan of very many", std::move(fan));
    const auto sized = [](float by) {
        Shape shape = hills(16);
        std::ranges::for_each(shape.corners, [&](ShapeCorner& one) { one.at = {(one.at.x - 5) / 5 * by, (one.at.y - 5) / 5 * by, one.at.z / 5 * by}; });
        return shape;
    };
    constexpr float kMost = std::numeric_limits<float>::max();
    out.emplace_back("as large as floats go", sized(kMost));
    out.emplace_back("as small as floats go", sized(1e-42F));
    Shape far = hills(16);
    std::ranges::for_each(far.corners, [](ShapeCorner& one) { one.at.x += 1e8F; });
    out.emplace_back("far away", std::move(far));
    Shape wild = hills(16);
    for (std::size_t i = 0; i < wild.corners.size(); ++i) {
        ShapeCorner& one = wild.corners[i];
        one.normal = i % 3 == 0 ? Vec3{} : i % 3 == 1 ? Vec3{kMost, kMost, -kMost} : Vec3{0, 0, 1e-42F};
        one.texture = {i % 2 == 0 ? kMost : -kMost, 0};
        one.along = {0, 0, 0, i % 2 == 0 ? 0.0F : -kMost};
    }
    out.emplace_back("wild normals and places on pictures", std::move(wild));
    Dice dice;
    Shape soup;
    for (int i = 0; i < 300; ++i) {
        const auto one = [&] { return static_cast<float>(dice.next(9)) - 4; };
        soup.corners.push_back(corner_at({one(), one(), one()}, {one(), one(), one()}, {one(), one()}));
        soup.skin.push_back({.bones = {static_cast<std::uint8_t>(dice.next(256)), 0, 7, 7}, .shares = {55, 100, 50, 50}});
    }
    for (int i = 0; i < 3 * 2000; ++i) {
        soup.triangles.push_back(dice.next(300));
    }
    out.emplace_back("anything with anything", soup);
    for (std::size_t i = 0; i < soup.corners.size(); ++i) {
        const auto byte = [&] { return static_cast<std::uint8_t>(dice.next(256)); };
        soup.extra.push_back({.texture = {i % 9 == 0 ? kMost : static_cast<float>(i), i % 7 == 0 ? -kMost : 0.5F}, .colour = {byte(), byte(), byte(), byte()}});
    }
    out.emplace_back("the same with second places and colours", std::move(soup));
    return out;
}
