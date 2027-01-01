// Edge collapse by quadric errors: Garland and Heckbert, "Surface Simplification Using Quadric Error Metrics" (1997). A point is always moved onto one of its
// neighbours and never to a new place. So every corner that is left is one of the old ones with all that belongs to it, nothing has to be mixed, and seams
// stay closed by themselves: a point on a seam, a border or a hard edge moves only along it, and all its corners at once, each onto its partner on the same side.
#include "engine/render/collapse.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "engine/render/collapser.hpp"
#include "engine/render/nearest.hpp"

namespace engine {

namespace {

constexpr double kEdgeHolds = 3;         // so many times its length squared a border or a seam counts as a surface that stands upright on it
constexpr double kNormals = 0.5, kPictures = 0.5, kColours = 0.5, kBones = 0.5;  // how much a wrong normal, place on a picture, colour or bone counts beside a wrong place
constexpr double kCancels = 1e-14;       // what a quadric says of a place that is on all its planes may be as much as this, for it is the difference of large numbers
constexpr double kShort = 1e-7;          // of two steps that cost the same the shorter one is better

}  // namespace

// What each point stands for at first: the planes of its triangles, and at each edge that has to stay one that stands upright on it.
void Collapser::weigh() {
    for (std::size_t t = 0; t < all_.shape_of.size(); ++t) {
        const std::uint32_t a = triangles_[t].point[0], b = triangles_[t].point[1], c = triangles_[t].point[2];
        ++first_of_piece_[all_.piece_of[a] + 1];
        const Exact3 out = outward(a, b, c);
        if (is_flat(out, a, b, c)) {
            continue;
        }
        const double twice = length(out), share = twice / 6;
        const Exact3 n = out * (1 / twice);
        for (const std::uint32_t point : {a, b, c}) {
            quadrics_[point].add_plane(n, -dot(n, all_.points[a]), share);
            quadrics_[point].weight += share;
        }
    }
    for (std::uint32_t point = 0; point < all_.points.size(); ++point) {
        if (!star(point, star_) || find_edges(point) == 0) {
            continue;
        }
        for (const Edge& edge : edges_) {
            for (const Use& use : std::span(uses_).subspan(edge.first, edge.smooth ? 0 : edge.count)) {
                const Ray& ray = star_[use.place];
                const Exact3 way = all_.points[use.other] - all_.points[point], upright = cross(way, ray.out);
                if (const double size = length(upright); !ray.flat && size > 0) {
                    const Exact3 n = upright * (1 / size);
                    quadrics_[point].add_plane(n, -dot(n, all_.points[point]), kEdgeHolds * dot(way, way));
                }
            }
        }
    }
}

double Collapser::skin_apart(std::uint32_t a, std::uint32_t b) const {  // 0: the same bones just as much, 1: all others
    const auto share = [&](std::uint32_t corner, std::uint8_t bone) {
        int sum = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            sum += skin_[corner].bones[i] == bone ? skin_[corner].shares[i] : 0;
        }
        return sum;
    };
    int apart = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto first = [&](const SkinCorner& one) { return static_cast<std::size_t>(std::ranges::find(one.bones, one.bones[i]) - one.bones.begin()) == i; };
        apart += first(skin_[a]) ? std::max(share(a, skin_[a].bones[i]) - share(b, skin_[a].bones[i]), 0) : 0;
    }
    return apart / 255.0;
}

// The same for what stands in ShapeExtra: how much is lost when this corner looks as a place between three others does, over so much surface.
double Collapser::extra_lost(std::uint32_t own, const std::array<std::uint32_t, 3>& there, const std::array<double, 3>& shares, double area) const {
    const LookExtra& was = extra_[own];
    const auto apart = [&](const auto& of, const auto& before) {  // squared
        double sum = 0;
        for (std::size_t way = 0; way < before.size(); ++way) {
            double off = -before[way];
            for (std::size_t i = 0; i < 3; ++i) {
                off += of(extra_[there[i]])[way] * shares[i];
            }
            sum += off * off;
        }
        return sum;
    };
    return kPictures * kPictures * apart([](const LookExtra& one) { return one.picture; }, was.picture) + kColours * kColours * apart([](const LookExtra& one) { return one.colour; }, was.colour) * area;
}

