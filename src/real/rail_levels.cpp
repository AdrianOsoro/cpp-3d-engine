#include "real/rail_levels.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <set>
#include <tuple>

#include "real/survey.hpp"

namespace real {

namespace {

constexpr float kEvery = 8;              // from one point of a line to the next
constexpr float kGrade = 1 / 40.f;       // what the lines aim for
constexpr float kRamp = 40 / 30.f;       // times that, up to a bridge: 1 in 30
constexpr float kOver = 6.5f;            // from a roadway up to the rails on a bridge above it
constexpr float kDeep = 6;                // from the land, or whatever is built over them, down to the rails in a tunnel
constexpr float kFar = 1e6f;

struct Node {
    Metres at;
    Metres ahead;
    float ground = 0;
    int storey = 0;
    bool covered = false;  // in a tunnel, or under a building or a square
    struct Link {
        int to;
        float climb;   // the most between the two, in metres
        bool beside;   // another track, not this one going on
    };
    std::vector<Link> links;
};

// The lowest heights that are nowhere below `from` and nowhere steeper than the links allow.
std::vector<float> not_below(const std::vector<Node>& nodes, std::vector<float> from, bool ramps = false) {
    std::priority_queue<std::pair<float, int>> open;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        open.emplace(from[i], static_cast<int>(i));
    }
    while (!open.empty()) {
        const auto [height, i] = open.top();
        open.pop();
        if (height < from[static_cast<std::size_t>(i)] || height <= -kFar) {
            continue;
        }
        for (const auto& [to, gentle, beside] : nodes[static_cast<std::size_t>(i)].links) {
            // The ramp to a bridge climbs beside tracks that stay down.
            if (ramps && beside && nodes[static_cast<std::size_t>(i)].storey == 0) {
                continue;
            }
            const float climb = ramps ? gentle * kRamp : gentle;
            if (float& there = from[static_cast<std::size_t>(to)]; height - climb > there + 1e-4f) {
                there = height - climb;
                open.emplace(there, to);
            }
        }
    }
    return from;
}
std::vector<float> turned(std::vector<float> v) {
    std::ranges::transform(v, v.begin(), std::negate{});
    return v;
}
std::vector<float> not_above(const std::vector<Node>& nodes, const std::vector<float>& from) { return turned(not_below(nodes, turned(from))); }

bool inside(const Outline& outline, Metres p) {
    bool in = false;
    for (std::size_t i = 0, k = outline.outer.size() - 1; i < outline.outer.size(); k = i++) {
        const Metres a = outline.outer[i], b = outline.outer[k];
        if ((a.z > p.z) != (b.z > p.z) && p.x < (b.x - a.x) * (p.z - a.z) / (b.z - a.z) + a.x) {
            in = !in;
        }
    }
    return in;
}

using Square = std::pair<int, int>;
constexpr int kSquare = 32;
Square square_of(Metres p) { return {column(p.x / kSquare), column(p.z / kSquare)}; }

}  // namespace

