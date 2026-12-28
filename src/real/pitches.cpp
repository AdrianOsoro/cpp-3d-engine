#include "real/pitches.hpp"

#include <tuple>

namespace real {

namespace {

bool line_at(double v, double at) { return v >= at - 0.5 && v < at + 0.5; }
bool ring_at(double u, double v, double r) { return std::abs(std::hypot(u, v) - r) < 0.5; }

void post(World& world, const Ground& g, const Frame& f, double u, double v, int high) {
    const int x = column(f.middle.x + u * f.ux - v * f.uz), z = column(f.middle.z + u * f.uz + v * f.ux);
    if (!g.cover.has(x, z) || g.cover.at(x, z) != Cover::green) {
        return;
    }
    const BlockId block = world.id("quartz_pillar[axis=y]");
    for (int h = 0; h < high; ++h) {
        world.set(x, g.y_on(x, z) + h, z, block);
    }
}

}  // namespace

Frame frame_of(const Line& line) {
    Frame best;
    double least = 1e18;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const Metres a = line[i], b = line[(i + 1) % line.size()];
        const double d = distance(a, b);
        if (d < 1e-3) {
            continue;
        }
        const double ux = (b.x - a.x) / d, uz = (b.z - a.z) / d;
        double low_u = 1e18, high_u = -1e18, low_v = 1e18, high_v = -1e18;
        for (const Metres p : line) {
            const double u = p.x * ux + p.z * uz, v = p.z * ux - p.x * uz;
            low_u = std::min(low_u, u), high_u = std::max(high_u, u), low_v = std::min(low_v, v), high_v = std::max(high_v, v);
        }
        const double size = (high_u - low_u) * (high_v - low_v);
        if (size < least - 1e-6) {
            least = size;
            const double u = (low_u + high_u) / 2, v = (low_v + high_v) / 2;
            best = {{u * ux - v * uz, u * uz + v * ux}, ux, uz, (high_u - low_u) / 2, (high_v - low_v) / 2};
        }
    }
    if (best.width > best.length) {
        std::swap(best.width, best.length);
        std::tie(best.ux, best.uz) = std::pair(-best.uz, best.ux);
    }
    return best;
}

Pitches::Pitches(World& world)
    : grass_(world.id("grass_block[snowy=false]")), dark_(world.id("moss_block")), white_(world.id("white_concrete")), sand_(world.id("smooth_sandstone")), blue_(world.id("light_blue_terracotta")),
      green_(world.id("green_terracotta")), red_(world.id("terracotta")), lime_(world.id("lime_terracotta")), stone_(world.id("smooth_stone")) {}

BlockId Pitches::at(std::string_view sport, const Frame& f, double u, double v, bool edge) const {
    const double au = std::abs(u), av = std::abs(v), l = f.length, w = f.width;
    const BlockId lawn = (static_cast<int>(std::floor(u / 6)) & 1) != 0 ? dark_ : grass_;  // mown in stripes
    if (sport.contains("australian_football") || sport.contains("cricket")) {
        const bool footy = sport.contains("football");
        if (!footy && l < 20) {
            return av < 1.6 && au < 10.5 ? sand_ : grass_;  // a net by itself
        }
        if (au < 10.5 && av < 1.5) {
            return line_at(au, 9) ? white_ : sand_;  // the wicket square lies in the middle all year
        }
        const double to_goal = std::hypot(l - 1 - au, v), square = std::max(au, av);
        const bool marks = footy && ((square < 25.5 && square >= 24.5) || ring_at(u, v, 5) || (l > 65 && std::abs(to_goal - 50) < 0.5 && au < l - 8) ||
                                     (l - au < 9.5 && (line_at(av, 3.2) || line_at(l - au, 9)) && av < 3.8));
        return edge || marks ? white_ : lawn;
    }
    if (sport.contains("tennis")) {
        const double half_long = std::min(11.9, l - 1), half_wide = std::min(5.5, w - 1), single = half_wide - 1.4;
        if (au > half_long + 0.5 || av > half_wide + 0.5) {
            return green_;
        }
        return line_at(au, half_long) || line_at(av, half_wide) || line_at(av, single) || (line_at(au, 6.4) && av < single) || (av < 0.5 && au < 6.4) ? white_ : blue_;
    }
    if (sport.contains("basketball") || sport.contains("netball") || sport.contains("multi")) {
        return edge || line_at(u, 0) || ring_at(u, v, 1.8) || (line_at(av, 2.5) && l - au < 6) || (line_at(l - au, 6) && av < 3) ? white_ : red_;
    }
    if (sport.contains("soccer") || sport.contains("rugby") || sport.contains("hockey")) {
        const bool box = l > 35 && ((line_at(l - au, 16) && av < 20.5) || (line_at(av, 20) && l - au < 16));
        return edge || line_at(u, 0) || (l > 25 && ring_at(u, v, 9)) || box ? white_ : sport.contains("hockey") ? blue_ : lawn;
    }
    if (sport.contains("bowls")) {
        return edge ? stone_ : lime_;
    }
    return sport.contains("skate") ? stone_ : lawn;
}

