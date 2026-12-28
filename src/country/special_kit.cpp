#include "country/special_kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

namespace special {

// ---- Land ----

Slopes natural_slopes(const Plot& plot) {
    World& w = plot.world();
    if (plot.climate() == Climate::dry) {
        return {soil(plot), w.mix({{"terracotta", 3}, {"orange_terracotta", 2}, {"red_sandstone", 2}, {"brown_terracotta", 1}}), Mix(w.id("sandstone"))};
    }
    return {soil(plot), w.mix({{"stone", 5}, {"andesite", 3}, {"tuff", 1}, {"cobblestone", 1}}), Mix(w.id("dirt"))};
}

void shape(Plot& p, const std::function<double(double, double)>& height, const Slopes& slopes, int steep) {
    const int wide = p.width(), deep = p.depth();
    std::vector<int> h(static_cast<std::size_t>(wide * deep));
    const auto at = [&](int u, int v) -> int& { return h[static_cast<std::size_t>(std::clamp(v, 0, deep - 1) * wide + std::clamp(u, 0, wide - 1))]; };
    for (int v = 0; v < deep; ++v) {
        for (int u = 0; u < wide; ++u) {
            at(u, v) = std::max(0, static_cast<int>(std::lround(height(u + 0.5, v + 0.5))));
        }
    }
    for (int v = 0; v < deep; ++v) {
        for (int u = 0; u < wide; ++u) {
            const int top = at(u, v);
            if (top == p.top(u, v)) {
                continue;
            }
            const int lowest = std::min({at(u - 1, v), at(u + 1, v), at(u, v - 1), at(u, v + 1)});
            const bool bare = top - lowest >= steep;
            p.set_top(u, v, top, bare ? slopes.rock : slopes.surface, slopes.rock);
            if (!bare) {
                p.put(u, top - 1, v, slopes.below);
                p.put(u, top - 2, v, slopes.below);
            }
        }
    }
}

std::vector<P3> over_land(const Plot& p, const std::vector<P2>& line, double steepest) {
    std::vector<P3> out;
    for (const P2& at : line) {
        out.push_back({at.u, static_cast<double>(p.top(static_cast<int>(at.u), static_cast<int>(at.v))), at.v});
    }
    const std::vector<P3> raw = out;
    const int n = static_cast<int>(out.size());
    for (int i = 0; i < n; ++i) {
        double sum = 0;
        for (int k = -10; k <= 10; ++k) {
            sum += raw[static_cast<std::size_t>(std::clamp(i + k, 0, n - 1))].h;
        }
        out[static_cast<std::size_t>(i)].h = sum / 21;
    }
    if (n > 1) {
        out.front().h = raw.front().h;
        out.back().h = raw.back().h;
    }
    const auto limit = [&](int i, int from) {
        P3& a = out[static_cast<std::size_t>(i)];
        const P3& b = out[static_cast<std::size_t>(from)];
        const double most = steepest * std::hypot(a.u - b.u, a.v - b.v);
        a.h = std::clamp(a.h, b.h - most, b.h + most);
    };
    for (int i = 1; i < n; ++i) {
        limit(i, i - 1);
    }
    for (int i = n - 2; i >= 0; --i) {
        limit(i, i + 1);
    }
    return out;
}

void lay_path(Plot& p, const std::vector<P3>& line, double half_width, const Paving& paving, double bank) {
    const int reach = static_cast<int>(half_width) + 9;
    const int wide = p.width(), deep = p.depth();
    std::vector<double> nearest(static_cast<std::size_t>(wide * deep), 1e9), level(nearest.size(), 0);
    for (const P3& at : line) {
        for (int v = std::max(0, static_cast<int>(at.v) - reach); v <= std::min(deep - 1, static_cast<int>(at.v) + reach); ++v) {
            for (int u = std::max(0, static_cast<int>(at.u) - reach); u <= std::min(wide - 1, static_cast<int>(at.u) + reach); ++u) {
                const double away = std::hypot(u + 0.5 - at.u, v + 0.5 - at.v);
                const auto i = static_cast<std::size_t>(v * wide + u);
                if (away < nearest[i]) {
                    nearest[i] = away;
                    level[i] = at.h;
                }
            }
        }
    }
    const Slopes slopes = natural_slopes(p);
    for (int v = 0; v < deep; ++v) {
        for (int u = 0; u < wide; ++u) {
            const auto i = static_cast<std::size_t>(v * wide + u);
            const Cover now = p.cover(u, v);
            if (nearest[i] > reach || now == Cover::built || now == Cover::water) {
                continue;
            }
            const int old = p.top(u, v);
            const double off = nearest[i] - half_width;
            if (off > 0) {
                if (now == Cover::path) {
                    continue;
                }
                const int most = static_cast<int>(std::floor(level[i] + off * bank + 0.5)), least = static_cast<int>(std::ceil(level[i] - off * bank - 0.5));
                if (const int to = std::clamp(old, std::min(least, most), std::max(least, most)); to != old) {
                    p.set_top(u, v, to, std::abs(to - old) > 1 ? slopes.rock : slopes.surface, slopes.rock);
                }
                continue;
            }
            const int to = static_cast<int>(std::floor(level[i] + 0.01));
            p.put(u, old + 1, v, air);
            p.set_top(u, v, to, off > -1 ? paving.edge : paving.middle, slopes.below);
            for (int k = 1; k <= 3; ++k) {
                p.put(u, to + k, v, air);
            }
            if (!paving.slab.empty() && level[i] - to >= 0.5) {
                p.put(u, to + 1, v, paving.slab + "[type=bottom]");
            }
            p.mark(u, v, Cover::path);
        }
    }
}

// ---- Shapes ----

void disc(const Plot& p, double u, double v, double radius, int h, const Mix& mix) { ring(p, u, v, -1, radius, h, h, mix); }

void ring(const Plot& p, double cu, double cv, double inner, double outer, int h0, int h1, const Mix& mix) {
    for (int v = static_cast<int>(std::floor(cv - outer)); v <= cv + outer; ++v) {
        for (int u = static_cast<int>(std::floor(cu - outer)); u <= cu + outer; ++u) {
            const double d = std::hypot(u - cu, v - cv);
            if (d > inner && d <= outer) {
                for (int h = h0; h <= h1; ++h) {
                    p.put(u, h, v, mix);
                }
            }
        }
    }
}

void dome(const Plot& p, double cu, int h, double cv, double radius, double tall, double thick, const Mix& shell,
          const std::function<bool(double, double, double)>& skip) {
    const int r = static_cast<int>(radius) + 1;
    for (int k = 0; k <= tall + 1; ++k) {
        for (int v = static_cast<int>(cv) - r; v <= static_cast<int>(cv) + r + 1; ++v) {
            for (int u = static_cast<int>(cu) - r; u <= static_cast<int>(cu) + r + 1; ++u) {
                const double a = u - cu, b = v - cv, away = std::hypot(a, b, k * radius / tall);
                if (away <= radius && !(skip && skip(a, k, b))) {
                    const double in_u = std::hypot(std::abs(a) + thick, b, k * radius / tall), in_v = std::hypot(a, std::abs(b) + thick, k * radius / tall),
                                 in_h = std::hypot(a, b, (k + thick) * radius / tall);
                    if (std::max({in_u, in_v, in_h}) > radius) {
                        p.put(u, h + k, v, shell);
                    }
                }
            }
        }
    }
}

void steps_up(Plot& p, int u, int h, int v, Side up, int count, int width, std::string_view family, const Mix& below) {
    const std::string step = p.stairs(family, up);
    for (int i = 0; i < count; ++i) {
        for (int w = 0; w < width; ++w) {
            const int cu = u + du(up) * i + (dv(up) != 0 ? w : 0), cv = v + dv(up) * i + (du(up) != 0 ? w : 0);
            for (int k = std::min(p.top(cu, cv) + 1, h + 1); k <= h + i; ++k) {
                p.put(cu, k, cv, below);
            }
            p.put(cu, h + 1 + i, cv, step);
            for (int k = 2; k <= 4; ++k) {
                p.put(cu, h + i + k, cv, air);
            }
            p.mark(cu, cv, Cover::built);
        }
    }
}

void ladder(const Plot& p, int u, int v, int h0, int h1, Side wall) {
    for (int h = h0; h <= h1; ++h) {
        p.put(u, h, v, p.facing("ladder", across(wall)));
    }
}

double spiral(const Plot& p, double cu, double cv, double radius, int h0, int h1, double from, std::string_view slab, bool clockwise) {
    const std::string low = std::string(slab) + "[type=bottom]", high = std::string(slab) + "[type=top]";
    // One cell of the middle of the walkway per half step.
    const double per_half = 1.0 / std::max(1.5, radius - 0.5);
    double angle = from;
    const int halves = 2 * (h1 - h0);
    std::vector<std::array<int, 3>> cells;
    for (int i = 0; i < halves; ++i) {
        const int h = h0 + i / 2;
        for (double r = radius - 1.6; r <= radius; r += 0.4) {
            for (double t = 0; t < 1; t += 0.25) {
                const double a = angle + (clockwise ? t : -t) * per_half;
                cells.push_back({static_cast<int>(std::lround(cu + std::cos(a) * r)), i, static_cast<int>(std::lround(cv + std::sin(a) * r))});
            }
        }
        (void)h;
        angle += clockwise ? per_half : -per_half;
    }
    for (const auto& [u, i, v] : cells) {
        for (int k = 1; k <= 3; ++k) {
            p.put(u, h0 + i / 2 + k, v, air);
        }
    }
    for (const auto& [u, i, v] : cells) {
        p.put(u, h0 + i / 2, v, i % 2 == 0 ? low : high);
    }
    return angle;
}

double ring_stair(const Plot& p, const Rect2& in, int floor, int storey, double from, std::string_view slab) {
    std::vector<std::pair<int, int>> cells;
    for (int u = in.u0; u < in.u1; ++u) {
        cells.emplace_back(u, in.v0);
    }
    for (int v = in.v0; v < in.v1; ++v) {
        cells.emplace_back(in.u1, v);
    }
    for (int u = in.u1; u > in.u0; --u) {
        cells.emplace_back(u, in.v1);
    }
    for (int v = in.v1; v > in.v0; --v) {
        cells.emplace_back(in.u0, v);
    }
    const int n = static_cast<int>(cells.size()), start = static_cast<int>(from * n);
    for (int i = 0; i < 2 * storey; ++i) {
        const auto [u, v] = cells[static_cast<std::size_t>((start + i) % n)];
        const int h = floor + 1 + i / 2;
        for (int k = 1; k <= 3; ++k) {
            if (h + k <= floor + storey) {
                p.put(u, h + k, v, air);
            }
        }
        p.put(u, h, v, std::string(slab) + (i % 2 == 0 ? "[type=bottom]" : "[type=top]"));
    }
    return static_cast<double>(start + 2 * storey) / n;
}

void hang_lamp(const Plot& p, int u, int ceiling, int v, int drop, std::string_view lamp) {
    for (int k = 1; k < drop; ++k) {
        p.put(u, ceiling - k, v, "iron_chain[axis=y]");
    }
    p.put(u, ceiling - drop, v, lamp);
}

void rowing_boat(const Plot& p, int u, int h, int v, bool along_u, std::string_view wood) {
    const std::string name(wood);
    for (int i = -3; i <= 3; ++i) {
        for (int k = -1; k <= 1; ++k) {
            const int bu = u + (along_u ? i : k), bv = v + (along_u ? k : i);
            const Side in = k < 0 ? (along_u ? Side::back : Side::right) : (along_u ? Side::front : Side::left);
            const Side bow = i < 0 ? (along_u ? Side::right : Side::back) : (along_u ? Side::left : Side::front);
            if (std::abs(i) == 3) {
                if (k == 0) {
                    p.put(bu, h, bv, p.stairs(name, bow));
                }
            } else if (k != 0) {
                p.put(bu, h, bv, p.stairs(name, across(in)));
            } else {
                p.put(bu, h, bv, name + (i == -1 || i == 1 ? "_slab[type=top]" : "_slab[type=bottom]"));
            }
        }
    }
}

// ---- Rooms ----

namespace {

class Furnisher {
public:
    Furnisher(const Plot& plot, const Rect2& area, int h, int ceiling, std::string_view wood, Rng& rng)
        : p_(plot), a_(area), h_(h), ceiling_(ceiling), wood_(wood), rng_(rng) {}

