#include "real/shapes.hpp"

#include <array>
#include <deque>
#include <map>
#include <unordered_map>

namespace real {
namespace {
Metres between(Metres a, Metres b, double t) { return {a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t}; }
constexpr double kFinderCell = 128;
std::uint64_t cell_key(int x, int z) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(z)) << 32 | static_cast<std::uint32_t>(x); }
int cell_of(double v) { return static_cast<int>(std::floor(v / kFinderCell)); }
}  // namespace

Box box_of(const Line& line) {
    Box box;
    for (const Metres p : line) {
        box.take(p);
    }
    return box;
}

Box tile_box(int region_x, int region_z) {
    const double x = region_x * region_size, z = region_z * region_size;
    return Box{x, z, x + region_size, z + region_size}.wider(kMargin);
}

double distance(Metres a, Metres b) { return std::hypot(a.x - b.x, a.z - b.z); }

double distance_to_segment(Metres p, Metres a, Metres b) {
    const double dx = b.x - a.x, dz = b.z - a.z, square = dx * dx + dz * dz;
    const double t = square > 0 ? std::clamp(((p.x - a.x) * dx + (p.z - a.z) * dz) / square, 0.0, 1.0) : 0;
    return distance(p, between(a, b, t));
}

double distance_to_line(Metres p, const Line& line) {
    double best = line.empty() ? std::numeric_limits<double>::infinity() : distance(p, line.front());
    for (std::size_t i = 1; i < line.size(); ++i) {
        best = std::min(best, distance_to_segment(p, line[i - 1], line[i]));
    }
    return best;
}

double length_of(const Line& line) {
    double sum = 0;
    for (std::size_t i = 1; i < line.size(); ++i) {
        sum += distance(line[i - 1], line[i]);
    }
    return sum;
}

Metres along(const Line& line, double way) {
    for (std::size_t i = 1; i < line.size(); ++i) {
        const double step = distance(line[i - 1], line[i]);
        if (way <= step && step > 0) {
            return between(line[i - 1], line[i], way / step);
        }
        way -= step;
    }
    return line.back();
}

double signed_area(const Line& ring) {
    double sum = 0;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Metres a = ring[i], b = ring[(i + 1) % ring.size()];
        // Counted from the first point: the products stay small however far away the ring lies.
        sum += (a.x - ring[0].x) * (b.z - ring[0].z) - (b.x - ring[0].x) * (a.z - ring[0].z);
    }
    return sum / 2;
}

double area_of(const Outline& outline) {
    double area = std::abs(signed_area(outline.outer));
    for (const Line& hole : outline.holes) {
        area -= std::abs(signed_area(hole));
    }
    return area;
}

Metres centre_of(const Line& ring) {
    const double area = signed_area(ring);
    double x = 0, z = 0;
    if (std::abs(area) < 0.01) {
        for (const Metres p : ring) {
            x += p.x, z += p.z;
        }
        const auto n = static_cast<double>(ring.size());
        return {x / n, z / n};
    }
    const Metres o = ring[0];
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Metres a{ring[i].x - o.x, ring[i].z - o.z}, b{ring[(i + 1) % ring.size()].x - o.x, ring[(i + 1) % ring.size()].z - o.z};
        const double part = a.x * b.z - b.x * a.z;
        x += (a.x + b.x) * part, z += (a.z + b.z) * part;
    }
    return {o.x + x / (6 * area), o.z + z / (6 * area)};
}

bool inside(const Line& ring, Metres p) {
    bool in = false;
    for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        const Metres a = ring[i], b = ring[j];
        if ((a.z > p.z) != (b.z > p.z) && p.x < (b.x - a.x) * (p.z - a.z) / (b.z - a.z) + a.x) {
            in = !in;
        }
    }
    return in;
}

bool inside(const Outline& outline, Metres p) {
    return inside(outline.outer, p) && std::ranges::none_of(outline.holes, [&](const Line& hole) { return inside(hole, p); });
}

bool segment_meets(Metres a, Metres b, const Box& box) {
    double from = 0, to = 1;
    const auto cut = [&](double start, double step, double low, double high) {
        if (step == 0) {
            return start >= low && start <= high;
        }
        double in = (low - start) / step, out = (high - start) / step;
        if (in > out) {
            std::swap(in, out);
        }
        from = std::max(from, in), to = std::min(to, out);
        return from <= to;
    };
    return cut(a.x, b.x - a.x, box.x0, box.x1) && cut(a.z, b.z - a.z, box.z0, box.z1);
}

