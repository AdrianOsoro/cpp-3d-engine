#include "life/course.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "core/noise.hpp"

namespace transit {

namespace {

double away(const Spot& a, const Spot& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
Spot between(const Spot& a, const Spot& b, double t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)}; }

}  // namespace

void Guide::add(const Spot& p) {
    constexpr double kLeast = 1e-3;
    if (points.empty()) {
        points.push_back(p);
        travelled.push_back(0);
    } else if (const double step = away(points.back(), p); step > kLeast) {
        points.push_back(p);
        travelled.push_back(travelled.back() + step);
    }
}

std::size_t Guide::index_at(double distance) const {
    const auto after = std::ranges::upper_bound(travelled, distance);
    return after == travelled.begin() ? 0 : std::min(static_cast<std::size_t>(after - travelled.begin() - 1), points.size() - 2);
}

Spot Guide::at(double distance) const {
    const std::size_t i = index_at(distance);
    return between(points[i], points[i + 1], (distance - travelled[i]) / (travelled[i + 1] - travelled[i]));
}

double Guide::bend_at(double distance, double reach) const {
    const Spot a = at(distance - reach), b = at(distance), c = at(distance + reach);
    const double x0 = b.x - a.x, z0 = b.z - a.z, x1 = c.x - b.x, z1 = c.z - b.z;
    if (std::hypot(x0, z0) < 1e-6 || std::hypot(x1, z1) < 1e-6) {
        return 0;
    }
    // Facing south (+z), left is east (+x).
    return std::atan2(z0 * x1 - x0 * z1, x0 * x1 + z0 * z1) / reach;
}

Course::Course(Guide guide, std::vector<double> limit, std::vector<TimedStop> halts, const Motion& motion) : guide_(std::move(guide)), halts_(std::move(halts)) {
    if (guide_.points.size() < 2 || halts_.size() < 2 || limit.empty() || (limit.size() > 1 && limit.size() != guide_.points.size())) {
        throw std::invalid_argument("a course needs a line, a start, an end and speed limits");
    }
    halts_.front().at = std::max(0.0, halts_.front().at);
    halts_.back().at = std::min(guide_.length(), halts_.back().at);
    for (std::size_t i = 1; i < halts_.size(); ++i) {
        if (halts_[i].at < halts_[i - 1].at + 2) {
            throw std::invalid_argument("two halts of a course are in one place");
        }
    }
    // Marks about every block, and one exactly at each halt.
    std::vector<std::size_t> halt_marks;
    std::size_t next_halt = 0;
    const double from = halts_.front().at, to = halts_.back().at;
    const auto limit_at = [&](double s) { return limit.size() == 1 ? limit.front() : limit[guide_.index_at(s)]; };
    const double reach = 4;
    const auto fastest = [&](double s) {
        const double bend = std::abs(guide_.bend_at(s, reach));
        return bend < 1e-4 ? limit_at(s) : std::min(limit_at(s), std::max(1.0, std::sqrt(motion.sideways / bend)));
    };
    for (double s = from;;) {
        if (next_halt < halts_.size() && s >= halts_[next_halt].at - 1e-9) {
            s = halts_[next_halt].at;
            halt_marks.push_back(marks_.size());
            marks_.push_back({s, 0, 0});
            ++next_halt;
        } else {
            marks_.push_back({s, fastest(s), 0});
        }
        if (s >= to) {
            break;
        }
        const double goal = halts_[next_halt].at;
        s = goal - s < 1.5 ? goal : s + 1;
        // Never two marks at rest side by side.
        if (s == goal && marks_.back().speed == 0) {
            s = (s + marks_.back().at) / 2;
        }
    }
    for (std::size_t i = 1; i < marks_.size(); ++i) {
        marks_[i].speed = std::min(marks_[i].speed, std::sqrt(marks_[i - 1].speed * marks_[i - 1].speed + 2 * motion.speed_up * (marks_[i].at - marks_[i - 1].at)));
    }
    for (std::size_t i = marks_.size() - 1; i-- > 0;) {
        marks_[i].speed = std::min(marks_[i].speed, std::sqrt(marks_[i + 1].speed * marks_[i + 1].speed + 2 * motion.brake * (marks_[i + 1].at - marks_[i].at)));
    }
    // The clock of a mark is when it is left; of a halt's mark that is after the stop.
    double clock = 0;
    next_halt = 0;
    for (std::size_t i = 0; i < marks_.size(); ++i) {
        if (i > 0) {
            clock += 2 * (marks_[i].at - marks_[i - 1].at) / (marks_[i].speed + marks_[i - 1].speed);
        }
        if (next_halt < halt_marks.size() && halt_marks[next_halt] == i) {
            halt_begins_.push_back(clock);
            clock += halts_[next_halt].seconds;
            ++next_halt;
        }
        marks_[i].clock = clock;
    }
    seconds_ = clock;
}

