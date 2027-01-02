// Trams that stand at their stops, in three parts with bellows between them, long and low as most are here. Modelled by eye: no plan of one was at hand.
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

using engine::cross;
using engine::unit;

namespace {

constexpr float kPartLong = 10.2F, kBellows = 0.75F, kNose = 1.7F;

// One part of a tram as a skin: `s` goes along its right side, round its front and back along its left side; only the first and last part have a front of glass.
class Skin {
public:
    Skin(float length, bool nose) : long_(length), nose_(nose) {}
    float end() const { return 2 * long_ + 1; }
    Vec3 operator()(float s, float y) const {
        const float side = s <= long_ + 0.5F ? 1.0F : -1.0F, x = std::min(side > 0 ? s : end() - s, long_);
        const float near_front = nose_ ? std::clamp(1 - (long_ - x) / kNose, 0.0F, 1.0F) : 0.0F;
        const float half = half_at(y) * (1 - 0.40F * near_front * near_front * near_front);
        float z = side * half, ahead = x;
        if (s > long_ && s < long_ + 1) {
            const float over = 1 - 2 * (s - long_);
            z = over * half, ahead += nose_ ? 0.16F * (1 - over * over) : 0;
        }
        ahead -= near_front * near_front * (y > 1.0F ? 0.30F * (y - 1.0F) + 0.10F * (y - 1.0F) * (y - 1.0F) : 0.25F * (1.0F - y) * (1.0F - y));
        return {ahead, y, z};
    }
    Vec3 normal(float s, float y) const {
        constexpr float kStep = 0.01F;
        const float low = std::clamp(y - kStep, 0.3F, 3.32F), high = std::clamp(y + kStep, 0.32F, 3.34F);
        // At an edge the slope is taken from the side the corner belongs to, which the caller sees to by staying a little inside.
        return unit(cross((*this)(s + kStep, y) - (*this)(s - kStep, y), (*this)(s, high) - (*this)(s, low)));
    }

private:
    static float half_at(float y) {
        constexpr std::array<std::array<float, 2>, 8> kLine{{{0.28F, 1.27F}, {0.9F, 1.325F}, {2.45F, 1.305F}, {2.75F, 1.26F}, {2.98F, 1.16F}, {3.15F, 1.0F}, {3.28F, 0.78F}, {3.36F, 0.0F}}};
        for (std::size_t i = 0; i + 1 < kLine.size(); ++i) {
            if (y <= kLine[i + 1][0]) {
                return std::lerp(kLine[i][1], kLine[i + 1][1], std::clamp((y - kLine[i][0]) / (kLine[i + 1][0] - kLine[i][0]), 0.0F, 1.0F));
            }
        }
        return 0;
    }
    float long_;
    bool nose_;
};

struct Door {
    float from, into;
};

// A tram's own colours: white with fields of green; round the windows all is dark.
Stuff stuff_of(float x, float y, bool front, bool nose, std::span<const Door> doors) {
    const bool door = !front && std::ranges::any_of(doors, [&](const Door& d) { return x > d.from && x < d.into; });
    if (y < 0.40F) {
        return Stuff::dark_steel;
    }
    if (y > 2.98F) {
        return Stuff::tram_roof;
    }
    if (front) {
        return y < 0.98F ? Stuff::tram_white : y < 2.45F ? Stuff::tram_glass : Stuff::black;
    }
    if (door && y < 2.45F) {
        return Stuff::tram_glass;
    }
    const float from_end = kPartLong - x;
    if (y < 1.05F || y > 2.55F) {
        // Long slanting fields of green, as all trams of the city have them.
        return nose && from_end > 1.9F + 0.5F * y && from_end < 7.4F - 0.6F * y ? Stuff::tram_green : Stuff::tram_white;
    }
    return y > 2.42F ? Stuff::black : Stuff::tram_glass;
}

void lay_skin(Solid& to, const Front& f, bool nose, std::span<const Door> doors) {
    const Skin skin(kPartLong, nose);
    constexpr std::array kRows{0.28F, 0.40F, 0.70F, 0.98F, 1.05F, 1.5F, 1.95F, 2.42F, 2.45F, 2.55F, 2.75F, 2.98F, 3.15F, 3.28F, 3.36F};
    std::vector<float> columns;
    const auto add_side = [&](bool right) {
        std::vector<float> xs;
        for (float x = 0; x < kPartLong - kNose - 0.01F; x += 0.85F) {
            xs.push_back(x);
        }
        for (int i = 0; i <= 8; ++i) {
            xs.push_back(kPartLong - kNose + kNose * static_cast<float>(i) / 8);
        }
        for (const Door& d : doors) {
            xs.push_back(d.from), xs.push_back(d.into);
        }
        std::ranges::sort(xs);
        for (const float x : xs) {
            columns.push_back(right ? x : skin.end() - x);
        }
    };
    add_side(true);
    for (int i = 1; i < 8; ++i) {
        columns.push_back(kPartLong + static_cast<float>(i) / 8);
    }
    add_side(false);
    std::ranges::sort(columns);
    columns.erase(std::unique(columns.begin(), columns.end(), [](float a, float b) { return b - a < 0.004F; }), columns.end());
    for (std::size_t i = 0; i + 1 < columns.size(); ++i) {
        const float a = columns[i], b = columns[i + 1], middle = (a + b) / 2;
        const bool front = middle > kPartLong && middle < kPartLong + 1;
        if (front && !nose) {
            continue;  // there the bellows are
        }
        const float x = middle <= kPartLong ? middle : skin.end() - middle;
        for (std::size_t j = 0; j + 1 < kRows.size(); ++j) {
            const float low = kRows[j], high = kRows[j + 1];
            engine::Shape& shape = to.of(stuff_of(x, (low + high) / 2, front, nose, doors));
            const auto first = static_cast<std::uint32_t>(shape.corners.size());
            for (const auto& [s, y] : {std::array{a, low}, {b, low}, {b, high}, {a, high}}) {
                const Vec3 p = skin(s, y), n = skin.normal(std::clamp(s, a + 0.011F, b - 0.011F), y);
                shape.corners.push_back({.at = f(p.x, p.y, p.z), .normal = f.way(n.x, n.y, n.z), .texture = {s / 2, -y / 2}, .along = {f.right.x, f.right.y, f.right.z, 1}});
            }
            shape.triangles.insert(shape.triangles.end(), {first, first + 1, first + 2});
            if (high < 3.35F) {
                shape.triangles.insert(shape.triangles.end(), {first, first + 2, first + 3});
            }
        }
    }
    // Seams of the doors, and the posts between the panes.
    for (const float side : {-1.0F, 1.0F}) {
        const auto seam = [&](float x, float low, float high, float half, Stuff stuff) {
            const float z = std::abs(skin(x, 1.5F).z) + 0.003F;
            box(to, stuff, f, {x - half, low, side * z - 0.02F}, {x + half, high, side * z + 0.006F}, kNoBottom);
        };
        for (const Door& d : doors) {
            seam(d.from, 0.36F, 2.5F, 0.05F, Stuff::tram_yellow), seam(d.into, 0.36F, 2.5F, 0.05F, Stuff::tram_yellow), seam((d.from + d.into) / 2, 0.36F, 2.5F, 0.07F, Stuff::tram_yellow);
        }
        for (float x = 0.1F; x < kPartLong - kNose; x += 1.7F) {
            if (std::ranges::none_of(doors, [&](const Door& d) { return x > d.from - 0.1F && x < d.into + 0.1F; })) {
                seam(x, 1.05F, 2.45F, 0.045F, Stuff::black);
            }
        }
    }
}

void lay_front(Solid& to, const Front& f, std::string_view number, std::string_view goes_to) {
    const Skin skin(kPartLong, true);
    const auto on_front = [&](float z, float y) {  // looks ahead
        const Vec3 p = skin(kPartLong + 0.5F, y);
        return Front{f(p.x - 0.03F + 0.05F * (1 - std::abs(z)), y, z), f.out * -1, f.up, f.right};
    };
    for (const float side : {-1.0F, 1.0F}) {
        const Front lamp{on_front(side * 0.55F, 0.72F).at, f.out, f.right, f.up};  // its axis looks ahead
        turned(to, Stuff::steel, lamp, {{0.13F, -0.1F}, {0.13F, 0.03F}, {0.11F, 0.045F}}, 20);
        turned(to, Stuff::head_light, lamp, {{0.11F, 0.02F}, {0.10F, 0.05F}, {0, 0.065F}}, 20);
    }
    const Front board = on_front(0, 2.62F);
    box(to, Stuff::black, board, {-0.72F, -0.17F, -0.25F}, {0.72F, 0.16F, 0.10F});
    write(to, Stuff::board_letters, board.moved(-0.52F, -0.09F, 0.101F), number, 0.19F, 0), write(to, Stuff::board_letters, board.moved(0.17F, -0.04F, 0.101F), goes_to, 0.08F, 0);
    box(to, Stuff::dark_steel, on_front(0, 0.45F), {-0.72F, -0.10F, -0.3F}, {0.72F, 0.06F, 0.10F});
    const Front glass = on_front(0, 1.05F);
    bar(to, Stuff::black, glass(-0.15F, 0, 0.04F), glass(0.42F, 0.55F, -0.07F), 0.012F, 6);  // the wiper
}

Solid tram(const Front& first, const Front& middle, const Front& last, std::string_view number, std::string_view goes_to) {
    Solid out;
    constexpr std::array<Door, 2> kDoors{{{1.3F, 2.7F}, {5.9F, 7.3F}}};
    const auto back = [](const Front& f, float length) { return Front{f(length, 0, 0), f.right * -1, f.up, f.out * -1}; };
    for (const auto& [part, nose] : {std::pair{first, true}, {back(middle, kPartLong), false}, {back(last, kPartLong), true}}) {
        lay_skin(out, part, nose, kDoors);
        box(out, Stuff::black, part, {0.6F, 0.12F, -1.05F}, {kPartLong - 1.2F, 0.32F, 1.05F}, kNoTop);
        box(out, Stuff::tram_roof, part, {1.2F, 3.25F, -0.75F}, {4.4F, 3.62F, 0.75F}, kNoBottom), box(out, Stuff::tram_roof, part, {5.2F, 3.25F, -0.62F}, {7.4F, 3.55F, 0.62F}, kNoBottom);
        if (nose) {
            lay_front(out, part, number, goes_to);
        }
    }
    for (const Front& part : {middle, last}) {  // bellows before the middle and the last part, in folds
        for (int i = 0; i < 6; ++i) {
            const float x = kPartLong + kBellows * static_cast<float>(i) / 6, out_by = i % 2 == 0 ? 0 : 0.05F;
            box(out, Stuff::black, part, {x - 0.01F, 0.34F, -1.2F - out_by}, {x + kBellows / 6 + 0.01F, 3.12F, 1.2F + out_by});
        }
    }
    constexpr float kWire = 5.55F;  // the arm that takes the current
    for (const float z : {-0.55F, 0.55F}) {
        bar(out, Stuff::dark_steel, middle(3.4F, 3.62F, z), middle(5.4F, 4.55F, z * 0.9F), 0.025F, 6), bar(out, Stuff::dark_steel, middle(5.4F, 4.55F, z * 0.9F), middle(4.2F, kWire, z * 0.6F), 0.02F, 6);
    }
    bar(out, Stuff::dark_steel, middle(4.2F, kWire, -0.85F), middle(4.2F, kWire, 0.85F), 0.025F, 6);
    return out;
}

// On the rails, so many metres along them from their beginning. It looks along them, or the other way.
std::optional<Front> on_track(const Land& land, const Line& track, double gone) {
    for (std::size_t i = 0; i + 1 < track.size(); ++i) {
        const double long_ = length(track[i + 1] - track[i]);
        if (gone <= long_ && gone >= 0) {
            const Point way = unit(track[i + 1] - track[i]), p = track[i] + way * gone, right = right_of(way);
            return Front{{static_cast<float>(p.x), static_cast<float>(land.road_height(p)), static_cast<float>(p.z)}, {static_cast<float>(way.x), 0, static_cast<float>(way.z)}, {0, 1, 0}, {static_cast<float>(right.x), 0, static_cast<float>(right.z)}};
        }
        gone -= long_;
    }
    return std::nullopt;
}
double nearest_on(const Line& track, Point to, double& away) {
    double best = 0, before = 0;
    away = 1e9;
    for (std::size_t i = 0; i + 1 < track.size(); ++i) {
        const Point way = track[i + 1] - track[i];
        const double long_ = length(way), part = std::clamp(dot(to - track[i], way) / std::max(dot(way, way), 1e-9), 0.0, 1.0);
        if (const double d = length(track[i] + way * part - to); d < away) {
            away = d, best = before + part * long_;
        }
        before += long_;
    }
    return best;
}

}  // namespace

