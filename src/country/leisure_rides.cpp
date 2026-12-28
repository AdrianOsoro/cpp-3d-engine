#include "country/leisure_rides.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <set>
#include <tuple>

namespace leisure {

namespace {

constexpr double kPi = 3.14159265;

int near(double value) { return static_cast<int>(std::lround(value)); }

// Points along the coaster, evenly spaced, with the direction sideways to the track. In a loop that direction stays put.
struct Rail {
    P3 at;
    double side_u, side_v;
    P3 up;
};

}  // namespace

// ---- Roller coaster ----

P2 roller_coaster(Plot& p, const Rect2& r, const Colours& c, Rng& rng) {
    // a runs along the longer side of the area and b across it, so one design fits both shapes.
    const bool along_u = r.width() >= r.depth();
    const double L = std::max(r.width(), r.depth()) - 1, S = std::min(r.width(), r.depth()) - 1;
    const auto to_plot = [&](double a, double h, double b) { return along_u ? P3{r.u0 + a, h, r.v0 + b} : P3{r.u0 + b, h, r.v0 + a}; };
    const double high = std::min(34.0, S * 0.56 + 2), base = 4;
    const double loop_a = L * 0.42, loop_r = 7.5, back = S - 5;
    std::vector<P3> before{
        {L * 0.30, base, 5},           {L * 0.42, base, 5},          {L * 0.56, base, 5},        {L * 0.72, base, 5},         {L - 14, base, 5},
        {L - 7, base + 1, 8},          {L - 5, base + 4, 14},        {L - 5, high * 0.45, S * 0.36}, {L - 5, high * 0.82, S * 0.6}, {L - 5.5, high, S * 0.72},
        {L - 8, high + 0.5, back - 4}, {L - 14, high, back},         {L - 18, high - 5, back},   {L - 23, high * 0.45, back}, {L - 28, base + 1.5, back},
        {loop_a + 9, base - 1, back},  {loop_a, base - 1, back}};
    std::vector<P3> after{
        {loop_a, base - 1, back - 5},      {loop_a - 7, base - 1, back - 5}, {15, base + 5, back - 4},     {8, base + 12, back - 7},   {5, base + 14, back - 14},
        {5, base + 6, S * 0.58},           {5, base + 1, S * 0.46},          {6, base + 8, S * 0.33},      {9, base + 11, S * 0.24},   {16, base + 10, S * 0.22 + 1}};
    // A helix in the middle, turning down towards the station.
    const double hu = L * 0.44, hb = S * 0.46, hr = std::min(9.5, S * 0.19);
    for (int i = 0; i <= 14; ++i) {
        const double angle = -kPi * 0.75 + i * kPi / 4;
        after.push_back({hu + std::cos(angle) * hr, base + 9.5 - i * 0.62, hb + std::sin(angle) * hr});
    }
    after.push_back({hu - hr - 5, base + 0.4, hb - 7});
    after.push_back({10, base, hb - hr - 1});
    after.push_back({6, base, 11});
    after.push_back({9, base, 6});
    after.push_back({L * 0.2, base, 5});
    after.push_back(before.front());

    std::vector<P3> line = curve(before, false, 0.35);
    const std::size_t loop_from = line.size();
    for (double t = 0.02; t < 1; t += 0.007) {
        const double angle = t * 2 * kPi;
        line.push_back({loop_a - loop_r * std::sin(angle), base - 1 + loop_r * (1 - std::cos(angle)), back - 5 * t});
    }
    const std::size_t loop_to = line.size();
    const std::vector<P3> rest = curve(after, false, 0.35);
    line.insert(line.end(), rest.begin(), rest.end());

    std::vector<Rail> rails;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const P3 a = line[(i + line.size() - 3) % line.size()], b = line[(i + 3) % line.size()];
        double tu = b.u - a.u, th = b.h - a.h, tv = b.v - a.v;
        const double length = std::max(1e-6, std::hypot(tu, th, tv));
        tu /= length;
        th /= length;
        tv /= length;
        double su = -tv, sv = tu;
        if (i >= loop_from && i < loop_to) {
            su = 0;
            sv = -1;
        } else {
            const double flat = std::max(1e-6, std::hypot(su, sv));
            su /= flat;
            sv /= flat;
        }
        // Up is across both the track and its sideways direction.
        P3 up{-(th * sv), tu * sv - tv * su, th * su};
        if (i < loop_from || i >= loop_to) {
            if (up.h < 0) {
                up = {-up.u, -up.h, -up.v};
            }
        } else {
            const double angle = (static_cast<double>(i - loop_from) / static_cast<double>(loop_to - loop_from)) * 2 * kPi;
            up = {std::sin(angle), std::cos(angle), 0};
        }
        rails.push_back({line[i], su, sv, up});
    }

