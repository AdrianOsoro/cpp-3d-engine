#include "real/rail_levels.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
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
constexpr float kMouth = 60;             // from a platform to the tunnels that belong to its station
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

// The lowest heights that are nowhere below `from` and nowhere steeper than `steeper` times what the links allow. `alone`: tracks on
// the ground do not take the ones beside them along.
std::vector<float> not_below(const std::vector<Node>& nodes, std::vector<float> from, float steeper = 1, bool alone = false) {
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
            if (alone && beside && nodes[static_cast<std::size_t>(i)].storey == 0) {
                continue;
            }
            const float climb = gentle * steeper;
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
std::vector<float> not_above(const std::vector<Node>& nodes, const std::vector<float>& from, float steeper = 1) { return turned(not_below(nodes, turned(from), steeper)); }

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

// Where a railway bridge truly crosses a lower way. Ways that share a point join there, and tracks that part lie close together for
// a long time; neither is a crossing. In the same way where a street on the ground crosses a tunnel.
struct Crossing {
    std::int64_t bridge = 0, other = 0;
    std::size_t piece = 0, other_piece = 0;  // between which points
    float t = 0, other_t = 0;
    Metres at;
};
std::vector<Crossing> find_crossings(const RailInput& input, bool of_tunnels = false) {
    struct Piece {
        const Way* way;
        std::size_t i;
    };
    std::map<Square, std::vector<Piece>> pieces;
    const auto squares_of = [](Metres a, Metres b, auto&& use) {
        const Square one = square_of({std::min(a.x, b.x), std::min(a.z, b.z)}), two = square_of({std::max(a.x, b.x), std::max(a.z, b.z)});
        for (int z = one.second; z <= two.second; ++z) {
            for (int x = one.first; x <= two.first; ++x) {
                use(Square{x, z});
            }
        }
    };
    for (const auto* ways : {&input.crossed, &input.rails}) {
        for (const auto& [id, way] : *ways) {
            for (std::size_t i = 0; i + 1 < way.points.size() && storey_of(way) >= 0; ++i) {
                squares_of(way.points[i], way.points[i + 1], [&](Square q) { pieces[q].push_back({&way, i}); });
            }
        }
    }
    std::vector<Crossing> all;
    for (const auto& [id, way] : input.rails) {
        if (of_tunnels ? storey_of(way) >= 0 : storey_of(way) <= 0) {
            continue;
        }
        const std::set<std::int64_t> mine(way.nodes.begin(), way.nodes.end());
        for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
            std::set<std::pair<std::int64_t, std::size_t>> seen;
            const Metres a = way.points[i], b = way.points[i + 1];
            squares_of(a, b, [&](Square q) {
                const auto found = pieces.find(q);
                for (std::size_t k = 0; found != pieces.end() && k < found->second.size(); ++k) {
                    const Way& other = *found->second[k].way;
                    const std::size_t j = found->second[k].i;
                    if (of_tunnels ? storey_of(other) != 0 || sort_of(other) != Sort::road : storey_of(other) >= storey_of(way)) {
                        continue;
                    }
                    if (!seen.emplace(other.id, j).second || std::ranges::any_of(other.nodes, [&](std::int64_t node) { return node != 0 && mine.contains(node); })) {
                        continue;
                    }
                    const Metres c = other.points[j], d = other.points[j + 1];
                    const double rx = b.x - a.x, rz = b.z - a.z, sx = d.x - c.x, sz = d.z - c.z, turn = rx * sz - rz * sx;
                    if (std::abs(turn) < 1e-9) {
                        continue;
                    }
                    const double t = ((c.x - a.x) * sz - (c.z - a.z) * sx) / turn, u = ((c.x - a.x) * rz - (c.z - a.z) * rx) / turn;
                    if (t >= 0 && t <= 1 && u >= 0 && u <= 1) {
                        all.push_back({id, other.id, i, j, static_cast<float>(t), static_cast<float>(u), {a.x + t * rx, a.z + t * rz}});
                    }
                }
            });
        }
    }
    return all;
}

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
    std::vector<std::set<int>> stations;
    std::vector<std::pair<int, int>> level;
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
        // The part of the same platform that goes on under a roof or a square is a tunnel in the map. Lines that only cross below
        // are not joined to the platform's own tracks and keep their depth.
        std::set<int> own;
        std::map<int, std::set<int>> others;  // by storey
        std::vector<std::set<int>> groups;
        std::vector<int> next;
        for (const int n : near) {
            if (nodes[static_cast<std::size_t>(n)].storey == 0 && !nodes[static_cast<std::size_t>(n)].covered) {
                own.insert(n);
                next.push_back(n);
            }
        }
        while (!next.empty()) {
            const int n = next.back();
            next.pop_back();
            for (const Node::Link& l : nodes[static_cast<std::size_t>(n)].links) {
                if (!l.beside && near.contains(l.to) && nodes[static_cast<std::size_t>(l.to)].storey <= 0 && own.insert(l.to).second) {
                    next.push_back(l.to);
                }
            }
        }
        groups.push_back(own);
        for (const int n : near) {
            if (!own.contains(n)) {
                std::set<int>& same = others[nodes[static_cast<std::size_t>(n)].storey];
                same.insert(n);
            }
        }
        for (auto& [storey, same] : others) {
            groups.push_back(std::move(same));
        }
        for (const std::set<int>& group : groups) {
            for (const int n : group) {
                if (n != *group.begin()) {
                    level.emplace_back(*group.begin(), n);
                }
            }
        }
        if (!own.empty()) {
            stations.push_back(std::move(own));
        }
    }

    // Where tunnels begin right at its platforms, a station lies as deep as they do: under the street above, with their room.
    std::vector<float> held(nodes.size(), kFar);
    for (const std::set<int>& station : stations) {
        std::map<int, float> reached;  // along the tracks, how far from the platform
        std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> next;
        for (const int n : station) {
            if (!nodes[static_cast<std::size_t>(n)].covered) {
                next.emplace(0.f, n);
            }
        }
        float street = -kFar;
        while (!next.empty()) {
            const auto [far, n] = next.top();
            next.pop();
            if (!reached.emplace(n, far).second) {
                continue;
            }
            const Node& node = nodes[static_cast<std::size_t>(n)];
            if (node.covered) {
                street = std::max(street, node.ground);
            }
            for (const Node::Link& l : node.links) {
                const float further = far + l.climb / kGrade;
                if (!l.beside && further <= kMouth && nodes[static_cast<std::size_t>(l.to)].storey <= 0) {
                    next.emplace(further, l.to);
                }
            }
        }
        for (const int n : station) {
            if (street > -kFar) {
                held[static_cast<std::size_t>(n)] = std::min(held[static_cast<std::size_t>(n)], street - kDeep);
            }
        }
    }
    for (const auto& [one, other] : level) {
        link(one, other, 0);
    }

    // The bed cuts through rises and fills hollows by the same amount: half way between the lowest line that touches no hollow
    // from above and the highest that touches no rise from below. Neither is steeper than the grade, so nor is their middle.
    std::vector<float> high(nodes.size(), -kFar), low(nodes.size(), kFar), over(nodes.size(), -kFar), under(nodes.size(), kFar);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].storey == 0 && !nodes[i].covered) {
            high[i] = low[i] = nodes[i].ground;
        }
    }
    const std::vector<float> top = not_below(nodes, high), bottom = not_above(nodes, low);
    // Of a closed line often only a bridge is left, joined to no open track. It runs straight from bank to bank, however steep that
    // is: no train comes here, and its ends must meet the old bed. The land between them is the bottom of a valley.
    std::vector<float> straight(nodes.size());
    for (const auto& [id, steps] : along) {
        const float first = nodes[static_cast<std::size_t>(steps.front().node)].ground, last = nodes[static_cast<std::size_t>(steps.back().node)].ground;
        for (const Step& step : steps) {
            straight[static_cast<std::size_t>(step.node)] = std::lerp(first, last, step.s / std::max(steps.back().s, 1e-3f));
        }
    }
    // At a level crossing the rails lie as high as the street, and near it they go there no steeper than up to a bridge. Where two
    // crossings are too close for that, both give way by the same amount.
    std::map<std::int64_t, float> streets;
    for (const auto& [id, way] : input.crossed) {
        for (std::size_t i = 0; i < way.nodes.size() && storey_of(way) == 0 && sort_of(way) == Sort::road; ++i) {
            if (way.nodes[i] != 0) {
                streets.emplace(way.nodes[i], way.ground[i]);
            }
        }
    }
    std::vector<float> no_lower(nodes.size(), -kFar), no_higher(nodes.size(), kFar);
    for (const auto& [node, first] : joints) {
        const auto i = static_cast<std::size_t>(first);
        if (const auto street = streets.find(node); street != streets.end() && nodes[i].storey == 0 && !nodes[i].covered) {
            no_lower[i] = no_higher[i] = street->second;
        }
    }
    no_lower = not_below(nodes, no_lower, kRamp);
    no_higher = not_above(nodes, no_higher, kRamp);
    const auto by_land = [&](std::size_t i) {
        const float free = top[i] <= -kFar / 2 ? straight[i] : (top[i] + bottom[i]) / 2;
        return no_lower[i] <= no_higher[i] ? std::clamp(free, no_lower[i], no_higher[i]) : (no_lower[i] + no_higher[i]) / 2;
    };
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
    // A street lies on the land also where it crosses a tunnel close to its mouth, so there the rails are as deep as further in.
    for (const Crossing& c : find_crossings(input, true)) {
        const Way& street = input.crossed.at(c.other);
        const float roadway = std::lerp(street.ground[c.other_piece], street.ground[c.other_piece + 1], c.other_t);
        const double reach = std::max(8.0, street.width / 2.0 + 4);
        for (const Step& step : along.at(c.bridge)) {
            if (const auto i = static_cast<std::size_t>(step.node); distance(nodes[i].at, c.at) < reach) {
                held[i] = std::min(held[i], roadway - kDeep);
            }
        }
    }
    at_points(held, [](float a, float b) { return std::min(a, b); });
    const std::vector<float> hold = not_above(nodes, held);
    // A track below a bridge may itself climb to the next bridge. So the bridges are laid once more over the tracks as they came out.
    const std::vector<Crossing> crossings = find_crossings(input);
    std::vector<float> bed(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        bed[i] = std::min(by_land(i), hold[i]);
    }
    constexpr int kRounds = 3;  // as many as lie on top of each other or side by side at a big junction
    for (int round = 0; round < kRounds; ++round) {
        for (const Crossing& c : crossings) {
            const auto rail = input.rails.find(c.other);
            const Way& other = rail != input.rails.end() ? rail->second : input.crossed.at(c.other);
            float roadway = std::lerp(other.ground[c.other_piece], other.ground[c.other_piece + 1], c.other_t);
            if (rail != input.rails.end() && storey_of(other) == 0) {
                double nearest = 1e9;
                for (const Step& step : along.at(c.other)) {
                    if (const double off = distance(nodes[static_cast<std::size_t>(step.node)].at, c.at); off < nearest) {
                        nearest = off;
                        roadway = bed[static_cast<std::size_t>(step.node)];
                    }
                }
            }
            const double reach = std::max(8.0, other.width / 2.0 + 4);
            for (const Step& step : along.at(c.bridge)) {
                const auto i = static_cast<std::size_t>(step.node);
                if (distance(nodes[i].at, c.at) < reach) {
                    over[i] = std::max(over[i], roadway + kOver * static_cast<float>(1 + storey_of(other)));
                }
            }
        }
        at_points(over, [](float a, float b) { return std::max(a, b); });
        const std::vector<float> bridges = not_below(nodes, over, kRamp, true);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            bed[i] = std::max(std::min(by_land(i), hold[i]), bridges[i]);
        }
    }
    std::vector<float> open(nodes.size(), -kFar);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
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
        for (std::size_t i = 0; i < way.nodes.size() && storey_of(way) == 0 && sort_of(way) == Sort::road; ++i) {
            street_at[way.nodes[i]] = way.ground[i];
        }
    }
    // Over streets on bridges nothing can be said here: how high those lie is worked out with the streets.
    std::map<std::int64_t, RailProblem> low;  // of each way the worst place
    for (const Crossing& c : find_crossings(input)) {
        const auto rail = levels.find(c.other);
        const Way& other = rail != levels.end() ? input.rails.at(c.other) : input.crossed.at(c.other);
        if (rail == levels.end() && storey_of(other) > 0) {
            continue;
        }
        const std::vector<float>& under = rail != levels.end() ? rail->second : other.ground;
        const std::vector<float>& mine = levels.at(c.bridge);
        const float clear = std::lerp(mine[c.piece], mine[c.piece + 1], c.t) - std::lerp(under[c.other_piece], under[c.other_piece + 1], c.other_t);
        const auto [worst, fresh] = low.try_emplace(c.bridge, RailProblem{RailProblem::Kind::low_bridge, c.bridge, c.at, clear});
        if (clear < worst->second.amount) {
            worst->second.amount = clear;
            worst->second.at = c.at;
        }
    }
    for (const auto& [id, problem] : low) {
        if (problem.amount < kClearBelow) {
            problems.push_back(problem);
        }
    }
    // Under a street a tunnel must be deep enough from its very mouth on.
    std::map<std::int64_t, RailProblem> under_street;  // of each way the worst place
    for (const Crossing& c : find_crossings(input, true)) {
        const Way& street = input.crossed.at(c.other);
        const std::vector<float>& mine = levels.at(c.bridge);
        const float cover = std::lerp(street.ground[c.other_piece], street.ground[c.other_piece + 1], c.other_t) - std::lerp(mine[c.piece], mine[c.piece + 1], c.t);
        const auto [worst, fresh] = under_street.try_emplace(c.bridge, RailProblem{RailProblem::Kind::shallow_tunnel, c.bridge, c.at, cover});
        if (cover < worst->second.amount) {
            worst->second.amount = cover;
            worst->second.at = c.at;
        }
    }
    for (const auto& [id, problem] : under_street) {
        if (problem.amount < kTunnelRoom) {
            problems.push_back(problem);
        }
    }
    std::map<std::int64_t, float> rail_at;
    std::vector<Metres> open_ends;
    for (const auto& [id, way] : input.rails) {
        for (std::size_t i = 0; i < way.nodes.size(); ++i) {
            const float here = levels.at(id)[i];
            const auto [there, fresh] = rail_at.try_emplace(way.nodes[i], here);
            if (constexpr float kStepless = 0.05f; !fresh && way.nodes[i] != 0 && std::abs(there->second - here) > kStepless) {
                problems.push_back({RailProblem::Kind::steep, id, way.points[i], std::abs(there->second - here)});
            }
        }
        if (!way.tunnel) {
            open_ends.push_back(way.points.front());
            open_ends.push_back(way.points.back());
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
        RailProblem shallow{RailProblem::Kind::shallow_tunnel, id, {}, kTunnelRoom};
        walk(way, [&](Metres p, float t, std::size_t i) {
            const float height = std::lerp(heights[i], heights[i + 1], t);
            // Near its mouth a tunnel has only begun to go down.
            constexpr double kMouth = 180;
            if (way.tunnel && std::ranges::none_of(open_ends, [&](Metres end) { return distance(end, p) < kMouth; })) {
                if (const float cover = std::lerp(way.ground[i], way.ground[i + 1], t) - height; cover < shallow.amount) {
                    shallow.amount = cover;
                    shallow.at = p;
                }
            }
        });
        if (shallow.amount < kTunnelRoom) {
            problems.push_back(shallow);
        }
    }
    return problems;
}

}  // namespace real