void set_up_pitch(World& world, const Ground& g, std::string_view sport, const Frame& f) {
    const double end = f.length - 1;
    for (const double side : {-end, end}) {
        if (sport.contains("australian_football") && f.length > 40) {
            for (const double v : {-3.2, 3.2}) {
                post(world, g, f, side, v, 13);
                post(world, g, f, side, v * 3, 9);
            }
        } else if (sport.contains("soccer") && f.length > 25) {
            post(world, g, f, side, -3.6, 3);
            post(world, g, f, side, 3.6, 3);
        } else if (sport.contains("basketball") || sport.contains("netball")) {
            post(world, g, f, side, 0, 4);
        }
    }
    if (sport.contains("tennis")) {
        const double half = std::min(6.0, f.width - 1);
        for (double v = -half; v <= half; v += 0.5) {
            const int x = column(f.middle.x - v * f.uz), z = column(f.middle.z + v * f.ux);
            if (g.cover.has(x, z) && g.cover.at(x, z) == Cover::green) {
                world.set(x, g.y_on(x, z), z, world.id("iron_bars"));
            }
        }
    }
}

void set_up_playground(World& world, const Ground& g, const Frame& f) {
    const int cx = column(f.middle.x), cz = column(f.middle.z);
    constexpr int kRoom = 4;
    for (int oz = -kRoom; oz <= kRoom; ++oz) {
        for (int ox = -kRoom; ox <= kRoom; ++ox) {
            if (!g.cover.has(cx + ox, cz + oz) || g.cover.at(cx + ox, cz + oz) != Cover::green || g.top.at(cx + ox, cz + oz) != g.top.at(cx, cz)) {
                return;
            }
        }
    }
    const int y = g.y_on(cx, cz);
    const auto put = [&](int ox, int h, int oz, std::string_view block) { world.set(cx + ox, y + h, cz + oz, world.id(block)); };
    // A tower with a ladder and a slide.
    for (int h = 0; h < 3; ++h) {
        for (const auto& [ox, oz] : {std::pair{-3, -2}, {-1, -2}, {-3, 0}, {-1, 0}}) {
            put(ox, h, oz, "red_concrete");
        }
        put(-2, h, 0, "yellow_concrete");
        put(-2, h, 1, "ladder[facing=south,waterlogged=false]");
    }
    for (int oz = -2; oz <= 0; ++oz) {
        for (int ox = -3; ox <= -1; ++ox) {
            put(ox, 3, oz, "yellow_concrete");
        }
    }
    for (int k = 0; k < 4; ++k) {
        for (int h = 0; h < 3 - k; ++h) {
            put(k, h, -1, "light_blue_concrete");
        }
        put(k, 3 - k, -1, "light_blue_concrete_stairs[facing=west,half=bottom,shape=straight,waterlogged=false]");
    }
    // Two swings.
    for (int ox = 0; ox <= 4; ++ox) {
        for (int h = 0; h < 4 && (ox == 0 || ox == 4); ++h) {
            put(ox, h, 3, "oak_fence");
        }
        put(ox, 4, 3, "oak_planks");
    }
    for (const int ox : {1, 3}) {
        put(ox, 3, 3, "iron_chain[axis=y,waterlogged=false]");
        put(ox, 2, 3, "iron_chain[axis=y,waterlogged=false]");
        put(ox, 1, 3, "oak_slab[type=bottom,waterlogged=false]");
    }
}

}  // namespace real
