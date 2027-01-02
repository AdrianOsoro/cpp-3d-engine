// What lies round the street: the ground on a wider net, and houses as plain prisms with a picture of windows. Their outlines, heights, roads, parks and the river are the map's;
// nothing on them is.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>

#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

constexpr double kStep = 10;
constexpr double kBed = -2;

struct FarKnot {
    Point at;
    std::array<double, 4> to{1000, 1000, 1000, 1000};  // as below
    double high = 0;
};
enum FarField : std::uint8_t { kFarRiver, kFarRoad, kFarRail, kFarPark };
using FarPiece = std::vector<FarKnot>;

std::array<FarPiece, 2> cut_by(const FarPiece& piece, FarField by) {
    std::array<FarPiece, 2> out;
    for (std::size_t i = 0; i < piece.size(); ++i) {
        const FarKnot &a = piece[i], &b = piece[(i + 1) % piece.size()];
        const bool inside = a.to[by] < 0;
        out[inside ? 0 : 1].push_back(a);
        if (inside != (b.to[by] < 0)) {
            const double t = a.to[by] / (a.to[by] - b.to[by]);
            FarKnot cut{.at = a.at + (b.at - a.at) * t, .high = std::lerp(a.high, b.high, t)};
            for (std::size_t k = 0; k < cut.to.size(); ++k) {
                cut.to[k] = std::lerp(a.to[k], b.to[k], t);
            }
            cut.to[by] = 0;
            out[0].push_back(cut), out[1].push_back(cut);
        }
    }
    for (FarPiece& one : out) {
        if (one.size() < 3) {
            one.clear();
        }
    }
    return out;
}
Vec3 up_at(Point p, double high) { return {static_cast<float>(p.x), static_cast<float>(high), static_cast<float>(p.z)}; }

void lay_flat(Solid& to, Stuff stuff, const FarPiece& piece, double by, double more) {
    std::vector<Vec3> corners;
    corners.reserve(piece.size());
    for (const FarKnot& k : piece) {
        corners.push_back(up_at(k.at, k.high * by + more));
    }
    if (corners.size() > 2) {
        face(to, stuff, corners);
    }
}

void lay(Solid& to, const FarPiece& whole) {
    const auto [river, dry] = cut_by(whole, kFarRiver);
    lay_flat(to, Stuff::earth, river, 0, kBed);
    for (std::size_t i = 0; i < dry.size(); ++i) {
        const FarKnot &a = dry[i], &b = dry[(i + 1) % dry.size()];
        if (a.to[kFarRiver] == 0 && b.to[kFarRiver] == 0 && !(a.at == b.at)) {
            face(to, Stuff::bridge_stone, {up_at(a.at, kBed), up_at(b.at, kBed), up_at(b.at, b.high), up_at(a.at, a.high)});
        }
    }
    const auto [road, rest] = cut_by(dry, kFarRoad);
    lay_flat(to, Stuff::asphalt, road, 1, -kKerbHigh);
    const auto [rail, other] = cut_by(rest, kFarRail);
    lay_flat(to, Stuff::ballast, rail, 1, 0);
    const auto [park, paved] = cut_by(other, kFarPark);
    lay_flat(to, Stuff::lawn, park, 1, 0), lay_flat(to, Stuff::bluestone, paved, 1, 0);
}