// The square of how far the point itself is from the surface without it, and how much of what is seen there differs: normals, pictures, bones.
double Collapser::missed(std::uint32_t point, std::uint32_t onto, double& looks) const {
    const Exact3 from = all_.points[point];
    double nearest = kFar;
    looks = 0;
    for (const auto& [own, far] : partners_) {
        NearOnTriangle best{.squared = kFar};
        std::array<std::uint32_t, 3> there{far, far, far};
        for (const Ray& ray : star_) {
            if (ray.own == own && ray.second_point != onto && ray.third_point != onto) {
                if (const NearOnTriangle one = near_on(from, all_.points[onto], all_.points[ray.second_point], all_.points[ray.third_point]); one.squared < best.squared) {
                    best = one, there = {far, ray.second, ray.third};
                }
            }
        }
        if (best.squared == kFar) {  // all of its side goes
            const Exact3 way = all_.points[onto] - from;
            best = {dot(way, way), {1, 0, 0}};
        }
        nearest = std::min(nearest, best.squared);
        Exact3 normal;
        std::array<double, 2> picture{};
        double bones = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            const Look& one = looks_[there[i]];
            normal = normal + one.normal * best.shares[i];
            picture[0] += one.picture[0] * best.shares[i], picture[1] += one.picture[1] * best.shares[i];
            bones += skin_.empty() || best.shares[i] == 0 ? 0 : skin_apart(own, there[i]) * best.shares[i];
        }
        const Look& was = looks_[own];
        const Exact3 turned = unit_or(normal, was.normal) - was.normal, way = all_.points[onto] - from;
        const double slid = (picture[0] - was.picture[0]) * (picture[0] - was.picture[0]) + (picture[1] - was.picture[1]) * (picture[1] - was.picture[1]);
        const double extra = extra_.empty() ? 0 : extra_lost(own, there, best.shares, quadrics_[point].weight);
        looks = std::max(looks, extra + missed_looks_[own] + kNormals * kNormals * dot(turned, turned) * quadrics_[point].weight + kPictures * kPictures * slid + kBones * kBones * bones * bones * dot(way, way));
    }
    return nearest;
}

// The square of how far the new triangles are from the old ones: across a hollow they would be in the air, though every old corner may be near them.
double Collapser::in_the_air(std::uint32_t point, std::uint32_t onto, double enough) const {
    double most = 0;
    for (const Ray& ray : star_) {
        if (ray.second_point == onto || ray.third_point == onto) {
            continue;
        }
        const Exact3 half = (all_.points[onto] + all_.points[ray.second_point]) * 0.5;
        double nearest = kFar;
        for (const Ray& old : star_) {
            nearest = nearest > most ? std::min(nearest, near_on(half, all_.points[point], all_.points[old.second_point], all_.points[old.third_point]).squared) : nearest;
        }
        most = std::max(most, nearest);
        if (most >= enough) {
            break;
        }
    }
    return most;
}

// How differently the new triangles throw the light, over all their surface: normals at the middle of each new edge, against those of the old surface there. What goes may be a narrow strip, and
// yet leave a wide triangle hanging on a corner that looks elsewhere: beside the gap round a door that is a streak of light as long as the door.
double Collapser::shaded_wrong(std::uint32_t point, std::uint32_t onto, double enough) const {
    double sum = 0;
    for (const Ray& ray : star_) {
        const double shine = limits_.shines[shape_of_[ray.own]];
        if (ray.second_point == onto || ray.third_point == onto || shine == 0) {
            continue;
        }
        const Exact3 a = all_.points[onto], b = all_.points[ray.second_point], half = (a + b) * 0.5;
        NearOnTriangle best{.squared = kFar};
        const Ray* under = nullptr;
        for (const Ray& old : star_) {
            if (old.own == ray.own) {
                if (const NearOnTriangle one = near_on(half, all_.points[point], all_.points[old.second_point], all_.points[old.third_point]); one.squared < best.squared) {
                    best = one, under = &old;
                }
            }
        }
        const Exact3 was = looks_[ray.own].normal * best.shares[0] + looks_[under->second].normal * best.shares[1] + looks_[under->third].normal * best.shares[2];
        const Exact3 is = looks_[std::ranges::find(partners_, ray.own, &Partner::own)->far].normal + looks_[ray.second].normal;
        const Exact3 turned = unit_or(is, {}) - unit_or(was, {});
        sum += shine * shine * dot(turned, turned) * length(cross(b - a, all_.points[ray.third_point] - a)) * 0.5;
        if (sum >= enough) {
            break;
        }
    }
    return sum;
}