    void run(Room kind) {
        lights(kind);
        switch (kind) {
            case Room::none: break;
            case Room::office:
                walls([&](Spot s) { s.i % 5 == 0 ? low_or(s, "bookshelf", 2) : s.i % 5 == 3 ? plant(s) : void(); });
                islands(4, 3, [&](int u, int v) { desk(u, v, "smooth_quartz_slab[type=top]"); });
                break;
            case Room::control:
                islands(4, 3, [&](int u, int v) { desk(u, v, "light_gray_concrete"); });
                break;
            case Room::lab:
                walls([&](Spot s) {
                    static constexpr std::array kThings{"brewing_stand[has_bottle_0=true,has_bottle_1=false,has_bottle_2=true]", "candle[candles=2,lit=true,waterlogged=false]",
                                                        "potted_fern", "amethyst_cluster[facing=up,waterlogged=false]", "lantern[hanging=false]"};
                    if (s.i % 7 == 6) {
                        low_or(s, "barrel[facing=up,open=false]", 1);
                        return;
                    }
                    put(s.u, 0, s.v, s.i % 4 == 2 ? "water_cauldron[level=3]" : "smooth_quartz");
                    if (s.i % 4 != 2 && s.i % 2 == 0) {
                        put(s.u, 1, s.v, kThings[hash_at(p_.seed(), s.u, h_, s.v) % kThings.size()]);
                    }
                });
                islands(4, 4, [&](int u, int v) {
                    put(u, 0, v, "smooth_quartz");
                    put(u + 1, 0, v, "smooth_quartz");
                    put(u, 1, v, "end_rod[facing=up]");
                });
                break;
            case Room::classroom:
            case Room::lecture: {
                board();
                seats(kind == Room::lecture);
                break;
            }
            case Room::library:
                walls([&](Spot s) { low_or(s, "bookshelf", 3); });
                if (a_.width() > 9 && a_.depth() > 9) {
                    // Free-standing cases with an aisle on every side.
                    for (int u = a_.u0 + 3; u <= a_.u1 - 3; u += 4) {
                        for (int v = a_.v0 + 2; v <= a_.v1 - 2; ++v) {
                            if ((v - a_.v0) % 7 != 6) {
                                for (int k = 0; k < 3; ++k) {
                                    put(u, k, v, "bookshelf");
                                }
                                put(u, 3, v, wood_ + "_slab[type=bottom]");
                            }
                        }
                    }
                } else {
                    islands(4, 3, [&](int u, int v) { table(u, v, "candle[candles=3,lit=true,waterlogged=false]"); });
                }
                break;
            case Room::bedroom: {
                static constexpr std::array kColours{"red", "blue", "green", "purple", "white", "cyan", "yellow"};
                const std::string_view colour = rng_.of(kColours);
                rug(colour);
                walls([&](Spot s) {
                    const Side out = across(s.wall);
                    if (s.i % 5 == 1 && beds_ < 2 && s.blind && free(s.u + du(out), s.v + dv(out)) && !keep_clear(s.u + du(out), s.v + dv(out))) {
                        p_.bed(s.u + du(out), h_, s.v + dv(out), s.wall, colour);
                        ++beds_;
                    } else if (s.i % 5 == 2 && beds_ > 0) {
                        put(s.u, 0, s.v, wood_ + "_planks");
                        put(s.u, 1, s.v, "lantern[hanging=false]");
                    } else if (s.i % 7 == 4) {
                        put(s.u, 0, s.v, facing("chest", out, "type=single,waterlogged=false"));
                    } else if (s.i % 7 == 6) {
                        low_or(s, wood_ == "spruce" ? "bookshelf" : "bookshelf", 2);
                    }
                });
                break;
            }
            case Room::dining:
                walls([&](Spot s) { s.i % 6 == 2 ? plant(s) : s.i % 6 == 5 ? low_or(s, "barrel[facing=up,open=false]", 1) : void(); });
                long_table();
                break;
            case Room::kitchen:
                walls([&](Spot s) {
                    const Side out = across(s.wall);
                    switch (s.i % 7) {
                        case 0: put(s.u, 0, s.v, facing("smoker", out, "lit=false")); break;
                        case 1: put(s.u, 0, s.v, facing("furnace", out, "lit=false")); break;
                        case 2: put(s.u, 0, s.v, "water_cauldron[level=3]"); break;
                        case 5: low_or(s, "barrel[facing=up,open=false]", 2); break;
                        default:
                            put(s.u, 0, s.v, "smooth_stone");
                            put(s.u, 1, s.v, s.i % 2 == 0 ? "potted_red_mushroom" : "stone_pressure_plate[powered=false]");
                    }
                });
                islands(5, 4, [&](int u, int v) {
                    put(u, 0, v, wood_ + "_planks");
                    put(u + 1, 0, v, wood_ + "_planks");
                    put(u, 1, v, "cake[bites=0]");
                });
                break;
            case Room::store:
                walls([&](Spot s) { s.i % 4 != 3 ? low_or(s, s.i % 3 == 0 ? "barrel[facing=up,open=false]" : s.i % 3 == 1 ? "stripped_spruce_wood[axis=y]" : "barrel[facing=up,open=false]", 1 + s.i % 3) : void(); });
                break;
            case Room::lounge:
                rug("light_gray");
                walls([&](Spot s) { s.i % 5 < 3 ? put(s.u, 0, s.v, p_.stairs(wood_, s.wall)) : plant(s); });
                islands(5, 4, [&](int u, int v) { table(u, v, "potted_azure_bluet"); });
                break;
            case Room::salon:
                rug(rng_.chance(0.5) ? "red" : "blue");
                walls([&](Spot s) {
                    switch (s.i % 8) {
                        case 1: case 2: put(s.u, 0, s.v, p_.stairs("quartz", s.wall)); break;
                        case 4: put(s.u, 0, s.v, "decorated_pot[cracked=false,facing=north,waterlogged=false]"); break;
                        case 6:
                            put(s.u, 0, s.v, "quartz_pillar[axis=y]");
                            put(s.u, 1, s.v, "candle[candles=4,lit=true,waterlogged=false]");
                            break;
                        default: break;
                    }
                });
                islands(6, 5, [&](int u, int v) { table(u, v, "potted_lily_of_the_valley"); });
                break;
            case Room::study:
                rug("green");
                walls([&](Spot s) { s.i % 9 == 4 ? put(s.u, 0, s.v, facing("lectern", across(s.wall), "has_book=false,powered=false")) : s.i % 3 != 2 ? low_or(s, "bookshelf", 3) : void(); });
                islands(5, 4, [&](int u, int v) { desk(u, v, wood_ + "_planks"); });
                break;
            case Room::music:
                rug("purple");
                walls([&](Spot s) { s.i % 6 == 1 ? put(s.u, 0, s.v, "note_block[instrument=harp,note=0,powered=false]") : s.i % 6 == 4 ? put(s.u, 0, s.v, p_.stairs(wood_, s.wall)) : void(); });
                islands(5, 4, [&](int u, int v) {
                    put(u, 0, v, "black_concrete");
                    put(u + 1, 0, v, "polished_blackstone_slab[type=top]");
                });
                break;
            case Room::workshop:
                walls([&](Spot s) {
                    static constexpr std::array kTools{"crafting_table", "smithing_table", "fletching_table", "cartography_table", "barrel[facing=up,open=false]", "stonecutter[facing=north]", "anvil[facing=north]"};
                    if (s.i % 3 != 2) {
                        put(s.u, 0, s.v, kTools[static_cast<std::size_t>(s.i) % kTools.size()]);
                    }
                });
                islands(4, 4, [&](int u, int v) { put(u, 0, v, wood_ + "_slab[type=top]"); });
                break;
            case Room::gallery:
                islands(5, 5, [&](int u, int v) {
                    static constexpr std::array kShown{"amethyst_cluster[facing=up,waterlogged=false]", "decorated_pot[cracked=false,facing=north,waterlogged=false]", "waxed_copper_golem_statue",
                                                       "dragon_egg", "lodestone", "skeleton_skull[rotation=4]", "conduit[waterlogged=false]", "gold_block", "sniffer_egg[hatch=0]"};
                    put(u, 0, v, "chiseled_quartz_block");
                    put(u, 1, v, kShown[hash_at(p_.seed(), u, h_, v) % kShown.size()]);
                });
                break;
            case Room::bath:
                walls([&](Spot s) { s.i % 3 == 0 ? put(s.u, 0, s.v, "water_cauldron[level=3]") : s.i % 3 == 1 ? put(s.u, 0, s.v, p_.stairs("quartz", s.wall)) : void(); });
                break;
        }
    }

private:
    struct Spot {
        int u, v;
        Side wall;  // where the wall is
        int i;      // counts along all walls
        bool blind; // no window behind
    };

