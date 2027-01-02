// What is painted on the road and let into it: lane lines, stop lines, where one crosses on foot, and the rails.
#include <algorithm>
#include <cmath>
#include <functional>

#include "engine/tools/smooth_street/land.hpp"

namespace street {

namespace {

constexpr float kPaint = 0.005F;        // metres over the road: too little to see, enough for the card to know which lies on top
constexpr Point kCrossing{3, -12.5};    // the middle of the two tram lines
constexpr double kFree = 21;            // no lane lines nearer than this

struct Step {
    Point at, way;
    double gone = 0;
};
// Points along a line, evenly and close enough to follow the ground.
std::vector<Step> steps_of(const Line& line, double apart) {
    std::vector<Step> out;
    double before = 0;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const double whole = length(line[i + 1] - line[i]);
        if (whole < 1e-6) {
            continue;
        }
        const Point way = unit(line[i + 1] - line[i]);
        const int parts = std::max(1, static_cast<int>(std::ceil(whole / apart)));
        for (int k = out.empty() ? 0 : 1; k <= parts; ++k) {
            const double gone = whole * k / parts;
            out.push_back({line[i] + way * gone, way, before + gone});
        }
        if (i > 0) {  // at a bend it looks half into each
            Step& bend = out[out.size() - 1 - static_cast<std::size_t>(parts)];
            bend.way = unit(bend.way + way);
        }
        before += whole;
    }
    return out;
}

using Where = std::function<bool(const Step&)>;

// A ribbon beside a line: its middle lies `aside` to the right. Only where `where` says so.
void ribbon(Solid& to, Stuff stuff, const Land& land, const Line& line, double aside, double half, float raised, const Where& where, double apart = 1.25) {
    const auto steps = steps_of(line, apart);
    const auto at = [&](const Step& step, double side) {
        const Point p = step.at + right_of(step.way) * side;
        return Vec3{static_cast<float>(p.x), static_cast<float>(land.road_height(p)) + raised, static_cast<float>(p.z)};
    };
    for (std::size_t i = 0; i + 1 < steps.size(); ++i) {
        if (where(steps[i]) && where(steps[i + 1])) {
            const Step &a = steps[i], &b = steps[i + 1];
            face(to, stuff, {at(a, aside + half), at(b, aside + half), at(b, aside - half), at(a, aside - half)});
        }
    }
}

void lay_rails(Solid& to, const Land& land) {
    constexpr double kGauge = 1.435, kHead = 0.036, kGroove = 0.022;
    for (const Line& track : land.tracks()) {
        for (const double side : {-1.0, 1.0}) {
            const auto everywhere = [&](const Step& s) { return std::abs(s.at.x) < 300 && s.at.z > -215 && s.at.z < 290; };
            ribbon(to, Stuff::rail, land, track, side * (kGauge / 2 + kHead), kHead, kPaint, everywhere);
            ribbon(to, Stuff::groove, land, track, side * (kGauge / 2 - kGroove), kGroove, kPaint * 0.7F, everywhere);
        }
    }
}

double to_track(const Land& land, Point at) {
    double out = 1000;
    for (const Line& track : land.tracks()) {
        out = std::min(out, distance_to_line(track, false, at));
    }
    return out;
}

void lay_lanes(Solid& to, const Land& land) {
    constexpr double kHalf = 0.06, kDash = 3, kGap = 6;
    for (const Roadway& road : land.roads()) {
        const bool main = road.name == "Flinders Street" || road.name == "Swanston Street";
        if (!main) {
            continue;
        }
        const auto free = [&](const Step& s) { return length(s.at - kCrossing) > kFree && land.to_road(s.at) < -1 && std::abs(s.at.x) < 290; };
        if (road.lanes == 2) {
            const auto dashed = [&](const Step& s) { return free(s) && std::fmod(s.gone, kDash + kGap) < kDash + 0.01; };
            ribbon(to, Stuff::white_line, land, road.line, 0, kHalf, kPaint, dashed, 0.75);
        }
        // Yellow along the tram's side, which cars may not cross, where there are trams beside it.
        const double beside = road.half - 0.35;
        ribbon(to, Stuff::yellow_line, land, road.line, beside, kHalf, kPaint, [&](const Step& s) { return free(s) && land.to_road(s.at + right_of(s.way) * beside) < -1.2 && to_track(land, s.at + right_of(s.way) * beside) > 1.6; });
    }
}

void lay_crossing(Solid& to, const Land& land) {
    constexpr double kReach = 18, kWalkNear = 13.5, kWalkFar = 17.5, kStop = 19.2, kThin = 0.075, kThick = 0.15;
    for (const Point way : {kAlongFlinders, kAlongFlinders * -1, kAlongSwanston, kAlongSwanston * -1}) {
        const Point side = right_of(way);
        const auto across = [&](double away, double half, double from, double into, Stuff stuff) {
            const Point middle = kCrossing + way * away;
            const auto on_road = [&](const Step& s) { return land.to_road(s.at) < -0.25; };
            ribbon(to, stuff, land, {middle + side * from, middle + side * into}, 0, half, kPaint, on_road, 0.5);
        };
        across(kWalkNear, kThin, -kReach, kReach, Stuff::white_line);
        across(kWalkFar, kThin, -kReach, kReach, Stuff::white_line);
        // One drives on the left: who comes towards the crossing has his stop line on the right of who leaves it.
        across(kStop, kThick, 2.5, kReach, Stuff::white_line);
    }
    // Short dashes that lead those who turn right round the middle, as in the photographs.
    constexpr double kShort = 0.9, kSpace = 1.1;
    for (const auto& [from, by, into] : {std::array{kAlongFlinders * 13.0 + kAlongSwanston * 7.0, Point{2.5, 3}, kAlongSwanston * 13.0 + kAlongFlinders * 6.0}, {kAlongFlinders * -13.0 + kAlongSwanston * 6.5, Point{-2, 4}, kAlongSwanston * 13.0 + kAlongFlinders * -5.0}}) {
        Line bow;
        for (int i = 0; i <= 24; ++i) {
            const double t = i / 24.0;
            bow.push_back(kCrossing + from * ((1 - t) * (1 - t)) + by * (2 * t * (1 - t)) + into * (t * t));
        }
        ribbon(to, Stuff::white_line, land, bow, 0, 0.07, kPaint, [&](const Step& s) { return std::fmod(s.gone, kShort + kSpace) < kShort; }, 0.3);
    }
}

// Sleepers and rails in the yard.
void lay_railway(Solid& to, const Land& land) {
    constexpr double kGauge = 1.6, kSleepers = 0.75;
    for (const Line& line : land.rails()) {
        const auto steps = steps_of(line, kSleepers);
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const Step& s = steps[i];
            if (s.at.x < -290) {
                continue;
            }
            const Point right = right_of(s.way);
            const Front f{{static_cast<float>(s.at.x), static_cast<float>(kYardHigh), static_cast<float>(s.at.z)}, {static_cast<float>(s.way.x), 0, static_cast<float>(s.way.z)}, {0, 1, 0}, {static_cast<float>(right.x), 0, static_cast<float>(right.z)}};
            box(to, Stuff::pole_concrete, f, {-0.12F, -0.05F, -1.25F}, {0.12F, 0.06F, 1.25F}, kNoBottom);
            if (i + 1 < steps.size()) {
                const auto long_ = static_cast<float>(length(steps[i + 1].at - s.at));
                for (const double side : {-kGauge / 2, kGauge / 2}) {
                    box(to, Stuff::rail, f, {0, 0.06F, static_cast<float>(side) - 0.035F}, {long_, 0.22F, static_cast<float>(side) + 0.035F}, kNoBottom);
                }
            }
        }
    }
}

}  // namespace

Solid road_marks(const Land& land) {
    Solid out;
    lay_rails(out, land);
    lay_lanes(out, land);
    lay_crossing(out, land);
    lay_railway(out, land);
    return out;
}

}  // namespace street
