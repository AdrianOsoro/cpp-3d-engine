#include "metro/streets.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "core/noise.hpp"

namespace cityplan {

namespace {

constexpr double kTurn = 2 * std::numbers::pi;
constexpr double kPostEvery = 11;      // lamps and trees along a kerb
constexpr double kPostsFromStop = 6;   // none nearer to a crossing

double angle_of(double x, double z) { return std::fmod(std::atan2(x, -z) + kTurn, kTurn); }  // clockwise from north

}  // namespace

Edge::Place Edge::at(double distance) const {
    const double d = std::clamp(distance, 0.0, length());
    const auto after = std::ranges::upper_bound(travelled, d);
    const auto i = std::min(static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, after - travelled.begin() - 1)), middle.size() - 2);
    const Point &a = middle[i], &b = middle[i + 1];
    const double step = travelled[i + 1] - travelled[i], t = (d - travelled[i]) / step;
    return {lerp(a.x, b.x, t), lerp(a.z, b.z, t), (b.x - a.x) / step, (b.z - a.z) / step};
}

Edge make_edge(int from, int to, StreetClass kind, std::vector<Point> through) {
    Edge edge{from, to, kind, false, {}, {}};
    for (const Point& p : through) {
        if (edge.middle.empty()) {
            edge.travelled.push_back(0);
        } else {
            const double step = std::hypot(p.x - edge.middle.back().x, p.z - edge.middle.back().z);
            if (step < 1e-6) {
                continue;
            }
            edge.travelled.push_back(edge.travelled.back() + step);
        }
        edge.middle.push_back(p);
    }
    return edge;
}

void finish_graph(StreetGraph& graph) {
    graph.arms.clear();
    for (int n = 0; n < static_cast<int>(graph.nodes.size()); ++n) {
        Node& node = graph.nodes[static_cast<std::size_t>(n)];
        std::vector<Arm> arms;
        for (int e = 0; e < static_cast<int>(graph.edges.size()); ++e) {
            const Edge& edge = graph.edges[static_cast<std::size_t>(e)];
            constexpr double kLookAhead = 12;
            if (edge.from == n) {
                const auto p = edge.at(kLookAhead);
                arms.push_back({n, e, true, angle_of(p.x - node.x, p.z - node.z), 0, 0});
            }
            if (edge.to == n) {
                const auto p = edge.at(edge.length() - kLookAhead);
                arms.push_back({n, e, false, angle_of(p.x - node.x, p.z - node.z), 0, 0});
            }
        }
        std::ranges::sort(arms, {}, &Arm::angle);
        // A road is clear once its own edge lies beyond the edge of every other.
        if (arms.size() > 1) {
            for (Arm& arm : arms) {
                const Edge& mine = graph.edges[static_cast<std::size_t>(arm.edge)];
                for (const Arm& other : arms) {
                    const double bend = std::abs(std::remainder(arm.angle - other.angle, kTurn));
                    if (&arm == &other || bend > 0.9 * std::numbers::pi) {
                        continue;  // the same street, carrying on
                    }
                    const Edge& its = graph.edges[static_cast<std::size_t>(other.edge)];
                    const double room = widths_of(mine.kind).road + widths_of(its.kind).road;
                    const double sharp = bend < std::numbers::pi / 2 - 0.05 ? room : widths_of(its.kind).road;
                    for (double d = 0; d < mine.length() / 2; d += 0.5) {
                        const auto p = mine.at(arm.at_start ? d : mine.length() - d);
                        const bool near = std::ranges::any_of(its.middle, [&](const Point& q) { return std::hypot(p.x - q.x, p.z - q.z) < sharp; });
                        if (near) {
                            arm.clear = std::max(arm.clear, d + 0.5);
                        }
                    }
                }
                arm.stop = arm.clear + kStopAfter;
            }
        }
        node.arms.clear();
        for (const Arm& arm : arms) {
            node.arms.push_back(static_cast<int>(graph.arms.size()));
            graph.arms.push_back(arm);
        }
    }
}