    void put(int u, int k, int v, std::string_view what) const { p_.put(u, h_ + k, v, what); }
    std::string facing(std::string_view name, Side side, std::string_view rest) const { return p_.facing(name, side, rest); }
    bool free(int u, int v) const { return a_.contains(u, v) && p_.get(u, h_, v) == air && p_.get(u, h_ + 1, v) == air; }
    bool open(int u, int v) const {
        if (a_.contains(u, v)) {
            return false;
        }
        const BlockId there = p_.get(u, h_, v);
        return there == air || p_.world().state(there).contains("_door[");
    }
    // In front of a door, or right beside that place.
    bool keep_clear(int u, int v) const {
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                for (const Side side : all_sides) {
                    if (a_.contains(u + a, v + b) && open(u + a + du(side), v + b + dv(side))) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    template <typename Place>
    void walls(Place place) {
        if (std::min(a_.width(), a_.depth()) < 3) {
            return;
        }
        int i = rng_.pick(0, 6);
        const auto visit = [&](int u, int v, Side wall) {
            ++i;
            if (free(u, v) && !keep_clear(u, v)) {
                const BlockId behind = p_.get(u + du(wall), h_ + 1, v + dv(wall));
                place(Spot{u, v, wall, i, behind != air && !p_.world().state(behind).contains("glass")});
            }
        };
        for (int u = a_.u0 + 1; u < a_.u1; ++u) {
            visit(u, a_.v0, Side::front);
        }
        for (int v = a_.v0 + 1; v < a_.v1; ++v) {
            visit(a_.u1, v, Side::right);
        }
        for (int u = a_.u1 - 1; u > a_.u0; --u) {
            visit(u, a_.v1, Side::back);
        }
        for (int v = a_.v1 - 1; v > a_.v0; --v) {
            visit(a_.u0, v, Side::left);
        }
    }

    // Things standing free, two blocks from every wall. Each may use (u, v) and (u + 1, v), and (u, v + 1) for a chair.
    template <typename Place>
    void islands(int step_u, int step_v, Place place) {
        const int room_u = a_.width() - 4 - 2, room_v = a_.depth() - 4 - 2;
        if (room_u < 0 || room_v < -1) {
            return;
        }
        const int many_u = room_u / step_u, many_v = std::max(0, room_v) / step_v;
        const int off_u = (room_u - many_u * step_u) / 2, off_v = (std::max(0, room_v) - many_v * step_v) / 2;
        for (int b = 0; b <= many_v; ++b) {
            for (int a = 0; a <= many_u; ++a) {
                const int u = a_.u0 + 2 + off_u + a * step_u, v = a_.v0 + 2 + off_v + b * step_v;
                if (free(u, v) && free(u + 1, v)) {
                    place(u, v);
                }
            }
        }
    }

    void low_or(Spot s, std::string_view what, int tall) const {
        for (int k = 0; k < (s.blind ? std::min(tall, ceiling_ - h_ - 1) : 1); ++k) {
            put(s.u, k, s.v, what);
        }
    }
    void plant(Spot s) const {
        static constexpr std::array kPots{"potted_fern", "potted_azalea_bush", "potted_red_tulip", "potted_bamboo", "potted_oxeye_daisy"};
        put(s.u, 0, s.v, wood_ + "_planks");
        put(s.u, 1, s.v, kPots[hash_at(p_.seed(), s.u, h_, s.v) % kPots.size()]);
    }
    void desk(int u, int v, std::string_view top) const {
        put(u, 0, v, top);
        put(u + 1, 0, v, top);
        put(u, 1, v, facing("iron_trapdoor", Side::back, "half=bottom,open=true,powered=false,waterlogged=false"));  // a screen
        if (free(u, v - 1)) {
            put(u, 0, v - 1, p_.stairs(wood_, Side::front));
        }
    }
    void table(int u, int v, std::string_view on_top) const {
        put(u, 0, v, wood_ + "_slab[type=top]");
        put(u + 1, 0, v, wood_ + "_slab[type=top]");
        put(u, 1, v, on_top);
        for (const int side : {-1, 1}) {
            if (free(u, v + side)) {
                put(u, 0, v + side, p_.stairs(wood_, side < 0 ? Side::front : Side::back));
            }
        }
    }
    void rug(std::string_view colour) const {
        for (int v = a_.v0 + 1; v < a_.v1; ++v) {
            for (int u = a_.u0 + 1; u < a_.u1; ++u) {
                const bool rim = u == a_.u0 + 1 || u == a_.u1 - 1 || v == a_.v0 + 1 || v == a_.v1 - 1;
                if (p_.get(u, h_, v) == air && !open(u, v)) {
                    // The rug is woven into the floor, so furniture can stand on it.
                    p_.put(u, h_ - 1, v, rim ? "white_wool" : std::string(colour) + "_wool");
                }
            }
        }
    }
    void long_table() const {
        const bool along_u = a_.width() >= a_.depth();
        const int length = along_u ? a_.width() : a_.depth(), across_it = along_u ? a_.depth() : a_.width();
        for (int row = 3; row + 2 < across_it; row += 5) {
            for (int i = 2; i < length - 2; ++i) {
                const int u = along_u ? a_.u0 + i : a_.u0 + row, v = along_u ? a_.v0 + row : a_.v0 + i;
                if (i % 12 == 11 || !free(u, v)) {
                    continue;
                }
                put(u, 0, v, wood_ + "_slab[type=top]");
                if (i % 3 == 0) {
                    put(u, 1, v, i % 6 == 0 ? "candle[candles=3,lit=true,waterlogged=false]" : "potted_dandelion");
                }
                for (const int side : {-1, 1}) {
                    const int cu = along_u ? u : u + side, cv = along_u ? v + side : v;
                    if (free(cu, cv)) {
                        put(cu, 0, cv, p_.stairs(wood_, along_u ? (side < 0 ? Side::front : Side::back) : (side < 0 ? Side::left : Side::right)));
                    }
                }
            }
        }
    }
    void board() const {
        // Black writing board on the low-u wall, a lectern before it.
        for (int v = a_.v0 + 2; v <= a_.v1 - 2; ++v) {
            const BlockId behind = p_.get(a_.u0 - 1, h_ + 1, v);
            if (behind != air && !p_.world().state(behind).contains("glass") && !p_.world().state(behind).contains("door")) {
                p_.put(a_.u0 - 1, h_ + 1, v, "black_concrete");
                p_.put(a_.u0 - 1, h_ + 2, v, "black_concrete");
            }
        }
        if (free(a_.u0 + 1, a_.mid_v())) {
            put(a_.u0 + 1, 0, a_.mid_v(), facing("lectern", Side::right, "has_book=false,powered=false"));
        }
    }
    void seats(bool rising) const {
        for (int u = a_.u0 + 4; u <= a_.u1 - 1; u += 3) {
            const int up = rising ? std::min(3, (u - a_.u0 - 4) / 3) : 0;
            for (int v = a_.v0 + 1; v <= a_.v1 - 1; ++v) {
                if (std::abs(v - a_.mid_v()) < 1 || keep_clear(u, v) || !free(u, v)) {
                    continue;
                }
                (void)up;
                put(u, 0, v, wood_ + "_slab[type=top]");
                if (free(u + 1, v)) {
                    put(u + 1, 0, v, p_.stairs(wood_, Side::right));
                }
            }
        }
    }
    void lights(Room kind) const {
        const int span = 6;
        for (int v = a_.v0 + std::min(span, a_.depth()) / 2; v <= a_.v1; v += span) {
            for (int u = a_.u0 + std::min(span, a_.width()) / 2; u <= a_.u1; u += span) {
                if (p_.get(u, ceiling_, v) == air || p_.get(u, ceiling_ - 1, v) != air) {
                    continue;
                }
                const bool plain = kind == Room::lab || kind == Room::office || kind == Room::control || kind == Room::classroom || kind == Room::lecture || kind == Room::gallery;
                if (plain) {
                    p_.put(u, ceiling_, v, "sea_lantern");
                } else {
                    p_.put(u, ceiling_ - 1, v, "lantern[hanging=true]");
                }
            }
        }
    }

    const Plot& p_;
    Rect2 a_;
    int h_, ceiling_;
    std::string wood_;
    Rng& rng_;
    int beds_ = 0;
};

}  // namespace

void furnish(const Plot& plot, const Rect2& area, int h, int ceiling, Room kind, std::string_view wood, Rng& rng) {
    if (area.width() > 0 && area.depth() > 0) {
        Furnisher(plot, area, h, ceiling, wood, rng).run(kind);
    }
}

// ---- Buildings of several floors ----

namespace {

class Storeys {
public:
    Storeys(Plot& plot, const Building& building, const Skin& skin, Rng& rng)
        : p_(plot), b_(building), s_(skin), rng_(rng), r_(building.walls), along_u_(r_.width() >= r_.depth()), length_(along_u_ ? r_.width() : r_.depth()),
          deep_(along_u_ ? r_.depth() : r_.width()), roof_(b_.base + b_.floors * b_.storey) {}