    const BlockId rail = p.id(c.of(c.first, "concrete")), tie = p.id("light_gray_concrete"), post = p.id("white_concrete"), brace = p.id("iron_bars");
    std::set<std::tuple<int, int, int>> track;
    const auto place = [&](const Rail& at, double side, double up, BlockId block, bool keep) {
        const P3 q = to_plot(at.at.u + at.side_u * side + at.up.u * up, at.at.h + at.up.h * up, at.at.v + at.side_v * side + at.up.v * up);
        const int u = near(q.u), h = near(q.h), v = near(q.v);
        if (keep) {
            track.insert({u, h, v});
        }
        p.put(u, h, v, block);
        if (p.cover(u, v) == Cover::free) {
            p.mark(u, v, h > 12 ? Cover::lawn : Cover::planted);
        }
    };
    // The way of the trains stays clear: first the space, then the rails.
    for (std::size_t i = 0; i < rails.size(); ++i) {
        if (i % 9 == 0) {
            place(rails[i], 0, 0, tie, true);
        }
        place(rails[i], -1, 0, rail, true);
        place(rails[i], 1, 0, rail, true);
        for (const double side : {-1.0, 0.0, 1.0}) {
            for (const double up : {1.0, 2.0}) {
                const P3 q = to_plot(rails[i].at.u + rails[i].side_u * side + rails[i].up.u * up, rails[i].at.h + rails[i].up.h * up, rails[i].at.v + rails[i].side_v * side + rails[i].up.v * up);
                track.insert({near(q.u), near(q.h), near(q.v)});
            }
        }
    }
    // Supports: pairs of posts with cross beams, as on a wooden lattice; closer and braced where the track is high.
    std::vector<P3> last;
    for (std::size_t i = 12; i < rails.size(); i += 17) {
        if (i + 6 >= loop_from && i <= loop_to + 6) {
            last.clear();
            continue;
        }
        const Rail& at = rails[i];
        const double wide = at.at.h > 14 ? 2.4 : 1.4;
        std::vector<P3> feet;
        for (const double side : {-1.0, 1.0}) {
            const P3 top = to_plot(at.at.u + at.side_u * side, at.at.h - 1, at.at.v + at.side_v * side);
            const P3 foot = to_plot(at.at.u + at.side_u * side * wide, 1, at.at.v + at.side_v * side * wide);
            const int steps = std::max(1, near(top.h) - 1);
            bool clear = true;
            for (int h = near(top.h); h >= 1; --h) {
                const double t = static_cast<double>(near(top.h) - h) / steps;
                clear &= !track.contains({near(lerp(top.u, foot.u, t)), h, near(lerp(top.v, foot.v, t))});
            }
            if (!clear) {
                continue;
            }
            for (int h = near(top.h); h >= 1; --h) {
                const double t = static_cast<double>(near(top.h) - h) / steps;
                const int u = near(lerp(top.u, foot.u, t)), v = near(lerp(top.v, foot.v, t));
                p.put(u, h, v, post);
                if (h == 1) {
                    p.put(u, 0, v, "smooth_stone");
                }
                p.mark(u, v, Cover::planted);
            }
            feet.push_back(foot);
        }
        const auto brace_between = [&](P3 a, P3 b, BlockId what) {
            const int steps = near(2 * std::max({std::abs(a.u - b.u), std::abs(a.h - b.h), std::abs(a.v - b.v)})) + 1;
            for (int k = 0; k <= steps; ++k) {
                const double t = static_cast<double>(k) / steps;
                const int u = near(lerp(a.u, b.u, t)), h = near(lerp(a.h, b.h, t)), v = near(lerp(a.v, b.v, t));
                if (!track.contains({u, h, v})) {
                    p.put_if_air(u, h, v, what);
                }
            }
        };
        if (feet.size() == 2) {
            const double top = at.at.h - 2;
            const auto leg = [&](double side, double h) {
                const double t = (top + 1 - h) / std::max(1.0, top);
                return to_plot(at.at.u + at.side_u * side * lerp(1, wide, t), h, at.at.v + at.side_v * side * lerp(1, wide, t));
            };
            for (double h = 5; h < top; h += 5) {
                brace_between(leg(-1, h), leg(1, h), brace);
            }
            if (!last.empty() && at.at.h > 9 && std::hypot(last[0].u - feet[0].u, last[0].v - feet[0].v) < 9) {
                for (double h = 5; h < top; h += 10) {
                    for (const std::size_t k : {0u, 1u}) {
                        brace_between({last[k].u, h - 4, last[k].v}, {feet[k].u, std::min(top, h + 5), feet[k].v}, brace);
                    }
                }
            }
            last = feet;
        } else {
            last.clear();
        }
    }
    // The loop hangs between two leaning posts on each side.
    for (const double b : {back + 2.4, back - 7.4}) {
        for (const double lean : {-9.0, 9.0}) {
            const P3 foot = to_plot(loop_a + lean, 1, b), top = to_plot(loop_a + lean * 0.25, base - 1 + 2 * loop_r, b);
            beam(p, foot, top, Mix(post));
            p.mark(near(foot.u), near(foot.v), Cover::planted);
        }
        const P3 a = to_plot(loop_a - 2.5, base - 1 + 2 * loop_r, b), z = to_plot(loop_a + 2.5, base - 1 + 2 * loop_r, b);
        beam(p, a, z, Mix(post));
    }
    {
        const P3 a = to_plot(loop_a, base + 2 * loop_r, back + 2.4), z = to_plot(loop_a, base + 2 * loop_r, back - 7.4);
        beam(p, a, z, Mix(post));
    }
    // Two trains: one in the station, one about to go over the top.
    const auto train = [&](std::size_t front, int cars, std::string_view colour) {
        for (int car = 0; car < cars; ++car) {
            for (int k = 0; k < 8; ++k) {
                const std::size_t i = (front + rails.size() - static_cast<std::size_t>(car * 11 + k)) % rails.size();
                for (const double side : {-1.0, 0.0, 1.0}) {
                    place(rails[i], side, 1, p.id(c.of(colour, "concrete")), false);
                    if (side != 0 && k >= 2 && k <= 5) {
                        place(rails[i], side, 2, p.id("black_concrete"), false);
                    }
                    if (car == 0 && k < 3) {
                        place(rails[i], side, 1, p.id(c.of(c.third, "concrete")), false);
                    }
                }
            }
        }
    };
    std::size_t top_at = 0, stop_at = 0;
    for (std::size_t i = 0; i < loop_from; ++i) {
        top_at = line[i].h > line[top_at].h ? i : top_at;
        if (line[i].u < L * 0.52 && line[i].v < 6) {
            stop_at = i;
        }
    }
    train(top_at - 22, 5, c.second);
    train(stop_at, 5, c.second);

