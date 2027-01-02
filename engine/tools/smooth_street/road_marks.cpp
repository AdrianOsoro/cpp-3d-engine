// What is painted on the road and let into it: lane lines, stop lines, where one crosses on foot, and the rails.
#include <algorithm>
#include <cmath>
#include <functional>

#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/road_things.hpp"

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

// The pieces of a line, `aside` to its right, where `where` says so, each from its beginning to its end.
void find_pieces(std::vector<PaintedLine>& to, const Line& line, double aside, double half, bool yellow, const Where& where, double apart) {
    const auto steps = steps_of(line, apart);
    for (std::size_t i = 0; i < steps.size(); ++i) {
        std::size_t last = i;
        while (last < steps.size() && where(steps[last])) {
            ++last;
        }
        if (last > i + 1) {
            to.push_back({steps[i].at + right_of(steps[i].way) * aside, steps[last - 1].at + right_of(steps[last - 1].way) * aside, half, yellow});
        }
        i = last;
    }
}

double to_track(const Land& land, Point at) {
    double out = 1000;
    for (const Line& track : land.tracks()) {
        out = std::min(out, distance_to_line(track, false, at));
    }
    return out;
}

void find_lanes(std::vector<PaintedLine>& to, const Land& land) {
    constexpr double kHalf = 0.06, kDash = 3, kGap = 6;
    for (const Roadway& road : land.roads()) {
        const bool main = road.name == "Flinders Street" || road.name == "Swanston Street";
        if (!main) {
            continue;
        }
        // Where the road bends off towards the crossing or a stop, its line on the map is no lane any more, so only what runs along the two streets is painted.
        const auto free = [&](const Step& s) {
            constexpr double kStraight = 0.9990;
            return length(s.at - kCrossing) > kFree && land.to_road(s.at) < -1 && std::abs(s.at.x) < 290 && std::max(std::abs(dot(s.way, kAlongFlinders)), std::abs(dot(s.way, kAlongSwanston))) > kStraight;
        };
        if (road.lanes == 2) {
            // Whole dashes only: a stray end of one is what nobody paints.
            const auto steps = steps_of(road.line, 0.75);
            for (std::size_t i = 0; i < steps.size(); ++i) {
                const Step &from = steps[i];
                const auto last = std::ranges::find_if(steps.begin() + static_cast<std::ptrdiff_t>(i), steps.end(), [&](const Step& s) { return s.gone >= from.gone + kDash; });
                if (std::fmod(from.gone, kDash + kGap) < 0.75 && last != steps.end() && std::all_of(steps.begin() + static_cast<std::ptrdiff_t>(i), last + 1, free) && length(last->at - from.at) > kDash * 0.99) {
                    to.push_back({from.at, from.at + unit(last->at - from.at) * kDash, kHalf, false});
                    i = static_cast<std::size_t>(last - steps.begin());
                }
            }
        }
        // Yellow along the tram's side, which cars may not cross, where there are trams beside it.
        const double beside = road.half - 0.35;
        find_pieces(to, road.line, beside, kHalf, true, [&](const Step& s) { return free(s) && land.to_road(s.at + right_of(s.way) * beside) < -1.2 && to_track(land, s.at + right_of(s.way) * beside) > 1.6; }, 1.25);
    }
}

void find_crossing(std::vector<PaintedLine>& to, const Land& land) {
    constexpr double kReach = 18, kWalkNear = 13.5, kWalkFar = 17.5, kStop = 19.2, kThin = 0.075, kThick = 0.15;
    for (const Point way : {kAlongFlinders, kAlongFlinders * -1, kAlongSwanston, kAlongSwanston * -1}) {
        const Point side = right_of(way);
        const auto across = [&](double away, double half, double from, double into) {
            const Point middle = kCrossing + way * away;
            const auto on_road = [&](const Step& s) { return land.to_road(s.at) < -0.25; };
            find_pieces(to, {middle + side * from, middle + side * into}, 0, half, false, on_road, 0.25);
        };
        across(kWalkNear, kThin, -kReach, kReach);
        across(kWalkFar, kThin, -kReach, kReach);
        // One drives on the left: who comes towards the crossing has his stop line on the right of who leaves it.
        across(kStop, kThick, 2.5, kReach);
    }
}

// Sleepers and rails in the yard. From farther than `kNear` one sees only the sleepers' tops.
void lay_railway(Solid& to, const Land& land) {
    constexpr double kGauge = 1.6, kSleepers = 0.75, kNear = 220, kStraight = 0.02;
    for (const Line& line : land.rails()) {
        const auto steps = steps_of(line, kSleepers);
        const auto front_at = [&](Point at, Point way) {
            const Point right = right_of(way);
            return Front{{static_cast<float>(at.x), static_cast<float>(kYardHigh), static_cast<float>(at.z)}, {static_cast<float>(way.x), 0, static_cast<float>(way.z)}, {0, 1, 0}, {static_cast<float>(right.x), 0, static_cast<float>(right.z)}};
        };
        for (const Step& s : steps) {
            if (s.at.x >= -290) {
                box(to, Stuff::pole_concrete, front_at(s.at, s.way), {-0.12F, -0.05F, -1.25F}, {0.12F, 0.06F, 1.25F}, length(s.at - kCrossing) < kNear ? kNoBottom : kNoBottom | kNoSides | kNoBack);
            }
        }
        for (std::size_t i = 0; i + 1 < steps.size();) {  // a rail is one piece for as long as it is straight
            std::size_t last = i + 1;
            const auto is_straight = [&](std::size_t to_there) {
                const Point way = unit(steps[to_there].at - steps[i].at), right = right_of(way);
                return std::ranges::all_of(steps.begin() + static_cast<std::ptrdiff_t>(i), steps.begin() + static_cast<std::ptrdiff_t>(to_there), [&](const Step& s) { return std::abs(dot(s.at - steps[i].at, right)) < kStraight; });
            };
            while (last + 1 < steps.size() && last - i < 40 && is_straight(last + 1)) {
                ++last;
            }
            if (steps[i].at.x >= -290) {
                const Front f = front_at(steps[i].at, unit(steps[last].at - steps[i].at));
                const auto long_ = static_cast<float>(length(steps[last].at - steps[i].at));
                for (const double side : {-kGauge / 2, kGauge / 2}) {
                    box(to, Stuff::rail, f, {0, 0.06F, static_cast<float>(side) - 0.035F}, {long_, 0.22F, static_cast<float>(side) + 0.035F}, kNoBottom);
                }
            }
            i = last;
        }
    }
}

}  // namespace

std::vector<PaintedLine> painted_lines(const Land& land) {
    std::vector<PaintedLine> out;
    find_lanes(out, land), find_crossing(out, land);
    return out;
}

Solid road_marks(const Land& land, const std::function<bool(Point)>& is_painted_there) {
    Solid out;
    lay_rails(out, land);
    for (const PaintedLine& line : painted_lines(land)) {
        ribbon(out, line.yellow ? Stuff::yellow_line : Stuff::white_line, land, {line.from, line.into}, 0, line.half, kPaint, [&](const Step& s) { return !is_painted_there(s.at); });
    }
    lay_railway(out, land);
    return out;
}

}  // namespace street