    Built build() {
        p_.mark(Rect2{r_.u0 - 1, r_.v0 - 1, r_.u1 + 1, r_.v1 + 1}, Cover::built);
        shell();
        for (const Side side : all_sides) {
            facade(side);
        }
        plan();
        roof();
        // Furniture last, when every door is in place.
        Built built{roof_, {}, {}};
        for (const auto& [area, h, kind] : rooms_) {
            if (kind == Room::none) {
                built.free_rooms.push_back(area);
                built.free_heights.push_back(h);
            } else {
                furnish(p_, area, h, h + b_.storey - 1, kind, s_.wood, rng_);
            }
        }
        return built;
    }

private:
    struct RoomHere {
        Rect2 area;
        int h;
        Room kind;
    };

    int floor_at(int floor) const { return b_.base + floor * b_.storey; }
    // a runs along the building, b across it.
    template <typename What>
    void put(int a, int h, int b, const What& what) const {
        p_.put(along_u_ ? r_.u0 + a : r_.u0 + b, h, along_u_ ? r_.v0 + b : r_.v0 + a, what);
    }
    Rect2 rect(int a0, int b0, int a1, int b1) const {
        return along_u_ ? Rect2{r_.u0 + a0, r_.v0 + b0, r_.u0 + a1, r_.v0 + b1} : Rect2{r_.u0 + b0, r_.v0 + a0, r_.u0 + b1, r_.v0 + a1};
    }
    Side high_a() const { return along_u_ ? Side::right : Side::back; }
    Side high_b() const { return along_u_ ? Side::back : Side::right; }

