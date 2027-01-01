#include "engine/render/clusters.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <utility>

#include "engine/render/curve.hpp"
#include "engine/render/exact.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kNone = UINT32_MAX;
constexpr std::size_t kLooks = 48;     // so many triangles of one corner are looked at; with a fan of a million round it a cluster needs no more to go on
constexpr double kNoCone = 0.995;      // of a wider one than 84 degrees nothing is ever sure to be turned away
constexpr float kFarther = 1.000001F;  // more than rounding may take away

float no_less(double v) {  // a float that is not smaller
    const auto out = static_cast<float>(std::min(v, static_cast<double>(std::numeric_limits<float>::max())));
    return static_cast<double>(out) < v ? std::nextafter(out, std::numeric_limits<float>::max()) : out;
}
Vec3 rounded(Exact3 v) { return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)}; }

class Clustering {
public:
    explicit Clustering(const Shape& shape);
    Clusters run();
    std::uint64_t looks() const { return read_; }

private:
    void add(std::uint32_t triangle);
    std::uint32_t next();
    std::uint32_t beside();
    void line_up();
    static std::uint32_t end_of(std::vector<std::uint32_t>& way, std::uint32_t from);
    void close();
    Exact3 at(std::uint32_t corner) const { return exact(shape_.corners[corner].at); }
    Exact3 middle_of(std::uint32_t triangle) const { return middles_[triangle]; }
    std::uint32_t corner(std::uint32_t triangle, std::size_t k) const { return shape_.triangles[3 * std::size_t{triangle} + k]; }

    const Shape& shape_;
    Clusters out_;
    Cluster now_;
    std::vector<std::uint32_t> first_, end_, at_;  // of each corner those of its triangles that are not in a cluster yet, as far as has been seen
    std::vector<std::uint32_t> left_;              // of each corner how many those are
    std::vector<Exact3> middles_;
    std::vector<std::uint8_t> is_in_;              // of each triangle: whether it is in a cluster
    std::vector<std::uint8_t> place_;              // of each corner: its number in this cluster, or kOut
    std::vector<std::uint32_t> near_;              // triangles that share a corner with this cluster
    std::vector<std::uint32_t> is_near_;           // of each triangle: with which cluster it was put there
    Exact3 sum_, looks_;                           // of the middles of its triangles, and of their normals, each as long as twice its area
    // All triangles along a curve through space. Of each place on it the next one, itself included, whose triangle is not in a cluster yet, or a shorter way there; and the same backwards.
    std::vector<std::uint32_t> on_curve_, place_on_it_, after_, before_;
    std::uint32_t last_ = 0;                       // the triangle that came last
    double reach_ = 0;                             // the square of how far from its middle a cluster looks for more when nothing hangs on it any more
    std::uint32_t from_start_ = 0;
    std::uint64_t read_ = 0;                       // entries of at_
    static constexpr std::uint8_t kOut = 255;
};

Clustering::Clustering(const Shape& shape) : shape_(shape) {
    const std::size_t corners = shape.corners.size(), triangles = shape.triangles.size() / 3;
    first_.assign(corners, 0), end_.assign(corners, 0), at_.resize(shape.triangles.size());
    for (const std::uint32_t one : shape.triangles) {
        ++end_[one];
    }
    std::uint32_t before = 0;
    for (std::size_t i = 0; i < corners; ++i) {
        const std::uint32_t count = end_[i];
        first_[i] = end_[i] = before, before += count;
    }
    for (std::size_t i = 0; i < shape.triangles.size(); ++i) {
        at_[end_[shape.triangles[i]]++] = static_cast<std::uint32_t>(i / 3);
    }
    left_.reserve(corners);
    for (std::size_t i = 0; i < corners; ++i) {
        left_.push_back(end_[i] - first_[i]);
    }
    middles_.reserve(triangles);
    for (std::uint32_t t = 0; t < triangles; ++t) {
        middles_.push_back((at(corner(t, 0)) + at(corner(t, 1)) + at(corner(t, 2))) * (1.0 / 3));
    }
    line_up();
    is_in_.assign(triangles, 0), is_near_.assign(triangles, kNone), place_.assign(corners, kOut);
}

Exact3 normal_of(const Shape& shape, std::uint32_t triangle) {
    const auto at = [&](std::size_t k) { return exact(shape.corners[shape.triangles[3 * std::size_t{triangle} + k]].at); };
    return cross(at(1) - at(0), at(2) - at(0));
}

