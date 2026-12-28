#include "life/real_walks.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <tuple>

#include "life/real_roads.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"

namespace {

constexpr double kStepUp = 0.6, kStairUp = 1.1;  // from one place to the next
constexpr double kJoined = 1.3;                  // ends this near to another way lead onto it
constexpr double kCorner = 9;                    // the widest corner that people cut across
constexpr double kShortest = 4;
constexpr double kCell = 8;

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
std::pair<int, int> cell_of(const Spot& p) { return {static_cast<int>(std::floor(p.x / kCell)), static_cast<int>(std::floor(p.z / kCell))}; }

bool is_walked(const real::Way& way) {
    using enum real::WayKind;
    return way.kind == service || way.kind == laneway || way.kind == pedestrian || way.kind == footway || way.kind == steps || way.kind == pier;
}

class Walks {
public:
    Walks(const real::Tile& tile, const real::StreetPlan& streets, const real::Ground& ground, const World& built) : tile_(tile), streets_(streets), ground_(ground), built_(built), region_(tile.region_x, tile.region_z) {}

    WalkPlan run(const std::vector<RoadMouth>& mouths) {
        for (std::size_t w = 0; w < tile_.ways.size(); ++w) {
            add_way(w);
        }
        const std::size_t footpaths = out_.pieces.size();
        for (std::size_t i = 0; i < footpaths; ++i) {
            enter(i);
        }
        std::vector<const RoadMouth*> without_kerbs;
        for (const RoadMouth& mouth : mouths) {
            if (!add_crossing(mouth) && mouth.lights && mouth.stop_at >= 0) {
                without_kerbs.push_back(&mouth);  // there are tracks beside it, or the other half of the road
            }
        }
        for (std::size_t i = footpaths; i < out_.pieces.size(); ++i) {
            enter(i);
        }
        for (const real::Spot& spot : tile_.spots) {
            if (spot.kind == real::SpotKind::crossing) {
                add_wide_crossing(spot, mouths);
            }
        }
        for (const RoadMouth* mouth : without_kerbs) {
            add_over_all_of_it(mouth->way, (mouth->clear_at + mouth->stop_at) / 2, mouths);
        }
        const std::size_t ways = out_.pieces.size();
        for (std::size_t i = 0; i < ways; ++i) {
            join(static_cast<int>(i), true);
            join(static_cast<int>(i), false);
        }
        leave_out_lost_crossings();
        for (WalkPlan::Piece& piece : out_.pieces) {
            piece.density = density_at(piece.path.at(piece.path.length() / 2).at);
            piece.narrow = is_narrow(piece);
        }
        add_squares();
        return std::move(out_);
    }

private:
    bool here(const Spot& p) const { return region_of(p.x, p.z) == region_; }
    real::Cover cover(const Spot& p) const { return ground_.cover.near(real::column(p.x), real::column(p.z)); }
    static bool on_wheels(real::Cover c) { return c == real::Cover::road || c == real::Cover::tram || c == real::Cover::train || c == real::Cover::water; }
    // Where somebody would stand, with room for the shoulders; nothing if something is in the way.
    std::optional<double> stand(double x, double y, double z, double reach) const {
        const auto top = surface_near(built_, x, y, z, reach, 2);
        if (!top) {
            return std::nullopt;
        }
        constexpr double kShoulder = 0.45, kDiagonal = 0.32;  // people keep up to this far to one side
        for (const auto& [dx, dz] : {std::pair{kShoulder, 0.0}, {-kShoulder, 0.0}, {0.0, kShoulder}, {0.0, -kShoulder}, {kDiagonal, kDiagonal}, {kDiagonal, -kDiagonal}, {-kDiagonal, kDiagonal}, {-kDiagonal, -kDiagonal}}) {
            if (region_of(x + dx, z + dz) == region_ && !surface_near(built_, x + dx, *top, z + dz, kStairUp, 2)) {
                return std::nullopt;
            }
        }
        return top;
    }