namespace {

// Where the free part of an edge begins and ends, between the crossings at its ends.
std::pair<double, double> free_part(const StreetGraph& graph, int edge) {
    double from = 0, to = graph.edges[static_cast<std::size_t>(edge)].length();
    for (const Arm& arm : graph.arms) {
        if (arm.edge == edge && arm.stop > 0) {
            (arm.at_start ? from : to) = arm.at_start ? arm.stop : to - arm.stop;
        }
    }
    return {from, to};
}

Dir nearest_dir(double x, double z) { return std::abs(x) > std::abs(z) ? (x > 0 ? Dir::east : Dir::west) : (z > 0 ? Dir::south : Dir::north); }

}  // namespace

std::vector<Post> street_posts(const StreetGraph& graph) {
    std::vector<Post> posts;
    for (int e = 0; e < static_cast<int>(graph.edges.size()); ++e) {
        const Edge& edge = graph.edges[static_cast<std::size_t>(e)];
        const Widths w = widths_of(edge.kind);
        const auto [from, to] = free_part(graph, e);
        int n = 0;
        for (double d = from + kPostsFromStop; d <= to - kPostsFromStop; d += kPostEvery, ++n) {
            const auto p = edge.at(d);
            for (const double side : {-1.0, 1.0}) {
                const double off = side * (w.road + 0.5);  // the row next to the kerb
                posts.push_back({p.x - p.along_z * off, p.z + p.along_x * off, nearest_dir(p.along_z * side, -p.along_x * side), n % 2 != 0});
            }
        }
    }
    return posts;
}

std::vector<Pavement> free_pavement(const StreetGraph& graph, double least_length) {
    std::vector<Pavement> found;
    constexpr double kRoundPost = 1.5;
    for (int e = 0; e < static_cast<int>(graph.edges.size()); ++e) {
        const Edge& edge = graph.edges[static_cast<std::size_t>(e)];
        const Widths w = widths_of(edge.kind);
        const auto [from, to] = free_part(graph, e);
        const auto add = [&](double a, double b) {
            if (b - a < least_length) {
                return;
            }
            const auto p = edge.at((a + b) / 2);
            for (const bool right : {false, true}) {
                const double off = (right ? 1 : -1) * (w.road + 0.5);
                found.push_back({e, right, a, b, p.x - p.along_z * off, p.z + p.along_x * off, p.along_x, p.along_z, nearest_dir(p.along_z * (right ? 1 : -1), -p.along_x * (right ? 1 : -1))});
            }
        };
        // The same steps as street_posts().
        double last = from;
        for (double d = from + kPostsFromStop; d <= to - kPostsFromStop; d += kPostEvery) {
            add(last, d - kRoundPost);
            last = d + kRoundPost;
        }
        add(last, to);
    }
    return found;
}

// ---- Painting ----

