#include "country/joints.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/world.hpp"

namespace {

constexpr double kSamePlace = 6;     // ends this close belong to one junction
constexpr double kOnRoad = 3.5;      // and a road this close runs through it
constexpr double kLevelWith = 1.6;
constexpr double kFarthestStop = 24;
constexpr double kMargin = 30;       // beyond the region's edge

bool carries_cars(RoadKind kind) { return kind == RoadKind::paved || kind == RoadKind::dirt || kind == RoadKind::ramp; }

double carriageway(RoadKind kind) { return kind == RoadKind::paved ? 4 : kind == RoadKind::ramp ? 3 : half_width_of(kind); }

struct Spot {
    double x, z, height;
};

std::size_t nearest(const Highway& road, double x, double z) {
    const auto away = [&](const RoadPoint& p) { return std::hypot(p.x - x, p.z - z); };
    return static_cast<std::size_t>(std::ranges::min_element(road.points, {}, away) - road.points.begin());
}

bool near_box(const Highway& road, double x, double z) { return x > road.x0 && x < road.x1 && z > road.z0 && z < road.z1; }

// Where two paved roads cross without either of them ending there.
std::vector<Spot> crossings(const Highway& a, const Highway& b) {
    std::vector<Spot> found;
    if (a.x1 < b.x0 || b.x1 < a.x0 || a.z1 < b.z0 || b.z1 < a.z0) {
        return found;
    }
    constexpr std::size_t kFromEnd = 12;
    for (std::size_t i = kFromEnd; i + kFromEnd < a.points.size();) {
        const RoadPoint& p = a.points[i];
        const std::size_t k = nearest(b, p.x, p.z);
        const double away = std::hypot(b.points[k].x - p.x, b.points[k].z - p.z);
        if (away < 0.8 && k >= kFromEnd && k + kFromEnd < b.points.size() && std::abs(b.points[k].height - p.height) < kLevelWith) {
            found.push_back({p.x, p.z, p.height});
            i += 40;
        } else {
            i += std::max<std::size_t>(1, static_cast<std::size_t>(away / 1.5));  // points lie about a block apart
        }
    }
    return found;
}

std::optional<Joint> joint_at(const Atlas& atlas, const std::vector<std::shared_ptr<const Highway>>& roads, const Spot& spot) {
    Joint joint{spot.x, spot.z, spot.height, JointKind::bend, {}, 0};
    for (const auto& road : roads) {
        if (!carries_cars(road->kind) || !near_box(*road, spot.x, spot.z)) {
            continue;
        }
        const std::size_t at = nearest(*road, spot.x, spot.z), last = road->points.size() - 1;
        const RoadPoint& p = road->points[at];
        if (std::hypot(p.x - spot.x, p.z - spot.z) > kOnRoad || std::abs(p.height - spot.height) > kLevelWith) {
            continue;
        }
        constexpr std::size_t kLook = 12, kLeast = 8;
        for (const int way : {1, -1}) {
            const std::size_t left = way > 0 ? last - at : at;
            if (left < kLeast) {
                continue;
            }
            const std::size_t look = std::min(kLook, left);
            const RoadPoint& q = road->points[way > 0 ? at + look : at - look];
            const double length = std::hypot(q.x - p.x, q.z - p.z);
            joint.arms.push_back({road, at, way, (q.x - p.x) / length, (q.z - p.z) / length, false, 0, carriageway(road->kind)});
        }
    }
    const auto cosine = [](const JointArm& a, const JointArm& b) { return a.out_x * b.out_x + a.out_z * b.out_z; };
    constexpr double kStraight = -0.95;
    if (joint.arms.size() < 2 || (joint.arms.size() == 2 && cosine(joint.arms[0], joint.arms[1]) < kStraight)) {
        return std::nullopt;
    }
    // The two paved arms that come nearest to one straight road have priority; all others give way.
    const JointArm *first = nullptr, *second = nullptr;
    double straightest = 2;
    for (const JointArm& a : joint.arms) {
        for (const JointArm& b : joint.arms) {
            // A road that runs through is preferred to two that happen to line up.
            const double score = cosine(a, b) - (a.road == b.road ? 0.5 : 0);
            if (&a < &b && a.road->kind == RoadKind::paved && b.road->kind == RoadKind::paved && score < straightest) {
                straightest = score;
                first = &a;
                second = &b;
            }
        }
    }
    double closest = -1;
    for (JointArm& a : joint.arms) {
        a.gives_way = &a != first && &a != second;
        a.stop = a.half + 2;
        for (const JointArm& b : joint.arms) {
            if (&a == &b) {
                continue;
            }
            closest = std::max(closest, cosine(a, b));
            // Walk outwards until this arm is clear of the other one.
            for (double t = a.stop; t <= kFarthestStop; t += 1) {
                const auto by = static_cast<std::size_t>(t);
                const std::size_t left = a.way > 0 ? a.road->points.size() - 1 - a.point : a.point;
                const RoadPoint& p = a.road->points[by >= left ? (a.way > 0 ? a.road->points.size() - 1 : 0) : a.way > 0 ? a.point + by : a.point - by];
                double away = 1e9;
                const std::size_t end = b.way > 0 ? b.road->points.size() - 1 - b.point : b.point;
                for (std::size_t k = 0; k <= std::min<std::size_t>(end, 34); ++k) {
                    const RoadPoint& q = b.road->points[b.way > 0 ? b.point + k : b.point - k];
                    away = std::min(away, std::hypot(p.x - q.x, p.z - q.z));
                }
                if (away < a.half + b.half + 0.5) {
                    a.stop = t + 1;
                }
            }
        }
        joint.reach = std::max(joint.reach, a.stop);
    }
    joint.reach = std::min(joint.reach, kFarthestStop) + 3;
    const auto paved = std::ranges::count_if(joint.arms, [](const JointArm& a) { return a.road->kind == RoadKind::paved; });
    const int rx = static_cast<int>(std::floor(spot.x / region_size)), rz = static_cast<int>(std::floor(spot.z / region_size));
    const auto village = atlas.village(rx, rz);
    const bool in_village = village && std::hypot(village->x - spot.x, village->z - spot.z) < kSamePlace;
    constexpr double kForked = 0.64;  // the cosine of about 50 degrees
    if (paved >= 4 && in_village) {
        joint.kind = JointKind::roundabout;
        for (JointArm& a : joint.arms) {
            a.gives_way = true;
        }
    } else if (joint.arms.size() == 2) {
        joint.kind = JointKind::bend;
    } else if (joint.arms.size() >= 4) {
        joint.kind = JointKind::crossroads;
    } else {
        joint.kind = closest > kForked ? JointKind::fork : JointKind::tee;
    }
    return joint;
}

}  // namespace