    void shell() {
        p_.clear(r_.u0, b_.base + 1, r_.v0, r_.u1, roof_ + 1, r_.v1);
        for (int v = r_.v0; v <= r_.v1; ++v) {
            for (int u = r_.u0; u <= r_.u1; ++u) {
                for (int h = p_.top(u, v) + 1; h < b_.base; ++h) {
                    p_.put(u, h, v, s_.plinth);
                }
            }
        }
        for (int floor = 0; floor <= b_.floors; ++floor) {
            const int h = floor_at(floor);
            if (floor == b_.floors) {
                p_.fill(r_.u0, h, r_.v0, r_.u1, h, r_.v1, s_.roof_fill);
            } else {
                p_.fill(r_.u0, h, r_.v0, r_.u1, h, r_.v1, s_.floor);
            }
        }
        for (int h = b_.base; h <= roof_; ++h) {
            const Mix& wall = h <= b_.base + 1 ? s_.plinth : s_.wall;
            p_.fill(r_.u0, h, r_.v0, r_.u1, h, r_.v0, wall);
            p_.fill(r_.u0, h, r_.v1, r_.u1, h, r_.v1, wall);
            p_.fill(r_.u0, h, r_.v0, r_.u0, h, r_.v1, wall);
            p_.fill(r_.u1, h, r_.v0, r_.u1, h, r_.v1, wall);
        }
    }