    void add_way(std::size_t w);
    void add_along(std::size_t w, float middle, float reach, bool beyond_kerb, bool stairs);
    void enter(std::size_t piece) {
        for (const Spot& p : out_.pieces[piece].path.points) {
            near_[cell_of(p)].insert(static_cast<int>(piece));
        }
    }
    bool is_on_a_footpath(const Spot& p, double reach) const;
    bool add_crossing(const RoadMouth& mouth);
    void add_wide_crossing(const real::Spot& spot, const std::vector<RoadMouth>& mouths);
    void add_over_all_of_it(std::size_t way, float along, const std::vector<RoadMouth>& mouths);
    std::optional<Path> across(const Spot& a, const Spot& b, bool over_road) const;
    std::optional<Path> way_between(const Spot& a, const Spot& b, bool over_road) const;
    void join(int piece, bool start);
    void leave_out_lost_crossings();
    double density_at(const Spot& at) const;
    bool is_narrow(const WalkPlan::Piece& piece) const;
    void add_squares();

    const real::Tile& tile_;
    const real::StreetPlan& streets_;
    const real::Ground& ground_;
    const World& built_;
    RegionKey region_;
    WalkPlan out_;
    std::map<std::pair<int, int>, std::set<int>> near_;
};

void Walks::add_way(std::size_t w) {
    const real::Way& way = tile_.ways[w];
    if (streets_.length(w) < 2) {
        return;
    }
    if (real::sort_of(way) == real::Sort::road) {
        const real::CrossSection section = real::cross_section(way);
        for (const auto& [strip, kerb] : {std::pair{section.footpath_left, section.kerb_left}, {section.footpath_right, section.kerb_right}}) {
            if (strip.exists()) {
                add_along(w, (strip.from + strip.to) / 2 - kerb, (strip.to - strip.from) / 2, true, false);
            }
        }
    } else if (is_walked(way)) {
        add_along(w, 0, std::max(way.width, 1.5F) / 2, false, way.kind == real::WayKind::steps);
    }
}

// Follows a way as near to the middle of its strip as posts, trees and benches allow.
void Walks::add_along(std::size_t w, float middle, float reach, bool beyond_kerb, bool stairs) {
    const real::Way& way = tile_.ways[w];
    const bool on_ground = way.layer == 0 && !way.bridge && !way.tunnel;
    const float length = streets_.length(w);
    Path path;
    double before = 0, height = 0;
    const auto finish = [&] {
        if (path.points.size() > 1 && path.length() >= kShortest) {
            out_.pieces.push_back({std::move(path), {}, 0, false, {}, {}});
        }
        path = {};
    };
    for (int i = 0; i <= static_cast<int>(length * 2); ++i) {
        const float s = static_cast<float>(i) / 2;
        const float side = beyond_kerb ? (middle < 0 ? -1.F : 1.F) * streets_.half_width(w, s) + middle : middle;
        std::optional<std::pair<double, Spot>> best;
        double best_offset = 0;
        const double most = std::max(0.0, static_cast<double>(reach) - 0.6);
        for (int k = -8; k <= 8; ++k) {
            const double offset = k * 0.5;
            if (std::abs(offset) > most || (!path.points.empty() && std::abs(offset - before) > 0.5)) {
                continue;
            }
            const float to = side + static_cast<float>(offset);
            const auto at = streets_.place(w, s, to);
            Spot p{at.x, path.points.empty() ? streets_.surface(w, s, to) : height, at.z};
            if (!here(p) || (on_wheels(cover(p)) && (on_ground || std::abs(p.y - ground_.top.near(real::column(p.x), real::column(p.z)) / 2.0) < 2.5))) {
                continue;
            }
            const auto top = stand(p.x, p.y, p.z, path.points.empty() ? 1.3 : stairs ? kStairUp : kStepUp);
            const double cost = std::abs(offset - before) * (path.points.empty() ? 0 : 1) + std::abs(offset) * 0.3;
            if (top && (!best || cost < best->first)) {
                p.y = *top;
                best = {cost, p};
                best_offset = offset;
            }
        }
        if (!best) {
            finish();
            continue;
        }
        path.add(best->second);
        before = best_offset;
        height = best->second.y;
    }
    finish();
}

// A straight line that somebody can walk, if there is one.
std::optional<Path> Walks::across(const Spot& a, const Spot& b, bool over_road) const {
    const int steps = std::max(1, static_cast<int>(std::ceil(flat(a, b) * 2)));
    Path path;
    double height = a.y;
    for (int i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        Spot p{std::lerp(a.x, b.x, t), height, std::lerp(a.z, b.z, t)};
        if (!here(p) || (!over_road && on_wheels(cover(p)))) {
            return std::nullopt;
        }
        const auto top = stand(p.x, height, p.z, kStepUp);
        if (!top) {
            return std::nullopt;
        }
        height = p.y = *top;
        path.add(p);
    }
    if (std::abs(height - b.y) > kStepUp || path.points.size() < 2) {
        return std::nullopt;
    }
    return path;
}

// The straight line, or a short way round the posts, chains and platforms that stand in it.
std::optional<Path> Walks::way_between(const Spot& a, const Spot& b, bool over_road) const {
    if (auto line = across(a, b, over_road)) {
        return line;
    }
    constexpr int kRound = 5;
    const int x0 = real::column(std::min(a.x, b.x)) - kRound, z0 = real::column(std::min(a.z, b.z)) - kRound;
    const int width = real::column(std::max(a.x, b.x)) + kRound - x0 + 1, depth = real::column(std::max(a.z, b.z)) + kRound - z0 + 1;
    const auto cell = [&](const Spot& p) { return (real::column(p.z) - z0) * width + real::column(p.x) - x0; };
    const double length = std::max(0.1, flat(a, b));
    struct Known {
        double cost = 1e9, height = 0;
        int from = -1;
        bool done = false;
    };
    std::vector<Known> known(static_cast<std::size_t>(width * depth));
    std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<>> open;
    const int start = cell(a), goal = cell(b);
    known[static_cast<std::size_t>(start)] = {0, a.y, -1, false};
    open.push({0, start});
    const auto step = [&](int x, int z, double height) -> std::optional<double> {
        const Spot p{x + 0.5, height, z + 0.5};
        if (x < x0 || z < z0 || x >= x0 + width || z >= z0 + depth || !here(p) || (!over_road && on_wheels(cover(p)))) {
            return std::nullopt;
        }
        return surface_near(built_, p.x, height, p.z, kStepUp, 2);
    };
    while (!open.empty()) {
        const int at = open.top().second;
        open.pop();
        Known& now = known[static_cast<std::size_t>(at)];
        if (now.done) {
            continue;
        }
        now.done = true;
        if (at == goal) {
            break;
        }
        const int x = x0 + at % width, z = z0 + at / width;
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                const auto top = dx == 0 && dz == 0 ? std::nullopt : step(x + dx, z + dz, now.height);
                if (!top || (dx != 0 && dz != 0 && (!step(x + dx, z, now.height) || !step(x, z + dz, now.height)))) {
                    continue;
                }
                const double beside = std::abs((x + dx + 0.5 - a.x) * (b.z - a.z) - (z + dz + 0.5 - a.z) * (b.x - a.x)) / length;
                const double cost = now.cost + std::hypot(dx, dz) * (1 + beside * 0.15);
                Known& next = known[static_cast<std::size_t>((z + dz - z0) * width + x + dx - x0)];
                if (cost < next.cost) {
                    next = {cost, *top, at, false};
                    open.push({cost, (z + dz - z0) * width + x + dx - x0});
                }
            }
        }
    }
    const Known& end = known[static_cast<std::size_t>(goal)];
    if (!end.done || std::abs(end.height - b.y) > kStepUp || end.cost > length * 1.7 + 4) {
        return std::nullopt;
    }
    std::vector<Spot> places{b};
    for (int at = end.from; at >= 0 && at != start; at = known[static_cast<std::size_t>(at)].from) {
        places.push_back({x0 + at % width + 0.5, known[static_cast<std::size_t>(at)].height, z0 + at / width + 0.5});
    }
    places.push_back(a);
    std::ranges::reverse(places);
    // Straight wherever nothing is in the way.
    Path path;
    path.add(a);
    for (std::size_t i = 0; i + 1 < places.size();) {
        std::size_t next = i + 1;
        std::optional<Path> line;
        for (std::size_t far = places.size() - 1; far > i + 1; --far) {
            if ((line = across(places[i], places[far], over_road))) {
                next = far;
                break;
            }
        }
        if (line) {
            for (const Spot& p : line->points) {
                path.add(p);
            }
        }
        path.add(places[next]);
        i = next;
    }
    if (path.points.size() < 2) {
        return std::nullopt;
    }
    return path;
}

