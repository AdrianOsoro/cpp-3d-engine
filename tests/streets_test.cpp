// Street plans other than the grid: that the drawn surface, the traffic and the building plots agree with one another.
#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <print>
#include <queue>
#include <set>
#include <vector>

#include "check.hpp"
#include "life/network.hpp"
#include "metro/streets.hpp"

using namespace cityplan;

namespace {

constexpr std::uint64_t kSeed = 1;

bool is_road(Surface s) { return s == Surface::road || s == Surface::line || s == Surface::zebra || s == Surface::stop; }

Surface at(const CityStreets& city, double x, double z) {
    const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
    return Map<int>::inside(ix, iz) ? city.surface(ix, iz) : Surface::road;
}

void graph_is_sound(const StreetGraph& graph) {
    int gates = 0;
    std::vector<bool> seen(graph.nodes.size());
    std::queue<int> open;
    open.push(0);
    seen[0] = true;
    while (!open.empty()) {
        const int n = open.front();
        open.pop();
        for (const Edge& e : graph.edges) {
            for (const auto& [a, b] : {std::pair{e.from, e.to}, std::pair{e.to, e.from}}) {
                if (a == n && !seen[static_cast<std::size_t>(b)]) {
                    seen[static_cast<std::size_t>(b)] = true;
                    open.push(b);
                }
            }
        }
    }
    CHECK(std::ranges::all_of(seen, [](bool s) { return s; }));
    for (const Node& n : graph.nodes) {
        if (n.kind == NodeKind::gate) {
            ++gates;
            CHECK(n.arms.size() == 1);
            CHECK(n.x == 0 || n.z == 0 || n.x == region_size || n.z == region_size);
        } else {
            CHECK(n.arms.size() >= 3);
        }
    }
    CHECK(gates == 12);
    // The last stretch before a gate is straight, so that it meets the road outside.
    for (const Edge& e : graph.edges) {
        for (const auto& [node, start] : {std::pair{e.from, true}, std::pair{e.to, false}}) {
            if (graph.nodes[static_cast<std::size_t>(node)].kind == NodeKind::gate) {
                const auto p = e.at(start ? 0 : e.length()), q = e.at(start ? 40 : e.length() - 40);
                CHECK(e.length() >= 40);
                CHECK(std::abs(p.x - q.x) < 0.01 || std::abs(p.z - q.z) < 0.01);
            }
        }
    }
    // Streets meet only at crossings.
    for (std::size_t a = 0; a < graph.edges.size(); ++a) {
        for (std::size_t b = a + 1; b < graph.edges.size(); ++b) {
            for (const Point& p : graph.edges[a].middle) {
                for (const Point& q : graph.edges[b].middle) {
                    if (std::hypot(p.x - q.x, p.z - q.z) < 1.5) {
                        CHECK(std::ranges::any_of(graph.nodes, [&](const Node& n) { return std::hypot(n.x - p.x, n.z - p.z) < 8; }));
                    }
                }
            }
        }
    }
    // Zebra crossings and stop lines leave room between two crossings.
    for (int e = 0; e < static_cast<int>(graph.edges.size()); ++e) {
        double used = 0;
        for (const Arm& arm : graph.arms) {
            used += arm.edge == e ? arm.stop : 0;
        }
        if (graph.edges[static_cast<std::size_t>(e)].length() - used < 20) {
            std::println("edge {}: {:.1f} long, crossings take {:.1f}", e, graph.edges[static_cast<std::size_t>(e)].length(), used);
        }
        CHECK(graph.edges[static_cast<std::size_t>(e)].length() - used >= 20);
    }
}

void surface_fits_graph(const CityStreets& city) {
    for (int e = 0; e < static_cast<int>(city.graph.edges.size()); ++e) {
        const Edge& edge = city.graph.edges[static_cast<std::size_t>(e)];
        const Widths w = widths_of(edge.kind);
        for (double d = 1; d < edge.length() - 1; d += 1) {
            const auto p = edge.at(d);
            for (const double side : {-1.0, 1.0}) {
                for (int lane = 0; lane < w.lane_count; ++lane) {
                    const double off = side * w.lanes[static_cast<std::size_t>(lane)];
                    CHECK(is_road(at(city, p.x - p.along_z * off, p.z + p.along_x * off)));
                }
            }
        }
    }
    // Every arm of a crossing has its zebra: stripes over the whole width, and pavement at both ends.
    for (const Arm& arm : city.graph.arms) {
        if (arm.stop <= 0) {
            continue;
        }
        const Edge& edge = city.graph.edges[static_cast<std::size_t>(arm.edge)];
        const Widths w = widths_of(edge.kind);
        const double d = arm.clear + (kZebraFrom + kZebraTo) / 2;
        const auto p = edge.at(arm.at_start ? d : edge.length() - d);
        int stripes = 0;
        for (double off = -w.road + 0.5; off < w.road; off += 0.5) {
            const Surface s = at(city, p.x - p.along_z * off, p.z + p.along_x * off);
            CHECK(is_road(s));
            stripes += s == Surface::zebra ? 1 : 0;
        }
        CHECK(stripes >= static_cast<int>(w.road) * 3 / 2);
        for (const double side : {-1.0, 1.0}) {
            const double off = side * w.walk;
            CHECK(at(city, p.x - p.along_z * off, p.z + p.along_x * off) == Surface::pavement);
        }
    }
}

void plots_reach_pavements(const CityStreets& city) {
    CHECK(city.areas.size() >= 60);
    std::array<int, 4> zones{};
    long built = 0;
    for (const Area& a : city.areas) {
        ++zones[static_cast<std::size_t>(a.zone)];
        built += static_cast<long>(a.x1 - a.x0 + 1) * (a.z1 - a.z0 + 1);
        for (int z = a.z0; z <= a.z1; ++z) {
            for (int x = a.x0; x <= a.x1; ++x) {
                CHECK(Map<int>::inside(x, z) && city.surface(x, z) == Surface::plot);
            }
        }
        int x = a.front == Dir::east ? a.x1 : a.front == Dir::west ? a.x0 : (a.x0 + a.x1) / 2, z = a.front == Dir::south ? a.z1 : a.front == Dir::north ? a.z0 : (a.z0 + a.z1) / 2;
        int steps = 0;
        do {
            x += dx(a.front), z += dz(a.front);
            CHECK(++steps < 16 && Map<int>::inside(x, z));
            CHECK(city.surface(x, z) == Surface::forecourt || city.surface(x, z) == Surface::pavement);
        } while (city.surface(x, z) != Surface::pavement);
    }
    std::println("{} plots ({} centre, {} inner, {} outer, {} edge) on {}% of the land", city.areas.size(), zones[0], zones[1], zones[2], zones[3], built * 100 / (region_size * region_size));
    CHECK(zones[0] >= 6 && zones[1] >= 10 && zones[2] >= 10 && zones[3] >= 10);
}

void free_pavement_is_free(const CityStreets& city) {
    const auto stretches = free_pavement(city.graph);
    CHECK(stretches.size() >= 100);
    const auto posts = street_posts(city.graph);
    std::set<int> edges;
    for (const Pavement& p : stretches) {
        edges.insert(p.edge);
        const Edge& edge = city.graph.edges[static_cast<std::size_t>(p.edge)];
        for (double d = p.from; d <= p.to; d += 0.5) {
            const auto q = edge.at(d);
            const double off = (p.right ? 1 : -1) * (widths_of(edge.kind).road + 1);
            CHECK(at(city, q.x - q.along_z * off, q.z + q.along_x * off) == Surface::pavement);
        }
        CHECK(std::ranges::none_of(posts, [&](const Post& post) { return std::hypot(post.x - p.x, post.z - p.z) < 1.5; }));
        // The road is where it says.
        CHECK(is_road(at(city, p.x + 2 * dx(p.road), p.z + 2 * dz(p.road))) || at(city, p.x + 2 * dx(p.road), p.z + 2 * dz(p.road)) == Surface::median);
    }
    CHECK(edges.size() == city.graph.edges.size());
}

// ---- Traffic ----

void traffic_fits_surface(const Atlas& atlas, const CitySite& site, const CityStreets& city) {
    Network network(kSeed, {.varied_streets = true});
    const RegionKey region{site.region_x, site.region_z};
    network.add_region(region);
    const double x0 = site.region_x * region_size, z0 = site.region_z * region_size;
    const auto here = [&](const Spot& p) { return at(city, p.x - x0, p.z - z0); };
    int lanes = 0, turns = 0;
    for (const Lane& lane : network.lanes()) {
        if (lane.way != Way::street && lane.way != Way::boulevard) {
            continue;
        }
        ++(lane.is_turn() ? turns : lanes);
        for (double d = lane.begin; d <= lane.end; d += 0.5) {
            const Spot p = lane.path.at(d).at;
            const Surface s = here(p);
            if (!is_road(s)) {
                std::println("{} at {:.1f} {:.1f} runs over surface {}", lane.is_turn() ? "turn" : "lane", p.x - x0, p.z - z0, static_cast<int>(s));
            }
            CHECK(is_road(s));
            CHECK(lane.is_turn() || s != Surface::zebra);  // vehicles wait before the zebra crossing
        }
        // A turn starts and ends across a zebra crossing, except at the gates.
        if (lane.is_turn()) {
            const Junction& j = network.junctions()[static_cast<std::size_t>(network.lanes()[static_cast<std::size_t>(lane.from)].junction)];
            const auto crosses = [&](double from, double to) {
                for (double d = from; d <= to; d += 0.25) {
                    for (const double side : {-1.0, 0.0, 1.0}) {
                        const Pose p = lane.path.at(d);
                        if (here({p.at.x - p.along_z * side, 0, p.at.z + p.along_x * side}) == Surface::zebra) {
                            return true;
                        }
                    }
                }
                return false;
            };
            const bool inside = std::ranges::any_of(city.graph.nodes, [&](const Node& n) { return n.kind != NodeKind::gate && std::hypot(n.x + x0 - j.at.x, n.z + z0 - j.at.z) < 1; });
            if (inside) {
                CHECK(crosses(0, 6) && crosses(lane.path.length() - 6, lane.path.length()));
            }
        }
    }
    std::println("{} lanes and {} turns", lanes, turns);
    // Signals stand where the plan says, and stop one axis at a time.
    for (const Node& n : city.graph.nodes) {
        if (n.kind == NodeKind::gate) {
            continue;
        }
        const auto& all = network.junctions();
        const auto j = std::ranges::find_if(all, [&](const Junction& q) { return std::hypot(q.at.x - x0 - n.x, q.at.z - z0 - n.z) < 0.5; });
        CHECK(j != all.end());
        CHECK(j->signals == (n.kind == NodeKind::signals));
        for (const int t : j->turns) {
            const Lane& turn = network.lanes()[static_cast<std::size_t>(t)];
            const Pose p = turn.path.at(0);
            CHECK(turn.north_south == (j->signals ? (std::abs(p.along_z) > std::abs(p.along_x) ? 1 : 0) : -1));
        }
    }
    // From every gate one can drive to every other.
    std::vector<int> in, out;
    for (std::size_t i = 0; i < network.lanes().size(); ++i) {
        const Lane& lane = network.lanes()[i];
        if (lane.is_turn() || (lane.way != Way::street && lane.way != Way::boulevard) || lane.number != 0) {
            continue;
        }
        const auto border = [&](const Spot& p) { return std::min({p.x - x0, p.z - z0, x0 + region_size - p.x, z0 + region_size - p.z}) < 2; };
        if (border(lane.path.points.front())) {
            in.push_back(static_cast<int>(i));
        }
        if (border(lane.path.points.back())) {
            out.push_back(static_cast<int>(i));
        }
    }
    CHECK(in.size() == 12 && out.size() == 12);
    for (const int start : in) {
        std::set<int> seen{start};
        std::vector<int> open{start};
        while (!open.empty()) {
            const int lane = open.back();
            open.pop_back();
            for (const int t : network.lanes()[static_cast<std::size_t>(lane)].turns) {
                const int next = network.lanes()[static_cast<std::size_t>(t)].to;
                if (seen.insert(next).second) {
                    open.push_back(next);
                }
            }
        }
        for (const int end : out) {
            CHECK(seen.contains(end));
        }
    }
    (void)atlas;
}

void switch_is_off_by_default() {
    const Atlas plain(kSeed), varied(kSeed, {.varied_streets = true});
    int rings = 0, cities = 0;
    for (int x = -8; x <= 8; x += 2) {
        for (int z = -8; z <= 8; z += 2) {
            const auto a = plain.city(x, z), b = varied.city(x, z);
            CHECK(a.has_value() == b.has_value());
            if (!a) {
                continue;
            }
            ++cities;
            CHECK(a->streets == StreetPlan::grid);
            CHECK(a->ground == b->ground && a->x == b->x && a->z == b->z && a->character == b->character);
            rings += b->streets == StreetPlan::rings ? 1 : 0;
        }
    }
    std::println("{} of {} cities have ring roads when the switch is on", rings, cities);
    CHECK(rings * 4 > cities && rings * 4 < cities * 3);
}

}  // namespace

int main() {
    switch_is_off_by_default();
    const Atlas atlas(kSeed, {.varied_streets = true});
    int tried = 0;
    for (int x = -4; x <= 4 && tried < 3; x += 2) {
        for (int z = -4; z <= 4 && tried < 3; z += 2) {
            const auto site = atlas.city(x, z);
            if (!site || site->streets != StreetPlan::rings) {
                continue;
            }
            ++tried;
            std::println("city {},{}", x, z);
            const CityStreets city = city_streets(*site, atlas.seed());
            graph_is_sound(city.graph);
            surface_fits_graph(city);
            plots_reach_pavements(city);
            free_pavement_is_free(city);
            traffic_fits_surface(atlas, *site, city);
        }
    }
    CHECK(tried == 3);
}
