#include "engine/tools/smooth_street/land.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <string_view>

namespace street {

namespace {

// The net: along Flinders Street and along Swanston Street, in metres from the crossing.
constexpr double kWest = -290, kEast = 290, kNorth = -230, kSouth = 300;
constexpr double kBlock = 5;              // the height changes evenly within half a square of this size
constexpr int kInBlock = 4;
constexpr double kFine = kBlock / kInBlock;
constexpr int kAcross = static_cast<int>((kEast - kWest) / kFine), kDown = static_cast<int>((kSouth - kNorth) / kFine);
constexpr int kBlocksAcross = kAcross / kInBlock, kBlocksDown = kDown / kInBlock;
constexpr int kFar = 1000;

struct Along {
    double u, v;
};
Along along(Point p) { return {dot(p, kAlongFlinders), dot(p, kAlongSwanston)}; }

bool is_any(std::string_view word, std::initializer_list<std::string_view> of) { return std::ranges::find(of, word) != of.end(); }

double number_of(std::string_view word, double otherwise) {
    double out = otherwise;
    return std::from_chars(word.data(), word.data() + word.size(), out).ec == std::errc() ? out : otherwise;
}

// The railway's yard and the low bank of the river, along and across Flinders Street. Their edges follow the outlines that were measured round them: the platforms' roofs and the
// concourse. Where the wall between them runs was drawn by eye, for the map says nothing of walls.
const Line kSouthWall{{-400, 62}, {-340, 72}, {-231, 95}, {-178, 104.5}, {-134.8, 110}, {-98, 114}, {-66, 118}};
Line whole_line(std::initializer_list<Point> before, std::initializer_list<Point> after) {
    Line out(before);
    out.insert(out.end(), kSouthWall.begin(), kSouthWall.end());
    out.insert(out.end(), after);
    for (Point& p : out) {
        p = in_grid(p.x, p.z);
    }
    return out;
}

}  // namespace

Land::Land(const MapCut& cut) {
    find_ways(cut);
    frame_ways();
    find_heights(cut);
    find_knots(cut);
}

void Land::find_ways(const MapCut& cut) {
    constexpr double kLane = 3.2, kGutter = 0.5, kAlley = 2.2;
    yard_ = tidy(whole_line({{-66, 20.9}, {-70.8, 16.4}, {-83.4, 12.6}, {-281, 14}, {-400, 20}}, {}));
    low_ = tidy(whole_line({{-400, 420}}, {{-37, 128}, {-11, 134}, {20, 148}, {58, 154}, {90, 160}, {205, 192}, {420, 260}, {420, 460}}));
    for (const Thing& t : cut.things) {
        const std::string_view kind = t.word("highway"), rail = t.word("railway"), name = t.word("name"), layer = t.word("layer");
        const bool below = layer.starts_with('-') || t.word("tunnel") == "yes";
        if (is_any(kind, {"primary", "secondary", "tertiary", "unclassified", "residential", "service"}) && !below && !t.closed && t.word("bridge").empty() && name != "Princes Walk" && is_any(t.word("service"), {"", "alley"})) {
            const double lanes = number_of(t.word("lanes"), kind == "service" ? 0 : 2);
            roads_.push_back({.name = std::string(name), .line = t.line, .half = lanes == 0 ? kAlley : lanes * kLane / 2 + kGutter, .lanes = static_cast<int>(lanes), .one_way = t.word("oneway") == "yes"});
        } else if (is_any(kind, {"primary", "secondary"}) && !t.closed && !below) {  // on the bridge
            const double lanes = number_of(t.word("lanes"), 1);
            roads_.push_back({.name = std::string(name), .line = t.line, .half = lanes * kLane / 2 + kGutter, .lanes = static_cast<int>(lanes), .one_way = true});
        } else if (rail == "tram" && t.line.size() > 1) {
            tracks_.push_back(t.line);
        } else if (rail == "platform" && t.closed) {
            const Line outline = tidy(t.line);
            if (outline.empty()) {
                continue;
            }
            (layer == "-1" ? platforms_ : stops_).push_back(outline);
        } else if (rail == "rail" && !below) {
            rails_.push_back(t.line);
        } else if (t.closed && t.word("landuse") == "grass") {
            lawns_.push_back(tidy(t.line));
        } else if (t.closed && t.word("place") == "square" && name == "Federation Square") {
            square_ = tidy(t.line);
        } else if (t.closed && t.word("man_made") == "bridge" && name == "Princes Bridge") {
            bridge_ = tidy(t.line);
        } else if (t.closed && t.word("natural") == "water" && t.word("water") == "river") {
            river_ = tidy(t.line);
        }
    }
    std::erase_if(lawns_, [](const Line& l) { return l.empty(); });
}

void Land::frame_ways() {
    constexpr double kTramHalf = 3.3;  // wide enough to leave no strip of footpath between the trams and the cars beside them
    for (const Line& track : tracks_) {
        beds_.push_back({.name = std::abs(dot(unit(track.back() - track.front()), kAlongFlinders)) > 0.7 ? "Flinders Street" : "Swanston Street", .line = track, .half = kTramHalf});
    }
    for (auto* const ways : {&roads_, &beds_}) {
        for (Roadway& way : *ways) {
            way.least = way.most = way.line.at(0);
            for (const Point p : way.line) {
                way.least = {std::min(way.least.x, p.x), std::min(way.least.z, p.z)}, way.most = {std::max(way.most.x, p.x), std::max(way.most.z, p.z)};
            }
        }
    }
}

void Land::find_heights(const MapCut& cut) {
    struct Foot {
        Point at;
        double high;
    };
    std::vector<Foot> feet;
    std::map<std::int64_t, bool> seen;
    constexpr std::array<std::int64_t, 4> kDeep{804817, 804816, 802351, 817391};  // the station stands in the yard, and the bridges in the river
    for (const Slice& s : cut.slices) {
        if (std::ranges::find(kDeep, s.structure) == kDeep.end() && !seen[s.structure] && !is_in(low_, s.outline[0])) {
            seen[s.structure] = true;
            feet.push_back({middle_of(s.outline), s.foot});
        }
    }
    // Over the river nothing was measured but the top of the railing, 11.5 m; the roadway is a man's chest lower.
    constexpr double kDeck = 10.6;
    for (const Point p : {Point{38, 108}, {58, 104}, {50, 135}, {66, 130}, {75, 195}, {100, 255}, {120, 310}}) {
        feet.push_back({p, kDeck});
    }
    // At each knot a plane through what stands near by, the nearer the more it counts.
    constexpr double kReach = 26;
    for (int j = 0; j <= kBlocksDown; ++j) {
        for (int i = 0; i <= kBlocksAcross; ++i) {
            const Point at = in_grid(kWest + i * kBlock, kNorth + j * kBlock);
            double w = 0, x = 0, z = 0, h = 0, xx = 0, xz = 0, zz = 0, xh = 0, zh = 0;
            double nearest = std::numeric_limits<double>::max();
            for (const Foot& f : feet) {
                nearest = std::min(nearest, length(f.at - at));
            }
            const double reach = std::max(kReach, nearest * 0.8);
            for (const Foot& f : feet) {
                const Point d = (f.at - at) * (1 / reach);
                const double by = std::exp(-dot(d, d) / 2) + 1e-9;
                w += by, x += by * d.x, z += by * d.z, h += by * f.high, xx += by * d.x * d.x, xz += by * d.x * d.z, zz += by * d.z * d.z, xh += by * d.x * f.high, zh += by * d.z * f.high;
            }
            x /= w, z /= w, h /= w;
            constexpr double kStiff = 0.35;  // or the plane would tilt wildly where all lie on one side
            xx = xx / w - x * x + kStiff, xz = xz / w - x * z, zz = zz / w - z * z + kStiff, xh = xh / w - x * h, zh = zh / w - z * h;
            const double below = xx * zz - xz * xz;
            heights_.push_back(static_cast<float>(h - x * (xh * zz - zh * xz) / below - z * (zh * xx - xh * xz) / below));
        }
    }
}

double Land::height(Point at) const {
    const Along a = along(at);
    const double x = std::clamp((a.u - kWest) / kBlock, 0.0, kBlocksAcross - 1e-6), y = std::clamp((a.v - kNorth) / kBlock, 0.0, kBlocksDown - 1e-6);
    const int i = static_cast<int>(x), j = static_cast<int>(y);
    const auto knot = [&](int di, int dj) { return static_cast<double>(heights_[static_cast<std::size_t>((j + dj) * (kBlocksAcross + 1) + i + di)]); };
    const double s = x - i, t = y - j, h = knot(0, 0), far = knot(1, 1);  // two triangles, cut from the first knot to the last, as the mesh is
    return s > t ? h + s * (knot(1, 0) - h) + t * (far - knot(1, 0)) : h + t * (knot(0, 1) - h) + s * (far - knot(0, 1));
}

double Land::to_road(Point at) const {
    constexpr double kNear = 25;  // nobody asks how much farther it is than this
    std::map<std::string_view, double> streets;  // side by side the parts of one street are one, and only where two streets meet the corner is round
    for (const auto* const ways : {&roads_, &beds_}) {
        for (const Roadway& way : *ways) {
            const double reach = kNear + way.half;
            if (at.x > way.least.x - reach && at.x < way.most.x + reach && at.z > way.least.z - reach && at.z < way.most.z + reach) {
                double& own = streets.try_emplace(way.name, kNear).first->second;
                own = std::min(own, distance_to_line(way.line, false, at) - way.half);
            }
        }
    }
    double out = kNear;
    for (const auto& [name, away] : streets) {
        constexpr double kCorner = 7;
        const double h = std::max(kCorner - std::abs(out - away), 0.0) / kCorner;
        out = std::min(out, away) - h * h * kCorner / 4;
    }
    return out;
}

void Land::find_knots(const MapCut& cut) {
    std::vector<Line> houses;
    std::map<std::int64_t, double> lowest;
    for (const Slice& s : cut.slices) {
        const auto [there, added] = lowest.try_emplace(s.structure, s.low);
        if (s.kind == "Structure" && s.low <= there->second + 0.5 && s.structure != 804817 && s.structure != 814434 && s.structure != 819362) {  // the station stands in the yard, the shed is gone, and round the cathedral its steps were measured too
            if (Line outline = tidy(s.outline); !outline.empty() && s.holes.empty()) {
                houses.push_back(std::move(outline));
            }
        }
    }
    knots_.resize(static_cast<std::size_t>((kAcross + 1) * (kDown + 1)));
    const auto knot = [&](int i, int j) -> Knot& { return knots_[static_cast<std::size_t>(j * (kAcross + 1) + i)]; };
    for (int j = 0; j <= kDown; ++j) {
        for (int i = 0; i <= kAcross; ++i) {
            Knot& k = knot(i, j);
            k.at = in_grid(kWest + i * kFine, kNorth + j * kFine);
            k.to.fill(static_cast<float>(kFar));
            k.to[kRoad] = static_cast<float>(to_road(k.at));
        }
    }
    // All knots in the field of these points and so many metres round it.
    const auto around = [&](std::span<const Point> points, double reach, const auto& change) {
        double u0 = kFar, u1 = -kFar, v0 = kFar, v1 = -kFar;
        for (const Point p : points) {
            const Along a = along(p);
            u0 = std::min(u0, a.u), u1 = std::max(u1, a.u), v0 = std::min(v0, a.v), v1 = std::max(v1, a.v);
        }
        const int i0 = std::max(0, static_cast<int>((u0 - reach - kWest) / kFine)), i1 = std::min(kAcross, static_cast<int>((u1 + reach - kWest) / kFine) + 1);
        const int j0 = std::max(0, static_cast<int>((v0 - reach - kNorth) / kFine)), j1 = std::min(kDown, static_cast<int>((v1 + reach - kNorth) / kFine) + 1);
        for (int j = j0; j <= j1; ++j) {
            for (int i = i0; i <= i1; ++i) {
                change(knot(i, j));
            }
        }
    };
    constexpr double kBed = 1.35;
    for (const Line& track : tracks_) {
        for (std::size_t i = 0; i + 1 < track.size(); ++i) {
            const std::array piece{track[i], track[i + 1]};
            around(piece, 6, [&](Knot& k) { k.to[kTram] = std::min(k.to[kTram], static_cast<float>(distance_to_line(piece, false, k.at) - kBed)); });
        }
    }
    const auto mark = [&](Field field, std::span<const Point> outline) {
        if (outline.empty()) {
            return;
        }
        around(outline, 4, [&](Knot& k) { k.to[field] = std::min(k.to[field], static_cast<float>(signed_distance(outline, k.at))); });
    };
    mark(kBridge, bridge_);
    mark(kBridge, tidy({in_grid(-13, 255), in_grid(-13, 330), in_grid(20, 330), in_grid(20, 262)}));  // and the road beyond it, which leaves the picture there
    mark(kLow, low_), mark(kRiver, river_), mark(kYard, yard_), mark(kSquare, square_);
    for (const auto& [field, lines] : {std::pair{kPlatform, &platforms_}, {kStop, &stops_}, {kLawn, &lawns_}, {kHouse, &houses}}) {
        for (const Line& line : *lines) {
            mark(field, line);
        }
    }
    houses_ = std::move(houses);
}

std::array<Land::Cut, 2> Land::split(const Cut& piece, Field by) {
    std::array<Cut, 2> out;
    for (std::size_t i = 0; i < piece.size(); ++i) {
        const Knot &a = piece[i], &b = piece[(i + 1) % piece.size()];
        const bool inside = a.to[by] < 0;
        out[inside ? 0 : 1].push_back(a);
        if (inside != (b.to[by] < 0)) {
            // Always from the same end, so that the neighbour on the other side of this line gets the very same point.
            const bool first = a.at.x < b.at.x || (a.at.x == b.at.x && a.at.z < b.at.z);
            const Knot &from = first ? a : b, &to = first ? b : a;
            const float t = from.to[by] / (from.to[by] - to.to[by]);
            Knot cut;
            cut.at = from.at + (to.at - from.at) * static_cast<double>(t);
            for (std::size_t k = 0; k < kFields; ++k) {
                cut.to[k] = from.to[k] + (to.to[k] - from.to[k]) * t;
            }
            cut.to[by] = 0;
            out[0].push_back(cut), out[1].push_back(cut);
        }
    }
    for (Cut& one : out) {
        if (one.size() < 3) {
            one.clear();
        }
    }
    return out;
}

void Land::lay_flat(Solid& to, Stuff stuff, const Cut& piece, double by, double level) const {
    if (piece.empty()) {
        return;
    }
    std::vector<Vec3> corners;
    for (const Knot& k : piece) {
        corners.push_back({static_cast<float>(k.at.x), static_cast<float>(by * height(k.at) + level), static_cast<float>(k.at.z)});
    }
    face(to, stuff, corners);
}

// Along the edge where `inside` was cut: from `low_by` times the ground's height plus `low` up to the same with `high`. It looks out of `inside`.
void Land::wall(Solid& to, Stuff stuff, const Cut& inside, Field by, double low_by, double low, double high_by, double high) const {
    for (std::size_t i = 0; i < inside.size(); ++i) {
        const Knot &a = inside[i], &b = inside[(i + 1) % inside.size()];
        if (a.to[by] != 0 || b.to[by] != 0 || a.at == b.at) {
            continue;
        }
        const auto at = [&](const Knot& k, double times, double more) { return Vec3{static_cast<float>(k.at.x), static_cast<float>(times * height(k.at) + more), static_cast<float>(k.at.z)}; };
        face(to, stuff, {at(a, low_by, low), at(b, low_by, low), at(b, high_by, high), at(a, high_by, high)});
    }
}

void Land::lay(Solid& to, const std::array<Knot, 3>& corners) const {
    const Cut whole(corners.begin(), corners.end());
    const auto [bridge, rest] = split(whole, kBridge);
    lay_street(to, bridge);
    if (rest.empty()) {
        return;
    }
    const auto [low, high] = split(rest, kLow);
    lay_low(to, low);
    wall(to, Stuff::bridge_stone, high, kLow, 0, kBankHigh, 1, 0);
    if (high.empty()) {
        return;
    }
    const auto [yard, street] = split(high, kYard);
    wall(to, Stuff::bridge_stone, street, kYard, 0, kYardHigh, 1, 0);
    lay_street(to, street);
    if (!yard.empty()) {
        const auto [platform, gravel] = split(yard, kPlatform);
        lay_flat(to, Stuff::ballast, gravel, 0, kYardHigh);
        lay_flat(to, Stuff::paving, platform, 0, kPlatformHigh);
        wall(to, Stuff::kerb, platform, kPlatform, 0, kYardHigh, 0, kPlatformHigh);
    }
}

void Land::lay_low(Solid& to, const Cut& piece) const {
    if (piece.empty()) {
        return;
    }
    constexpr double kBed = -2;
    const auto [river, bank] = split(piece, kRiver);
    lay_flat(to, Stuff::earth, river, 0, kBed);
    wall(to, Stuff::bridge_stone, bank, kRiver, 0, kBed, 0, kBankHigh);
    const auto [lawn, path] = split(bank, kLawn);
    lay_flat(to, Stuff::lawn, lawn, 0, kBankHigh);
    lay_flat(to, Stuff::paving, path, 0, kBankHigh);
}

void Land::lay_street(Solid& to, const Cut& piece) const {
    if (piece.empty()) {
        return;
    }
    constexpr float kHidden = -1.6F;  // so far within a house nobody sees the ground
    if (std::ranges::all_of(piece, [](const Knot& k) { return k.to[kHouse] < kHidden; })) {
        return;
    }
    const auto [stop, rest] = split(piece, kStop);
    lay_flat(to, Stuff::paving, stop, 1, kStopHigh - kKerbHigh);
    wall(to, Stuff::kerb, stop, kStop, 1, -kKerbHigh, 1, kStopHigh - kKerbHigh);
    if (rest.empty()) {
        return;
    }
    auto [road, path] = split(rest, kRoad);
    wall(to, Stuff::kerb, path, kRoad, 1, -kKerbHigh, 1, 0);
    if (!road.empty()) {
        const auto [bed, plain] = split(road, kTram);
        lay_flat(to, Stuff::tram_bed, bed, 1, -kKerbHigh), lay_flat(to, Stuff::asphalt, plain, 1, -kKerbHigh);
    }
    if (path.empty()) {
        return;
    }
    constexpr float kKerbWide = 0.32F;
    for (Knot& k : path) {
        k.to[kRoad] -= kKerbWide;
    }
    const auto [kerb, beyond] = split(path, kRoad);
    lay_flat(to, Stuff::kerb, kerb, 1, 0);
    if (beyond.empty()) {
        return;
    }
    const auto [square, other] = split(beyond, kSquare);
    for (const auto& [part, stuff] : {std::pair{&square, Stuff::cobbles}, {&other, Stuff::bluestone}}) {
        if (!part->empty()) {
            const auto [lawn, paved] = split(*part, kLawn);
            lay_flat(to, Stuff::lawn, lawn, 1, 0), lay_flat(to, stuff, paved, 1, 0);
        }
    }
}

std::vector<Solid> Land::meshes() const {
    constexpr int kTile = 12;  // blocks
    std::vector<Solid> out(static_cast<std::size_t>((kBlocksAcross / kTile + 1) * (kBlocksDown / kTile + 1)));
    const auto knot = [&](int i, int j) -> const Knot& { return knots_[static_cast<std::size_t>(j * (kAcross + 1) + i)]; };
    const auto square = [&](Solid& to, int i, int j, int wide) {
        const Knot &a = knot(i, j), &b = knot(i + wide, j), &c = knot(i + wide, j + wide), &d = knot(i, j + wide);
        lay(to, {a, d, c}), lay(to, {a, c, b});
    };
    for (int j = 0; j < kBlocksDown; ++j) {
        for (int i = 0; i < kBlocksAcross; ++i) {
            Solid& to = out[static_cast<std::size_t>(j / kTile * (kBlocksAcross / kTile + 1) + i / kTile)];
            // A block through which no edge goes is laid whole.
            bool whole = true;
            for (std::size_t k = 0; k < kFields && whole; ++k) {
                constexpr float kWide = 8;  // farther than any point of the block from any other, so nothing small hides between the knots
                float least = kFar, most = -kFar;
                for (const auto& [di, dj] : {std::pair{0, 0}, {kInBlock, 0}, {0, kInBlock}, {kInBlock, kInBlock}}) {
                    const float away = knot(i * kInBlock + di, j * kInBlock + dj).to[k];
                    least = std::min(least, away), most = std::max(most, away);
                }
                whole = least > kWide || most < -kWide;
                if (k == kRiver || k == kBridge || k == kLow || k == kYard || k == kSquare || k == kHouse) {  // large things
                    whole = least > kWide || most < -kWide || (k == kHouse && least > 0);
                }
            }
            if (whole) {
                square(to, i * kInBlock, j * kInBlock, kInBlock);
                continue;
            }
            for (int y = 0; y < kInBlock; ++y) {
                for (int x = 0; x < kInBlock; ++x) {
                    square(to, i * kInBlock + x, j * kInBlock + y, 1);
                }
            }
        }
    }
    std::erase_if(out, [](const Solid& s) { return s.triangles() == 0; });
    return out;
}

Solid Land::far() const {
    constexpr double kWide = 1400, kStep = 10;
    Solid out;
    const auto at = [&](double u, double v) {
        const Point edge = in_grid(std::clamp(u, kWest, kEast), std::clamp(v, kNorth, kSouth));
        const double level = is_in(yard_, edge) ? kYardHigh : is_in(low_, edge) && !is_in(bridge_, edge) ? kRiverHigh - 0.3 : height(edge) - kKerbHigh;
        return spot(u, v, level - (u == std::clamp(u, kWest, kEast) && v == std::clamp(v, kNorth, kSouth) ? 0.02 : 0.15));
    };
    const auto strip = [&](bool across, double edge, double away, double from, double into) {
        for (double t = from; t < into; t += kStep) {
            const double next = std::min(t + kStep, into);
            std::array corners = across ? std::array{at(t, away), at(next, away), at(next, edge), at(t, edge)} : std::array{at(away, next), at(away, t), at(edge, t), at(edge, next)};
            if (cross(corners[1] - corners[0], corners[3] - corners[0]).y < 0) {
                std::ranges::reverse(corners);
            }
            face(out, Stuff::asphalt, corners);
        }
    };
    strip(true, kNorth, kNorth - kWide, kWest, kEast), strip(true, kSouth, kSouth + kWide, kWest, kEast);
    strip(false, kWest, kWest - kWide, kNorth, kSouth), strip(false, kEast, kEast + kWide, kNorth, kSouth);
    for (const double u : {kWest - kWide, kEast}) {
        for (const double v : {kNorth - kWide, kSouth}) {
            face(out, Stuff::asphalt, {at(u, v + kWide), at(u + kWide, v + kWide), at(u + kWide, v), at(u, v)});
        }
    }
    return out;
}

}  // namespace street