namespace {

struct Near {
    double off = 1e9;  // to the middle line of the edge that wins here
    double along = 0;
    int edge = -1;
    bool paved = false;
};

void paint_streets(const StreetGraph& graph, Map<Surface>& surface, Map<Near>& nearest) {
    for (int e = 0; e < static_cast<int>(graph.edges.size()); ++e) {
        const Edge& edge = graph.edges[static_cast<std::size_t>(e)];
        const Widths w = widths_of(edge.kind);
        const int reach = static_cast<int>(std::ceil(w.kerb)) + 1;
        for (std::size_t i = 0; i + 1 < edge.middle.size(); ++i) {
            const Point &a = edge.middle[i], &b = edge.middle[i + 1];
            const double step = edge.travelled[i + 1] - edge.travelled[i], ax = (b.x - a.x) / step, az = (b.z - a.z) / step;
            for (int z = static_cast<int>(a.z) - reach; z <= static_cast<int>(a.z) + reach; ++z) {
                for (int x = static_cast<int>(a.x) - reach; x <= static_cast<int>(a.x) + reach; ++x) {
                    if (!Map<int>::inside(x, z)) {
                        continue;
                    }
                    const double px = x + 0.5 - a.x, pz = z + 0.5 - a.z;
                    const double along = std::clamp(px * ax + pz * az, 0.0, step);
                    const double off = std::hypot(px - ax * along, pz - az * along);
                    if (off > w.kerb) {
                        continue;
                    }
                    // Roads beat pavements, and among roads the one whose middle is nearest wins.
                    Near& best = nearest(x, z);
                    const bool road = off <= w.road;
                    if (best.edge < 0 || (road && !best.paved) || (road == best.paved && off < best.off)) {
                        const bool left = px * az - pz * ax > 0;
                        best = {left ? -off : off, edge.travelled[i] + along, e, road};
                        best.off = std::abs(best.off);
                        surface(x, z) = road ? Surface::road : Surface::pavement;
                    }
                }
            }
        }
    }
    // Lines and zebra crossings, on roads that are clear of the others.
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const Near& here = nearest(x, z);
            if (!here.paved) {
                continue;
            }
            const Edge& edge = graph.edges[static_cast<std::size_t>(here.edge)];
            const bool wide = edge.kind == StreetClass::boulevard;
            bool plain = true;
            Surface mark = Surface::road;
            for (const Arm& arm : graph.arms) {
                if (arm.edge != here.edge || arm.stop <= 0) {
                    continue;
                }
                const double d = arm.at_start ? here.along : edge.length() - here.along;
                if (d < arm.stop + 0.8) {
                    plain = false;
                }
                if (d >= arm.clear + kZebraFrom && d < arm.clear + kZebraTo) {
                    mark = static_cast<int>(here.off + 0.5) % 2 == 0 ? Surface::zebra : Surface::road;
                } else if (d >= arm.clear + kZebraTo + 0.4 && d < arm.clear + kZebraTo + 1.4 && here.off > 0.6) {
                    mark = Surface::stop;
                }
            }
            if (plain) {
                const bool dash = std::fmod(here.along, 8) < 5;
                if (wide) {
                    mark = here.off < 0.7 ? Surface::median : (here.off >= 5.5 && here.off < 6.5 && dash) || (here.off >= 9.7 && here.off < 10.7) ? Surface::line : Surface::road;
                } else {
                    mark = here.off < 0.5 && dash ? Surface::line : Surface::road;
                }
            }
            surface(x, z) = mark;
        }
    }
}

// ---- Plots ----