bool Walks::add_crossing(const RoadMouth& mouth) {
    const auto way = static_cast<std::size_t>(mouth.way);
    const float length = streets_.length(way);
    const float middle = mouth.walk && mouth.stop_at >= 0 ? (mouth.clear_at + mouth.stop_at) / 2 : mouth.clear_at + 1.5F * static_cast<float>(mouth.outward);
    for (const float shift : {0.F, 1.F, -1.F, 2.F, 3.F}) {
        const float s = middle + shift * static_cast<float>(mouth.outward);
        if (s < 0 || s > length) {
            continue;
        }
        // Corners are rounded off, so the kerb can lie farther out than along the street.
        const auto kerb = [&](float sign) -> std::optional<Spot> {
            constexpr float kWidest = 9;
            for (float out = 1.2F; out < kWidest; out += 0.5F) {
                const float side = sign * (streets_.half_width(way, s) + out);
                const auto at = streets_.place(way, s, side);
                const Spot p{at.x, streets_.surface(way, s, side), at.z};
                if (!here(p)) {
                    return std::nullopt;
                }
                if (on_wheels(cover(p))) {
                    continue;
                }
                if (const auto top = stand(p.x, p.y, p.z, 1.6)) {
                    return Spot{p.x, *top, p.z};
                }
            }
            return std::nullopt;
        };
        const auto left = kerb(-1), right = kerb(1);
        if (!left || !right) {
            continue;
        }
        const Spot &a = *left, &b = *right;
        if (auto path = way_between(a, b, true)) {
            WalkPlan::Crossing crossing;
            if (mouth.lights) {
                crossing.signals = mouth.junction;
            }
            crossing.crosses_north_south = mouth.drives_along_x;
            out_.pieces.push_back({std::move(*path), crossing, 0, false, {}, {}});
            return true;
        }
    }
    return false;
}