    // The station: platforms on both sides of the track, under a roof, with steps and rails for the queue.
    const auto put = [&](double a, int h, double b, std::string_view what) {
        const P3 q = to_plot(a, h, b);
        p.put(near(q.u), h, near(q.v), what);
    };
    const int from = near(L * 0.28), to = near(L * 0.6);
    for (int a = from; a <= to; ++a) {
        for (const int b : {1, 2, 3, 7, 8, 9}) {
            const bool open = b == 3 || b == 7;
            put(a, 4, b, open ? "yellow_concrete" : "smooth_stone");
            for (int h = 1; h <= 3; ++h) {
                put(a, h, b, b == 1 || b == 9 || a == from || a == to ? "stone_bricks" : "smooth_stone");
            }
            if ((b == 1 || b == 9) && !(a >= from + 1 && a <= from + 2 && b == 1)) {
                put(a, 5, b, "iron_bars");
            }
            if ((b == 1 || b == 9) && (a - from) % 5 == 0) {
                for (int h = 5; h <= 9; ++h) {
                    put(a, h, b, c.of(c.second, "concrete"));
                }
            }
        }
        for (int b = 0; b <= 10; ++b) {
            const int rise = std::min(b, 10 - b) / 2;
            put(a, 10 + rise, b, a % 4 < 2 ? c.of(c.first, "wool") : std::string("white_wool"));
            if (b % 5 == 2 && a % 6 == 3) {
                put(a, 9 + rise, b, "lantern[hanging=true]");
            }
        }
        const P3 q = to_plot(a, 0, 0);
        (void)q;
    }
    for (int a = from - 1; a <= to + 1; ++a) {
        for (int b = 0; b <= 10; ++b) {
            const P3 q = to_plot(a, 0, b);
            p.mark(near(q.u), near(q.v), Cover::built);
        }
    }
    // Steps up along the front, ending at the gap in the railing.
    const Side ahead = along_u ? Side::left : Side::front;
    for (int i = 0; i < 4; ++i) {
        const P3 q = to_plot(from + 2 + 4 - i, 0, 0);
        p.put(near(q.u), i + 1, near(q.v), p.stairs("stone_brick", ahead));
        for (int h = 1; h <= i; ++h) {
            p.put(near(q.u), h, near(q.v), "stone_bricks");
        }
    }
    for (const int a : {from + 1, from + 2}) {
        for (int h = 1; h <= 4; ++h) {
            put(a, h, 0, h == 4 ? "smooth_stone" : "stone_bricks");
        }
    }
    const P3 foot = to_plot(from + 7, 0, 0);
    p.mark(near(foot.u), near(foot.v), Cover::path);
    p.put(near(foot.u), 0, near(foot.v), "smooth_stone");
    (void)rng;
    return along_u ? P2{foot.u, foot.v - 1} : P2{foot.u - 1, foot.v};
}

// ---- Log flume ----