// Fills the land between the streets with rectangles, the largest first, each with a front on a street.
void place_areas(CityStreets& city) {
    constexpr int kLargest = 48, kSmallest = 17, kShallowest = 13, kGap = 2, kFarthestFront = 13;
    Map<unsigned char> blocked;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            blocked(x, z) = city.surface(x, z) != Surface::open;
        }
    }
    const auto reach_of = [&](int x, int z, Dir d) {
        int n = 0;
        while (n <= kFarthestFront && Map<int>::inside(x + dx(d) * (n + 1), z + dz(d) * (n + 1)) && city.surface(x + dx(d) * (n + 1), z + dz(d) * (n + 1)) == Surface::open) {
            ++n;
        }
        const int px = x + dx(d) * (n + 1), pz = z + dz(d) * (n + 1);
        return Map<int>::inside(px, pz) && city.surface(px, pz) == Surface::pavement ? n : kFarthestFront + 1;
    };
    while (true) {
        // Largest square-ish rectangle of free land, by the usual growing of runs, row by row.
        std::vector<int> tall(static_cast<std::size_t>(region_size), 0);
        Area best{};
        double most = 0;
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                int& t = tall[static_cast<std::size_t>(x)];
                t = blocked(x, z) ? 0 : std::min(t + 1, kLargest);
            }
            for (int x0 = 0; x0 < region_size; ++x0) {
                int low = kLargest;
                for (int x1 = x0; x1 < std::min(region_size, x0 + kLargest); ++x1) {
                    low = std::min(low, tall[static_cast<std::size_t>(x1)]);
                    if (low < kShallowest) {
                        break;
                    }
                    const int w = x1 - x0 + 1;
                    if (w < kShallowest || std::max(w, low) < kSmallest || std::max(w, low) > 2.4 * std::min(w, low)) {
                        continue;
                    }
                    const double size = static_cast<double>(w) * low;
                    if (size <= most) {
                        continue;
                    }
                    const Area area{x0, z - low + 1, x1, z, Dir::north, Zone::edge, -1};
                    bool open = false;
                    for (const Dir d : all_dirs) {
                        const int mx = (area.x0 + area.x1) / 2, mz = (area.z0 + area.z1) / 2;
                        const int fx = d == Dir::east ? area.x1 : d == Dir::west ? area.x0 : mx, fz = d == Dir::south ? area.z1 : d == Dir::north ? area.z0 : mz;
                        open = open || reach_of(fx, fz, d) <= kFarthestFront;
                    }
                    if (open) {
                        most = size, best = area;
                    }
                }
            }
        }
        if (most == 0) {
            break;
        }
        // It faces the nearest street, and boulevards rather than others.
        int nearest = kFarthestFront + 1;
        for (const Dir d : all_dirs) {
            const int mx = (best.x0 + best.x1) / 2, mz = (best.z0 + best.z1) / 2;
            const int fx = d == Dir::east ? best.x1 : d == Dir::west ? best.x0 : mx, fz = d == Dir::south ? best.z1 : d == Dir::north ? best.z0 : mz;
            const int n = reach_of(fx, fz, d);
            if (n < nearest) {
                nearest = n, best.front = d;
            }
        }
        for (int z = std::max(0, best.z0 - kGap); z <= std::min(region_size - 1, best.z1 + kGap); ++z) {
            for (int x = std::max(0, best.x0 - kGap); x <= std::min(region_size - 1, best.x1 + kGap); ++x) {
                blocked(x, z) = 1;
            }
        }
        for (int z = best.z0; z <= best.z1; ++z) {
            for (int x = best.x0; x <= best.x1; ++x) {
                city.surface(x, z) = Surface::plot;
            }
        }
        // The forecourt: straight out from the front to the pavement.
        const bool along_x = best.front == Dir::north || best.front == Dir::south;
        for (int i = along_x ? best.x0 : best.z0; i <= (along_x ? best.x1 : best.z1); ++i) {
            const int fx = along_x ? i : best.front == Dir::east ? best.x1 : best.x0, fz = along_x ? (best.front == Dir::south ? best.z1 : best.z0) : i;
            const int n = reach_of(fx, fz, best.front);
            for (int k = 1; k <= n && n <= kFarthestFront; ++k) {
                const int x = fx + dx(best.front) * k, z = fz + dz(best.front) * k;
                city.surface(x, z) = Surface::forecourt;
                blocked(x, z) = 1;
            }
        }
        city.areas.push_back(best);
    }
}

}  // namespace

