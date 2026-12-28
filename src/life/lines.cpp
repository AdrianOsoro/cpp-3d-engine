#include "life/lines.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"
#include "country/atlas.hpp"

namespace transit {

namespace {

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
Spot moved(const Spot& p, double x, double z, double by, double up = 0) { return {p.x + x * by, p.y + up, p.z + z * by}; }

// The direction of a line at a distance, level.
std::pair<double, double> heading(const Guide& line, double at) {
    const Spot a = line.at(at - 1.5), b = line.at(at + 1.5);
    const double step = std::max(1e-9, flat(a, b));
    return {(b.x - a.x) / step, (b.z - a.z) / step};
}

// A place beside a line, to the right of its direction.
Spot beside(const Guide& line, double at, double right, double up = 0) {
    const auto [x, z] = heading(line, at);
    return moved(line.at(at), -z, x, right, up);
}

Guide line_of(const std::vector<Spot>& points) {
    Guide line;
    for (const Spot& p : points) {
        line.add(p);
    }
    return line;
}

Guide reversed(const Guide& line) { return line_of({line.points.rbegin(), line.points.rend()}); }

}  // namespace

GuidedLine::Bounds GuidedLine::bounds() const {
    Bounds b{1e18, 1e18, -1e18, -1e18};
    for (const Duty& duty : duties) {
        for (const Trip& trip : duty.trips) {
            for (const Spot& p : trip.course.guide().points) {
                b = {std::min(b.x0, p.x), std::min(b.z0, p.z), std::max(b.x1, p.x), std::max(b.z1, p.z)};
            }
        }
    }
    return b;
}

// ---- Railways ----

GuidedLine make_railway(const Fleet& fleet, const RailPlan& plan, std::uint64_t seed) {
    constexpr double kInStation = 9, kLayover = 34, kOnTheWay = 14;
    Rng rng(stream_seed(seed, plan.name));
    GuidedLine line{plan.name, LineKind::train, {1.1, 1.1, 1.5}, {}, {}, {}, {}, false, 1e9};
    const Guide middle = line_of(plan.middle);
    const double length = middle.length();

    // How far right of the middle a train is: on its own track in each station, on its main track between them.
    const auto side = [&](double at, double main) {
        const double start = lerp(plan.first.track, main, smoothstep(plan.first.throat_from, plan.first.throat_to, at));
        return lerp(start, plan.last.track, smoothstep(length - plan.last.throat_to, length - plan.last.throat_from, at));
    };
    const auto stand = [](const Terminus& t) { return (t.platform_from + t.platform_to) / 2; };
    std::vector<Trip> trips;
    for (const bool back : {false, true}) {
        Guide guide;
        std::vector<double> limit;
        for (std::size_t i = 0; i < middle.points.size(); ++i) {
            const double at = middle.travelled[back ? middle.points.size() - 1 - i : i];
            guide.add(beside(middle, at, side(at, (back ? -1 : 1) * kKerbSide * plan.main_track)));
            if (limit.size() < guide.points.size()) {
                const bool near_end = at < plan.first.throat_to || at > length - plan.last.throat_to;
                limit.push_back(near_end ? kInStation : plan.top_speed);
            }
        }
        // The guide is a little longer than the middle where the tracks cross over, so the halts are found by place.
        const auto nearest = [&](double at, double main) {
            const Spot p = beside(middle, at, side(at, main));
            const auto best = std::ranges::min_element(guide.points, {}, [&](const Spot& q) { return flat(p, q); });
            return guide.travelled[static_cast<std::size_t>(best - guide.points.begin())];
        };
        const double main = (back ? -1 : 1) * kKerbSide * plan.main_track;
        const double from = nearest(back ? length - stand(plan.last) : stand(plan.first), main), to = nearest(back ? stand(plan.first) : length - stand(plan.last), main);
        std::vector<TimedStop> halts{{from, 0, back ? 1 : 0}};
        for (std::size_t i = 0; i < plan.on_the_way.size(); ++i) {
            const std::size_t n = back ? plan.on_the_way.size() - 1 - i : i;
            const WayStop& s = plan.on_the_way[n];
            halts.push_back({nearest((s.from + s.to) / 2, main), kOnTheWay, static_cast<int>(2 + 2 * n + (back ? 1 : 0))});
        }
        halts.push_back({to, kLayover, back ? 0 : 1});
        trips.push_back({Course(std::move(guide), std::move(limit), std::move(halts), line.motion), back});
    }
    line.duties.emplace_back(std::move(trips));

    for (const Terminus* end : {&plan.first, &plan.last}) {
        const bool is_first = end == &plan.first;
        const double sign = end->platform;
        const auto on = [&](double at, double out) { return beside(middle, is_first ? at : length - at, end->track + sign * (end->platform_edge + out), end->platform_height); };
        const auto [x, z] = heading(middle, is_first ? stand(*end) : length - stand(*end));
        line.stops.push_back({end->name, on(end->platform_from + 2, 0.5), on(end->platform_to - 2, 0.5), -z * sign, x * sign, 2.4, 14, {on(end->way_out, 1.8)}, 1e9});
    }
    for (const WayStop& s : plan.on_the_way) {
        for (const int way : {1, -1}) {
            const double sign = way * kKerbSide, half = std::min(20.0, (s.to - s.from) / 2 - 2), at = (s.from + s.to) / 2;
            const auto on = [&](double along, double out) { return beside(middle, along, sign * (plan.main_track + s.platform_edge + out), s.platform_height); };
            const auto [x, z] = heading(middle, at);
            line.stops.push_back({s.name, on(at - half, 0.5), on(at + half, 0.5), -z * sign, x * sign, 1.8, 6, {on(s.from + 1, 2)}, 1e9});
        }
    }
    // A passenger train and, by turns, another one or a goods train. They keep half a round apart.
    const int livery = rng.pick(0, kTrainLiveries - 1);
    const bool goods = rng.chance(0.5);
    const double room = std::min(plan.first.platform_to - plan.first.platform_from, plan.last.platform_to - plan.last.platform_from);
    const auto fitting = [&](double ends, double each, int most) { return std::min(most, static_cast<int>((room - ends) / each)); };
    line.consists.push_back(goods || rng.chance(0.5) ? express_train(fleet, livery, 2 + fitting(40, 18, 2)) : local_train(fleet, livery, fitting(0, 18, 3)));
    line.consists.push_back(goods ? freight_train(fleet, rng.bits(), fitting(17, 13, 4)) : local_train(fleet, rng.pick(0, kTrainLiveries - 1), fitting(0, 18, 3)));
    const double offset = rng.range(0, line.duties[0].cycle);
    line.runs = {{0, offset, 0, true}, {0, offset + line.duties[0].cycle / 2, 1, !goods}};
    return line;
}

// ---- Underground lines ----

GuidedLine make_through_line(const Fleet& fleet, const ThroughPlan& plan, std::uint64_t seed) {
    constexpr double kAtStop = 13;
    Rng rng(stream_seed(seed, plan.name));
    GuidedLine line{plan.name, LineKind::metro, {1.3, 1.3, 1.6}, {}, {}, {}, {}, true, plan.ceiling};
    const Guide middle = line_of(plan.middle);
    const int livery = rng.pick(0, kTrainLiveries - 1);
    line.consists.push_back(metro_train(fleet, livery, plan.cars));
    const double half = line.consists[0].length() / 2 + 0.5;
    for (const bool back : {false, true}) {
        const Guide own = back ? reversed(middle) : middle;
        Guide guide;
        for (const double at : own.travelled) {
            guide.add(beside(own, at, kKerbSide * plan.track));
        }
        const double scale = guide.length() / own.length();
        std::vector<TimedStop> halts{{half, 0, -1}};
        for (std::size_t i = 0; i < plan.stops.size(); ++i) {
            const std::size_t n = back ? plan.stops.size() - 1 - i : i;
            const double at = back ? middle.length() - plan.stops[n] : plan.stops[n];
            halts.push_back({at * scale, kAtStop, static_cast<int>(line.stops.size())});
            const auto [x, z] = heading(own, at);
            const double out = kKerbSide * (plan.track + plan.platform_edge + 0.5), reach = plan.platform_half - 3;
            const Spot from = beside(own, at - reach, out, plan.platform_height), to = beside(own, at + reach, out, plan.platform_height);
            line.stops.push_back({plan.stop_names[n], from, to, -z * kKerbSide, x * kKerbSide, plan.platform_depth, 12, {beside(own, at - reach, out + kKerbSide * plan.platform_depth / 2, plan.platform_height)}, plan.ceiling});
        }
        halts.push_back({guide.length() - half, 1, -1});
        const Course trial(guide, {plan.top_speed}, halts, line.motion);
        const int trains = static_cast<int>(std::ceil((trial.seconds() + 2) / plan.headway));
        halts.front().seconds = trains * plan.headway - trial.seconds();
        const double offset = rng.range(0, plan.headway);
        for (int i = 0; i < trains; ++i) {
            line.runs.push_back({line.duties.size(), offset + i * plan.headway, 0, true});
        }
        line.duties.emplace_back(std::vector<Trip>{{Course(std::move(guide), {plan.top_speed}, std::move(halts), line.motion), false}});
    }
    return line;
}

// ---- Trams ----

GuidedLine make_tram_line(const Fleet& fleet, const TramPlan& plan, std::uint64_t seed) {
    // Longer than people need, because a tram that had to wait at red lights leaves sooner.
    constexpr double kAtStop = 19, kLayover = 22, kGoesRound = 4;
    Rng rng(stream_seed(seed, plan.name));
    GuidedLine line{plan.name, LineKind::tram, {1.2, 1.3, 1.1}, {}, {}, {}, {}, false, 1e9};
    line.tracks = plan.tracks;
    line.consists.push_back(tram(fleet, plan.type, plan.route));
    const Guide middle = line_of(plan.middle);
    const double half = line.consists[0].length() / 2 + 1, length = middle.length();
    for (const bool back : {false, true}) {
        const Guide own = back ? reversed(middle) : middle;
        for (std::size_t i = 0; i < plan.stops.size(); ++i) {
            const TramStop& s = plan.stops[i];
            const double at = back ? length - s.at : s.at, out = kKerbSide * (plan.track + s.kerb);
            const auto [x, z] = heading(own, at);
            line.stops.push_back({s.name, beside(own, at - s.half, out), beside(own, at + s.half, out), -z * kKerbSide, x * kKerbSide, s.depth, 7});
            line.cars_wait.push_back(s.cars_wait);
        }
    }
    std::vector<Trip> trips;
    for (const bool back : {false, true}) {
        const Guide own = back ? reversed(middle) : middle;
        Guide guide;
        std::vector<double> limit;
        for (const double at : own.travelled) {
            // It came by the other track, and is on its own one after the crossover.
            const double side = lerp(-1, 1, smoothstep(2 * half - 1, std::max(2 * half + 8, plan.crossover), at));
            guide.add(beside(own, at, side * kKerbSide * plan.track));
            if (limit.size() < guide.points.size()) {
                limit.push_back(at < plan.crossover + half ? kGoesRound : plan.top_speed * 0.85);
            }
        }
        const auto on_guide = [&](double at) {
            const Spot p = beside(own, at, kKerbSide * plan.track);
            const auto best = std::ranges::min_element(guide.points, {}, [&](const Spot& q) { return flat(p, q); });
            return guide.travelled[static_cast<std::size_t>(best - guide.points.begin())];
        };
        const int first = back ? static_cast<int>(plan.stops.size()) : 0;
        std::vector<TimedStop> halts{{half, 0, -1}};
        for (std::size_t i = 0; i < plan.stops.size(); ++i) {
            const std::size_t n = back ? plan.stops.size() - 1 - i : i;
            const double at = back ? length - plan.stops[n].at : plan.stops[n].at;
            // Where the tracks still cross there is no way to its own kerb.
            if (at > plan.crossover + half && at < length - 1.5 * half) {
                halts.push_back({on_guide(at), kAtStop, first + static_cast<int>(n)});
            }
        }
        halts.push_back({guide.length() - half, kLayover, -1});
        trips.push_back({Course(std::move(guide), std::move(limit), std::move(halts), line.motion), back});
    }
    line.duties.emplace_back(std::move(trips));
    // Evenly spread over the round, so that they come every so many seconds.
    const double cycle = line.duties[0].cycle;
    const int trams = std::max(1, static_cast<int>(std::floor(cycle / plan.headway)));
    const double offset = rng.range(0, cycle);
    for (int i = 0; i < trams; ++i) {
        line.runs.push_back({0, offset + i * cycle / trams, 0, true});
    }
    return line;
}

// ---- On the water ----

std::optional<GuidedLine> make_ferry(const Fleet& fleet, const std::string& name, const Pier& a, const Pier& b, const std::vector<Spot>& way, bool river, std::uint64_t seed) {
    const double radius = river ? 12 : 24, ahead = river ? 22 : 34, fast = river ? 4 : 6.5, slow = 2;
    const bool round_trip = a.name == b.name;  // back to where it came from
    const int first = 0, second = round_trip ? 0 : 1;
    GuidedLine line{name, river ? LineKind::river_boat : LineKind::ferry, {0.4, 0.4, 0.9}, round_trip ? std::vector{a.place} : std::vector{a.place, b.place}, {}, {}, {}, false, 1e9};
    const int livery = static_cast<int>(stream_seed(seed, name) % kBoatLiveries);
    line.consists.push_back(river ? river_boat(fleet, livery) : ferry(fleet, livery));
    std::vector<Trip> trips;
    for (const bool back : {false, true}) {
        const Pier &from = back ? b : a, &to = back ? a : b;
        std::vector<Spot> places{from.berth, moved(from.berth, from.along_x, from.along_z, ahead)};
        for (std::size_t i = 0; i < way.size(); ++i) {
            const Spot& p = way[back ? way.size() - 1 - i : i];
            if (flat(p, places.back()) > radius && flat(p, to.berth) > ahead) {
                places.push_back({p.x, from.berth.y, p.z});
            }
        }
        places.push_back(moved(to.berth, to.along_x, to.along_z, -ahead));
        places.push_back(to.berth);
        Guide guide = round_off(places, radius);
        std::vector<double> limit;
        for (const double s : guide.travelled) {
            limit.push_back(std::min(s, guide.length() - s) < ahead ? slow : fast);
        }
        const double length = guide.length();
        trips.push_back({Course(std::move(guide), std::move(limit), {{0, 0, back ? second : first}, {length, 40, back ? first : second}}, line.motion), false});
    }
    line.duties.emplace_back(std::move(trips));
    const double cycle = line.duties[0].cycle, offset = unit_at(seed, 3, 1, 4) * cycle;
    line.runs.push_back({0, offset, 0, true});
    if (cycle > 260) {
        line.runs.push_back({0, offset + cycle / 2, 0, true});
    }
    return line;
}

// ---- In the air ----

namespace {

// Which way an aircraft flies: how fast, how steep, how wide.
struct Flying {
    double fast, climb, radius, before, beyond, roll;
    int laps;
    double lowest;  // height of the circuit above the runway
    Motion motion;
};
Flying flying(Airstrip::Size size) {
    switch (size) {
        case Airstrip::Size::airliner: return {30, 0.2, 135, 330, 190, 175, 0, 80, {3, 2.4, 6.8}};
        case Airstrip::Size::light: return {16, 0.17, 48, 150, 80, 62, 1, 40, {2.4, 2.2, 6}};
        case Airstrip::Size::glider: return {11, 0.34, 34, 90, 40, 26, 3, 55, {3, 1.6, 4.5}};
        case Airstrip::Size::sea: return {15, 0.16, 48, 170, 90, 75, 0, 38, {1.8, 1.6, 5.5}};
    }
    return {};
}

// Smooths heights so that nothing bends sharply upwards or down.
void smooth(std::vector<double>& heights, int reach) {
    for (int round = 0; round < 2; ++round) {
        std::vector<double> sums(heights.size() + 1, 0);
        for (std::size_t i = 0; i < heights.size(); ++i) {
            sums[i + 1] = sums[i] + heights[i];
        }
        const int n = static_cast<int>(heights.size());
        for (int i = 0; i < n; ++i) {
            const int r = std::min({reach, i, n - 1 - i});
            heights[static_cast<std::size_t>(i)] = (sums[static_cast<std::size_t>(i + r + 1)] - sums[static_cast<std::size_t>(i - r)]) / (2 * r + 1);
        }
    }
}

constexpr double kHighest = 296;  // the world ends at 320, and aircraft have height themselves

}  // namespace

std::optional<GuidedLine> make_circuit(const Fleet& fleet, const Airstrip& strip, const Obstruction& highest, std::uint64_t seed) {
    using Size = Airstrip::Size;
    const Flying how = flying(strip.size);
    Rng rng(stream_seed(seed, strip.name));
    const double run = flat(strip.start, strip.end);
    if (run < how.roll + 10) {
        return std::nullopt;
    }
    const double rx = (strip.end.x - strip.start.x) / run, rz = (strip.end.z - strip.start.z) / run;
    GuidedLine line{strip.name, LineKind::aircraft, how.motion, {strip.place}, {}, {}, {}, false, 1e9};
    const int livery = rng.pick(0, kPlaneLiveries - 1);
    line.consists.push_back(strip.size == Size::airliner ? airliner(fleet, livery) : strip.size == Size::light ? propeller_plane(fleet, livery) : strip.size == Size::glider ? glider(fleet) : seaplane(fleet));

    std::vector<Trip> trips;
    std::vector<Spot> begin{strip.stand};
    const double taxi_bend = strip.size == Size::airliner ? 14 : 6, taxi_speed = strip.size == Size::airliner ? 6 : 4;
    if (strip.size == Size::airliner) {
        // Pushed back round the corner, until it faces along the taxiway.
        const Spot corner = strip.taxi_out.front(), next = strip.taxi_out.size() > 1 ? strip.taxi_out[1] : strip.start;
        const double step = flat(corner, next), x = (next.x - corner.x) / step, z = (next.z - corner.z) / step;
        const Spot end = moved(corner, x, z, -26);
        Guide push = round_off({strip.stand, corner, end}, taxi_bend);
        const double length = push.length();
        trips.push_back({Course(std::move(push), {2.0}, {{0, 2, -1}, {length, 4, -1}}, {0.8, 0.8, 1}), true});
        begin = {end};
    }
    begin.insert(begin.end(), strip.taxi_out.begin(), strip.taxi_out.end());
    begin.push_back(strip.start);
    const double wide = how.radius * 2.15;
    // Places in the runway's own frame: along it from its start, and out to one side.
    const auto off_runway = [&](double along, double out, double side) { return Spot{strip.start.x + rx * along - rz * out * side, strip.start.y, strip.start.z + rz * along + rx * out * side}; };
    const double touch = strip.size == Size::airliner ? 14 : 6;
    const double first_side = rng.chance(0.5) ? 1 : -1;
    for (const double side : {first_side, -first_side}) {
        std::vector<Spot> places = begin;
        places.push_back(off_runway(run + how.beyond, 0, side));
        for (int lap = 0; lap < how.laps; ++lap) {
            places.push_back(off_runway(run + how.beyond, wide, side));
            places.push_back(off_runway(run + how.beyond - wide * 1.3, wide, side));
            places.push_back(off_runway(run + how.beyond - wide * 1.3, wide * 2.1, side));
            places.push_back(off_runway(run + how.beyond, wide * 2.1, side));
        }
        places.push_back(off_runway(run + how.beyond, wide, side));
        places.push_back(off_runway(-how.before, wide, side));
        places.push_back(off_runway(-how.before, 0, side));
        places.push_back(strip.end);
        places.insert(places.end(), strip.taxi_in.begin(), strip.taxi_in.end());
        places.push_back(strip.stand);
        // Tight bends on the ground, wide ones in the air: two lines that meet on the runway.
        const std::size_t ground_from = begin.size();
        std::vector<Spot> out(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(ground_from)), in(places.end() - static_cast<std::ptrdiff_t>(strip.taxi_in.size() + 2), places.end());
        const Spot lined_up = off_runway(2 * taxi_bend, 0, side), rolled_out = off_runway(run - 2 * taxi_bend, 0, side);
        out.push_back(lined_up);
        in.insert(in.begin(), rolled_out);
        std::vector<Spot> air{lined_up};
        air.insert(air.end(), places.begin() + static_cast<std::ptrdiff_t>(ground_from), places.end() - static_cast<std::ptrdiff_t>(strip.taxi_in.size() + 2));
        air.push_back(rolled_out);
        Guide whole = round_off(out, taxi_bend);
        const double off_from = whole.length();
        for (const Spot& p : round_off(air, how.radius).points) {
            whole.add(p);
        }
        const double off_to = whole.length();
        for (const Spot& p : round_off(in, taxi_bend).points) {
            whole.add(p);
        }
        const double lift = off_from + how.roll - 2 * taxi_bend + 15, down = off_to - (run - 2 * taxi_bend) + touch;
        // As low as the land and its towers allow.
        for (double above = how.lowest; strip.start.y + above < kHighest; above += 12) {
            std::vector<double> heights;
            const int reach = static_cast<int>(how.fast);
            for (const double s : whole.travelled) {
                heights.push_back(std::max(0.0, std::min({(s - lift - reach) * how.climb, (down - reach * 0.6 - s) * how.climb * 0.8, above})));
            }
            smooth(heights, reach / 2);
            bool clear = true;
            constexpr double kUnder = 14;
            for (std::size_t i = 0; i < whole.points.size() && clear; i += 6) {
                const double s = whole.travelled[i];
                const bool by_the_runway = s < off_from + run || s > off_to - run - 25;
                clear = by_the_runway || strip.start.y + heights[i] > highest(whole.points[i].x, whole.points[i].z) + std::min(kUnder, heights[i] * 0.35);
            }
            if (!clear) {
                continue;
            }
            Guide guide;
            std::vector<double> limit;
            for (std::size_t i = 0; i < whole.points.size(); ++i) {
                Spot p = whole.points[i];
                p.y += heights[i];
                const std::size_t before = guide.points.size();
                guide.add(p);
                if (guide.points.size() > before) {
                    limit.push_back(whole.travelled[i] < off_from || whole.travelled[i] > off_to ? taxi_speed : how.fast);
                }
            }
            const double length = guide.length();
            std::vector<TimedStop> halts{{0, trips.empty() ? 2.0 : 0.0, -1}, {off_from + 1, 3, -1}, {length, strip.size == Size::airliner ? 48.0 : 32.0, 0}};
            trips.push_back({Course(std::move(guide), std::move(limit), std::move(halts), how.motion), false});
            line.duties.emplace_back(std::move(trips));
            line.runs.push_back({0, rng.range(0, line.duties[0].cycle), 0, true});
            return line;
        }
    }
    return std::nullopt;
}

namespace {

std::optional<GuidedLine> tour(const Pad& pad, Consist consist, std::vector<Spot> past, const Obstruction& highest, double least_up, double under, double fast, double rising, double rest, const Motion& motion, std::uint64_t seed) {
    double top = pad.at.y + least_up;
    past.insert(past.begin(), pad.at);
    past.push_back(pad.at);
    for (std::size_t i = 1; i < past.size(); ++i) {
        const double step = flat(past[i - 1], past[i]);
        for (double s = 0; s <= step; s += 4) {
            const double t = step < 1 ? 0 : s / step;
            const double x = lerp(past[i - 1].x, past[i].x, t), z = lerp(past[i - 1].z, past[i].z, t);
            for (const auto& [ox, oz] : {std::pair{0.0, 0.0}, {7.0, 7.0}, {-7.0, 7.0}, {7.0, -7.0}, {-7.0, -7.0}}) {
                top = std::max(top, highest(x + ox, z + oz) + under);
            }
        }
    }
    if (top > kHighest) {
        return std::nullopt;
    }
    for (Spot& p : past) {
        p.y = top;
    }
    // It leaves its pad straight up, along the line that it comes down by.
    past.insert(past.begin(), pad.at);
    past.push_back(pad.at);
    Guide guide = round_off(past, 30);
    std::vector<double> limit;
    for (std::size_t i = 0; i < guide.points.size(); ++i) {
        const Spot &p = guide.points[i], &q = guide.points[std::min(i + 1, guide.points.size() - 1)];
        limit.push_back(std::abs(q.y - p.y) > flat(p, q) || i + 1 == guide.points.size() ? rising : fast);
    }
    const double length = guide.length();
    GuidedLine line{pad.name, LineKind::aircraft, motion, {pad.place}, {}, {}, {}, false, 1e9};
    line.consists.push_back(std::move(consist));
    std::vector<Trip> trips;
    trips.push_back({Course(std::move(guide), std::move(limit), {{0, 0, 0}, {length, rest, 0}}, motion), false});
    line.duties.emplace_back(std::move(trips));
    line.runs.push_back({0, unit_at(seed, 7, 7, 7) * line.duties[0].cycle, 0, true});
    return line;
}

}  // namespace

std::optional<GuidedLine> make_helicopter_tour(const Fleet& fleet, const Pad& pad, const std::vector<Spot>& past, const Obstruction& highest, std::uint64_t seed) {
    return tour(pad, helicopter(fleet, static_cast<int>(seed % kPlaneLiveries)), past, highest, 30, 12, 14, 4, 45, {2, 2, 4}, seed);
}

std::optional<GuidedLine> make_balloon_flight(const Fleet& fleet, const Pad& pad, const Obstruction& highest, std::uint64_t seed) {
    // Round in a wide ring that begins and ends above the meadow.
    std::vector<Spot> ring;
    constexpr int kCorners = 8;
    constexpr double kRadius = 62;
    const double start = unit_at(seed, 1, 2, 3) * 2 * std::numbers::pi;
    for (int i = 1; i < kCorners; ++i) {
        const double angle = start + i * 2 * std::numbers::pi / kCorners;
        ring.push_back({pad.at.x + (std::cos(angle) - std::cos(start)) * kRadius, pad.at.y, pad.at.z + (std::sin(angle) - std::sin(start)) * kRadius});
    }
    return tour(pad, balloon(fleet, static_cast<int>(seed % kBalloonLiveries)), ring, highest, 38, 14, 2.6, 1.7, 50, {0.35, 0.35, 0.5}, seed);
}

}  // namespace transit