P2 log_flume(Plot& p, const Rect2& r, Rng& rng) {
    World& w = p.world();
    const std::uint64_t rough = rng.bits();
    const int high = 13;
    struct Step {
        int u, v, h;
        bool dry;
        bool drop;
    };
    // The middle of the channel, cell by cell. It is 3 wide between its walls.
    std::vector<Step> way;
    const int left = r.u0 + 8, right = r.u1 - 5, front = r.v0 + 9, back = r.v1 - 6;
    const int climb_from = front + 5;
    for (int u = left; u <= right; ++u) { way.push_back({u, front, 2, false, false}); }
    for (int v = front + 1; v < climb_from; ++v) { way.push_back({right, v, 2, false, false}); }
    for (int v = climb_from; v <= back; ++v) {
        const int h = std::min(high, 2 + (v - climb_from) * 2 / 3);
        way.push_back({right, v, h, h > 2 && h < high, false});
    }
    // The dry belt lifts the logs; from the top they float again.
    for (int u = right - 1; u >= left; --u) { way.push_back({u, back, high, false, false}); }
    const int fall_from = back - 4;
    for (int v = back - 1; v > front; --v) {
        const int h = std::max(2, high - std::max(0, fall_from - v));
        way.push_back({left, v, h, false, h < high && h > 2});
    }
    // Rock is heaped up to just under the channel wherever that is high.
    const auto rock_at = [&](int u, int v) {
        double h = 0;
        for (const Step& s : way) {
            if (s.h > 2) {
                const double d = std::hypot(u - s.u, v - s.v);
                h = std::max(h, s.h - 1 - std::max(0.0, d - 2.6) * (0.9 + 0.9 * noise2(rough, u / 5.0, v / 5.0)));
            }
        }
        const double edge = std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v}) * 2.4;
        return std::clamp(static_cast<int>(std::lround(std::min(h, edge) + (h > 1 ? 2.2 * (noise2(rough ^ 1, u / 4.0, v / 4.0) - 0.5) : 0))), 0, high - 1);
    };
    const Mix rock = p.climate() == Climate::dry ? w.mix({{"red_sandstone", 2}, {"terracotta", 2}, {"orange_terracotta", 1}})
                                                 : w.mix({{"stone", 4}, {"andesite", 3}, {"cobblestone", 1}, {"mossy_cobblestone", 1}});
    const Mix grass = w.mix({{"grass_block[snowy=false]", 5}, {"moss_block", 1}});
    std::vector<unsigned char> near_way(static_cast<std::size_t>(r.width() * r.depth()));
    for (const Step& s : way) {
        for (int b = -3; b <= 3; ++b) {
            for (int a = -3; a <= 3; ++a) {
                if (r.contains(s.u + a, s.v + b)) {
                    near_way[static_cast<std::size_t>((s.v + b - r.v0) * r.width() + s.u + a - r.u0)] = 1;
                }
            }
        }
    }
    for (int v = r.v0; v <= r.v1; ++v) {
        for (int u = r.u0; u <= r.u1; ++u) {
            const int h = rock_at(u, v);
            if (h > 0) {
                const bool level = std::abs(rock_at(u + 1, v) - h) + std::abs(rock_at(u, v + 1) - h) < 2;
                p.set_top(u, v, h, level && noise2(rough ^ 2, u / 4.0, v / 4.0) > 0.35 ? grass : rock, rock);
            }
            if (near_way[static_cast<std::size_t>((v - r.v0) * r.width() + u - r.u0)] != 0) {
                p.mark(u, v, h > 1 ? Cover::lawn : Cover::planted);
            }
        }
    }
    const Mix wall = w.mix({{"stripped_dark_oak_wood[axis=y]", 1}, {"dark_oak_planks", 2}});
    const BlockId water = p.id("water[level=0]"), running = p.id("water[level=1]"), belt = p.id("black_concrete"), bed = p.id("dark_oak_planks");
    // Walls first, then the water inside them, so that corners stay open.
    for (const Step& s : way) {
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                for (int h = s.h - 1; h <= s.h + 1; ++h) {
                    p.put(s.u + a, h, s.v + b, wall);
                }
                for (int h = s.h + 2; h <= s.h + 5; ++h) {
                    p.put(s.u + a, h, s.v + b, air);
                }
            }
        }
    }
    for (const Step& s : way) {
        const bool across = s.v == front || s.v == back;  // running along u
        const bool corner = (s.u == left || s.u == right) && (s.v == front || s.v == back);
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                if (!corner && (across ? a != 0 : b != 0)) {
                    continue;
                }
                p.put(s.u + a, s.h - 1, s.v + b, bed);
                p.put(s.u + a, s.h, s.v + b, s.dry ? belt : water);
                for (int h = s.h + 1; h <= s.h + 4; ++h) {
                    p.put(s.u + a, h, s.v + b, h == s.h + 1 && s.drop ? running : air);
                }
            }
        }
        // The wall steps down with the channel.
        for (int side = -2; side <= 2; side += 4) {
            const int u = across ? s.u : s.u + side, v = across ? s.v + side : s.v;
            if (!corner) {
                p.put(u, s.h + 1, v, wall);
                p.put(u, s.h + 2, v, s.h > 2 && s.h < high ? wall : Mix(air));
            }
        }
    }
    // Where the fall meets the level water, one more cell runs.
    for (std::size_t i = 1; i < way.size(); ++i) {
        if (way[i].h == 2 && way[i - 1].h == 3) {
            for (int a = -1; a <= 1; ++a) {
                p.put(way[i].u + a, 3, way[i].v, running);
            }
            for (const int a : {-2, 2}) {
                p.put(way[i].u + a, 3, way[i].v, wall);
                p.put(way[i].u + a, 4, way[i].v, wall);
            }
        }
    }
    // Posts where the channel stands clear of the ground.
    for (std::size_t i = 2; i < way.size(); i += 4) {
        for (int h = p.top(way[i].u, way[i].v) + 1; h < way[i].h - 1; ++h) {
            for (const int side : {-1, 1}) {
                const bool across = way[i].v == front || way[i].v == back;
                p.put(way[i].u + (across ? 0 : side), h, way[i].v + (across ? side : 0), "dark_oak_log[axis=y]");
            }
        }
    }
    // Logs with people's seats, spaced round the ride.
    for (const std::size_t i : {std::size_t{6}, way.size() / 3, way.size() / 2 + 6, way.size() - 12}) {
        const Step& s = way[i];
        const bool across = s.v == front || s.v == back;
        for (int k = -2; k <= 2; ++k) {
            const Step& each = way[static_cast<std::size_t>(static_cast<int>(i) + k)];
            if (each.h == s.h && !each.dry) {
                p.put(across ? each.u : s.u, s.h + 1, across ? s.v : each.v, std::abs(k) == 2 ? p.axis("stripped_spruce_log", across) : p.stairs("spruce", across ? Side::left : Side::front));
            }
        }
    }
    // The boarding deck, over the front run.
    const int su = (left + right) / 2;
    for (int u = su - 6; u <= su + 6; ++u) {
        for (int v = front - 5; v <= front - 3; ++v) {
            p.put(u, 1, v, "spruce_planks");
            p.put(u, 2, v, "spruce_planks");
            p.mark(u, v, Cover::built);
            const bool post = (u == su - 6 || u == su || u == su + 6) && v == front - 5;
            if (v == front - 5 && std::abs(u - su) > 1 && !post) {
                p.put(u, 3, v, "spruce_fence");
            }
            for (int h = 3; post && h <= 6; ++h) {
                p.put(u, h, v, u == su ? "air" : "stripped_spruce_log[axis=y]");
            }
        }
        for (int v = front - 6; v <= front + 3; ++v) {
            const int rise = std::min(v - (front - 6), front + 3 - v) / 2;
            p.put(u, 7 + rise, v, (v - front) % 2 == 0 ? "spruce_planks" : "spruce_slab[type=bottom]");
            if (v == front + 2 && std::abs(u - su) == 6) {
                for (int h = p.top(u, v) + 1; h <= 7; ++h) {
                    p.put(u, h, v, "stripped_spruce_log[axis=y]");
                }
            }
        }
    }
    p.put(su, 6, front - 4, "lantern[hanging=true]");
    p.put(su, 7, front - 4, "spruce_planks");
    for (int k = -1; k <= 1; ++k) {
        p.put(su + k, 1, front - 7, p.stairs("spruce", Side::back));
        p.put(su + k, 1, front - 6, "spruce_planks");
        p.put(su + k, 2, front - 6, p.stairs("spruce", Side::back));
        p.mark(su + k, front - 6, Cover::built);
        p.mark(su + k, front - 7, Cover::built);
    }
    for (int i = 0; i < 26; ++i) {  // trees on the rock
        const int u = rng.pick(r.u0 + 2, r.u1 - 2), v = rng.pick(r.v0 + 12, r.v1 - 2);
        if (p.all_free({u - 1, v - 1, u + 1, v + 1})) {
            plant(p, u, v, p.climate() == Climate::dry ? Plant::acacia : rng.chance(0.7) ? Plant::spruce : Plant::pine, rng);
        }
    }
    return {su + 0.0, front - 8.0};
}

// ---- Wheels, towers and ships ----