class Wide {
public:
    Wide(const MapCut& cut, const Land& land) {
        for (const Thing& t : cut.things) {
            if (t.word("natural") == "water" && t.closed) {
                areas_[kFarRiver].push_back(t.line);
            } else if (t.closed && (t.word("leisure") == "park" || t.word("leisure") == "garden" || t.word("landuse") == "grass")) {
                areas_[kFarPark].push_back(t.line);
            } else if (t.word("railway") == "rail" && t.word("tunnel") != "yes" && t.line.size() > 1) {
                rails_.push_back(t.line);
            }
        }
        corner_ = {kOuterWest, kOuterNorth};
        across_ = static_cast<int>((kOuterEast - kOuterWest) / kStep), down_ = static_cast<int>((kOuterSouth - kOuterNorth) / kStep);
        knots_.resize(static_cast<std::size_t>((across_ + 1) * (down_ + 1)));
        for (int j = 0; j <= down_; ++j) {
            for (int i = 0; i <= across_; ++i) {
                FarKnot& k = knot(i, j);
                k.at = in_grid(corner_.x + i * kStep, corner_.z + j * kStep);
                k.high = land.outer_level(k.at);
                k.to[kFarRoad] = land.to_road(k.at);
            }
        }
        for (const FarField field : {kFarRiver, kFarPark}) {
            for (const Line& line : areas_[field]) {
                around(line, [&](FarKnot& k) { k.to[field] = std::min(k.to[field], signed_distance(line, k.at)); });
            }
        }
        for (const Line& line : rails_) {
            for (std::size_t i = 0; i + 1 < line.size(); ++i) {
                const std::array piece{line[i], line[i + 1]};
                around(piece, [&](FarKnot& k) { k.to[kFarRail] = std::min(k.to[kFarRail], distance_to_line(piece, false, k.at) - 4); });
            }
        }
    }

    std::vector<Solid> meshes() {
        constexpr int kTile = 30;  // squares
        std::map<std::pair<int, int>, Solid> tiles;
        for (int j = 0; j < down_; ++j) {
            for (int i = 0; i < across_; ++i) {
                const FarKnot &a = knot(i, j), &b = knot(i + 1, j), &c = knot(i + 1, j + 1), &d = knot(i, j + 1);
                if (is_near((a.at + c.at) * 0.5, 0)) {
                    continue;
                }
                Solid& to = tiles[{i / kTile, j / kTile}];
                lay(to, {a, d, c}), lay(to, {a, c, b});
            }
        }
        std::vector<Solid> out;
        out.reserve(tiles.size() + 1);
        for (auto& [place, solid] : tiles) {
            out.push_back(std::move(solid));
        }
        out.push_back(beyond());
        return out;
    }

private:
    FarKnot& knot(int i, int j) { return knots_[static_cast<std::size_t>(j * (across_ + 1) + i)]; }
    static bool is_near(Point p, double more) {
        const double u = dot(p, kAlongFlinders), v = dot(p, kAlongSwanston);
        return u > kNearWest - more && u < kNearEast + more && v > kNearNorth - more && v < kNearSouth + more;
    }
    void around(std::span<const Point> points, const std::function<void(FarKnot&)>& change) {
        double u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9;
        for (const Point p : points) {
            const double u = dot(p, kAlongFlinders), v = dot(p, kAlongSwanston);
            u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
        }
        const auto field = [](double x, double from, int most) { return std::clamp(static_cast<int>((x - from) / kStep), 0, most); };
        for (int j = field(v0 - 2 * kStep, corner_.z, down_); j <= field(v1 + 3 * kStep, corner_.z, down_); ++j) {
            for (int i = field(u0 - 2 * kStep, corner_.x, across_); i <= field(u1 + 3 * kStep, corner_.x, across_); ++i) {
                change(knot(i, j));
            }
        }
    }
    // Beyond the last houses the plain goes on until the haze takes it.
    Solid beyond() {
        constexpr double kFarOut = 9000;
        Solid out;
        const double u0 = kOuterWest, u1 = kOuterEast, v0 = kOuterNorth, v1 = kOuterSouth;
        const auto side = [&](int i, int j, int di, int dj, double out_u, double out_v) {
            const FarKnot &a = knot(i, j), &b = knot(i + di, j + dj);
            const auto away = [&](const FarKnot& k) { return up_at(k.at + in_grid(out_u, out_v) * kFarOut, 5); };
            face(out, Stuff::lawn, {up_at(a.at, a.high), away(a), away(b)}), face(out, Stuff::lawn, {up_at(a.at, a.high), away(b), up_at(b.at, b.high)});
        };
        for (int i = 0; i < across_; ++i) {
            side(i + 1, 0, -1, 0, 0, -1), side(i, down_, 1, 0, 0, 1);
        }
        for (int j = 0; j < down_; ++j) {
            side(0, j, 0, 1, -1, 0), side(across_, j + 1, 0, -1, 1, 0);
        }
        for (const double u : {u0 - kFarOut, u1}) {
            for (const double v : {v0 - kFarOut, v1}) {
                face(out, Stuff::lawn, {spot(u, v + kFarOut, 5), spot(u + kFarOut, v + kFarOut, 5), spot(u + kFarOut, v, 5), spot(u, v, 5)});
            }
        }
        return out;
    }