bool line_meets(const Line& line, const Box& box) {
    if (line.size() == 1) {
        return box.holds(line[0]);
    }
    for (std::size_t i = 1; i < line.size(); ++i) {
        if (segment_meets(line[i - 1], line[i], box)) {
            return true;
        }
    }
    return false;
}

bool outline_meets(const Outline& outline, const Box& box) {
    if (line_meets(outline.outer, box) || segment_meets(outline.outer.back(), outline.outer.front(), box)) {
        return true;
    }
    return inside(outline, {(box.x0 + box.x1) / 2, (box.z0 + box.z1) / 2}) ||
           std::ranges::any_of(outline.holes, [&](const Line& hole) { return line_meets(hole, box); });
}

Line clip(const Line& ring, const Box& box) {
    Line now = ring;
    for (int side = 0; side < 4 && !now.empty(); ++side) {
        const auto room = [&](Metres p) {  // how far within this side
            switch (side) {
                case 0: return p.x - box.x0;
                case 1: return box.x1 - p.x;
                case 2: return p.z - box.z0;
                default: return box.z1 - p.z;
            }
        };
        Line next;
        for (std::size_t i = 0; i < now.size(); ++i) {
            const Metres a = now[(i + now.size() - 1) % now.size()], b = now[i];
            const double in_a = room(a), in_b = room(b);
            if ((in_a >= 0) != (in_b >= 0)) {
                next.push_back(between(a, b, in_a / (in_a - in_b)));
            }
            if (in_b >= 0) {
                next.push_back(b);
            }
        }
        now = std::move(next);
    }
    return now;
}

Line strip(const Line& line, double width) {
    Line left, right;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const Metres before = line[i > 0 ? i - 1 : 0], after = line[std::min(i + 1, line.size() - 1)];
        const double long_way = std::max(distance(before, after), 1e-9);
        const double x = -(after.z - before.z) / long_way * width / 2, z = (after.x - before.x) / long_way * width / 2;
        left.push_back({line[i].x - x, line[i].z - z});
        right.push_back({line[i].x + x, line[i].z + z});
    }
    left.insert(left.end(), right.rbegin(), right.rend());
    return left;
}

std::vector<Metres> samples(const Outline& outline, int most) {
    const Box box = box_of(outline.outer);
    const double step = std::max(0.7, std::sqrt(std::max(area_of(outline), 0.0) / most));
    std::vector<Metres> found;
    for (double z = box.z0 + step / 2; z < box.z1; z += step) {
        for (double x = box.x0 + step / 2; x < box.x1; x += step) {
            if (inside(outline, {x, z})) {
                found.push_back({x, z});
            }
        }
    }
    if (found.empty()) {
        found.push_back(centre_of(outline.outer));
    }
    return found;
}

std::vector<Line> join_rings(std::vector<Piece> pieces, int& open) {
    std::vector<Line> rings;
    std::multimap<std::int64_t, std::size_t> ends;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (pieces[i].nodes.size() > 1) {
            ends.emplace(pieces[i].nodes.front(), i);
            ends.emplace(pieces[i].nodes.back(), i);
        }
    }
    std::vector<bool> used(pieces.size());
    for (std::size_t first = 0; first < pieces.size(); ++first) {
        if (used[first] || pieces[first].nodes.size() < 2) {
            continue;
        }
        used[first] = true;
        Piece ring = pieces[first];
        while (ring.nodes.front() != ring.nodes.back()) {
            std::size_t next = pieces.size();
            for (auto [it, end] = ends.equal_range(ring.nodes.back()); it != end; ++it) {
                if (!used[it->second]) {
                    next = it->second;
                    break;
                }
            }
            if (next == pieces.size()) {
                break;
            }
            used[next] = true;
            Piece& more = pieces[next];
            if (more.nodes.front() != ring.nodes.back()) {
                std::ranges::reverse(more.nodes);
                std::ranges::reverse(more.points);
            }
            ring.nodes.insert(ring.nodes.end(), more.nodes.begin() + 1, more.nodes.end());
            ring.points.insert(ring.points.end(), more.points.begin() + 1, more.points.end());
        }
        if (ring.nodes.front() != ring.nodes.back() || ring.nodes.size() < 4) {
            ++open;
            continue;
        }
        ring.points.pop_back();
        rings.push_back(std::move(ring.points));
    }
    return rings;
}