Collapser::Choice Collapser::best(std::uint32_t point) {
    Choice out;
    if (!star(point, star_) || star_.empty()) {
        return out;
    }
    const std::size_t sharp = find_edges(point);
    if (limits_.borders_stay && std::ranges::any_of(edges_, [](const Edge& one) { return one.count % 2 != 0; })) {
        return out;
    }
    struct Way {
        double cost;
        const Edge* edge;
    };
    std::array<Way, 2 * kMostRound> ways;
    std::size_t count = 0;
    for (const Edge& edge : edges_) {
        if (sharp == 0 || !edge.smooth) {
            ways[count++] = {quadrics_[point].at(all_.points[uses_[edge.first].other]), &edge};
        }
    }
    std::ranges::sort(std::span(ways).first(count), [](const Way& a, const Way& b) { return a.cost != b.cost ? a.cost < b.cost : a.edge->first < b.edge->first; });
    for (const Way& way : std::span(ways).first(count)) {
        if (way.cost >= out.key || way.cost > most_ + kCancels) {
            break;
        }
        const std::uint32_t onto = uses_[way.edge->first].other;
        if (!partners(std::span(uses_).subspan(way.edge->first, way.edge->count), sharp != 0 && sharp != 2)) {  // a point within a line of hard edges stays on it
            continue;
        }
        double looks = 0;
        const double away = missed(point, onto, looks);
        const Exact3 step = all_.points[onto] - all_.points[point];
        const double shorter = kShort * dot(step, step);
        const double least = std::max(way.cost - kCancels, 0.0);
        if (std::max(least, away) + looks <= most_ && std::max(way.cost, away) + looks + shorter < out.key && may(point, onto)) {  // false too if it is no number
            const double off = std::max(away, in_the_air(point, onto, out.key));
            looks += !limits_.shines.empty() ? shaded_wrong(point, onto, out.key) : 0;
            const double cost = std::max(way.cost, off) + looks;
            if (std::max(least, off) + looks <= most_ && cost + shorter < out.key) {
                out = {cost, cost + shorter, onto, looks};
            }
        }
    }
    return out;
}

void Collapser::wish(std::uint32_t point) {
    if (const Choice choice = best(point); choice.onto != kNone) {
        wishes_.push({choice.key, point, ++numbers_[point]});
    } else {
        numbers_[point] = 0;
    }
}

void Collapser::move(std::uint32_t point, std::uint32_t onto) {  // after best(), or what it found is not of this point
    const auto edge = std::ranges::find_if(edges_, [&](const Edge& one) { return uses_[one.first].other == onto; });
    partners(std::span(uses_).subspan(edge->first, edge->count), true);
    const auto step = static_cast<std::uint32_t>(done_.steps.size());
    around_.clear();
    std::uint32_t last = kNone;
    for (const Ray& ray : star_) {
        around_.insert(around_.end(), {ray.second_point, ray.third_point});
        if (ray.second_point == onto || ray.third_point == onto) {
            triangles_[ray.slot / 3].corner[0] = kNone, done_.gone_since[ray.slot / 3] = step;
            --left_, --triangles_of_piece_[all_.piece_of[point]];
            continue;
        }
        triangles_[ray.slot / 3].point[ray.slot % 3] = onto;
        triangles_[ray.slot / 3].corner[ray.slot % 3] = std::ranges::find(partners_, ray.own, &Partner::own)->far;
        last = ray.slot;
    }
    for (const auto& [own, far] : partners_) {
        done_.becomes[own] = far, done_.becomes_since[own] = step;
    }
    // star() has let go of all others, so what hangs on the point are just those, in this order. Those that went now are let go of later.
    if (last != kNone) {
        std::uint32_t end = last;
        while (next_of(end) != kNone) {
            end = next_of(end);
        }
        next_of(end) = first_slot_[onto], first_slot_[onto] = first_slot_[point];
    }
    first_slot_[point] = kNone;
    quadrics_[onto].add(quadrics_[point]);
    point_gone_[point] = 1;
}

void Collapser::drop_piece(std::uint32_t piece) {
    const auto step = static_cast<std::uint32_t>(done_.steps.size());
    for (std::uint32_t i = first_of_piece_[piece]; i < first_of_piece_[piece + 1]; ++i) {
        const std::uint32_t t = by_piece_[i];
        if (!triangles_[t].gone()) {
            triangles_[t].corner[0] = kNone, done_.gone_since[t] = step, --left_;
        }
    }
    done_.piece_since[piece] = step;
}