P2 ferris_wheel(Plot& p, int u, int v, int radius, const Colours& c) {
    const int hub = radius + 7;
    const BlockId rim = p.id("white_concrete"), spoke = p.id("iron_bars"), lit = p.id("sea_lantern"), leg = p.id(c.of(c.first, "concrete"));
    p.mark(Rect2{u - radius - 1, v - 1, u + radius + 1, v + 5}, Cover::lawn);
    for (const int side : {0, 4}) {
        for (double angle = 0; angle < 2 * kPi; angle += 0.4 / radius) {
            for (const double r : {radius * 1.0, radius - 3.0}) {
                p.put(near(u + std::cos(angle) * r), near(hub + std::sin(angle) * r), v + side, r < radius - 1 ? leg : rim);
            }
        }
        for (int k = 0; k < 12; ++k) {
            const double angle = k * kPi / 6;
            beam(p, {u + std::cos(angle) * 2, hub + std::sin(angle) * 2, v + side + 0.0}, {u + std::cos(angle) * (radius - 1), hub + std::sin(angle) * (radius - 1), v + side + 0.0}, Mix(spoke));
            p.put(near(u + std::cos(angle) * (radius - 1.5)), near(hub + std::sin(angle) * (radius - 1.5)), v + side, rim);
            p.put(near(u + std::cos(angle) * radius), near(hub + std::sin(angle) * radius), v + side, lit);
        }
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                if (std::hypot(a, b) < 2.5) {
                    p.put(u + a, hub + b, v + side, std::hypot(a, b) < 1.3 ? leg : rim);
                }
            }
        }
        // Legs lean outwards from the hub to the ground.
        const int out = side == 0 ? -1 : 5;
        for (const int lean : {-1, 1}) {
            beam(p, {u + 0.0, hub + 0.0, v + out + 0.0}, {u + lean * radius * 0.62, 1, v + out + 0.0}, Mix(leg));
            beam(p, {u + lean * 1.0, hub + 0.0, v + out + 0.0}, {u + lean * (radius * 0.62 + 1), 1, v + out + 0.0}, Mix(leg));
            for (int a = -1; a <= 1; ++a) {
                const int fu = near(u + lean * radius * 0.62) + a;
                p.put(fu, 1, v + out, "smooth_stone");
                p.mark(fu, v + out, Cover::built);
            }
        }
        p.put(u, hub, v + out, rim);
    }
    for (int k = v - 1; k <= v + 5; ++k) {
        p.put(u, hub, k, "polished_andesite");
    }
    const std::array cabins{c.first, c.second, c.third};
    for (int k = 0; k < 12; ++k) {
        const double angle = k * kPi / 6;
        const int cu = near(u + std::cos(angle) * radius), ch = near(hub + std::sin(angle) * radius);
        const std::string colour(cabins[static_cast<std::size_t>(k) % 3]);
        for (int i = 1; i <= 3; ++i) {  // an axle between the rims, with the cabin under it
            p.put(cu, ch, v + i, "iron_bars");
        }
        p.put(cu, ch, v + 2, "polished_andesite");
        for (int a = -1; a <= 1; ++a) {
            for (int b = 1; b <= 3; ++b) {
                p.put(cu + a, ch - 1, v + b, colour + (a == 0 && b == 2 ? "_concrete" : "_concrete_slab[type=bottom]"));
                p.put(cu + a, ch - 2, v + b, a == 0 && b == 2 ? "air" : a != 0 && b != 2 ? "white_concrete" : "glass_pane");
                p.put(cu + a, ch - 3, v + b, a == 0 && b == 2 ? "air" : colour + "_concrete");
                p.put(cu + a, ch - 4, v + b, colour + "_concrete_slab[type=top]");
            }
        }
    }
    // A deck level with the lowest cabin.
    for (int a = -4; a <= 4; ++a) {
        for (int b = -4; b <= -1; ++b) {
            p.put(u + a, 1, v + b, "smooth_stone");
            p.put(u + a, 2, v + b, "smooth_stone");
            p.mark(u + a, v + b, Cover::built);
            if ((std::abs(a) == 4 || b == -4) && std::abs(a) > 1) {
                p.put(u + a, 3, v + b, "iron_bars");
            }
        }
        if (std::abs(a) <= 1) {
            p.put(u + a, 1, v - 6, p.stairs("stone_brick", Side::back));
            p.put(u + a, 1, v - 5, "stone_bricks");
            p.put(u + a, 2, v - 5, p.stairs("stone_brick", Side::back));
            p.mark(u + a, v - 5, Cover::built);
            p.mark(u + a, v - 6, Cover::built);
        }
    }
    return {u + 0.0, v - 7.0};
}

P2 carousel(Plot& p, int u, int v, const Colours& c) {
    const std::array horses{std::string_view("white"), std::string_view("brown"), c.first, std::string_view("light_gray"), c.third};
    for (int b = -8; b <= 8; ++b) {
        for (int a = -8; a <= 8; ++a) {
            const double d = std::hypot(a, b);
            if (d > 8.3) {
                continue;
            }
            const int slice = static_cast<int>((std::atan2(b, a) + 3.2) / 6.2832 * 16);
            const std::string stripe(slice % 2 == 0 ? c.first : c.second);
            p.mark(u + a, v + b, Cover::built);
            if (d < 7.4) {
                p.put(u + a, 0, v + b, "smooth_stone");
                p.put(u + a, 1, v + b, d > 6.5 ? "smooth_quartz_slab[type=bottom]" : d > 5.7 ? "birch_slab[type=bottom]" : "spruce_slab[type=bottom]");
            }
            if (d < 2.4) {
                for (int h = 1; h <= 7; ++h) {
                    p.put(u + a, h, v + b, h % 3 == 0 ? c.of(c.third, "concrete") : (a + b) % 2 == 0 ? "glass" : "smooth_quartz");
                }
            }
            // The canopy: a valance, then a striped cone.
            if (d <= 8.3 && d > 7.3) {
                p.put(u + a, 6, v + b, slice % 2 == 0 ? c.of(c.third, "wool_slab[type=top]") : std::string("white_wool_slab[type=top]"));
            }
            const int rise = static_cast<int>((8.3 - d) * 0.62);
            p.put(u + a, 7 + rise, v + b, stripe + "_wool");
            if (d > 1 && rise > 0) {
                p.put(u + a, 6 + rise, v + b, d > 2.4 ? stripe + "_wool" : std::string("smooth_quartz"));
            }
        }
    }
    for (int h = 12; h <= 13; ++h) {
        p.put(u, h, v, "gold_block");
    }
    p.put(u, 14, v, "end_rod[facing=up]");
    for (int k = 0; k < 14; ++k) {
        const double angle = k * 2 * kPi / 14, r = k % 2 == 0 ? 5.4 : 3.9;
        const int hu = near(u + std::cos(angle) * r), hv = near(v + std::sin(angle) * r);
        const std::string coat(horses[static_cast<std::size_t>(k) % horses.size()]);
        const Side ahead = std::abs(std::cos(angle)) > std::abs(std::sin(angle)) ? (std::cos(angle) > 0 ? Side::back : Side::front) : (std::sin(angle) > 0 ? Side::left : Side::right);
        const int lift = k % 4 < 2 ? 2 : 3;
        for (int h = 2; h <= 6; ++h) {
            p.put_if_air(hu, h, hv, "iron_bars");
        }
        p.put(hu, lift, hv, coat + "_wool");
        p.put_if_air(hu + du(ahead), lift, hv + dv(ahead), p.stairs(coat + "_wool", across(ahead)));
        p.put_if_air(hu + du(ahead), lift + 1, hv + dv(ahead), coat + "_wool_slab[type=bottom]");
    }
    return {u + 0.0, v - 9.0};
}