std::vector<Line> join_lines(std::vector<Piece> pieces) {
    std::unordered_map<std::int64_t, std::size_t> starts;
    std::unordered_map<std::int64_t, bool> is_end;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        starts.emplace(pieces[i].nodes.front(), i);
        is_end[pieces[i].nodes.back()] = true;
    }
    std::vector<Line> lines;
    std::vector<bool> used(pieces.size());
    const auto follow = [&](std::size_t i) {
        Line line = pieces[i].points;
        used[i] = true;
        for (auto next = starts.find(pieces[i].nodes.back()); next != starts.end() && !used[next->second]; next = starts.find(pieces[i].nodes.back())) {
            i = next->second;
            used[i] = true;
            line.insert(line.end(), pieces[i].points.begin() + 1, pieces[i].points.end());
        }
        lines.push_back(std::move(line));
    };
    for (const bool rings : {false, true}) {  // first the lines with a beginning, then what goes round
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (!used[i] && (rings || !is_end.contains(pieces[i].nodes.front()))) {
                follow(i);
            }
        }
    }
    return lines;
}

std::vector<Outline> sea_in(const std::vector<Line>& coasts, const Box& box, bool all_sea, int& broken) {
    const double wide = box.x1 - box.x0, high = box.z1 - box.z0, round = 2 * (wide + high);
    // How far round the box a place on its edge lies, clockwise on the map from the north-west corner.
    const auto place_on_edge = [&](Metres p) {
        const std::array<double, 4> gap{std::abs(p.z - box.z0), std::abs(p.x - box.x1), std::abs(p.z - box.z1), std::abs(p.x - box.x0)};
        switch (std::ranges::min_element(gap) - gap.begin()) {
            case 0: return p.x - box.x0;
            case 1: return wide + p.z - box.z0;
            case 2: return wide + high + box.x1 - p.x;
            default: return 2 * wide + high + box.z1 - p.z;
        }
    };
    const std::array<std::pair<double, Metres>, 4> corners{{{0, {box.x0, box.z0}}, {wide, {box.x1, box.z0}},
                                                            {wide + high, {box.x1, box.z1}}, {2 * wide + high, {box.x0, box.z1}}}};
    std::vector<Line> crossing, rings;
    for (const Line& coast : coasts) {
        const bool closed = coast.size() > 3 && distance(coast.front(), coast.back()) < 0.005;
        if (closed && std::ranges::all_of(coast, [&](Metres p) { return box.holds(p); })) {
            rings.emplace_back(coast.begin(), coast.end() - 1);
            continue;
        }
        // Cut the line into the runs inside. A ring begins outside, so that no run is cut in two.
        const std::size_t n = coast.size() - 1;
        std::size_t start = 0;
        if (closed) {
            while (box.holds(coast[start])) {
                ++start;
            }
        }
        Line run;
        for (std::size_t k = 0; k < n; ++k) {
            const Metres a = coast[(start + k) % n], b = closed ? coast[(start + k + 1) % n] : coast[k + 1];
            const bool in_a = box.holds(a), in_b = box.holds(b);
            if (!in_a && !in_b && !segment_meets(a, b, box)) {
                continue;
            }
            double from = 0, to = 1;
            const auto cut = [&](double p, double step, double low, double top) {
                if (step != 0) {
                    from = std::max(from, std::min((low - p) / step, (top - p) / step));
                    to = std::min(to, std::max((low - p) / step, (top - p) / step));
                }
            };
            cut(a.x, b.x - a.x, box.x0, box.x1);
            cut(a.z, b.z - a.z, box.z0, box.z1);
            if (run.empty()) {
                if (in_a) {  // only an open line's first point
                    ++broken;
                }
                run.push_back(in_a ? a : between(a, b, from));
                if (in_a) {
                    run.front().x = std::numeric_limits<double>::quiet_NaN();
                }
            }
            run.push_back(in_b ? b : between(a, b, to));
            if (!in_b) {
                if (!std::isnan(run.front().x)) {
                    crossing.push_back(std::move(run));
                }
                run.clear();
            }
        }
        broken += !run.empty();
    }
    std::vector<Outline> seas;
    std::vector<Line> islands;
    for (Line& ring : rings) {
        if (signed_area(ring) > 0) {
            seas.push_back({std::move(ring), {}});
        } else {
            islands.push_back(std::move(ring));
        }
    }
    // From where one coast leaves the box, the sea's edge follows the box clockwise to where the next one enters.
    std::vector<bool> used(crossing.size());
    for (std::size_t first = 0; first < crossing.size(); ++first) {
        if (used[first]) {
            continue;
        }
        Line ring;
        for (std::size_t now = first;;) {
            used[now] = true;
            ring.insert(ring.end(), crossing[now].begin(), crossing[now].end());
            const double leaves = place_on_edge(crossing[now].back());
            std::size_t next = first;
            double least = std::numeric_limits<double>::infinity();
            for (std::size_t i = 0; i < crossing.size(); ++i) {
                double gap = place_on_edge(crossing[i].front()) - leaves;
                gap += gap < 0 ? round : 0;
                if (gap < least && (!used[i] || i == first)) {
                    least = gap, next = i;
                }
            }
            for (int turn = 0; turn < 2; ++turn) {
                for (const auto& [at, corner] : corners) {
                    const double gap = at + turn * round - leaves;
                    if (gap > 0 && gap < least) {
                        ring.push_back(corner);
                    }
                }
            }
            if (next == first) {
                break;
            }
            now = next;
        }
        seas.push_back({std::move(ring), {}});
    }
    if (seas.empty() && all_sea) {
        seas.push_back({{corners[0].second, corners[1].second, corners[2].second, corners[3].second}, {}});
    }
    for (Line& island : islands) {
        for (Outline& sea : seas) {
            if (inside(sea.outer, island.front())) {
                sea.holes.push_back(std::move(island));
                break;
            }
        }
    }
    return seas;
}