bool Walks::is_on_a_footpath(const Spot& p, double reach) const {
    const auto [cx, cz] = cell_of(p);
    for (int x = cx - 1; x <= cx + 1; ++x) {
        for (int z = cz - 1; z <= cz + 1; ++z) {
            const auto found = near_.find({x, z});
            if (found != near_.end() && std::ranges::any_of(found->second, [&](int i) {
                    const WalkPlan::Piece& piece = out_.pieces[static_cast<std::size_t>(i)];
                    return !piece.crossing && std::ranges::any_of(piece.path.points, [&](const Spot& q) { return flat(p, q) < reach && std::abs(p.y - q.y) < 1.6; });
                })) {
                return true;
            }
        }
    }
    return false;
}

// Where the map has a crossing on a street whose two directions, and the tracks between them, are ways of their own: from
// the footpath on one side to that on the other, over all of it.
void Walks::add_wide_crossing(const real::Spot& spot, const std::vector<RoadMouth>& mouths) {
    constexpr float kOnTheWay = 2.5F;
    std::optional<std::pair<std::size_t, float>> on;
    float least = kOnTheWay;
    for (std::size_t w = 0; w < tile_.ways.size(); ++w) {
        if (real::sort_of(tile_.ways[w]) != real::Sort::road) {
            continue;
        }
        for (float s = 0; s <= streets_.length(w); s += 1) {
            const auto at = streets_.place(w, s, 0);
            if (const auto away = static_cast<float>(std::hypot(at.x - spot.at.x, at.z - spot.at.z)); away < least) {
                least = away;
                on = {w, s};
            }
        }
    }
    if (on) {
        add_over_all_of_it(on->first, on->second, mouths);
    }
}