StreetGraph ring_city() {
    // The outer ring passes exactly through the corners where the gate streets meet.
    constexpr double kInner = 92, kOuter = kGateAside * std::numbers::sqrt2;
    constexpr double kEighth = std::numbers::pi / 4;
    StreetGraph graph;
    const auto node = [&](double x, double z, NodeKind kind) {
        graph.nodes.push_back({x, z, kind, {}});
        return static_cast<int>(graph.nodes.size()) - 1;
    };
    const auto spoke = [&](double angle, double r) { return Point{kCentre + std::sin(angle) * r, kCentre - std::cos(angle) * r}; };
    const auto line = [&](int from, int to, StreetClass kind) {
        const Node &a = graph.nodes[static_cast<std::size_t>(from)], &b = graph.nodes[static_cast<std::size_t>(to)];
        const int pieces = std::max(2, static_cast<int>(std::hypot(b.x - a.x, b.z - a.z)));
        std::vector<Point> through;
        for (int i = 0; i <= pieces; ++i) {
            through.push_back({lerp(a.x, b.x, static_cast<double>(i) / pieces), lerp(a.z, b.z, static_cast<double>(i) / pieces)});
        }
        graph.edges.push_back(make_edge(from, to, kind, std::move(through)));
    };
    const auto arc = [&](int from, int to, double r, double angle) {
        const int pieces = static_cast<int>(r * kEighth);
        std::vector<Point> through;
        for (int i = 0; i <= pieces; ++i) {
            through.push_back(spoke(angle + kEighth * i / pieces, r));
        }
        graph.edges.push_back(make_edge(from, to, StreetClass::street, std::move(through)));
    };
    const int middle = node(kCentre, kCentre, NodeKind::signals);
    std::array<int, 8> inner{}, outer{};
    for (int i = 0; i < 8; ++i) {
        const bool boulevard = i % 2 == 0;
        const Point p = spoke(i * kEighth, kInner), q = spoke(i * kEighth, kOuter);
        inner[static_cast<std::size_t>(i)] = node(p.x, p.z, boulevard ? NodeKind::signals : NodeKind::crossing);
        outer[static_cast<std::size_t>(i)] = node(q.x, q.z, boulevard ? NodeKind::signals : NodeKind::crossing);
    }
    for (int i = 0; i < 8; ++i) {
        const auto here = static_cast<std::size_t>(i), next = static_cast<std::size_t>((i + 1) % 8);
        arc(inner[here], inner[next], kInner, i * kEighth);
        arc(outer[here], outer[next], kOuter, i * kEighth);
        const StreetClass kind = i % 2 == 0 ? StreetClass::boulevard : StreetClass::street;
        line(inner[here], outer[here], kind);
        if (i % 2 == 0) {
            line(middle, inner[here], kind);
        }
    }
    // Out to the gates.
    for (int side = 0; side < 4; ++side) {
        const double angle = side * std::numbers::pi / 2, ox = std::sin(angle), oz = -std::cos(angle);  // outwards
        const double edge = region_size / 2.0;
        for (const int aside : {-1, 0, 1}) {
            // The gate lies on the region's very border, which is not the same distance from the middle on both sides.
            const double across_x = kCentre - oz * aside * kGateAside, across_z = kCentre + ox * aside * kGateAside;
            const double x = std::abs(ox) > 0.5 ? (ox > 0 ? 2 * edge : 0) : across_x, z = std::abs(oz) > 0.5 ? (oz > 0 ? 2 * edge : 0) : across_z;
            const int gate = node(x, z, NodeKind::gate);
            line(outer[static_cast<std::size_t>((side * 2 + aside + 8) % 8)], gate, aside == 0 ? StreetClass::boulevard : StreetClass::street);
        }
    }
    finish_graph(graph);
    return graph;
}

CityStreets city_streets(const CitySite& site, std::uint64_t seed) {
    CityStreets city{site.streets, {}, {}, {}};
    switch (site.streets) {
        case StreetPlan::rings: city.graph = ring_city(); break;
        case StreetPlan::grid: throw std::invalid_argument("the grid is described by metro/layout.hpp");
    }
    Map<Near> nearest;
    paint_streets(city.graph, city.surface, nearest);
    place_areas(city);
    for (Area& area : city.areas) {
        const double x = (area.x0 + area.x1 + 1) / 2.0, z = (area.z0 + area.z1 + 1) / 2.0, out = std::hypot(x - kCentre, z - kCentre);
        constexpr double kCentreRing = 92, kOuterRing = 181;
        area.zone = out < kCentreRing ? Zone::centre : out < kOuterRing ? Zone::inner : std::max(std::abs(x - kCentre), std::abs(z - kCentre)) < 175 ? Zone::outer : Zone::edge;
        double best = 1e9;
        const double fx = x + dx(area.front) * area.width() / 2.0, fz = z + dz(area.front) * area.depth() / 2.0;
        for (int e = 0; e < static_cast<int>(city.graph.edges.size()); ++e) {
            for (const Point& p : city.graph.edges[static_cast<std::size_t>(e)].middle) {
                if (const double away = std::hypot(p.x - fx, p.z - fz); away < best) {
                    best = away, area.edge = e;
                }
            }
        }
    }
    (void)seed;
    return city;
}

}  // namespace cityplan