std::vector<Joint> joints_in(const Atlas& atlas, int region_x, int region_z) {
    const auto roads = atlas.roads(region_x, region_z);
    const double x0 = region_x * region_size - kMargin, z0 = region_z * region_size - kMargin;
    const double x1 = x0 + region_size + 2 * kMargin, z1 = z0 + region_size + 2 * kMargin;
    std::vector<Spot> spots;
    const auto add = [&](const Spot& spot) {
        const bool known = std::ranges::any_of(spots, [&](const Spot& s) { return std::hypot(s.x - spot.x, s.z - spot.z) < kSamePlace; });
        if (!known && spot.x > x0 && spot.x < x1 && spot.z > z0 && spot.z < z1) {
            spots.push_back(spot);
        }
    };
    // Paved ends first, so that a village's junction lies exactly in its middle.
    for (const RoadKind kind : {RoadKind::paved, RoadKind::ramp, RoadKind::dirt}) {
        for (const auto& road : roads) {
            if (road->kind == kind) {
                for (const RoadPoint* end : {&road->points.front(), &road->points.back()}) {
                    add({end->x, end->z, end->height});
                }
            }
        }
    }
    for (std::size_t i = 0; i < roads.size(); ++i) {
        for (std::size_t k = i + 1; k < roads.size(); ++k) {
            if (roads[i]->kind == RoadKind::paved && roads[k]->kind == RoadKind::paved) {
                std::ranges::for_each(crossings(*roads[i], *roads[k]), add);
            }
        }
    }
    std::vector<Joint> found;
    for (const Spot& spot : spots) {
        if (auto joint = joint_at(atlas, roads, spot)) {
            found.push_back(std::move(*joint));
        }
    }
    return found;
}