    std::vector<int> posts(int length) const {
        const int bays = std::max(1, static_cast<int>(std::lround(static_cast<double>(length - 1) / b_.bay)));
        std::vector<int> out;
        for (int i = 0; i <= bays; ++i) {
            out.push_back(static_cast<int>(std::lround(static_cast<double>(i) * (length - 1) / bays)));
        }
        return out;
    }

    void facade(Side side) {
        const bool along = dv(side) != 0;
        const int length = along ? r_.width() : r_.depth();
        const auto put_at = [&](int i, int out, int h, const auto& what) {
            const int u = along ? r_.u0 + i : (side == Side::right ? r_.u1 : r_.u0) + du(side) * out;
            const int v = along ? (side == Side::back ? r_.v1 : r_.v0) + dv(side) * out : r_.v0 + i;
            p_.put(u, h, v, what);
        };
        const std::vector<int> post = posts(length);
        const auto door_at = [&](int i, int margin) {
            return std::ranges::any_of(b_.doors, [&](const Opening& o) { return o.side == side && i >= o.at - margin && i < o.at + o.wide + margin; });
        };
        const std::string top_slab = s_.trim + "_slab[type=top]", low_slab = s_.trim + "_slab[type=bottom]";
        for (const int i : post) {
            for (int h = b_.base; h < roof_; ++h) {
                put_at(i, 0, h, std::string_view(s_.post));
                if (!(door_at(i, 1) && h > b_.base && h < b_.base + b_.storey - 1)) {
                    put_at(i, 1, h, h <= b_.base + 1 ? s_.plinth : Mix(p_.id(s_.post)));
                }
            }
        }
        for (int floor = 0; floor < b_.floors; ++floor) {
            const int f = floor_at(floor);
            for (std::size_t k = 0; k + 1 < post.size(); ++k) {
                const int from = post[k] + 1, to = post[k + 1] - 1, space = to - from + 1;
                bool blocked = false;
                for (int i = from; i <= to; ++i) {
                    blocked |= floor == 0 && door_at(i, 0);
                }
                if (space < 1 || blocked) {
                    continue;
                }
                const int wide = b_.wide_windows ? space : space >= 5 ? space - 2 : space >= 3 ? space - (space % 2 == 1 ? 2 : 2) + (space == 4 ? 0 : 0) : space;
                const int glass = std::max(1, wide), left = from + (space - glass) / 2;
                for (int i = left; i < left + glass; ++i) {
                    for (int h = f + 2; h <= f + b_.storey - 2; ++h) {
                        put_at(i, 0, h, std::string_view(s_.glass));
                    }
                    put_at(i, 1, f + 1, top_slab);
                    put_at(i, 1, f + b_.storey - 1, p_.stairs(s_.trim, across(side), true));
                }
                if (!b_.wide_windows && glass < space) {
                    // Side frames of the window.
                    for (const int i : {left - 1, left + glass}) {
                        put_at(i, 1, f + b_.storey - 1, top_slab);
                    }
                }
            }
            // A band between the floors, and a deeper cornice at the top.
            for (int i = -1; i <= length; ++i) {
                if (floor + 1 < b_.floors) {
                    put_at(i, 1, f + b_.storey, top_slab);
                } else {
                    put_at(i, 1, roof_ - 1 + 1, p_.stairs(s_.trim, across(side), true));
                }
            }
        }
        for (const Opening& o : b_.doors) {
            if (o.side != side) {
                continue;
            }
            const int h = b_.base;
            const int tall = o.wide > 2 ? std::min(4, b_.storey - 1) : 2;
            for (int i = o.at; i < o.at + o.wide; ++i) {
                for (int k = 1; k <= tall; ++k) {
                    put_at(i, 0, h + k, air);
                    put_at(i, 1, h + k, air);
                }
                put_at(i, 0, h, std::string_view(s_.floor));
                put_at(i, 1, h, std::string_view(s_.floor));
                put_at(i, 1, h + 3, o.wide > 2 ? BlockId(air) : p_.id(low_slab));
                if (o.wide <= 2) {
                    const int u = along ? r_.u0 + i : side == Side::right ? r_.u1 : r_.u0;
                    const int v = along ? (side == Side::back ? r_.v1 : r_.v0) : r_.v0 + i;
                    const Side partner = i == o.at ? (along ? Side::right : Side::back) : (along ? Side::left : Side::front);
                    p_.door(u, h + 1, v, across(side), s_.wood, o.wide == 2 ? &partner : nullptr);
                    put_at(i, 0, h + 3, std::string_view(s_.glass));
                }
            }
            for (const int i : {o.at - 1, o.at + o.wide}) {
                for (int k = 1; k <= tall; ++k) {
                    put_at(i, 0, h + k, std::string_view(s_.post));
                }
                put_at(i, 1, h + 3, p_.facing("wall_torch", side));
                put_at(i, 1, h + 2, air);
                put_at(i, 1, h + 1, air);
            }
        }
    }