void Walks::add_over_all_of_it(std::size_t way, float along, const std::vector<RoadMouth>& mouths) {
    constexpr float kWidest = 32, kOnlyAShift = 6;
    constexpr double kOnThePath = 2, kTheSame = 6;
    const float length = streets_.length(way);
    for (int k = 0; k <= 2 * static_cast<int>(kOnlyAShift); ++k) {
        const float s = along + static_cast<float>(k % 2 == 0 ? k / 2 : -(k + 1) / 2);
        if (s < 1 || s > length - 1) {
            continue;
        }
        const auto side_of = [&](float sign) -> std::optional<Spot> {
            for (float out = streets_.half_width(way, s) + 1; out < kWidest; out += 0.5F) {
                const auto at = streets_.place(way, s, sign * out);
                Spot p{at.x, streets_.surface(way, s, 0), at.z};
                if (!here(p)) {
                    return std::nullopt;
                }
                if (on_wheels(cover(p))) {
                    continue;
                }
                const auto top = stand(p.x, p.y, p.z, 1.6);
                p.y = top.value_or(p.y);
                if (top && is_on_a_footpath(p, kOnThePath)) {
                    return p;
                }
            }
            return std::nullopt;
        };
        const auto left = side_of(-1), right = side_of(1);
        if (!left || !right) {
            continue;
        }
        const Spot &a = *left, &b = *right;
        // The other carriageway's crossing is part of the same one, and so may be the one at the junction's mouth.
        const auto same = [&](const WalkPlan::Piece& p) {
            const Spot &c = p.path.points.front(), &d = p.path.points.back();
            return p.crossing && ((flat(a, c) < kTheSame && flat(b, d) < kTheSame) || (flat(a, d) < kTheSame && flat(b, c) < kTheSame));
        };
        if (std::ranges::any_of(out_.pieces, same)) {
            return;
        }
        auto path = way_between(a, b, true);
        if (!path) {
            continue;
        }
        const auto before = streets_.place(way, s - 1, 0), after = streets_.place(way, s + 1, 0);
        WalkPlan::Crossing crossing;
        crossing.crosses_north_south = std::abs(after.x - before.x) > std::abs(after.z - before.z);
        const auto here_on = streets_.place(way, s, 0);
        constexpr double kOfThisJunction = 40;
        double nearest = kOfThisJunction;
        for (const RoadMouth& mouth : mouths) {
            const double away = std::hypot(mouth.junction.x - here_on.x, mouth.junction.z - here_on.z);
            if (mouth.lights && away < nearest) {
                nearest = away;
                crossing.signals = mouth.junction;
            }
        }
        out_.pieces.push_back({std::move(*path), crossing, 0, false, {}, {}});
        enter(out_.pieces.size() - 1);
        return;
    }
}

// Where one can go on from the end of a piece: onto another beside it, or round the corner.
void Walks::join(int piece, bool start) {
    const auto of = [&](int i) -> WalkPlan::Piece& { return out_.pieces[static_cast<std::size_t>(i)]; };
    const Spot end = start ? of(piece).path.points.front() : of(piece).path.points.back();
    struct Place {
        double away;
        int piece;
        std::size_t point;
        auto operator<=>(const Place&) const = default;
    };
    std::vector<Place> places;
    std::set<int> others;
    const auto [cx, cz] = cell_of(end);
    for (int x = cx - 2; x <= cx + 2; ++x) {
        for (int z = cz - 2; z <= cz + 2; ++z) {
            if (const auto found = near_.find({x, z}); found != near_.end()) {
                others.insert(found->second.begin(), found->second.end());
            }
        }
    }
    others.erase(piece);
    for (const int other : others) {
        const auto& points = of(other).path.points;
        // A crossing is entered at its ends only.
        const std::size_t step = of(other).crossing ? points.size() - 1 : 1;
        Place best{kCorner, other, 0};
        for (std::size_t n = 0; n < points.size(); n += step) {
            if (const double away = flat(points[n], end); away < best.away && std::abs(points[n].y - end.y) < 2) {
                best = {away, other, n};
            }
        }
        if (best.away < kCorner) {
            places.push_back(best);
        }
    }
    std::ranges::sort(places);
    const auto links = [&](int i, bool from_start) -> std::vector<WalkPlan::Link>& { return from_start ? of(i).from_start : of(i).from_end; };
    int corners = 0;
    for (const Place& place : places) {
        const double at = of(place.piece).path.travelled[place.point];
        if (place.away < kJoined) {
            links(piece, start).push_back({place.piece, at});
        } else if (corners < 4) {
            if (auto path = way_between(end, of(place.piece).path.points[place.point], false)) {
                ++corners;
                const int corner = static_cast<int>(out_.pieces.size());
                const double length = path->length();
                out_.pieces.push_back({std::move(*path), {}, 0, false, {{piece, start ? 0 : of(piece).path.length()}}, {{place.piece, at}}});
                links(piece, start).push_back({corner, 0});
                // Those who come the other way, from the end of a piece, take the same corner.
                if (at < 0.5) {
                    links(place.piece, true).push_back({corner, length});
                } else if (at > of(place.piece).path.length() - 0.5) {
                    links(place.piece, false).push_back({corner, length});
                }
            }
        }
    }
}