void build_trams(Town& to, const Land& land) {
    struct Waits {
        double u, v;             // of its middle, along the streets
        std::string_view number, goes_to;
    };
    for (const Waits& one : {Waits{-56, -8.5, "70", "tram west"}, {5.0, -62, "1", "tram north"}, {3.2, 78, "6", "tram south"}}) {
        const Point middle = in_grid(one.u, one.v);
        const Line* best = nullptr;
        double gone = 0, least = 4;
        for (const Line& track : land.tracks()) {
            double away = 0;
            if (const double here = nearest_on(track, middle, away); away < least) {
                least = away, gone = here, best = &track;
            }
        }
        if (best == nullptr) {
            continue;
        }
        constexpr double kStep = static_cast<double>(kPartLong + kBellows), kHalf = static_cast<double>(kPartLong) / 2;
        // Each part stands where its two ends are on the rails, so it turns with them.
        const auto part = [&](double from) -> std::optional<Front> {
            const auto a = on_track(land, *best, from), b = on_track(land, *best, from + 2 * kHalf);
            if (!a || !b) {
                return std::nullopt;
            }
            const Vec3 way = unit(b->at - a->at), side = unit(cross(way, Vec3{0, 1, 0}));
            return Front{a->at, way, cross(side, way), side};
        };
        const auto last = part(gone - kHalf - kStep), centre = part(gone - kHalf), first = part(gone - kHalf + kStep);
        if (first && centre && last) {
            to.built.push_back({.name = "tram", .solid = tram(*first, *centre, *last, one.number, sign(one.goes_to))});
        }
    }
}

}  // namespace street