P2 drop_tower(Plot& p, int u, int v, int height, const Colours& c) {
    for (int b = -6; b <= 6; ++b) {
        for (int a = -6; a <= 6; ++a) {
            const double d = std::hypot(a, b);
            if (d < 6.4) {
                p.put(u + a, 0, v + b, d > 5.4 ? c.of(c.first, "concrete") : std::string("smooth_stone"));
                p.mark(u + a, v + b, Cover::built);
            }
            if (d < 6.4 && d >= 5.4 && !(b < 0 && std::abs(a) <= 1)) {
                p.put(u + a, 1, v + b, "iron_bars");
            }
        }
    }
    for (int h = 1; h <= height; ++h) {
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                const bool corner = std::abs(a) == 2 && std::abs(b) == 2, shell = std::abs(a) == 2 || std::abs(b) == 2;
                if (corner) {
                    p.put(u + a, h, v + b, h / 6 % 2 == 0 ? "white_concrete" : c.of(c.first, "concrete"));
                } else if (shell && (h % 6 == 0 || (std::abs(a) == 2 ? b : a) == (h % 6 < 4 ? h % 6 - 2 : 4 - h % 6))) {
                    p.put(u + a, h, v + b, h % 6 == 0 ? "white_concrete" : "iron_bars");
                }
            }
        }
    }
    const int seats = near(height * 0.62);
    for (int b = -4; b <= 4; ++b) {
        for (int a = -4; a <= 4; ++a) {
            const int ring = std::max(std::abs(a), std::abs(b));
            if (ring < 3 || std::abs(a) + std::abs(b) > 6) {
                continue;
            }
            const Side out = std::abs(a) > std::abs(b) ? (a > 0 ? Side::right : Side::left) : (b > 0 ? Side::back : Side::front);
            p.put(u + a, seats, v + b, ring == 3 ? c.of(c.second, "concrete") : p.stairs(c.of(c.third, "concrete"), across(out)));
            if (ring == 3) {
                p.put(u + a, seats + 1, v + b, c.of(c.second, "concrete"));
                p.put(u + a, seats + 2, v + b, c.of(c.first, "concrete_slab[type=bottom]"));
            }
        }
    }
    for (int b = -3; b <= 3; ++b) {
        for (int a = -3; a <= 3; ++a) {
            p.put(u + a, height + 1, v + b, std::max(std::abs(a), std::abs(b)) == 3 ? c.of(c.third, "concrete") : std::string("white_concrete"));
            if (std::abs(a) == 3 && std::abs(b) == 3) {
                p.put(u + a, height + 2, v + b, "lantern[hanging=false]");
            }
        }
    }
    spire(p, u, v, 2.6, height + 2, 7, Mix(p.id(c.of(c.first, "concrete"))), Mix(p.id("white_concrete")));
    return {u + 0.0, v - 7.0};
}

P2 swinging_ship(Plot& p, int u, int v, double swing, const Colours& c) {
    const int pivot = 17;
    const double r = 12;
    const BlockId frame = p.id(c.of(c.first, "concrete")), wood = p.id("dark_oak_planks"), trim = p.id("gold_block"), arm = p.id("light_gray_concrete");
    p.mark(Rect2{u - 14, v - 6, u + 14, v + 6}, Cover::lawn);
    for (const int side : {-5, 5}) {
        for (const int lean : {-1, 1}) {
            beam(p, {u + 0.0, pivot + 0.0, v + side + 0.0}, {u + lean * 9.0, 1, v + side + 0.0}, Mix(frame));
            beam(p, {u + lean * 1.0, pivot + 0.0, v + side + 0.0}, {u + lean * 10.0, 1, v + side + 0.0}, Mix(frame));
            p.mark(Rect2{u + lean * 9 - 1, v + side, u + lean * 9 + 1, v + side}, Cover::built);
        }
        beam(p, {u - 5.0, 8, v + side + 0.0}, {u + 5.0, 8, v + side + 0.0}, Mix(p.id("white_concrete")));
    }
    for (int b = -5; b <= 5; ++b) {
        p.put(u, pivot, v + b, std::abs(b) == 5 ? trim : arm);
    }
    // The hull is an arc hung from the pivot; its ends curl up.
    for (double t = -0.72; t <= 0.72; t += 0.03) {
        const double lift = 3.2 * std::pow(std::abs(t) / 0.72, 3);
        for (int b = -2; b <= 2; ++b) {
            const double wide = 2.3 * (1 - 0.65 * std::pow(std::abs(t) / 0.72, 3));
            if (std::abs(b) > wide) {
                continue;
            }
            const bool gunwale = std::abs(b) + 1 > wide;
            for (double depth = 0; depth <= (gunwale ? 2.2 : 0.5); depth += 0.5) {
                const double at = r - lift - depth;
                p.put(near(u + std::sin(swing + t) * at), near(pivot - std::cos(swing + t) * at), v + b, gunwale && depth > 1.7 ? trim : wood);
            }
        }
    }
    for (const double t : {-0.5, 0.0, 0.5}) {
        for (const int b : {-3, 3}) {
            beam(p, {u + 0.0, pivot + 0.0, v + b + 0.0}, {u + std::sin(swing + t) * (r - 1.5), pivot - std::cos(swing + t) * (r - 1.5), v + b * 0.67}, Mix(p.id("iron_bars")));
        }
        for (int b = -1; b <= 1; ++b) {
            const double at = r - 1.2;
            p.put_if_air(near(u + std::sin(swing + t * 0.8) * at), near(pivot - std::cos(swing + t * 0.8) * at), v + b, c.of(c.third, "wool"));
        }
    }
    fence_round(p, {u - 14, v - 6, u + 14, v + 6}, "iron_bars");
    for (int k = -1; k <= 1; ++k) {
        p.put(u + k, 1, v - 6, air);
        p.mark(u + k, v - 6, Cover::path);
    }
    return {u + 0.0, v - 7.0};
}