Moment Course::at(double clock) const {
    clock = std::clamp(clock, 0.0, seconds_);
    for (std::size_t i = 0; i < halts_.size(); ++i) {
        const double since = clock - halt_begins_[i];
        if (since < 0) {
            break;
        }
        if (since <= halts_[i].seconds) {
            return {halts_[i].at, 0, halts_[i].stop, true, since, halts_[i].seconds - since};
        }
    }
    const auto after = std::ranges::upper_bound(marks_, clock, {}, &Mark::clock);
    const Mark& b = after == marks_.end() ? marks_.back() : *after;
    const Mark& a = after == marks_.begin() ? marks_.front() : *(after - 1);
    const double distance = b.at - a.at;
    if (distance <= 0) {
        return {a.at, 0, -1, true, 0, 0};
    }
    const double t = std::min(clock - a.clock, 2 * distance / (a.speed + b.speed)), push = (b.speed * b.speed - a.speed * a.speed) / (2 * distance);
    return {std::min(b.at, a.at + a.speed * t + push * t * t / 2), std::max(0.0, a.speed + push * t), -1, false, 0, 0};
}

Duty::Duty(std::vector<Trip> all) : trips(std::move(all)) {
    for (const Trip& trip : trips) {
        starts.push_back(cycle);
        cycle += trip.course.seconds();
    }
}

Duty::Now Duty::at(double clock) const {
    clock -= std::floor(clock / cycle) * cycle;
    const auto after = std::ranges::upper_bound(starts, clock);
    const std::size_t i = after == starts.begin() ? 0 : static_cast<std::size_t>(after - starts.begin() - 1);
    return {i, trips[i].course.at(clock - starts[i])};
}

Body body_on(const Guide& guide, double at, bool backwards, double ahead, double base, double length, double width) {
    const double way = backwards ? -1 : 1;
    const Spot front = guide.at(at + way * (ahead + base / 2)), rear = guide.at(at + way * (ahead - base / 2));
    Body body;
    double dx = front.x - rear.x, dz = front.z - rear.z;
    const double flat = std::hypot(dx, dz);
    // Straight up or down, it faces the way it goes further on or came from.
    constexpr double kFar = 200;
    for (double reach = base; std::hypot(dx, dz) < base * 0.2 && reach < kFar; reach *= 2) {
        const double low = std::clamp(at - reach, 0.0, guide.length()), high = std::clamp(at + reach, 0.0, guide.length());
        const Spot p = guide.at(way > 0 ? high : low), q = guide.at(way > 0 ? low : high);
        dx = p.x - q.x;
        dz = p.z - q.z;
    }
    if (const double size = std::hypot(dx, dz); size > 1e-6) {
        body.along_x = dx / size;
        body.along_z = dz / size;
    }
    body.pitch = -std::atan2(front.y - rear.y, flat) * 180 / std::numbers::pi;
    body.middle = between(rear, front, 0.5);
    body.length = length;
    body.width = width;
    return body;
}

Guide round_off(const std::vector<Spot>& places, double radius, double step) {
    Guide guide;
    const auto straight = [&](const Spot& to) {
        if (guide.points.empty()) {
            guide.add(to);
            return;
        }
        const Spot from = guide.points.back();
        const int pieces = std::max(1, static_cast<int>(std::ceil(away(from, to) / step)));
        for (int i = 1; i <= pieces; ++i) {
            guide.add(between(from, to, static_cast<double>(i) / pieces));
        }
    };
    straight(places.front());
    for (std::size_t i = 1; i + 1 < places.size(); ++i) {
        const Spot &a = places[i - 1], &b = places[i], &c = places[i + 1];
        const double in = std::hypot(b.x - a.x, b.z - a.z), out = std::hypot(c.x - b.x, c.z - b.z);
        const double cos = in * out < 1e-9 ? 1 : ((b.x - a.x) * (c.x - b.x) + (b.z - a.z) * (c.z - b.z)) / (in * out);
        const double turn = std::acos(std::clamp(cos, -1.0, 1.0));
        if (turn < 0.01) {
            straight(b);
            continue;
        }
        // An arc that touches both sides, as wide as wanted or as there is room for.
        const double tan = std::tan(turn / 2);
        const double cut = std::min({radius * tan, in * (i == 1 ? 0.98 : 0.49), out * (i + 2 == places.size() ? 0.98 : 0.49)});
        const Spot start = between(b, a, cut / in), end = between(b, c, cut / out);
        straight(start);
        const double r = cut / tan;
        const double left = (b.z - a.z) * (c.x - b.x) - (b.x - a.x) * (c.z - b.z) > 0 ? 1 : -1;
        const double ux = (b.x - a.x) / in, uz = (b.z - a.z) / in;
        const Spot centre{start.x + left * uz * r, 0, start.z - left * ux * r};
        const int pieces = std::max(2, static_cast<int>(std::ceil(r * turn / step)));
        for (int k = 1; k <= pieces; ++k) {
            const double t = static_cast<double>(k) / pieces, angle = left * turn * t;
            // From the centre to the start, turned to the left by the angle.
            const double ox = -left * uz * r, oz = left * ux * r;
            const double height = t < 0.5 ? lerp(start.y, b.y, 2 * t) : lerp(b.y, end.y, 2 * t - 1);
            guide.add({centre.x + ox * std::cos(angle) + oz * std::sin(angle), height, centre.z + oz * std::cos(angle) - ox * std::sin(angle)});
        }
    }
    straight(places.back());
    return guide;
}

}  // namespace transit