Collapses Collapser::run() {
    read_looks();
    begin();
    weigh();
    for (std::size_t i = 1; i < first_of_piece_.size(); ++i) {
        triangles_of_piece_[i - 1] = first_of_piece_[i];
        first_of_piece_[i] += first_of_piece_[i - 1];
    }
    by_piece_.resize(all_.shape_of.size());
    std::vector<std::uint32_t> next(first_of_piece_.begin(), first_of_piece_.end());
    for (std::uint32_t t = 0; t < by_piece_.size(); ++t) {
        by_piece_[next[all_.piece_of[triangles_[t].point[0]]]++] = t;
    }
    const auto points = static_cast<std::uint32_t>(all_.points.size());
    for (std::uint32_t point = 0; point < points; ++point) {
        wish(point);
    }
    const auto largest = static_cast<std::uint32_t>(std::ranges::max_element(all_.piece_size) - all_.piece_size.begin());  // without it nothing would be left
    for (std::uint32_t piece = 0; piece < all_.piece_size.size(); ++piece) {
        if (const double cost = all_.piece_size[piece] * all_.piece_size[piece]; piece != largest && cost <= most_) {
            wishes_.push({cost, points + piece, 0});
        }
    }
    double most = 0;
    while (!wishes_.empty() && left_ > limits_.triangles) {
        const Wish top = wishes_.top();
        wishes_.pop();
        if (top.who >= points) {
            const std::uint32_t piece = top.who - points;
            if (triangles_of_piece_[piece] > 0) {
                drop_piece(piece);
                most = std::max(most, top.key);
                done_.steps.push_back({most, static_cast<std::uint32_t>(left_)});
            }
            continue;
        }
        const std::uint32_t point = top.who;
        if (point_gone_[point] != 0 || numbers_[point] != top.number || done_.piece_since[all_.piece_of[point]] != Collapses::kNever) {
            continue;
        }
        const Choice choice = best(point);  // its neighbours may have changed since
        if (choice.onto == kNone) {
            numbers_[point] = 0;
            continue;
        }
        if (choice.key > top.key) {
            wishes_.push({choice.key, point, ++numbers_[point]});
            continue;
        }
        move(point, choice.onto);
        for (const auto& [own, far] : partners_) {
            missed_looks_[far] = std::max(missed_looks_[far], choice.looks);
        }
        most = std::max(most, choice.cost);
        done_.steps.push_back({most, static_cast<std::uint32_t>(left_)});
        around_.push_back(choice.onto);
        std::ranges::sort(around_);
        around_.erase(std::ranges::unique(around_).begin(), around_.end());
        for (const std::uint32_t one : around_) {
            if (numbers_[one] == 0 && one != point) {  // it could not move before; perhaps it can now
                wish(one);
            }
        }
    }
    return std::move(done_);
}

Collapses collapse(std::span<const Shape* const> shapes, const JoinedShapes& all, const CollapseLimits& limits) { return Collapser(shapes, all, limits).run(); }

void Collapses::after(const JoinedShapes& of, std::size_t steps_done, std::vector<std::uint32_t>& corners, std::vector<std::uint32_t>& which) const {
    corners.clear(), which.clear();
    std::vector<std::uint32_t> now(becomes.size(), JoinedShapes::kNone);
    std::vector<std::uint32_t> way;
    const auto follow = [&](std::uint32_t corner) {
        way.clear();
        while (now[corner] == JoinedShapes::kNone && becomes_since[corner] < steps_done) {
            way.push_back(corner);
            corner = becomes[corner];
        }
        const std::uint32_t end = now[corner] != JoinedShapes::kNone ? now[corner] : corner;
        now[corner] = end;
        std::ranges::for_each(way, [&](std::uint32_t one) { now[one] = end; });
        return end;
    };
    for (std::uint32_t t = 0; t < gone_since.size(); ++t) {
        if (gone_since[t] >= steps_done) {
            for (std::size_t k = 0; k < 3; ++k) {
                corners.push_back(follow(of.triangles[3 * std::size_t{t} + k]));
            }
            which.push_back(t);
        }
    }
}

}  // namespace engine