void Clustering::line_up() {
    const auto triangles = static_cast<std::uint32_t>(middles_.size());
    constexpr double kBeyond = std::numeric_limits<double>::infinity();
    Exact3 low{kBeyond, kBeyond, kBeyond}, high = low * -1;
    double area = 0;
    for (std::uint32_t t = 0; t < triangles; ++t) {
        const Exact3 one = middles_[t];
        low = {std::min(low.x, one.x), std::min(low.y, one.y), std::min(low.z, one.z)}, high = {std::max(high.x, one.x), std::max(high.y, one.y), std::max(high.z, one.z)};
        area += length(normal_of(shape_, t)) / 2;
    }
    reach_ = triangles > 0 ? area / triangles * kClusterTriangles : 0;  // a usual full cluster is a patch about so large
    const double size = std::max({high.x - low.x, high.y - low.y, high.z - low.z});
    std::vector<std::pair<std::uint64_t, std::uint32_t>> order;
    order.reserve(triangles);
    for (std::uint32_t t = 0; t < triangles; ++t) {
        order.emplace_back(size > 0 ? place_on_curve((middles_[t] - low) * (1 / size)) : 0, t);
    }
    std::ranges::sort(order);
    on_curve_.reserve(triangles), place_on_it_.resize(triangles), after_.reserve(triangles + 1), before_.reserve(triangles + 1);
    for (std::uint32_t i = 0; i < triangles; ++i) {
        on_curve_.push_back(order[i].second), place_on_it_[order[i].second] = i;
    }
    for (std::uint32_t i = 0; i <= triangles; ++i) {  // one more at the end of after_, and one at the beginning of before_, which are never taken
        after_.push_back(i), before_.push_back(i);
    }
}

std::uint32_t Clustering::end_of(std::vector<std::uint32_t>& way, std::uint32_t from) {
    while (way[from] != from) {
        from = way[from] = way[way[from]];
    }
    return from;
}

// The nearest of a few that lie near the last one on the curve, if it looks to about the same side and is not too far away. kNone if there is none.
std::uint32_t Clustering::beside() {
    constexpr int kEachWay = 6;
    const Exact3 middle = sum_ * (1.0 / now_.triangles);
    std::uint32_t best = kNone;
    double nearest = reach_;
    const auto ask = [&](std::uint32_t one) {
        std::uint32_t brings = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            brings += place_[corner(one, k)] == kOut ? 1 : 0;
        }
        const Exact3 way = middle_of(one) - middle;
        if (const double away = dot(way, way); now_.corners + brings <= kClusterCorners && away < nearest && dot(normal_of(shape_, one), looks_) >= 0) {
            best = one, nearest = away;
        }
    };
    const auto count = static_cast<std::uint32_t>(on_curve_.size());
    std::uint32_t at = place_on_it_[last_];
    for (int i = 0; i < kEachWay && (at = end_of(after_, at)) < count; ++i, ++at) {
        ask(on_curve_[at]);
    }
    at = place_on_it_[last_] + 1;  // in before_ place i is i + 1
    for (int i = 0; i < kEachWay && (at = end_of(before_, at)) > 0; ++i, --at) {
        ask(on_curve_[at - 1]);
    }
    return best;
}

void Clustering::add(std::uint32_t triangle) {
    std::array<std::uint8_t, 3> places{};
    is_in_[triangle] = 1, last_ = triangle;
    after_[place_on_it_[triangle]] = place_on_it_[triangle] + 1, before_[place_on_it_[triangle] + 1] = place_on_it_[triangle];
    for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t one = corner(triangle, k);
        --left_[one];
        if (place_[one] == kOut) {
            place_[one] = static_cast<std::uint8_t>(now_.corners++);
            out_.corners.push_back(one);
            // Takes a few of those that are in no cluster yet, and lets go of the others on the way there. What comes after stays where it is, so nothing is let go of twice.
            std::array<std::uint32_t, kLooks> taken;
            std::uint32_t count = 0, i = first_[one];
            for (; i < end_[one] && count < kLooks; ++i) {
                const std::uint32_t other = at_[i];
                ++read_;
                if (is_in_[other] == 0) {
                    taken[count++] = other;
                    if (is_near_[other] != out_.clusters.size()) {
                        is_near_[other] = static_cast<std::uint32_t>(out_.clusters.size());
                        near_.push_back(other);
                    }
                }
            }
            first_[one] = i - count;
            std::ranges::copy(std::span(taken).first(count), at_.begin() + first_[one]);
        }
        places[k] = place_[one];
    }
    out_.triangles.push_back(places);
    sum_ = sum_ + middle_of(triangle), looks_ = looks_ + normal_of(shape_, triangle);
    ++now_.triangles;
}

// The one that brings the fewest new corners, and of those the nearest to the middle. kNone if none has room.
std::uint32_t Clustering::next() {
    std::erase_if(near_, [&](std::uint32_t one) { return is_in_[one] != 0; });
    const Exact3 middle = sum_ * (1.0 / now_.triangles);
    std::uint32_t best = kNone, fewest = 4;
    double nearest = 0;
    for (const std::uint32_t one : near_) {
        std::uint32_t brings = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            brings += place_[corner(one, k)] == kOut ? 1 : 0;
        }
        if (now_.corners + brings > kClusterCorners || brings > fewest) {
            continue;
        }
        const Exact3 way = middle_of(one) - middle;
        if (const double away = dot(way, way); brings < fewest || away < nearest) {
            best = one, fewest = brings, nearest = away;
        }
    }
    return best;
}

