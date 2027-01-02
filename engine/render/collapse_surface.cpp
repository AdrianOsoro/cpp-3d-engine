#include <algorithm>
#include <cmath>
#include <tuple>

#include "engine/render/collapser.hpp"

namespace engine {

namespace {

constexpr double kFolded = -0.5;         // the cosine between two triangles from which on they are the two sides of a sheet, not one surface
constexpr double kTurned = 0.25;         // the cosine by which a triangle may turn in one step at most
constexpr double kAlike = 0.94;          // the cosine between two normals at one place up to which they belong to one smooth surface: 20 degrees
constexpr double kFlat = 1e-20;          // a triangle whose area, squared, is so small a part of its longest edge to the fourth is a line

}  // namespace

void Collapser::read_looks() {
    std::vector<double> scale(shapes_.size(), 0), on_picture(shapes_.size(), 0), on_second(shapes_.size(), 0);
    const auto corner = [&](std::uint32_t shape, std::uint32_t number) -> const ShapeCorner& { return shapes_[shape]->corners[number - all_.first_corner[shape]]; };
    for (std::size_t t = 0; t < all_.shape_of.size(); ++t) {
        const std::uint32_t shape = all_.shape_of[t], a = all_.triangles[3 * t], b = all_.triangles[3 * t + 1], c = all_.triangles[3 * t + 2];
        const auto twice_area = [](const std::array<float, 2>& p, const std::array<float, 2>& q, const std::array<float, 2>& r) {
            const auto from_p = [&](const std::array<float, 2>& one, std::size_t way) { return static_cast<double>(one[way]) - static_cast<double>(p[way]); };
            return std::abs(from_p(q, 0) * from_p(r, 1) - from_p(q, 1) * from_p(r, 0));
        };
        scale[shape] += length(outward(point_of(a), point_of(b), point_of(c)));
        on_picture[shape] += twice_area(corner(shape, a).texture, corner(shape, b).texture, corner(shape, c).texture);
        if (const std::vector<ShapeExtra>& extra = shapes_[shape]->extra; !extra.empty()) {
            const std::uint32_t first = all_.first_corner[shape];
            on_second[shape] += twice_area(extra[a - first].texture, extra[b - first].texture, extra[c - first].texture);
        }
    }
    looks_.resize(all_.point_of.size()), shape_of_.resize(all_.point_of.size());
    const bool bends = std::ranges::any_of(shapes_, [](const Shape* one) { return !one->skin.empty(); });
    skin_.resize(bends ? all_.point_of.size() : 0);
    extra_.resize(std::ranges::any_of(shapes_, [](const Shape* one) { return !one->extra.empty(); }) ? all_.point_of.size() : 0);
    for (std::uint32_t shape = 0; shape < shapes_.size(); ++shape) {
        const auto sized = [&](double picture) {
            const double by = std::sqrt(scale[shape] / picture);
            return std::isfinite(by) ? by : 0;  // it has no picture, or all of it lies on one point
        };
        const double by = sized(on_picture[shape]), second_by = sized(on_second[shape]);
        for (std::uint32_t i = all_.first_corner[shape]; i < all_.first_corner[shape + 1]; ++i) {
            const ShapeCorner& from = corner(shape, i);
            shape_of_[i] = shape;
            looks_[i] = {unit_or(exact(from.normal), {}), {static_cast<double>(from.texture[0]) * by, static_cast<double>(from.texture[1]) * by}};
            if (!shapes_[shape]->skin.empty()) {
                skin_[i] = shapes_[shape]->skin[i - all_.first_corner[shape]];
            }
            if (!shapes_[shape]->extra.empty()) {
                const ShapeExtra& more = shapes_[shape]->extra[i - all_.first_corner[shape]];
                extra_[i].picture = {static_cast<double>(more.texture[0]) * second_by, static_cast<double>(more.texture[1]) * second_by};
                std::ranges::transform(more.colour, extra_[i].colour.begin(), [](std::uint8_t one) { return one / 255.0; });
            }
        }
    }
}

void Collapser::begin() {
    const std::size_t triangles = all_.shape_of.size(), points = all_.points.size();
    left_ = triangles;
    done_.gone_since.assign(triangles, Collapses::kNever);
    done_.becomes.assign(all_.point_of.size(), kNone);
    done_.becomes_since.assign(all_.point_of.size(), Collapses::kNever);
    done_.piece_since.assign(all_.piece_size.size(), Collapses::kNever);
    done_.steps.reserve(points);
    missed_looks_.assign(all_.point_of.size(), 0);
    quadrics_.resize(points), numbers_.assign(points, 0), point_gone_.assign(points, 0), mark_.assign(points, 0);
    first_slot_.assign(points, kNone), triangles_.resize(triangles);
    triangles_of_piece_.assign(all_.piece_size.size(), 0), first_of_piece_.assign(all_.piece_size.size() + 1, 0);
    for (std::size_t slot = 3 * triangles; slot-- > 0;) {
        Triangle& own = triangles_[slot / 3];
        own.corner[slot % 3] = all_.triangles[slot];
        std::uint32_t& first = first_slot_[own.point[slot % 3] = point_of(all_.triangles[slot])];
        own.next[slot % 3] = first, first = static_cast<std::uint32_t>(slot);
    }
}

bool Collapser::is_flat(Exact3 out, std::uint32_t a, std::uint32_t b, std::uint32_t c) const {
    const Exact3 ab = all_.points[b] - all_.points[a], ac = all_.points[c] - all_.points[a], bc = all_.points[c] - all_.points[b];
    const double longest = std::max({dot(ab, ab), dot(ac, ac), dot(bc, bc)});
    return !(dot(out, out) > kFlat * longest * longest);
}

// Calls each(slot, triangle, which of its corners is here) for all triangles at a point until it says false, and lets go of those that are gone. Whether it never did.
template <typename Each>
bool Collapser::each_at(std::uint32_t point, const Each& each) {
    std::uint32_t* link = &first_slot_[point];
    while (*link != kNone) {
        const std::uint32_t slot = *link, here = slot % 3;
        Triangle& one = triangles_[slot / 3];
        if (one.gone()) {
            *link = one.next[here];
            continue;
        }
        if (!each(slot, one, here)) {
            return false;
        }
        link = &one.next[here];
    }
    return true;
}

// All of them. False if there are too many to look at.
bool Collapser::star(std::uint32_t point, std::vector<Ray>& out) {
    out.clear();
    return each_at(point, [&](std::uint32_t slot, const Triangle& one, std::uint32_t here) {
        const std::uint32_t second = here == 2 ? 0 : here + 1, third = here == 0 ? 2 : here - 1;
        out.push_back({.slot = slot, .own = one.corner[here], .second = one.corner[second], .third = one.corner[third], .second_point = one.point[second], .third_point = one.point[third], .out = {}});
        return out.size() <= kMostRound;
    });
}

void Collapser::look_out(std::uint32_t point, std::vector<Ray>& rays) const {
    for (Ray& ray : rays) {
        ray.out = outward(point, ray.second_point, ray.third_point);
        ray.flat = is_flat(ray.out, point, ray.second_point, ray.third_point);
    }
}

// Sorts the star's edges by the point at their other end, and says how many are no smooth part of a surface.
std::size_t Collapser::find_edges(std::uint32_t point) {
    look_out(point, star_);
    uses_.clear(), edges_.clear();
    for (std::uint32_t i = 0; i < star_.size(); ++i) {
        const Ray& ray = star_[i];
        uses_.push_back({.other = ray.second_point, .own = ray.own, .far = ray.second, .place = i, .leaves = true});
        uses_.push_back({.other = ray.third_point, .own = ray.own, .far = ray.third, .place = i, .leaves = false});
    }
    std::ranges::sort(uses_, [](const Use& a, const Use& b) { return std::tie(a.other, a.place, a.leaves) < std::tie(b.other, b.place, b.leaves); });
    std::size_t sharp = 0;
    for (std::uint32_t i = 0; i < uses_.size();) {
        std::uint32_t end = i + 1;
        while (end < uses_.size() && uses_[end].other == uses_[i].other) {
            ++end;
        }
        edges_.push_back({i, end - i, is_smooth(std::span(uses_).subspan(i, end - i))});
        sharp += edges_.back().smooth ? 0 : 1;
        i = end;
    }
    return sharp;
}

// Each triangle on one side of it has a partner on the other with the same corners at both ends. A sheet that is given once for each side is smooth too, and so is
// one of which only some triangles are given for the other side as well: some exporters do that.
bool Collapser::is_smooth(std::span<Use> edge) const {
    for (Use& one : edge) {
        if (one.paired) {
            continue;
        }
        const Ray& own = star_[one.place];
        const auto partner = std::ranges::find_if(edge, [&](const Use& other) {
            const Ray& there = star_[other.place];
            return !other.paired && other.leaves != one.leaves && alike(other.own, one.own) && alike(other.far, one.far) &&
                   (own.flat || there.flat || dot(own.out, there.out) > kFolded * std::sqrt(dot(own.out, own.out) * dot(there.out, there.out)));
        });
        if (partner != edge.end()) {
            one.paired = partner->paired = true;
        }
    }
    const auto across = [&](const Use& one) { return one.leaves ? star_[one.place].third_point : star_[one.place].second_point; };
    return std::ranges::all_of(edge, [&](const Use& one) {
        return one.paired || std::ranges::any_of(edge, [&](const Use& other) { return other.paired && other.leaves != one.leaves && across(other) == across(one); });
    });
}

// Whether light and picture go on from one corner to the other as if they were one. Exporters often give a smooth surface normals that differ a little.
bool Collapser::alike(std::uint32_t a, std::uint32_t b) const {
    return a == b || (shape_of_[a] == shape_of_[b] && looks_[a].picture == looks_[b].picture && dot(looks_[a].normal, looks_[b].normal) > kAlike && (skin_.empty() || skin_[a] == skin_[b]) &&
                      (extra_.empty() || (extra_[a].picture == extra_[b].picture && extra_[a].colour == extra_[b].colour)));
}

// For every corner at the point the one at the other end of this edge that takes its place: the one beside it. If one has none there or two, then none will do, or, with
// `any`, the one that looks most like it: that is how a corner where several hard edges meet can go. False if there is none.
bool Collapser::partners(std::span<const Use> edge, bool any) {
    partners_.clear();
    const auto apart = [&](std::uint32_t a, std::uint32_t b) {
        const Look &one = looks_[a], &other = looks_[b];
        const Exact3 turned = one.normal - other.normal;
        const double right = one.picture[0] - other.picture[0], down = one.picture[1] - other.picture[1];
        return dot(turned, turned) + right * right + down * down + (extra_.empty() ? 0 : extra_lost(a, {b, b, b}, {1, 0, 0}, 1));
    };
    for (const Use& use : edge) {
        const auto known = std::ranges::find(partners_, use.own, &Partner::own);
        if (known == partners_.end()) {
            partners_.push_back({use.own, use.far});
        } else if (known->far != use.far) {
            if (!any && !alike(known->far, use.far)) {
                return false;
            }
            known->far = apart(use.own, use.far) < apart(use.own, known->far) ? use.far : known->far;
        }
    }
    bool has_star = false;
    for (const Ray& ray : star_) {
        if (std::ranges::contains(partners_, ray.own, &Partner::own)) {
            continue;
        }
        std::uint32_t found = kNone;
        if (!has_star && !star(edge.front().other, other_star_)) {
            return false;
        }
        has_star = true;
        for (const Ray& there : other_star_) {
            if (shape_of_[there.own] == shape_of_[ray.own] && (found == kNone || apart(ray.own, there.own) < apart(ray.own, found))) {
                found = there.own;
            }
        }
        if (found == kNone || (!any && !std::ranges::any_of(partners_, [&](const Partner& one) { return alike(one.own, ray.own); }))) {
            return false;
        }
        partners_.push_back({ray.own, found});
    }
    return true;
}

// Whether all triangles at a point lie at this edge, so that they would go together and nothing be left there, however far from the edge it is.
bool Collapser::is_left_alone(std::uint32_t across, std::uint32_t point, std::uint32_t onto) {
    return each_at(across, [&](std::uint32_t /*slot*/, const Triangle& one, std::uint32_t here) {
        const std::uint32_t second = one.point[here == 2 ? 0 : here + 1], third = one.point[here == 0 ? 2 : here - 1];
        return (second == point && third == onto) || (second == onto && third == point);
    });
}

// Whether the surface hangs together afterwards as it did before, and no triangle turns over.
bool Collapser::may(std::uint32_t point, std::uint32_t onto) {
    if (!star(onto, other_star_)) {
        return false;
    }
    const std::uint64_t near = ++mark_now_, across = ++mark_now_;
    std::size_t shared = 0;
    for (const Ray& ray : star_) {
        mark_[ray.second_point] = mark_[ray.third_point] = near;
    }
    for (const Ray& ray : star_) {
        if (ray.second_point == onto || ray.third_point == onto) {
            const std::uint32_t other = ray.second_point == onto ? ray.third_point : ray.second_point;
            if (is_left_alone(other, point, onto)) {
                return false;
            }
            mark_[other] = across;
            ++shared;
        }
    }
    if (star_.size() + other_star_.size() - 2 * shared > kMostRound) {
        return false;
    }
    for (const Ray& ray : other_star_) {  // only the points across from the edge may be beside both, or the surface would close upon itself
        if (ray.second_point == point || ray.third_point == point) {
            continue;
        }
        const std::uint64_t second = mark_[ray.second_point], third = mark_[ray.third_point];
        if (second == near || third == near) {
            return false;
        }
        if (second == across && third == across && std::ranges::any_of(star_, [&](const Ray& own) {
                return (own.second_point == ray.second_point && own.third_point == ray.third_point) || (own.second_point == ray.third_point && own.third_point == ray.second_point);
            })) {
            return false;
        }
    }
    for (const Ray& ray : star_) {
        if (ray.second_point == onto || ray.third_point == onto) {
            continue;
        }
        const Exact3 out = outward(onto, ray.second_point, ray.third_point);
        if (is_flat(out, onto, ray.second_point, ray.third_point)) {
            if (!ray.flat) {
                return false;
            }
            continue;
        }
        if (!ray.flat && dot(out, ray.out) <= kTurned * std::sqrt(dot(out, out) * dot(ray.out, ray.out))) {
            return false;
        }
        // Many small turns must not become a whole one: it still has to look to where its corners say that the surface does.
        const std::uint32_t taken = std::ranges::find(partners_, ray.own, &Partner::own)->far;
        const auto with = [&](std::uint32_t corner, Exact3 way) { return dot(looks_[corner].normal, way); };
        if (with(taken, out) + with(ray.second, out) + with(ray.third, out) <= 0 && (ray.flat || with(ray.own, ray.out) + with(ray.second, ray.out) + with(ray.third, ray.out) > 0)) {
            return false;
        }
    }
    return true;
}

}  // namespace engine