// ---- On foot ----

P2 haunted_house(Plot& p, const Rect2& area, Rng& rng) {
    // The house stands at the back; a graveyard fills the front.
    const Rect2 r{area.mid_u() - 10, area.v1 - 14, area.mid_u() + 10, area.v1 - 1};
    const Skin skin = make_skin(p.world(), "dark");
    Hall hall{.walls = r, .height = 9, .steep = true, .openings = {{Side::front, 3}, {Side::front, 17}}, .ceiling_lights = false};
    build_hall(p, hall, skin);
    // Boarded and broken windows.
    for (int v = r.v0; v <= r.v1; ++v) {
        for (int u = r.u0; u <= r.u1; ++u) {
            for (int h = 2; h <= 8; ++h) {
                const BlockId here = p.get(u, h, v);
                if (here != air && p.world().state(here).ends_with("glass_pane")) {
                    const double roll = rng.unit();
                    if (h == 5 || roll < 0.2) {
                        p.put(u, h, v, "spruce_planks");
                    } else if (roll < 0.35) {
                        p.put(u, h, v, "cobweb");
                    }
                }
            }
        }
    }
    // A leaning tower with a pointed roof over one corner.
    const int tu = r.u1 - 1, tv = r.v0 + 3;
    for (int h = 10; h <= 22; ++h) {
        const int lean = h > 17 ? 1 : 0;
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                const bool shell = std::abs(a) == 2 || std::abs(b) == 2, corner = std::abs(a) == 2 && std::abs(b) == 2;
                if (shell) {
                    const bool window = !corner && (a == 0 || b == 0) && (h == 19 || h == 20 || h == 14);
                    p.put(tu + a + lean, h, tv + b, corner ? Mix(p.id("stripped_dark_oak_log[axis=y]")) : window ? Mix(p.id("orange_stained_glass")) : skin.wall);
                }
            }
        }
    }
    spire(p, tu + 1, tv, 3.7, 23, 11, skin.roof_fill, skin.roof_fill);
    p.put(tu + 1, 20, tv, "lantern[hanging=false]");
    p.put(tu + 1, 19, tv, "dark_oak_planks");
    // Five rooms, one after the other: in at the left, round the back, and out at the right.
    const int a = r.u0 + 7, b = r.u0 + 13, m = r.v0 + 7;
    const Mix wall = p.world().mix({{"spruce_planks", 2}, {"dark_oak_planks", 2}, {"purple_terracotta", 1}});
    p.fill(r.u0 + 1, 5, r.v0 + 1, r.u1 - 1, 5, r.v1 - 1, "dark_oak_planks");
    p.fill(a, 1, r.v0 + 1, a, 4, r.v1 - 1, wall);
    p.fill(b, 1, r.v0 + 1, b, 4, r.v1 - 1, wall);
    p.fill(r.u0 + 1, 1, m, r.u1 - 1, 4, m, wall);
    const auto gap = [&](int u, int v) { p.fill(u, 1, v, u, 3, v, Mix(air)); };
    gap(r.u0 + 2, m);
    gap(a, r.v1 - 2);
    gap(b, m + 2);
    gap(r.u1 - 2, m);
    // What waits in them.
    const auto soul = [&](int u, int v) { p.put(u, 4, v, "soul_lantern[hanging=true,waterlogged=false]"); };
    for (const auto& [u, v] : {std::pair{r.u0 + 3, r.v0 + 3}, {r.u0 + 4, m + 4}, {a + 3, m + 3}, {b + 4, m + 4}, {b + 3, r.v0 + 3}, {a + 3, r.v0 + 3}}) {
        soul(u, v);
    }
    for (int v = m + 1; v < r.v1; ++v) {  // the library
        for (int h = 1; h <= 4; ++h) {
            p.put(r.u0 + 1, h, v, h == 2 && v % 2 == 0 ? "cobweb" : "bookshelf");
        }
    }
    p.put(r.u0 + 4, 1, r.v1 - 1, p.facing("lectern", Side::front, "has_book=false,powered=false"));
    for (int u = a + 1; u < b; u += 2) {  // coffins, one of them open
        for (int v = m + 1; v <= m + 3; ++v) {
            const bool open = u == a + 3;
            p.put(u, 1, v, open ? "dark_oak_slab[type=bottom]" : "dark_oak_planks");
            if (!open) {
                p.put(u, 2, v, "dark_oak_slab[type=bottom]");
            } else if (v == m + 3) {
                p.put(u, 1, v, "bone_block[axis=y]");
                p.put(u, 2, v, "skeleton_skull[rotation=0]");
            }
        }
    }
    for (int u = b + 2; u < r.u1 - 1; ++u) {  // a table laid for nobody
        p.put(u, 1, r.v1 - 3, "dark_oak_slab[type=top]");
        p.put(u, 2, r.v1 - 3, u % 2 == 0 ? "candle[candles=2,lit=true,waterlogged=false]" : "skeleton_skull[rotation=8]");
        p.put(u, 1, r.v1 - 2, p.stairs("dark_oak", Side::back));
    }
    for (int u = a + 1; u < b; ++u) {  // seen through bars: something large and white
        p.put(u, 1, r.v0 + 2, u % 2 == 0 ? "amethyst_block" : "crying_obsidian");
    }
    p.put(a + 3, 2, r.v0 + 2, "white_wool");
    p.put(a + 3, 3, r.v0 + 2, p.facing("carved_pumpkin", Side::left));
    for (int h = 2; h <= 3; ++h) {
        for (int v = r.v0 + 2; v <= r.v0 + 4; ++v) {
            p.put(a, h, v, "iron_bars");
            p.put(b, h, v, "iron_bars");
        }
    }
    for (const auto& [u, v] : {std::pair{r.u0 + 1, r.v0 + 1}, {r.u0 + 6, r.v0 + 1}, {b + 1, m + 1}, {r.u1 - 1, r.v1 - 1}, {a + 1, r.v1 - 1}, {b + 1, r.v0 + 5}}) {
        p.put_if_air(u, 4, v, "cobweb");
        p.put_if_air(u, 3, v, "cobweb");
    }
    // The graveyard, with a path in and a path out.
    const Mix earth = p.world().mix({{"podzol[snowy=false]", 3}, {"coarse_dirt", 2}, {"rooted_dirt", 1}});
    for (int v = area.v0; v < r.v0 - 1; ++v) {
        for (int u = area.u0; u <= area.u1; ++u) {
            p.put(u, 0, v, earth);
            const bool lane = std::abs(u - r.u0 - 3) <= 1 || std::abs(u - r.u0 - 17) <= 1;
            p.mark(u, v, lane ? Cover::path : Cover::planted);
            if (lane) {
                p.put(u, 0, v, "cobbled_deepslate");
            } else if (v == area.v0) {
                p.put(u, 1, v, u % 4 == 0 ? "cobbled_deepslate_wall" : "iron_bars");
                if (u % 4 == 0) {
                    p.put(u, 2, v, u % 8 == 0 ? p.facing("jack_o_lantern", Side::front) : std::string("cobbled_deepslate_wall"));
                }
            } else if ((v - area.v0) % 3 == 2 && u % 3 == 0 && rng.chance(0.75)) {
                p.put(u, 1, v, rng.of(std::array{"stone_brick_wall", "mossy_cobblestone_wall", "chiseled_stone_bricks", "cobblestone_slab[type=bottom]"}));
                if (rng.chance(0.3)) {
                    p.put(u, 1, v - 1, "wither_rose");
                }
            } else if (rng.chance(0.12)) {
                p.put(u, 1, v, "dead_bush");
            }
        }
    }
    for (int v = area.v0; v <= area.v1; ++v) {
        for (const int u : {area.u0, area.u1}) {
            p.put(u, 1, v, v % 4 == 0 ? "cobbled_deepslate_wall" : "iron_bars");
            p.mark(u, v, Cover::planted);
        }
    }
    plant(p, r.mid_u(), area.v0 + 3, Plant::dead, rng);
    plant(p, area.u0 + 2, r.v0 - 4, Plant::dead, rng);
    return {r.u0 + 3.0, area.v0 - 1.0};
}

