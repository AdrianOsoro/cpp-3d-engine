// The mesh of the ground: every square of the net, cut along the edges of what lies on it.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "engine/tools/smooth_street/land_net.hpp"
#include "engine/tools/smooth_street/sight.hpp"

namespace street {

using engine::unit;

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

void Land::lay_flat(Solid& to, Stuff stuff, const Cut& piece, double by, double level, bool arched) const {
    if (piece.empty()) {
        return;
    }
    constexpr double kNothing = 1e-7, kBeside = 1.5;
    engine::Shape& shape = to.of(stuff);
    const auto first = static_cast<std::uint32_t>(shape.corners.size());
    const float metres = metres_of(stuff);
    for (const Knot& k : piece) {
        // The light falls on it as on the slope round it, not as on each small triangle. The picture lies along the two streets, the same all over the city.
        const double east = by * (height(k.at + Point{kBeside, 0}) - height(k.at - Point{kBeside, 0})) / (2 * kBeside), south = by * (height(k.at + Point{0, kBeside}) - height(k.at - Point{0, kBeside})) / (2 * kBeside);
        const Along a = along(k.at);
        shape.corners.push_back({.at = {static_cast<float>(k.at.x), static_cast<float>(by * height(k.at) + level + (arched ? camber(static_cast<double>(-k.to[kRoad])) : 0)), static_cast<float>(k.at.z)},
                                 .normal = unit(Vec3{static_cast<float>(-east), 1, static_cast<float>(-south)}),
                                 .texture = {static_cast<float>(a.u / static_cast<double>(metres)), static_cast<float>(a.v / static_cast<double>(metres))},
                                 .along = {static_cast<float>(kAlongFlinders.x), 0, static_cast<float>(kAlongFlinders.z), -1}});
    }
    for (std::uint32_t i = 1; i + 1 < piece.size(); ++i) {
        const Point b = piece[i].at - piece[0].at, c = piece[i + 1].at - piece[0].at;
        if (std::abs(b.x * c.z - b.z * c.x) > kNothing) {
            shape.triangles.insert(shape.triangles.end(), {first, first + i, first + i + 1});
        }
    }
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
    Cut wider = rest;
    for (Knot& k : wider) {
        k.to[kRoad] = road_edge(k);
    }
    auto [road, path] = split(wider, kRoad);
    wall(to, Stuff::kerb, path, kRoad, 1, -kKerbHigh, 1, 0);
    if (!road.empty()) {
        const auto [bed, plain] = split(road, kTram);
        lay_flat(to, Stuff::tram_bed, bed, 1, -kKerbHigh, true), lay_flat(to, Stuff::asphalt, plain, 1, -kKerbHigh, true);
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
    // The stones of the square were laid in large fields, each from another lot.
    const Along here = along(beyond[0].at);
    const float lot = chance(static_cast<std::uint32_t>(static_cast<int>(std::floor((here.u + 1000) / 10))), static_cast<std::uint32_t>(static_cast<int>(std::floor((here.v + 1000) / 10))));
    const Stuff stones = lot < 0.4F ? Stuff::cobbles : lot < 0.7F ? Stuff::cobbles_red : Stuff::cobbles_grey;
    for (const auto& [part, stuff] : {std::pair{&square, stones}, {&other, Stuff::bluestone}}) {
        if (!part->empty()) {
            const auto [lawn, paved] = split(*part, kLawn);
            lay_flat(to, Stuff::lawn, lawn, 1, 0), lay_flat(to, stuff, paved, 1, 0);
        }
    }
}

std::vector<Ground> Land::meshes() const {
    constexpr int kTile = static_cast<int>(kTileWide / kBlock);  // blocks
    std::vector<Ground> out(static_cast<std::size_t>(kTilesAcross * kTilesDown));
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].tile = static_cast<int>(i);
    }
    const auto knot = [&](int i, int j) -> const Knot& { return knots_[static_cast<std::size_t>(j * (kAcross + 1) + i)]; };
    const auto square = [&](Solid& to, int i, int j, int wide) {
        const Knot &a = knot(i, j), &b = knot(i + wide, j), &c = knot(i + wide, j + wide), &d = knot(i, j + wide);
        lay(to, {a, d, c}), lay(to, {a, c, b});
    };
    for (int j = 0; j < kBlocksDown; ++j) {
        for (int i = 0; i < kBlocksAcross; ++i) {
            Solid& to = out[static_cast<std::size_t>(j / kTile * kTilesAcross + i / kTile)].solid;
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
    std::erase_if(out, [](const Ground& g) { return g.solid.triangles() == 0; });
    return out;
}

}  // namespace street