    std::array<std::vector<Line>, 4> areas_;
    std::vector<Line> rails_;
    Point corner_;
    int across_ = 0, down_ = 0;
    std::vector<FarKnot> knots_;
};

}  // namespace

void build_outskirts(Town& to, const MapCut& cut, const Land& land) {
    Wide wide(cut, land);
    int number = 0;
    for (Solid& piece : wide.meshes()) {
        to.built.push_back({.name = std::format("far ground {}", ++number), .solid = std::move(piece), .casts = false});
    }
    constexpr double kTile = 220;
    constexpr Point kCrossing{3, -12.5};
    std::map<std::int64_t, std::vector<const Slice*>> houses;
    for (const Slice& s : cut.slices) {
        houses[s.structure].push_back(&s);
    }
    std::map<std::pair<int, int>, Solid> tiles;
    for (const auto& [structure, slices] : houses) {
        const Point at = middle_of(slices[0]->outline);
        double nearest = 1e9, high = 0;
        for (const Slice* const s : slices) {
            nearest = std::min(nearest, length(middle_of(s->outline) - kCrossing)), high = std::max(high, s->high - s->foot);
        }
        const bool bridge = slices[0]->kind == "Bridge";
        if ((!bridge && nearest <= kHousesTo) || (slices[0]->kind != "Structure" && !bridge) || std::ranges::contains(kOwnBridges, structure)) {
            continue;
        }
        Solid& solid = tiles[{static_cast<int>(std::floor(at.x / kTile)), static_cast<int>(std::floor(at.z / kTile))}];
        const auto lot = [&](std::uint32_t kind) { return chance(static_cast<std::uint32_t>(structure), 600 + kind); };
        constexpr std::array<Stuff, 4> kStones{Stuff::far_stone, Stuff::far_brown, Stuff::far_white, Stuff::far_stone};
        const Stuff stuff = bridge ? Stuff::pole_concrete : lot(0) < (high > 50 ? 0.5F : 0.12F) ? Stuff::far_glass : kStones[static_cast<std::size_t>(lot(1) * 3.99F)];
        for (const Slice* const s : slices) {
            const Line outline = tidy(s->outline);
            if (outline.empty()) {
                continue;
            }
            constexpr double kThick = 1.3;
            const double low = bridge ? s->high - kThick : s->low <= s->foot + 0.5 ? std::min(s->low, land.outer_level(middle_of(outline))) - 1.5 : s->low;
            walls(solid, stuff, outline, low, s->high);
            std::vector<Line> holes;
            for (const Line& hole : s->holes) {
                if (Line own = tidy(hole); !own.empty()) {
                    std::ranges::reverse(own);
                    walls(solid, stuff, own, low, s->high);
                    holes.push_back(std::move(own));
                }
            }
            lid(solid, bridge ? Stuff::asphalt : Stuff::roof, outline, holes, s->high);
            if (bridge) {
                lid(solid, stuff, outline, holes, low, false);
            }
        }
    }
    for (auto& [tile, solid] : tiles) {
        to.built.push_back({.name = std::format("far houses {} {}", tile.first, tile.second), .solid = std::move(solid)});
    }
}

}  // namespace street