// Nobody sets out over a road where there is no way on at the other side.
void Walks::leave_out_lost_crossings() {
    std::vector<int> number(out_.pieces.size(), 0);
    std::vector<WalkPlan::Piece> kept;
    for (std::size_t i = 0; i < number.size(); ++i) {
        WalkPlan::Piece& p = out_.pieces[i];
        if (p.crossing && (p.from_start.empty() || p.from_end.empty())) {
            number[i] = -1;
        } else {
            number[i] = static_cast<int>(kept.size());
            kept.push_back(std::move(p));
        }
    }
    for (WalkPlan::Piece& p : kept) {
        for (auto* links : {&p.from_start, &p.from_end}) {
            std::erase_if(*links, [&](const WalkPlan::Link& l) { return number[static_cast<std::size_t>(l.piece)] < 0; });
            for (WalkPlan::Link& l : *links) {
                l.piece = number[static_cast<std::size_t>(l.piece)];
            }
        }
    }
    out_.pieces = std::move(kept);
}

bool Walks::is_narrow(const WalkPlan::Piece& piece) const {
    constexpr double kAside = 0.45;
    for (double s = 0; s < piece.path.length() + 0.25; s += 0.25) {
        const Pose p = piece.path.at(std::min(s, piece.path.length()));
        for (const double side : {-kAside, kAside}) {
            const Spot at{p.at.x - p.along_z * side, p.at.y, p.at.z + p.along_x * side};
            if (here(at) && (!surface_near(built_, at.x, at.y, at.z, kStairUp, 2) || (!piece.crossing && on_wheels(cover(at))))) {
                return true;
            }
        }
    }
    return false;
}

// Crowds near shops, food, stops and stations; quiet elsewhere.
double Walks::density_at(const Spot& at) const {
    constexpr double kNear = 45;
    double busy = 0;
    for (const real::Spot& s : tile_.spots) {
        using enum real::SpotKind;
        const double weight = s.kind == shop || s.kind == food ? 1 : s.kind == tram_stop || s.kind == station_entrance ? 2 : s.kind == station ? 5 : 0;
        busy += weight > 0 && std::hypot(s.at.x - at.x, s.at.z - at.z) < kNear ? weight : 0;
    }
    return std::lerp(1 / 26.0, 1 / 4.0, std::min(1.0, busy / 12));
}

void Walks::add_squares() {
    constexpr int kSide = 48, kFewest = 200;
    const int x0 = region_.first * region_size, z0 = region_.second * region_size;
    for (const real::Area& area : tile_.areas) {
        const bool plaza = area.kind == real::AreaKind::plaza;
        if (!plaza && area.kind != real::AreaKind::park && area.kind != real::AreaKind::garden) {
            continue;
        }
        std::map<std::pair<int, int>, WalkPlan::Square> parts;
        real::fill_outline(area.outline, x0, z0, 0, [&](int x, int z) {
            const Spot at{x + 0.5, 0, z + 0.5};
            if (!here(at) || on_wheels(cover(at)) || cover(at) == real::Cover::building || cover(at) == real::Cover::lane) {
                return;
            }
            const int px = (x - x0) / kSide, pz = (z - z0) / kSide;
            WalkPlan::Square& part = parts[{px, pz}];
            if (part.inside.empty()) {
                part = {x0 + px * kSide, z0 + pz * kSide, kSide, kSide, 0, std::vector<bool>(static_cast<std::size_t>(kSide * kSide), false), plaza ? 22.0 : 150.0};
            }
            part.inside[static_cast<std::size_t>((z - part.z0) * kSide + (x - part.x0))] = true;
        });
        for (auto& [key, part] : parts) {
            std::vector<int> heights;
            for (int i = 0; i < kSide * kSide; ++i) {
                if (part.inside[static_cast<std::size_t>(i)]) {
                    heights.push_back(ground_.y_on(part.x0 + i % kSide, part.z0 + i / kSide));
                }
            }
            if (static_cast<int>(heights.size()) >= kFewest) {
                std::ranges::nth_element(heights, heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2));
                part.y = heights[heights.size() / 2];
                out_.squares.push_back(std::move(part));
            }
        }
    }
}

}  // namespace

WalkPlan plan_walks(const real::Tile& tile, const real::StreetPlan& streets, const real::Ground& ground, const World& built, const std::vector<RoadMouth>& mouths) { return Walks(tile, streets, ground, built).run(mouths); }