Side side_of(const std::vector<Line>& coasts, Metres p) {
    constexpr double kSame = 1e-6;
    double best = std::numeric_limits<double>::infinity(), best_aside = 0;
    Side found = Side::unknown;
    for (const Line& coast : coasts) {
        const bool closed = distance(coast.front(), coast.back()) < 0.005;
        for (std::size_t i = 1; i < coast.size(); ++i) {
            const Metres a = coast[i - 1], b = coast[i];
            const double long_way = distance(a, b), apart = distance_to_segment(p, a, b);
            if (long_way == 0 || apart > best + kSame) {
                continue;
            }
            // Where a corner is nearest, both its pieces are equally far and may disagree. The one that the place lies further
            // aside of is right, whether the corner points to the sea or to the land.
            const double side = ((b.x - a.x) * (p.z - a.z) - (b.z - a.z) * (p.x - a.x)) / long_way;
            if (apart < best - kSame || std::abs(side) > best_aside) {
                best = std::min(best, apart), best_aside = std::abs(side), found = side > 0 ? Side::sea : Side::land;
                const bool at_end = !closed && ((i == 1 && distance(p, a) <= apart + kSame) || (i + 1 == coast.size() && distance(p, b) <= apart + kSame));
                found = at_end ? Side::unknown : found;
            }
        }
    }
    return found;
}

void Finder::add(const Box& box, std::uint32_t thing) {
    for (int z = cell_of(box.z0); z <= cell_of(box.z1); ++z) {
        for (int x = cell_of(box.x0); x <= cell_of(box.x1); ++x) {
            cells_.emplace_back(cell_key(x, z), thing);
        }
    }
}

void Finder::finish() { std::ranges::sort(cells_); }

std::vector<std::uint32_t> Finder::near(const Box& box) const {
    std::vector<std::uint32_t> found;
    for (int z = cell_of(box.z0); z <= cell_of(box.z1); ++z) {
        for (int x = cell_of(box.x0); x <= cell_of(box.x1); ++x) {
            const std::uint64_t key = cell_key(x, z);
            for (auto it = std::ranges::lower_bound(cells_, std::pair{key, 0U}); it != cells_.end() && it->first == key; ++it) {
                found.push_back(it->second);
            }
        }
    }
    std::ranges::sort(found);
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

}  // namespace real