P2 maze(Plot& p, const Rect2& r, Rng& rng) {
    const int columns = (r.width() - 1) / 3, rows = (r.depth() - 1) / 3;
    const auto index = [&](int c, int k) { return static_cast<std::size_t>(k * columns + c); };
    // Bit s of a cell is set where its side s is open.
    std::vector<unsigned> open(static_cast<std::size_t>(columns * rows));
    std::vector<std::pair<int, int>> trail{{columns / 2, rows - 1}};
    open[index(columns / 2, rows - 1)] = 16;
    while (!trail.empty()) {
        const auto [c, k] = trail.back();
        std::vector<Side> ways;
        for (const Side side : all_sides) {
            const int nc = c + du(side), nk = k + dv(side);
            if (nc >= 0 && nk >= 0 && nc < columns && nk < rows && open[index(nc, nk)] == 0) {
                ways.push_back(side);
            }
        }
        if (ways.empty()) {
            trail.pop_back();
            continue;
        }
        const Side side = rng.of(ways);
        open[index(c, k)] |= 1u << static_cast<int>(side);
        open[index(c + du(side), k + dv(side))] |= 16u | 1u << static_cast<int>(across(side));
        trail.emplace_back(c + du(side), k + dv(side));
    }
    const std::array leaf{p.id("oak_leaves[persistent=true]"), p.id("flowering_azalea_leaves[persistent=true]")};
    const Mix floor = p.world().mix({{"packed_mud", 3}, {"rooted_dirt", 1}});
    for (int v = r.v0; v < r.v0 + 3 * rows + 1; ++v) {
        for (int u = r.u0; u < r.u0 + 3 * columns + 1; ++u) {
            const int a = (u - r.u0) % 3, b = (v - r.v0) % 3, c = std::min(columns - 1, (u - r.u0) / 3), k = std::min(rows - 1, (v - r.v0) / 3);
            const bool last_u = u == r.u0 + 3 * columns, last_v = v == r.v0 + 3 * rows;
            bool wall = (a == 0 && b == 0) || last_u || last_v;
            if (!wall && a == 0) {
                wall = (open[index(c, k)] & (1u << static_cast<int>(Side::left))) == 0;
            } else if (!wall && b == 0) {
                wall = (open[index(c, k)] & (1u << static_cast<int>(Side::front))) == 0;
            }
            if (v == r.v0 && c == columns / 2 && a != 0) {
                wall = false;  // the way in
            }
            p.put(u, 0, v, wall ? Mix(p.id("grass_block[snowy=false]")) : floor);
            p.mark(u, v, wall ? Cover::built : Cover::path);
            for (int h = 1; wall && h <= 3; ++h) {
                p.put(u, h, v, leaf[unit_at(p.seed(), u, h, v) < 0.12 ? 1 : 0]);
            }
        }
    }
    // The goal, against the far side: a small temple.
    const int gu = r.u0 + 3 * (columns / 2) + 1, gv = r.v0 + 3 * (rows - 1) + 1;
    p.put(gu, 1, gv + 1, "polished_diorite");
    p.put(gu, 2, gv + 1, "bell[attachment=floor,facing=north,powered=false]");
    for (const int a : {-1, 2}) {
        for (int h = 1; h <= 5; ++h) {
            p.put(gu + a, h, gv - 1, "quartz_pillar[axis=y]");
            p.put(gu + a, h, gv + 2, "quartz_pillar[axis=y]");
        }
    }
    for (int v = gv - 1; v <= gv + 2; ++v) {
        for (int u = gu - 1; u <= gu + 2; ++u) {
            p.put(u, 6, v, "smooth_quartz_slab[type=bottom]");
        }
    }
    return {r.u0 + 3 * (columns / 2) + 1.0, r.v0 - 1.0};
}

}  // namespace leisure