void Clustering::close() {
    const auto corners = std::span(out_.corners).subspan(now_.first_corner);
    // A ball round the two that are farthest apart along one axis, made larger for every corner that is out of it: Ritter, "An Efficient Bounding Sphere" (1990).
    std::array<std::uint32_t, 6> ends;
    ends.fill(corners[0]);
    for (const std::uint32_t one : corners) {
        const Vec3 p = shape_.corners[one].at;
        ends[0] = p.x < shape_.corners[ends[0]].at.x ? one : ends[0], ends[1] = p.x > shape_.corners[ends[1]].at.x ? one : ends[1];
        ends[2] = p.y < shape_.corners[ends[2]].at.y ? one : ends[2], ends[3] = p.y > shape_.corners[ends[3]].at.y ? one : ends[3];
        ends[4] = p.z < shape_.corners[ends[4]].at.z ? one : ends[4], ends[5] = p.z > shape_.corners[ends[5]].at.z ? one : ends[5];
    }
    Exact3 middle;
    double radius = -1;
    for (std::size_t i = 0; i < 6; i += 2) {
        if (const double half = length(at(ends[i + 1]) - at(ends[i])) * 0.5; half > radius) {
            radius = half, middle = (at(ends[i]) + at(ends[i + 1])) * 0.5;
        }
    }
    for (const std::uint32_t one : corners) {
        if (const Exact3 way = at(one) - middle; length(way) > radius) {
            const double away = length(way), larger = (radius + away) * 0.5;
            middle = middle + way * ((larger - radius) / away), radius = larger;
        }
    }
    now_.middle = rounded(middle);
    radius = 0;
    for (const std::uint32_t one : corners) {  // once more, from the middle as a float has it
        radius = std::max(radius, length(at(one) - exact(now_.middle)));
    }
    now_.radius = no_less(radius);

    Exact3 sum;
    std::array<Exact3, kClusterTriangles> normals;
    std::size_t count = 0;
    for (const std::array<std::uint8_t, 3>& one : std::span(out_.triangles).subspan(now_.first_triangle)) {
        const Exact3 a = at(corners[one[0]]), out = cross(at(corners[one[1]]) - a, at(corners[one[2]]) - a);
        if (dot(out, out) > 0) {  // one that is a line is never seen
            normals[count] = unit_or(out, {});
            sum = sum + normals[count++];
        }
    }
    now_.axis = rounded(unit_or(sum, {0, 1, 0}));
    double least = 1;
    const Exact3 axis = unit_or(exact(now_.axis), {});
    for (const Exact3 normal : std::span(normals).first(count)) {
        least = std::min(least, dot(normal, axis));
    }
    const double spread = least > 0 ? std::sqrt(std::max(1 - least * least, 0.0)) : 1;
    now_.spread = spread < kNoCone ? no_less(spread + 1e-6) : 1;  // the axis is a float and not quite of length 1

    std::ranges::for_each(corners, [&](std::uint32_t one) { place_[one] = kOut; });
    out_.clusters.push_back(now_);
    now_ = {.first_corner = static_cast<std::uint32_t>(out_.corners.size()), .first_triangle = static_cast<std::uint32_t>(out_.triangles.size()), .middle = {}};
    near_.clear(), sum_ = {}, looks_ = {};
}

Clusters Clustering::run() {
    const auto count = static_cast<std::uint32_t>(is_in_.size());
    out_.triangles.reserve(count);
    std::uint32_t narrow = kNone;  // a triangle next to the last cluster, in the narrowest corner that is left, so that the next one leaves no crumbs there
    while (true) {
        std::uint32_t one = narrow;
        narrow = kNone;
        while (one == kNone && from_start_ < count) {
            one = is_in_[from_start_] == 0 ? from_start_ : kNone;
            from_start_ += one == kNone ? 1 : 0;
        }
        if (one == kNone) {
            return std::move(out_);
        }
        while (one != kNone && now_.triangles < kClusterTriangles) {
            add(one);
            one = next();
            one = one == kNone && now_.triangles < kClusterTriangles ? beside() : one;
        }
        std::erase_if(near_, [&](std::uint32_t other) { return is_in_[other] != 0; });
        std::uint32_t fewest = kNone;
        for (const std::uint32_t other : near_) {
            if (const std::uint32_t left = left_[corner(other, 0)] + left_[corner(other, 1)] + left_[corner(other, 2)]; left < fewest) {
                fewest = left, narrow = other;
            }
        }
        close();
    }
}

}  // namespace

Clusters clusters_of(const Shape& shape, std::uint64_t* looks) {
    must_fit(shape);
    Clustering all(shape);
    Clusters out = all.run();
    if (looks != nullptr) {
        *looks = all.looks();
    }
    return out;
}

// From anywhere in the ball, d away from the eye, every direction within the cone has to lead away from the eye. With a for the angle between the axis and the way to the ball's middle, and s for
// that of the cone, this is d cos(a + s) >= radius; and cos(a) - sin(s) is never more than cos(a + s) as long as a + s is less than a right angle.
bool is_turned_away(const Cluster& cluster, Vec3 eye) {
    const Exact3 way = exact(cluster.middle) - exact(eye);
    return cluster.spread < 1 && dot(way, exact(cluster.axis)) > (static_cast<double>(cluster.spread) * length(way) + static_cast<double>(cluster.radius)) * static_cast<double>(kFarther);
}

}  // namespace engine