    void partition(int a0, int b0, int a1, int b1, int f) const {
        for (int h = f + 1; h < f + b_.storey; ++h) {
            for (int b = b0; b <= b1; ++b) {
                for (int a = a0; a <= a1; ++a) {
                    put(a, h, b, s_.wall);
                }
            }
        }
    }
    void doorway(int a, int b, int f, bool through_a, bool leaf) const {
        // `through_a`: people walk along the building through it.
        for (int k = 1; k <= 2; ++k) {
            put(a, f + k, b, air);
        }
        if (leaf) {
            const int u = along_u_ ? r_.u0 + a : r_.u0 + b, v = along_u_ ? r_.v0 + b : r_.v0 + a;
            p_.door(u, f + 1, v, through_a ? high_a() : high_b(), s_.wood);
        }
    }

    void plan() {
        const std::vector<int> post = posts(length_);
        const int bays = static_cast<int>(post.size()) - 1;
        const bool stairs = b_.floors > 1;
        // The stair hall takes as many bays as its flights need.
        int slot = 0, slot_bays = 0;
        if (stairs) {
            for (slot_bays = 1; slot_bays < bays && post[static_cast<std::size_t>(slot_bays)] - 1 < b_.storey + 2; ++slot_bays) {
            }
            slot = b_.stair_slot >= 0 ? std::min(b_.stair_slot, bays - slot_bays) : (bays - slot_bays) / 2;
        }
        const auto at = [&](int i) { return post[static_cast<std::size_t>(i)]; };
        // Room walls stand on posts, two bays apart where that leaves a sensible room.
        std::vector<std::pair<int, int>> spans;  // in bays; the stair hall has its own
        const auto divide = [&](int from, int to) {
            while (from < to) {
                int next = from + 1;
                while (next < to && at(next) - at(from) < 7) {
                    ++next;
                }
                if (next < to && at(to) - at(next) < 6) {
                    next = to;
                }
                spans.emplace_back(from, next);
                from = next;
            }
        };
        divide(0, slot);
        if (stairs) {
            spans.emplace_back(slot, slot + slot_bays);
        }
        divide(slot + slot_bays, bays);

        constexpr int kHallway = 3;
        const int side_room = (deep_ - 2 - kHallway - 2) / 2;
        const bool hallway = b_.corridor && side_room >= 4;
        const int c0 = 1 + side_room + 1, c1 = c0 + (deep_ - 2 - 2 * side_room - 2) - 1;  // the hallway's own cells
        for (int floor = 0; floor < b_.floors; ++floor) {
            const int f = floor_at(floor);
            int index = 0;
            if (hallway) {
                partition(1, c0 - 1, length_ - 2, c0 - 1, f);
                partition(1, c1 + 1, length_ - 2, c1 + 1, f);
                for (int a = 4; a < length_ - 2; a += 7) {
                    put(a, f + b_.storey - 1, (c0 + c1) / 2, "lantern[hanging=true]");
                }
            }
            for (std::size_t i = 0; i < spans.size(); ++i) {
                const auto [from, to] = spans[i];
                const bool hall = stairs && from == slot && to == slot + slot_bays;
                const int a0 = at(from) + 1, a1 = at(to) - 1;
                if (i + 1 < spans.size()) {
                    const int wall = at(to);
                    if (hallway) {
                        partition(wall, 1, wall, c0 - 2, f);
                        partition(wall, c1 + 2, wall, deep_ - 2, f);
                    } else {
                        partition(wall, 1, wall, deep_ - 2, f);
                        doorway(wall, 2, f, true, false);
                        doorway(wall, 3, f, true, false);
                    }
                }
                if (hallway) {
                    const int middle = (a0 + a1) / 2;
                    for (const bool high : {false, true}) {
                        const Rect2 area = high ? rect(a0, c1 + 2, a1, deep_ - 2) : rect(a0, 1, a1, c0 - 2);
                        if (hall && high) {
                            for (int a = a0; a <= a1; ++a) {
                                for (int h = f + 1; h < f + b_.storey - 1; ++h) {
                                    put(a, h, c1 + 1, air);
                                }
                            }
                            continue;
                        }
                        const bool entrance = floor == 0 && opens_into(area);
                        if (entrance) {
                            for (int a = middle - 1; a <= middle + 1; ++a) {
                                for (int k = 1; k <= 3; ++k) {
                                    put(a, f + k, high ? c1 + 1 : c0 - 1, air);
                                }
                            }
                        } else {
                            doorway(middle, high ? c1 + 1 : c0 - 1, f, false, true);
                        }
                        rooms_.push_back({area, f + 1, entrance ? Room::lounge : b_.rooms ? b_.rooms(floor, index) : Room::office});
                        ++index;
                    }
                } else if (!hall) {
                    rooms_.push_back({rect(a0, 1, a1, deep_ - 2), f + 1, b_.rooms ? b_.rooms(floor, index) : Room::office});
                    ++index;
                }
            }
        }
        if (stairs) {
            const int a0 = at(slot) + 1;
            for (int floor = 0; floor + 1 < b_.floors; ++floor) {
                flight(a0, floor);
            }
            for (int floor = 0; floor < b_.floors; ++floor) {
                put(a0, floor_at(floor) + b_.storey - 1, deep_ - 6 > 0 ? deep_ - 6 : 1, "lantern[hanging=true]");
            }
        }
    }