RailLevels rail_levels(const RailInput& input) {
    std::vector<Node> nodes;
    std::map<std::int64_t, int> joints;  // the map's shared points
    struct Step {
        int node;
        float s;
        bool point;  // of the map; the others lie between two of them
    };
    std::map<std::int64_t, std::vector<Step>> along;
    const auto link = [&](int a, int b, float climb, bool beside = false) {
        nodes[static_cast<std::size_t>(a)].links.push_back({b, climb, beside});
        nodes[static_cast<std::size_t>(b)].links.push_back({a, climb, beside});
    };
    for (const auto& [id, way] : input.rails) {
        float s = 0;
        const int storey = storey_of(way);
        for (std::size_t i = 0; i < way.points.size(); ++i) {
            const Metres here = way.points[i];
            const auto place = [&](Metres at, Metres ahead, float ground) {
                nodes.push_back({at, ahead, ground, storey, way.tunnel, {}});
                return static_cast<int>(nodes.size()) - 1;
            };
            const Metres next = way.points[std::min(i + 1, way.points.size() - 1)], before = way.points[i == 0 ? 0 : i - 1];
            const Metres from = i + 1 < way.points.size() ? here : before, to = i + 1 < way.points.size() ? next : here;
            const double run = std::max(1e-6, distance(from, to));
            const Metres ahead{(to.x - from.x) / run, (to.z - from.z) / run};
            const int first = place(here, ahead, way.ground[i]);
            if (!along[id].empty()) {
                link(along[id].back().node, first, (s - along[id].back().s) * kGrade);
            }
            along[id].push_back({first, s, true});
            if (const auto [joint, fresh] = joints.emplace(way.nodes[i], first); !fresh) {
                link(joint->second, first, 0);
            }
            if (i + 1 == way.points.size()) {
                break;
            }
            const auto length = static_cast<float>(distance(here, next));
            const int pieces = std::max(1, static_cast<int>(std::ceil(length / kEvery)));
            for (int k = 1; k < pieces; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(pieces), last = along[id].back().s;
                const int n = place({std::lerp(here.x, next.x, t), std::lerp(here.z, next.z, t)}, ahead, std::lerp(way.ground[i], way.ground[i + 1], t));
                link(along[id].back().node, n, (s + t * length - last) * kGrade);
                along[id].push_back({n, s + t * length, false});
            }
            s += length;
        }
    }

    std::map<Square, std::vector<int>> squares;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        squares[square_of(nodes[i].at)].push_back(static_cast<int>(i));
    }
    const auto around = [&](Metres p, auto&& use) {
        const Square middle = square_of(p);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (const auto found = squares.find({middle.first + dx, middle.second + dz}); found != squares.end()) {
                    std::ranges::for_each(found->second, use);
                }
            }
        }
    };
    // Tracks side by side lie level with each other.
    constexpr double kBeside = 7, kParallel = 0.97;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        around(nodes[i].at, [&](int k) {
            const Node &a = nodes[i], &b = nodes[static_cast<std::size_t>(k)];
            const double off = distance(a.at, b.at);
            if (static_cast<int>(i) < k && a.storey == b.storey && off < kBeside && std::abs(a.ahead.x * b.ahead.x + a.ahead.z * b.ahead.z) > kParallel) {
                const double forward = std::abs((b.at.x - a.at.x) * a.ahead.x + (b.at.z - a.at.z) * a.ahead.z);
                link(static_cast<int>(i), k, static_cast<float>(forward) * kGrade, true);
            }
        });
    }
    // And level along a platform.
    std::set<int> level;
    for (const Outline& platform : input.platforms) {
        std::set<int> near;
        for (std::size_t i = 0; i < platform.outer.size(); ++i) {
            const Metres a = platform.outer[i], b = platform.outer[(i + 1) % platform.outer.size()];
            const int steps = static_cast<int>(distance(a, b) / 4) + 1;
            for (int k = 0; k <= steps; ++k) {
                const double t = static_cast<double>(k) / steps;
                const Metres p{std::lerp(a.x, b.x, t), std::lerp(a.z, b.z, t)};
                constexpr double kTrack = 5;
                around(p, [&](int n) {
                    if (distance(nodes[static_cast<std::size_t>(n)].at, p) < kTrack || inside(platform, nodes[static_cast<std::size_t>(n)].at)) {
                        near.insert(n);
                    }
                });
            }
        }
        for (const int n : near) {
            if (n != *near.begin() && nodes[static_cast<std::size_t>(n)].storey == nodes[static_cast<std::size_t>(*near.begin())].storey) {
                link(*near.begin(), n, 0);
            }
        }
    }

    // The bed cuts through rises and fills hollows by the same amount: half way between the lowest line that touches no hollow
    // from above and the highest that touches no rise from below. Neither is steeper than the grade, so nor is their middle.
    std::vector<float> high(nodes.size(), -kFar), low(nodes.size(), kFar), over(nodes.size(), -kFar), under(nodes.size(), kFar);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].storey == 0 && !nodes[i].covered) {
            high[i] = low[i] = nodes[i].ground;
        }
    }
    // Where a bridge crosses a road, a path or another line.
    std::map<Square, std::vector<std::tuple<Metres, float, int>>> below;
    const auto lay = [&](const Way& way) {
        for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
            const int steps = static_cast<int>(distance(way.points[i], way.points[i + 1]) / 4) + 1;
            for (int k = 0; k < steps && storey_of(way) >= 0; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(steps);
                const Metres p{std::lerp(way.points[i].x, way.points[i + 1].x, t), std::lerp(way.points[i].z, way.points[i + 1].z, t)};
                below[square_of(p)].emplace_back(p, std::lerp(way.ground[i], way.ground[i + 1], t), storey_of(way));
            }
        }
    };
    for (const auto& [id, way] : input.crossed) {
        lay(way);
    }
    for (const auto& [id, way] : input.rails) {
        lay(way);
    }
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].storey <= 0) {
            continue;
        }
        const Square middle = square_of(nodes[i].at);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const auto found = below.find({middle.first + dx, middle.second + dz});
                for (std::size_t k = 0; found != below.end() && k < found->second.size(); ++k) {
                    const auto& [p, ground, storey] = found->second[k];
                    constexpr double kReach = 7;
                    if (storey < nodes[i].storey && distance(p, nodes[i].at) < kReach) {
                        over[i] = std::max(over[i], ground + kOver * static_cast<float>(1 + storey));
                    }
                }
            }
        }
    }
    // Between two points of the map the bed runs straight, so what is needed between them is needed at both.
    const auto at_points = [&](std::vector<float>& v, auto more) {
        for (const auto& [id, steps] : along) {
            for (std::size_t from = 0; from + 1 < steps.size();) {
                std::size_t to = from + 1;
                float most = v[static_cast<std::size_t>(steps[from].node)];
                for (; !steps[to].point; ++to) {
                    most = more(most, v[static_cast<std::size_t>(steps[to].node)]);
                }
                if (to > from + 1) {
                    for (const std::size_t end : {from, to}) {
                        float& there = v[static_cast<std::size_t>(steps[end].node)];
                        there = more(there, most);
                    }
                }
                from = to;
            }
        }
    };
    at_points(over, [](float a, float b) { return std::max(a, b); });
    const std::vector<float> top = not_below(nodes, high), bottom = not_above(nodes, low), bridges = not_below(nodes, over, true);
    std::vector<float> bed(nodes.size()), open(nodes.size(), -kFar);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        bed[i] = std::max(top[i] <= -kFar / 2 ? nodes[i].ground : (top[i] + bottom[i]) / 2, bridges[i]);
        if (nodes[i].storey == 0 && !nodes[i].covered) {
            open[i] = bed[i];
        }
    }
    // A tunnel goes down from the open track at its mouth as deep as it can, and never pulls that track down with it.
    const std::vector<float> deepest = not_below(nodes, open);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].covered) {
            under[i] = std::max(deepest[i], nodes[i].ground - kDeep * static_cast<float>(std::max(1, -nodes[i].storey)));
        }
    }
    const std::vector<float> tunnels = not_above(nodes, under);
    RailLevels levels;
    for (const auto& [id, steps] : along) {
        for (const Step& step : steps) {
            if (step.point) {
                const auto i = static_cast<std::size_t>(step.node);
                levels[id].push_back(std::min(bed[i], tunnels[i]));
            }
        }
    }
    return levels;
}