    bool opens_into(const Rect2& area) const {
        for (const Opening& o : b_.doors) {
            const bool along = dv(o.side) != 0;
            const int u = along ? r_.u0 + o.at : o.side == Side::right ? r_.u1 - 1 : r_.u0 + 1;
            const int v = along ? (o.side == Side::back ? r_.v1 - 1 : r_.v0 + 1) : r_.v0 + o.at;
            if (area.contains(u, v)) {
                return true;
            }
        }
        return false;
    }

    // Two lanes by the far wall take turns: up one way, and back the other way on the next floor.
    void flight(int a0, int floor) const {
        const int f = floor_at(floor), rise = b_.storey, lane = floor % 2;
        const bool forward = lane == 0;
        const int b0 = lane == 0 ? deep_ - 5 : deep_ - 3;
        for (int i = 1; i <= rise; ++i) {
            const int a = forward ? a0 + i : a0 + rise + 1 - i;
            for (int b = b0; b <= b0 + 1; ++b) {
                put(a, f + rise, b, air);
            }
            if (lane == 0) {
                put(a, f + rise + 1, b0 - 1, s_.wood + "_fence");
            }
        }
        for (int i = 1; i <= rise; ++i) {
            const int a = forward ? a0 + i : a0 + rise + 1 - i;
            for (int b = b0; b <= b0 + 1; ++b) {
                for (int k = 1; k < i; ++k) {
                    put(a, f + k, b, s_.plinth);
                }
                put(a, f + i, b, p_.stairs(s_.trim, forward ? high_a() : across(high_a())));
            }
        }
    }

    void roof() {
        const std::string low = s_.trim + "_slab[type=bottom]";
        const Rect2 e{r_.u0 - 1, r_.v0 - 1, r_.u1 + 1, r_.v1 + 1};
        if (b_.top == Top::flat) {
            // A low wall with raised corners and posts.
            for (int v = r_.v0; v <= r_.v1; ++v) {
                for (int u = r_.u0; u <= r_.u1; ++u) {
                    const bool rim_u = u == r_.u0 || u == r_.u1, rim_v = v == r_.v0 || v == r_.v1;
                    if (rim_u || rim_v) {
                        const int i = rim_v ? u - r_.u0 : v - r_.v0;
                        p_.put(u, roof_ + 1, v, s_.wall);
                        p_.put(u, roof_ + 2, v, low);
                        if (i % (2 * b_.bay) == 0 || (rim_u && rim_v)) {
                            p_.put(u, roof_ + 2, v, std::string_view(s_.post));
                            p_.put(u, roof_ + 3, v, low);
                        }
                    }
                }
            }
        } else if (b_.top == Top::hip || b_.top == Top::mansard) {
            const int courses = b_.top == Top::mansard ? 3 : 1000;
            const int rise = b_.top == Top::mansard ? 2 : 1;
            for (int v = e.v0; v <= e.v1; ++v) {
                for (int u = e.u0; u <= e.u1; ++u) {
                    const int in_u = std::min(u - e.u0, e.u1 - u), in_v = std::min(v - e.v0, e.v1 - v), t = std::min(in_u, in_v);
                    const Side up = in_v <= in_u ? (v - e.v0 <= e.v1 - v ? Side::back : Side::front) : (u - e.u0 <= e.u1 - u ? Side::right : Side::left);
                    if (t < courses) {
                        const int h = roof_ + 1 + t * rise;
                        const bool ridge = in_v <= in_u ? v - e.v0 == e.v1 - v : u - e.u0 == e.u1 - u;
                        if (rise == 2) {
                            p_.put(u, h, v, s_.roof_fill);
                            p_.put(u, h + 1, v, p_.stairs(s_.roof, up));
                        } else {
                            p_.put(u, h, v, ridge ? s_.roof + "_slab[type=bottom]" : p_.stairs(s_.roof, up));
                        }
                    } else {
                        // Above the steep part it rises gently, by half a block at a time.
                        const int more = t - courses, h = roof_ + 1 + courses * rise + more / 2;
                        p_.put(u, h, v, (more == 0 ? s_.trim : s_.roof) + (more % 2 == 0 ? "_slab[type=bottom]" : "_slab[type=top]"));
                    }
                }
            }
            if (b_.top == Top::mansard) {
                dormers();
            }
        }
    }

    void dormers() {
        for (const Side side : all_sides) {
            const bool along = dv(side) != 0;
            const int length = along ? r_.width() : r_.depth();
            const std::vector<int> post = posts(length);
            for (std::size_t k = 0; k + 1 < post.size(); ++k) {
                const int i = (post[k] + post[k + 1]) / 2;
                if (i < 3 || i > length - 4 || k % 2 == 1) {
                    continue;
                }
                const auto put_at = [&](int j, int in, int h, const auto& what) {
                    const int u = along ? r_.u0 + j : (side == Side::right ? r_.u1 : r_.u0) - du(side) * in;
                    const int v = along ? (side == Side::back ? r_.v1 : r_.v0) - dv(side) * in : r_.v0 + j;
                    p_.put(u, roof_ + h, v, what);
                };
                for (int in = 0; in <= 1; ++in) {
                    for (const int j : {-1, 1}) {
                        put_at(i + j, in, 2, s_.wall);
                        put_at(i + j, in, 3, s_.wall);
                        put_at(i + j, in, 4, p_.stairs(s_.trim, along == (j < 0) ? (along ? Side::right : Side::front) : (along ? Side::left : Side::back)));
                    }
                    put_at(i, in, 4, s_.wall);
                    put_at(i, in, 5, s_.trim + "_slab[type=bottom]");
                }
                put_at(i, 0, 2, std::string_view(s_.glass));
                put_at(i, 0, 3, std::string_view(s_.glass));
                put_at(i, -1, 2, s_.trim + "_slab[type=bottom]");
            }
        }
    }

    Plot& p_;
    const Building& b_;
    const Skin& s_;
    Rng& rng_;
    Rect2 r_;
    bool along_u_;
    int length_, deep_, roof_;
    std::vector<RoomHere> rooms_;
};

}  // namespace

Built build_storeys(Plot& plot, const Building& building, const Skin& skin, Rng& rng) { return Storeys(plot, building, skin, rng).build(); }

}  // namespace special