std::vector<RailProblem> rail_problems(const RailInput& input, const RailLevels& levels) {
    std::vector<RailProblem> problems;
    std::map<Square, std::vector<std::tuple<Metres, float, int, std::int64_t>>> below;
    std::map<std::int64_t, float> street_at;
    // Calls use(place, share of the way between the points, which piece) every few blocks.
    const auto walk = [](const Way& way, auto&& use) {
        for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
            const int steps = static_cast<int>(distance(way.points[i], way.points[i + 1]) / 3) + 1;
            for (int k = 0; k < steps; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(steps);
                use(Metres{std::lerp(way.points[i].x, way.points[i + 1].x, t), std::lerp(way.points[i].z, way.points[i + 1].z, t)}, t, i);
            }
        }
    };
    for (const auto& [id, way] : input.crossed) {
        const int storey = storey_of(way);
        if (storey == 0) {
            walk(way, [&](Metres p, float t, std::size_t i) { below[square_of(p)].emplace_back(p, std::lerp(way.ground[i], way.ground[i + 1], t), storey, id); });
            for (std::size_t i = 0; i < way.nodes.size() && sort_of(way) == Sort::road; ++i) {
                street_at[way.nodes[i]] = way.ground[i];
            }
        }
    }
    for (const auto& [id, way] : input.rails) {
        const std::vector<float>& heights = levels.at(id);
        if (storey_of(way) >= 0) {
            walk(way, [&](Metres p, float t, std::size_t i) { below[square_of(p)].emplace_back(p, std::lerp(heights[i], heights[i + 1], t), storey_of(way), id); });
        }
    }
    for (const auto& [id, way] : input.rails) {
        const std::vector<float>& heights = levels.at(id);
        const int storey = storey_of(way);
        for (std::size_t i = 0; i < way.points.size(); ++i) {
            constexpr float kRounding = 0.002f;
            if (i + 1 < way.points.size()) {
                const auto run = static_cast<float>(distance(way.points[i], way.points[i + 1]));
                if (const float grade = std::abs(heights[i + 1] - heights[i]) / std::max(run, 1.f); grade > kSteepest + kRounding) {
                    problems.push_back({RailProblem::Kind::steep, id, way.points[i], grade});
                }
            }
            if (const auto street = street_at.find(way.nodes[i]); storey == 0 && !way.tunnel && street != street_at.end() && std::abs(street->second - heights[i]) > kCrossingStep) {
                problems.push_back({RailProblem::Kind::crossing, id, way.points[i], heights[i] - street->second});
            }
        }
        // One entry for each way: the worst place.
        RailProblem low{RailProblem::Kind::low_bridge, id, {}, kClearBelow}, shallow{RailProblem::Kind::shallow_tunnel, id, {}, kTunnelRoom};
        walk(way, [&](Metres p, float t, std::size_t i) {
            const float height = std::lerp(heights[i], heights[i + 1], t);
            if (way.tunnel) {
                if (const float cover = std::lerp(way.ground[i], way.ground[i + 1], t) - height; cover < shallow.amount) {
                    shallow.amount = cover;
                    shallow.at = p;
                }
            }
            if (storey <= 0) {
                return;
            }
            if (const auto found = below.find(square_of(p)); found != below.end()) {
                for (const auto& [q, level, under, other] : found->second) {
                    constexpr double kCrosses = 2.5;
                    if (under < storey && other != id && distance(p, q) < kCrosses && height - level < low.amount) {
                        low.amount = height - level;
                        low.at = p;
                    }
                }
            }
        });
        if (low.amount < kClearBelow) {
            problems.push_back(low);
        }
        if (shallow.amount < kTunnelRoom) {
            problems.push_back(shallow);
        }
    }
    return problems;
}

}  // namespace real
