#include "country/industry_kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>

#include "detail/nature.hpp"

namespace industry {

namespace {

constexpr int kGateInset = 11;  // the drive stays this far from a site's corners, clear of the bend in its ring road

constexpr std::string_view kRail = "iron_bars";

int sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

bool is_solid(const World& world, BlockId block) {
    const std::string& state = world.state(block);
    return block != air && !state.ends_with("_grass") && !state.contains("fern") && !state.contains("bars") && !state.contains("fence");
}

}  // namespace

SiteGate gate_of(const Site& site) {
    SiteGate gate{};
    gate.out = site.front;
    const bool on_z = dx(site.front) == 0;  // the front runs along x
    const int along = static_cast<int>(std::floor(on_z ? site.road_x : site.road_z));
    if (on_z) {
        gate.x = std::clamp(along, site.x0 + kGateInset, site.x1 - kGateInset);
        gate.z = site.front == Dir::north ? site.z0 : site.z1;
    } else {
        gate.z = std::clamp(along, site.z0 + kGateInset, site.z1 - kGateInset);
        gate.x = site.front == Dir::west ? site.x0 : site.x1;
    }
    return gate;
}

std::string_view paint(Rng& rng) {
    static constexpr std::array kColours{"red", "blue", "white", "orange", "green", "light_gray", "cyan", "yellow", "brown", "light_blue"};
    return rng.of(kColours);
}

Works::Works(const Frame& frame, int length, int depth, std::uint64_t seed) : rng(seed), f_(frame), length_(length), depth_(depth) {
    World& w = f_.world();
    concrete = w.mix({{"light_gray_concrete", 5}, {"smooth_stone", 3}, {"andesite", 1}});
    asphalt = w.mix({{"gray_concrete", 7}, {"cyan_terracotta", 1}, {"light_gray_concrete", 0.4}});
    gravel = w.mix({{"gravel", 6}, {"andesite", 2}, {"coarse_dirt", 1}});
    steel = w.mix({{"light_gray_concrete", 1}});
    rust = w.mix({{"brown_terracotta", 3}, {"orange_terracotta", 2}, {"waxed_exposed_copper", 1}});
    brick = w.mix({{"bricks", 7}, {"granite", 1}, {"terracotta", 1}});
}

SiteGate corner_of(const Site& site, bool turned) {
    const bool wide = site.width() >= site.depth();
    const Dir front = wide ? (turned ? Dir::north : Dir::south) : (turned ? Dir::west : Dir::east);
    return {front == Dir::south || front == Dir::west ? site.x0 : site.x1, front == Dir::south || front == Dir::east ? site.z1 : site.z0, front};
}

Works Works::on(World& world, const Site& site, bool turned) {
    const SiteGate corner = corner_of(site, turned);
    return Works(Frame(world, corner.x, site.ground, corner.z, corner.out), std::max(site.width(), site.depth()), std::min(site.width(), site.depth()), site.seed);
}

Works Works::part(int u, int v, Side front, int length, int depth, std::uint64_t salt) const {
    return Works(Frame(world(), f_.x(u, v), f_.y(), f_.z(u, v), f_.dir(front)), length, depth, hash_at(salt, f_.x(u, v), f_.y(), f_.z(u, v)));
}

std::pair<int, int> Works::local(int x, int z) const {
    const int ox = x - f_.x(0, 0), oz = z - f_.z(0, 0);
    const Dir right = f_.dir(Side::right), back = f_.dir(Side::back);
    return {ox * dx(right) + oz * dz(right), ox * dx(back) + oz * dz(back)};
}

std::string Works::stair(std::string_view family, Side up, bool top) const {
    // Smooth stone comes without stairs; andesite is the closest that has them.
    return f_.facing(std::string(family == "smooth_stone" ? "polished_andesite" : family) + "_stairs", up, top ? "half=top" : "half=bottom");
}

void Works::box(int u0, int y0, int v0, int u1, int y1, int v1, const Mix& mix) const {
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y) {
        for (int v = std::min(v0, v1); v <= std::max(v0, v1); ++v) {
            for (int u = std::min(u0, u1); u <= std::max(u0, u1); ++u) {
                f_.put(u, y, v, mix);
            }
        }
    }
}

void Works::box(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view state) const {
    box(u0, y0, v0, u1, y1, v1, Mix(world().id(state)));
}

void Works::clear(int u0, int y0, int v0, int u1, int y1, int v1) const { box(u0, y0, v0, u1, y1, v1, Mix(air)); }

void Works::walls(int u0, int y0, int v0, int u1, int y1, int v1, const Mix& mix) const {
    box(u0, y0, v0, u1, y1, v0, mix);
    box(u0, y0, v1, u1, y1, v1, mix);
    box(u0, y0, v0, u0, y1, v1, mix);
    box(u1, y0, v0, u1, y1, v1, mix);
}

void Works::walls(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view state) const {
    walls(u0, y0, v0, u1, y1, v1, Mix(world().id(state)));
}

void Works::disc(double u, double v, double radius, int y, const Mix& mix) const {
    const int r = static_cast<int>(radius) + 1;
    for (int b = static_cast<int>(v) - r; b <= static_cast<int>(v) + r; ++b) {
        for (int a = static_cast<int>(u) - r; a <= static_cast<int>(u) + r; ++a) {
            if (std::hypot(a - u, b - v) <= radius) {
                f_.put(a, y, b, mix);
            }
        }
    }
}

void Works::ring(double u, double v, double radius, int y0, int y1, const Mix& mix) const {
    const int r = static_cast<int>(radius) + 1;
    const auto within = [&](int a, int b) { return std::hypot(a - u, b - v) <= radius; };
    for (int b = static_cast<int>(v) - r; b <= static_cast<int>(v) + r; ++b) {
        for (int a = static_cast<int>(u) - r; a <= static_cast<int>(u) + r; ++a) {
            // On the edge if any straight neighbour lies outside; that leaves no gaps a player could slip through.
            if (within(a, b) && !(within(a - 1, b) && within(a + 1, b) && within(a, b - 1) && within(a, b + 1))) {
                for (int y = y0; y <= y1; ++y) {
                    f_.put(a, y, b, mix);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------- buildings

void Works::hall(const Hall& h, const HallLook& look) {
    const std::string coping = look.slab + "_slab[type=bottom]", sill = look.slab + "_slab[type=top]";
    box(h.u0, 0, h.v0, h.u1, 0, h.v1, look.floor);
    clear(h.u0, 1, h.v0, h.u1, h.height + 1, h.v1);
    const auto wall_block = [&](int along_wall, int y) -> std::pair<const Mix*, bool> {
        const int in_bay = along_wall % look.bay;
        const bool pane = in_bay != 0 && in_bay != 1 && in_bay != look.bay - 1;
        if (y <= 2) {
            return {&look.base, false};
        }
        if (y >= h.height - 1) {
            return {&look.stripe, false};
        }
        const bool low_row = y >= 4 && y <= 5, high_row = h.height >= 11 && y >= h.height - 5 && y <= h.height - 3;
        return {&look.wall, pane && (low_row || high_row)};
    };
    const auto wall = [&](Side side, int count) {
        const auto at = [&](int i, int out) {
            switch (side) {
                case Side::front: return std::pair{h.u0 + i, h.v0 - out};
                case Side::back: return std::pair{h.u0 + i, h.v1 + out};
                case Side::left: return std::pair{h.u0 - out, h.v0 + i};
                case Side::right: return std::pair{h.u1 + out, h.v0 + i};
            }
            return std::pair{0, 0};
        };
        for (int i = 0; i <= count; ++i) {
            const auto [u, v] = at(i, 0);
            const auto [pu, pv] = at(i, 1);
            const bool pier = i % look.bay == 0 || i == count;
            for (int y = 1; y <= h.height; ++y) {
                const auto [mix, window] = wall_block(i < count - 1 ? i : 0, y);
                if (window) {
                    set(u, y, v, look.window);
                    if (wall_block(i, y - 1).second == false) {
                        set(pu, y - 1, pv, sill);
                    }
                } else {
                    set(u, y, v, *mix);
                }
                if (pier) {
                    set(pu, y, pv, look.pier);
                }
            }
            // Tall walls get a ledge now and then.
            for (int y = 10; y < h.height - 6; y += 9) {
                if (!pier) {
                    set(pu, y, pv, coping);
                }
            }
            // A plinth and a cornice give every wall a foot and a head.
            if (!pier) {
                set(pu, 1, pv, stair(look.slab, across(side)));
                set(pu, h.height, pv, stair(look.slab, across(side), true));
            } else {
                set(pu, h.height + 1, pv, coping);
            }
        }
    };
    wall(Side::front, h.u1 - h.u0);
    wall(Side::back, h.u1 - h.u0);
    wall(Side::left, h.v1 - h.v0);
    wall(Side::right, h.v1 - h.v0);

    const int top = h.height + 1;
    switch (h.roofing) {
        case Roofing::flat: {
            box(h.u0, top, h.v0, h.u1, top, h.v1, look.roof);
            walls(h.u0, top + 1, h.v0, h.u1, top + 1, h.v1, look.stripe);
            // Rooflights.
            for (int u = h.u0 + 6; u + 3 < h.u1 - 3; u += 10) {
                for (int v = h.v0 + 5; v + 2 < h.v1 - 3; v += 9) {
                    box(u, top, v, u + 3, top, v + 2, "light_blue_stained_glass");
                    walls(u - 1, top + 1, v - 1, u + 4, top + 1, v + 3, look.slab + "_slab[type=bottom]");
                }
            }
            break;
        }
        case Roofing::gable:
        case Roofing::barrel: {
            // The ridge runs along the longer side; rows of half blocks give a shallow pitch.
            const bool in_u = h.u1 - h.u0 >= h.v1 - h.v0;
            const int span = in_u ? h.v1 - h.v0 : h.u1 - h.u0, run = in_u ? h.u1 - h.u0 : h.v1 - h.v0;
            const auto rise = [&](int off) {
                const int in = std::min(off, span - off);
                if (h.roofing == Roofing::gable) {
                    return std::max(0, in + 1);
                }
                const double half = span / 2.0, t = (off - half) / (half + 1);
                return static_cast<int>(half * 0.75 * std::sqrt(std::max(0.0, 1 - t * t)));
            };
            for (int off = -1; off <= span + 1; ++off) {
                const int halves = rise(std::clamp(off, 0, span)) + (off < 0 || off > span ? -1 : 0);
                const int y = top + std::max(0, halves) / 2;
                const bool upper = std::max(0, halves) % 2 == 1;
                for (int i = -1; i <= run + 1; ++i) {
                    const int u = in_u ? h.u0 + i : h.u0 + off, v = in_u ? h.v0 + off : h.v0 + i;
                    const bool light = i % 12 >= 5 && i % 12 <= 6 && off > 2 && off < span - 2;
                    if (light) {
                        set(u, y, v, "light_blue_stained_glass");
                    } else {
                        set(u, y, v, std::format("{}_slab[type={}]", look.roof, upper ? "double" : "bottom"));
                        if (!upper && i > 0 && i < run && off > 0 && off < span) {
                            set(u, y - 1, v, std::format("{}_slab[type=top]", look.roof));
                        }
                    }
                    if ((i == 0 || i == run) && off >= 0 && off <= span) {
                        for (int k = top; k < y; ++k) {
                            set(u, k, v, look.wall);
                        }
                    }
                }
            }
            break;
        }
        case Roofing::saw_tooth: {
            // Each tooth is a glazed upright facing u = 0 and a slope down behind it.
            constexpr int kTooth = 10, kRise = 6;
            for (int u = h.u0; u <= h.u1; ++u) {
                const int in = (u - h.u0) % kTooth, tooth = u - in;
                const int whole = std::min(kTooth, h.u1 - tooth + 1);
                const int halves = whole < 5 ? 0 : (whole - 1 - in) * 2 * kRise / kTooth;
                const int y = top + halves / 2;
                for (int v = h.v0; v <= h.v1; ++v) {
                    const bool gable = v == h.v0 || v == h.v1;
                    if (in == 0 && halves > 0) {
                        for (int k = top; k < y; ++k) {
                            set(u, k, v, gable || (v - h.v0) % 6 == 0 ? Mix(world().id(look.pier)) : k == top ? look.stripe : Mix(world().id("light_blue_stained_glass")));
                        }
                    } else if (gable) {
                        for (int k = top; k < y; ++k) {
                            set(u, k, v, look.wall);
                        }
                    }
                    set(u, y, v, std::format("{}_slab[type={}]", look.roof, halves % 2 == 1 ? "double" : "bottom"));
                    if (halves % 2 == 0 && !gable && in != 0) {
                        set(u, y - (halves > 0 ? 1 : 0), v, halves > 0 ? std::format("{}_slab[type=top]", look.roof) : std::format("{}_slab[type=double]", look.roof));
                    }
                }
                for (const int v : {h.v0 - 1, h.v1 + 1}) {
                    set(u, y, v, std::format("{}_slab[type=bottom]", look.slab));
                }
            }
            break;
        }
    }
}

void Works::lights_under(const Hall& h, int every) const {
    for (int u = h.u0 + every / 2 + 1; u < h.u1 - 1; u += every) {
        for (int v = h.v0 + every / 2 + 1; v < h.v1 - 1; v += every) {
            // Hangs from the roof on a chain.
            int top = h.height;
            while (top < h.height + 16 && get(u, top, v) == air) {
                ++top;
            }
            for (int y = h.height - 1; y < top; ++y) {
                set(u, y, v, "iron_chain[axis=y]");
            }
            set(u, h.height - 2, v, "lantern[hanging=true]");
        }
    }
}

void Works::gateway(const Hall& h, Side side, int at, int width, int height, bool shut) const {
    const auto cell = [&](int i, int out) {
        switch (side) {
            case Side::front: return std::pair{i, h.v0 - out};
            case Side::back: return std::pair{i, h.v1 + out};
            case Side::left: return std::pair{h.u0 - out, i};
            case Side::right: return std::pair{h.u1 + out, i};
        }
        return std::pair{0, 0};
    };
    for (int i = at - 1; i <= at + width; ++i) {
        const bool post = i == at - 1 || i == at + width;
        for (int y = 1; y <= height + 1; ++y) {
            const auto [u, v] = cell(i, 0);
            const auto [pu, pv] = cell(i, 1);
            if (post || y == height + 1) {
                set(u, y, v, "smooth_stone");
                set(pu, y, pv, (i + y) % 2 == 0 ? "yellow_concrete" : "black_concrete");
            } else {
                clear(u, y, v, pu, y, pv);
                if (shut || y == height) {
                    set(u, y, v, y % 2 == 0 ? "light_gray_concrete" : "white_concrete");  // a roller shutter, or the end of a raised one
                }
            }
        }
    }
    for (int i = at - 1; i <= at + width; ++i) {
        const auto [u, v] = cell(i, 2);
        if (get(u, height + 2, v) == air) {
            set(u, height + 2, v, "smooth_stone_slab[type=bottom]");
            const auto [pu, pv] = cell(i, 1);
            set(pu, height + 2, pv, "smooth_stone_slab[type=bottom]");
        }
    }
}

void Works::door(const Hall& h, Side side, int at, std::string_view wood) const {
    const int u = side == Side::left ? h.u0 : side == Side::right ? h.u1 : at;
    const int v = side == Side::front ? h.v0 : side == Side::back ? h.v1 : at;
    const Side back = across(side);
    for (const int out : {1, 2}) {
        const int pu = u + du(side) * out, pv = v + dv(side) * out;
        clear(pu, 1, pv, pu, 3, pv);
        set(pu, 0, pv, "smooth_stone");
        set(pu, 4, pv, "smooth_stone_slab[type=bottom]");
    }
    for (const int half : {0, 1}) {
        set(u, 1 + half, v, facing(std::string(wood) + "_door", back, std::format("half={},hinge=left,open=false,powered=false", half == 0 ? "lower" : "upper")));
    }
    set(u, 3, v, "smooth_stone");
    clear(u + du(back), 1, v + dv(back), u + du(back), 2, v + dv(back));
}

void Works::steps(int u, int v, int y, Side up, int count, int width, std::string_view family, bool rails) const {
    const Side side = up == Side::back || up == Side::front ? Side::right : Side::back;
    for (int i = 0; i < count; ++i) {
        for (int k = 0; k < width; ++k) {
            const int a = u + du(up) * i + du(side) * k, b = v + dv(up) * i + dv(side) * k;
            clear(a, y + i + 1, b, a, y + i + 5, b);
            set(a, y + i + 1, b, stair(family, up));
            if (i > 0) {
                set(a, y + i, b, stair(family, across(up), true));
            }
        }
        if (rails && i > 0) {
            for (const int k : {-1, width}) {
                const int a = u + du(up) * i + du(side) * k, b = v + dv(up) * i + dv(side) * k;
                for (const int h : {1, 2}) {
                    if (get(a, y + i + h, b) == air) {
                        set(a, y + i + h, b, kRail);
                    }
                }
            }
        }
    }
}

void Works::platform(int u0, int v0, int u1, int v1, int y, std::string_view slab, bool posts) const {
    box(u0, y, v0, u1, y, v1, std::string(slab) + "_slab[type=top]");
    for (int u = u0; u <= u1; ++u) {
        for (int v = v0; v <= v1; ++v) {
            const bool edge = u == u0 || u == u1 || v == v0 || v == v1;
            if (edge && get(u, y + 1, v) == air) {
                set(u, y + 1, v, kRail);
            }
        }
    }
    if (!posts) {
        return;
    }
    for (int u = u0; u <= u1; u += std::max(1, std::min(6, u1 - u0))) {
        for (const int v : {v0, v1}) {
            for (int k = y - 1; k > 0 && get(u, k, v) == air; --k) {
                set(u, k, v, "andesite_wall");
            }
        }
    }
}

void Works::ladder(int u, int v, int y0, int y1, Side back) const {
    for (int y = y0; y <= y1; ++y) {
        set(u, y, v, facing("ladder", across(back)));
    }
}

void Works::desk(int u, int v, Side front) const {
    const Side right = static_cast<Side>((static_cast<int>(front) + 1) & 3);
    for (int i = -1; i <= 1; ++i) {
        set(u + du(right) * i, 1, v + dv(right) * i, stair("smooth_quartz", front, true));
    }
    set(u, 2, v, facing("black_glazed_terracotta", across(front)));
    set(u + du(right), 2, v + dv(right), "potted_fern");
    set(u + du(across(front)), 1, v + dv(across(front)), facing("dark_oak_stairs", across(front), "half=bottom"));
}

void Works::shelves(int u0, int v0, int u1, int v1, int levels) {
    static constexpr std::array kGoods{"barrel[facing=up,open=false]", "barrel[facing=up,open=false]", "hay_block[axis=y]", "white_wool", "brown_wool",
                                       "spruce_planks", "light_gray_shulker_box[facing=up]", "note_block[instrument=harp,note=0,powered=false]",
                                       "crafting_table", "yellow_concrete", "blue_concrete", "white_concrete", "red_wool"};
    const bool in_u = std::abs(u1 - u0) >= std::abs(v1 - v0);
    for (int u = u0; u <= u1; ++u) {
        for (int v = v0; v <= v1; ++v) {
            const int i = in_u ? u - u0 : v - v0, last = in_u ? u1 - u0 : v1 - v0;
            const bool post = i % 5 == 0 || i == last;
            for (int level = 0; level < levels; ++level) {
                const int y = 1 + level * 3;
                if (post) {
                    box(u, y, v, u, y + 2, v, "iron_bars");
                    continue;
                }
                if (level > 0) {
                    set(u, y - 1, v, "orange_concrete_slab[type=top]");
                }
                // Whole pallets of one thing.
                const std::uint64_t pallet = hash_at(0x5e1f, f_.x(u, v) / 2, f_.y() + level, f_.z(u, v) / 2);
                if (pallet % 7 != 0) {
                    const std::string_view goods = kGoods[pallet / 7 % kGoods.size()];
                    set(u, y, v, goods);
                    if (pallet / 97 % 3 != 0 && level < levels - 1) {
                        set(u, y + 1, v, goods);
                    }
                }
            }
            if (post) {
                set(u, 1 + levels * 3, v, "smooth_stone_slab[type=bottom]");
            }
        }
    }
}

void Works::roof_plant(int u0, int v0, int u1, int v1, int y) {
    for (int u = u0 + 2; u + 4 < u1; u += rng.pick(8, 12)) {
        for (int v = v0 + 2; v + 4 < v1; v += rng.pick(8, 12)) {
            if (get(u, y - 1, v) == air || is_solid(world(), get(u, y, v)) || is_solid(world(), get(u + 3, y, v + 3))) {
                continue;
            }
            const int kind = rng.pick(0, 2);
            if (kind == 0) {
                // A fan unit.
                box(u, y, v, u + 2, y, v + 2, "light_gray_concrete");
                box(u, y + 1, v, u + 2, y + 1, v + 2, "smooth_stone_slab[type=bottom]");
                set(u + 1, y + 1, v + 1, "iron_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
            } else if (kind == 1) {
                // A duct that turns down into the roof.
                box(u, y, v, u, y + 1, v, "white_concrete");
                box(u, y + 1, v, u + 3, y + 1, v, "white_concrete");
                set(u + 3, y, v, "white_concrete");
            } else {
                box(u, y, v, u + 1, y + 1, v + 1, "gray_concrete");
                set(u, y + 2, v, "iron_bars");
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------- machinery

void Works::tank(double u, double v, double radius, int height, const Mix& skin, std::string_view band, std::string_view roof_slab) {
    disc(u, v, radius + 1.2, 0, concrete);
    for (int y = 1; y <= height; ++y) {
        const bool seam = y == 1 || y == height || y % 5 == 0;
        ring(u, v, radius, y, y, seam ? Mix(world().id(band)) : skin);
    }
    disc(u, v, radius, height, Mix(world().id(band)));
    disc(u, v, radius - 1, height, skin);
    // A shallow cone.
    for (int step = 0; step < static_cast<int>(radius) / 2; ++step) {
        const int y = height + 1 + step / 2;
        disc(u, v, radius - 1.5 - 2 * step, y, Mix(world().id(std::format("{}_slab[type={}]", roof_slab, step % 2 == 0 ? "bottom" : "double"))));
    }
    ring(u, v, radius, height + 1, height + 1, Mix(world().id(kRail)));
    // Steps wind up round the outside.
    const double around = radius + 1;
    std::pair<int, int> last{1 << 20, 0};
    int halves = 1;
    const int turns = static_cast<int>(around * 60);
    const double begin = rng.unit() * 6.28;
    for (int i = 0; i < turns && halves <= 2 * height; ++i) {
        const double a = begin + i * 2 * 3.14159265 / turns * 2;
        const std::pair cell{static_cast<int>(std::lround(u + around * std::cos(a))), static_cast<int>(std::lround(v + around * std::sin(a)))};
        if (cell == last) {
            continue;
        }
        // Only straight moves, so that every step can be walked.
        if (last.first != 1 << 20 && std::abs(cell.first - last.first) + std::abs(cell.second - last.second) > 1) {
            const std::pair corner{cell.first, last.second};
            const bool inside = std::hypot(corner.first - u, corner.second - v) <= radius;
            const std::pair bend = inside ? std::pair{last.first, cell.second} : corner;
            if (halves <= 2 * height) {
                set(bend.first, (halves + 1) / 2, bend.second, halves % 2 == 1 ? "smooth_stone_slab[type=bottom]" : "smooth_stone_slab[type=top]");
                ++halves;
            }
        }
        if (halves <= 2 * height) {
            set(cell.first, (halves + 1) / 2, cell.second, halves % 2 == 1 ? "smooth_stone_slab[type=bottom]" : "smooth_stone_slab[type=top]");
            ++halves;
            last = cell;
        }
    }
    // An opening in the rail where the steps arrive.
    for (const Side side : all_sides) {
        const int a = last.first + du(side), b = last.second + dv(side);
        if (get(a, height + 1, b) == world().id(kRail)) {
            clear(a, height + 1, b, a, height + 1, b);
        }
    }
}

void Works::silo(double u, double v, double radius, int height, const Mix& skin, std::string_view band) const {
    disc(u, v, radius + 1.2, 0, concrete);
    // Stands on legs above a hopper, high enough for a lorry.
    constexpr int kLegs = 5;
    const int r = static_cast<int>(radius * 0.72);
    for (const int a : {-r, r}) {
        for (const int b : {-r, r}) {
            box(static_cast<int>(u) + a, 1, static_cast<int>(v) + b, static_cast<int>(u) + a, kLegs + 1, static_cast<int>(v) + b, "polished_andesite");
        }
    }
    disc(u, v, radius - 2, kLegs - 1, skin);
    disc(u, v, radius - 1, kLegs, skin);
    disc(u, v, radius, kLegs + 1, Mix(world().id(band)));
    for (int y = kLegs + 2; y <= height; ++y) {
        ring(u, v, radius, y, y, y % 6 == 0 ? Mix(world().id(band)) : skin);
    }
    for (int step = 0; radius - step > 0.3; ++step) {
        disc(u, v, radius - step, height + 1 + step / 2, Mix(world().id(std::format("smooth_stone_slab[type={}]", step % 2 == 0 ? "bottom" : "double"))));
    }
    const int side = static_cast<int>(std::floor(radius)) + 1;
    ladder(static_cast<int>(u) - side, static_cast<int>(v), kLegs + 1, height, Side::right);
}

void Works::ball(double u, double v, double radius, int foot, const Mix& skin) const {
    disc(u, v, radius + 1, 0, concrete);
    const double middle = foot + radius;
    const int r = static_cast<int>(radius) + 1;
    for (int y = foot - 1; y <= static_cast<int>(middle) + r; ++y) {
        const double h = y - middle;
        if (std::abs(h) <= radius) {
            const double here = std::sqrt(radius * radius - h * h);
            disc(u, v, here, y, std::abs(h) < 0.6 ? Mix(world().id("light_gray_concrete")) : skin);
        }
    }
    for (int i = 0; i < 8; ++i) {
        const double a = i * 3.14159265 / 4;
        const int lu = static_cast<int>(std::lround(u + std::cos(a) * radius * 0.82)), lv = static_cast<int>(std::lround(v + std::sin(a) * radius * 0.82));
        for (int y = 1; y < static_cast<int>(middle) && !is_solid(world(), get(lu, y, lv)); ++y) {
            set(lu, y, lv, "polished_andesite");
        }
    }
    const int crown = static_cast<int>(middle + radius);
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            if (a != 0 || b != 0) {
                set(static_cast<int>(u) + a, crown + 1, static_cast<int>(v) + b, "iron_bars");
            }
        }
    }
}

void Works::drum(int u0, int v0, bool in_u, int size, int radius, int y, const Mix& skin, std::string_view band) const {
    for (int i = 0; i < size; ++i) {
        const bool end = i == 0 || i == size - 1;
        const double r = end ? radius - 0.6 : radius + 0.3;
        for (int a = -radius; a <= radius; ++a) {
            for (int h = -radius; h <= radius; ++h) {
                if (std::hypot(a, h) <= r) {
                    const int u = in_u ? u0 + i : u0 + a, v = in_u ? v0 + a : v0 + i;
                    if (i % 5 == 2) {
                        set(u, y + h, v, band);
                    } else {
                        set(u, y + h, v, skin);
                    }
                }
            }
        }
        if (i % 5 == 2) {
            for (int k = 1; k <= y - radius; ++k) {
                for (int a = -radius / 2; a <= radius / 2; ++a) {
                    const int u = in_u ? u0 + i : u0 + a, v = in_u ? v0 + a : v0 + i;
                    if (get(u, k, v) == air) {
                        set(u, k, v, "smooth_stone");
                    }
                }
            }
        }
    }
}

void Works::pipe(const std::vector<Vec3>& corners, std::string_view block, bool feet) const {
    const bool pillar = block.ends_with("basalt") || block.ends_with("pillar") || block.ends_with("chain");
    int count = 0;
    for (std::size_t i = 1; i < corners.size(); ++i) {
        const Vec3 a = corners[i - 1], b = corners[i];
        const int su = sign(b.x - a.x), sy = sign(b.y - a.y), sv = sign(b.z - a.z);
        const int n = std::abs(b.x - a.x) + std::abs(b.y - a.y) + std::abs(b.z - a.z);
        const std::string run = !pillar ? std::string(block) : sy != 0 ? std::string(block) + "[axis=y]" : along(block, su != 0);
        for (int k = 0; k <= n; ++k) {
            const int u = a.x + su * k, y = a.y + sy * k, v = a.z + sv * k;
            const BlockId there = get(u, y, v);
            if (k > 0 && k < n && is_solid(world(), there)) {
                continue;  // it passes through what is already there
            }
            set(u, y, v, run);
            if (feet && sy == 0 && ++count % 7 == 3) {
                int low = y - 1;
                while (low > 0 && get(u, low, v) == air) {
                    --low;
                }
                for (int h = low + 1; h < y; ++h) {
                    set(u, h, v, "andesite_wall");
                }
            }
        }
    }
}

void Works::chimney(double u, double v, double foot, double top, int height, const Mix& skin, std::string_view band) const {
    disc(u, v, foot + 1.5, 0, concrete);
    ring(u, v, foot + 1, 1, 2, Mix(world().id("polished_andesite")));
    for (int y = 1; y <= height; ++y) {
        const double t = static_cast<double>(y) / height;
        const double r = lerp(foot, top, 1 - (1 - t) * (1 - t));
        const bool painted = t > 0.62 && y / 6 % 2 == 0;
        ring(u, v, r, y, y, painted || y > height - 2 ? Mix(world().id(band)) : skin);
        if (y == height / 2 || y == height - 7) {
            // A gallery for whoever looks after the lamps.
            ring(u, v, r + 1, y, y, Mix(world().id("smooth_stone_slab[type=top]")));
            ring(u, v, r + 1, y + 1, y + 1, Mix(world().id("iron_bars")));
            for (const int a : {-1, 1}) {
                set(static_cast<int>(std::lround(u + a * r)), y + 2, static_cast<int>(std::lround(v)), "ochre_froglight[axis=y]");
            }
        }
    }
    disc(u, v, top, height - 4, Mix(world().id("blackstone")));
    for (const auto& [a, b] : {std::pair{0, 0}, std::pair{1, 0}, std::pair{0, 1}}) {
        smoke(static_cast<int>(std::lround(u)) + a, height - 4, static_cast<int>(std::lround(v)) + b);
    }
}

void Works::smoke(int u, int y, int v) const {
    set(u, y, v, "hay_block[axis=y]");  // sends the smoke higher
    set(u, y + 1, v, facing("campfire", Side::front, "lit=true,signal_fire=true,waterlogged=false"));
}

void Works::conveyor(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view cargo, bool roofed) const {
    const bool in_u = u0 != u1;
    const int n = std::abs(in_u ? u1 - u0 : v1 - v0), step = sign(in_u ? u1 - u0 : v1 - v0);
    for (int i = 0; i <= n; ++i) {
        const int halves = 2 * y0 + 2 * (y1 - y0) * i / std::max(1, n);
        const int y = halves / 2, u = in_u ? u0 + step * i : u0, v = in_u ? v0 : v0 + step * i;
        const std::string half = halves % 2 == 0 ? "[type=bottom]" : "[type=double]";
        for (int side = -1; side <= 1; ++side) {
            const int a = in_u ? u : u + side, b = in_u ? v + side : v;
            set(a, y, b, "polished_deepslate_slab" + half);
            if (halves % 2 == 0) {
                set(a, y - 1, b, "polished_deepslate_slab[type=top]");
            }
            if (side == 0) {
                set(a, y + 1, b, i % 3 == 2 ? "black_carpet" : cargo);
            } else {
                set(a, y + 1, b, roofed ? "light_gray_concrete" : "iron_bars");
            }
            if (roofed) {
                if (side != 0 && i % 4 != 0) {
                    set(a, y + 2, b, "light_blue_stained_glass_pane");
                } else if (side != 0) {
                    set(a, y + 2, b, "light_gray_concrete");
                } else {
                    clear(a, y + 2, b, a, y + 2, b);
                }
                set(a, y + 3, b, "smooth_stone_slab" + half);
            }
        }
        if (i % 9 == 4) {
            // Trestle legs, braced once on the way down.
            for (const int side : {-1, 1}) {
                const int a = in_u ? u : u + side, b = in_u ? v + side : v;
                for (int k = y - 2; k > 0 && !is_solid(world(), get(a, k, b)); --k) {
                    set(a, k, b, "polished_andesite");
                }
            }
            for (int k = y - 4; k > 2; k -= 5) {
                if (get(u, k, v) == air) {
                    set(u, k, v, "iron_bars");
                }
            }
        }
    }
}

void Works::transformer(int u, int v) const {
    box(u - 3, 0, v - 2, u + 3, 0, v + 2, "smooth_stone");
    box(u - 2, 1, v - 1, u + 2, 3, v + 1, "gray_concrete");
    for (int k = -2; k <= 2; k += 2) {
        for (const int b : {-2, 2}) {
            box(u + k, 1, v + b, u + k, 2, v + b, "iron_bars");  // cooling fins
        }
    }
    box(u - 2, 4, v - 1, u + 2, 4, v + 1, "smooth_stone_slab[type=bottom]");
    for (const int k : {-1, 1}) {
        box(u + k, 4, v, u + k, 5, v, "brown_terracotta");  // insulators
        set(u + k, 6, v, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    }
}

// ---------------------------------------------------------------------------------------------------- outside

void Works::fence(std::string_view post, std::string_view mesh, int high) const {
    const auto column = [&](int u, int v, int i) {
        set(u, 0, v, "smooth_stone");
        for (int y = 1; y <= high; ++y) {
            set(u, y, v, i % 6 == 0 ? post : mesh);
        }
        if (i % 6 == 0) {
            set(u, high + 1, v, "smooth_stone_slab[type=bottom]");
        }
    };
    for (int u = 0; u < length_; ++u) {
        column(u, 0, u);
        column(u, depth_ - 1, u);
    }
    for (int v = 0; v < depth_; ++v) {
        column(0, v, v);
        column(length_ - 1, v, v);
    }
}

void Works::open_gate(const Site& site, int half) const {
    const SiteGate gate = gate_of(site);
    const Dir side = turn(gate.out, 1), in = opposite(gate.out);
    World& w = world();
    for (int k = -half - 1; k <= half + 1; ++k) {
        for (int i = 0; i < 3; ++i) {
            const int x = gate.x + dx(side) * k + dx(in) * i, z = gate.z + dz(side) * k + dz(in) * i;
            const bool post = std::abs(k) == half + 1;
            if (i == 0) {
                for (int y = 1; y <= 5; ++y) {
                    w.set(x, site.ground + y, z, post && y <= 4 ? w.id("smooth_stone") : post ? w.id("lantern[hanging=false]") : air);
                }
            }
            if (!post) {
                w.set(x, site.ground, z, asphalt.at(x, site.ground, z));
            }
        }
    }
    // The leaves of the gate stand open inside.
    for (const int k : {-half - 1, half + 1}) {
        for (int i = 1; i <= 2; ++i) {
            for (int y = 1; y <= 2; ++y) {
                w.set(gate.x + dx(side) * k + dx(in) * i, site.ground + y, gate.z + dz(side) * k + dz(in) * i, w.id("iron_bars"));
            }
        }
    }
}

void Works::road(int u0, int v0, int u1, int v1) const {
    box(u0, 0, v0, u1, 0, v1, asphalt);
    clear(u0, 1, v0, u1, 3, v1);
}

void Works::ring_road(int from, int width) const {
    const int to = from + width - 1, L = length_ - 1, D = depth_ - 1;
    road(from, from, L - from, to);
    road(from, D - to, L - from, D - from);
    road(from, from, to, D - from);
    road(L - to, from, L - from, D - from);
    // A broken line down the middle.
    const int m = from + width / 2;
    for (int u = to + 2; u < L - to; ++u) {
        if (u % 6 < 3) {
            set(u, 0, m, "white_concrete");
            set(u, 0, D - m, "white_concrete");
        }
    }
    for (int v = to + 2; v < D - to; ++v) {
        if (v % 6 < 3) {
            set(m, 0, v, "white_concrete");
            set(L - m, 0, v, "white_concrete");
        }
    }
}

void Works::lamp(int u, int v, Side arm, int high) const {
    set(u, 0, v, "smooth_stone");
    set(u, 1, v, "polished_deepslate");
    for (int y = 2; y <= high; ++y) {
        set(u, y, v, "polished_deepslate_wall");
    }
    set(u, high + 1, v, "smooth_stone_slab[type=bottom]");
    set(u + du(arm), high + 1, v + dv(arm), "smooth_stone_slab[type=bottom]");
    set(u + 2 * du(arm), high + 1, v + 2 * dv(arm), "smooth_stone_slab[type=bottom]");
    set(u + 2 * du(arm), high, v + 2 * dv(arm), "lantern[hanging=true]");
}

void Works::heap(double u, double v, double ru, double rv, int high, const Mix& mix) const {
    for (int b = static_cast<int>(v - rv) - 1; b <= static_cast<int>(v + rv) + 1; ++b) {
        for (int a = static_cast<int>(u - ru) - 1; a <= static_cast<int>(u + ru) + 1; ++a) {
            const double d = std::hypot((a - u) / ru, (b - v) / rv);
            const double top = (1 - d) * high * 1.25 + 1.6 * (noise2(0x4ea9, f_.x(a, b) / 4.0, f_.z(a, b) / 4.0) - 0.5);
            const int y1 = std::min(high, static_cast<int>(std::lround(top)));
            for (int y = 1; y <= y1 && d < 1; ++y) {
                set(a, y, b, mix);
            }
        }
    }
}

void Works::tree(int u, int v) {
    const std::string& ground = world().state(get(u, 0, v));
    if (get(u, 1, v) != air || (!ground.contains("grass_block") && !ground.contains("moss") && !ground.contains("podzol") && !ground.contains("snow"))) {
        return;
    }
    const bool cold = ground.contains("snow") || ground.contains("podzol");
    grow_tree(world(), f_.x(u, v), f_.y() + 1, f_.z(u, v), cold ? Tree::spruce : rng.chance(0.5) ? Tree::birch : Tree::oak, Rng(rng.bits()));
}

void Works::trees(int tries) {
    constexpr int kRoom = 3;
    for (int i = 0; i < tries; ++i) {
        const int u = rng.pick(kRoom + 1, length_ - kRoom - 2), v = rng.pick(kRoom + 1, depth_ - kRoom - 2);
        bool free = true;
        for (int a = -kRoom; a <= kRoom && free; ++a) {
            for (int b = -kRoom; b <= kRoom && free; ++b) {
                for (const int y : {1, 3, 6, 9}) {
                    free = free && get(u + a, y, v + b) == air;
                }
                free = free && !world().state(get(u + a, 0, v + b)).contains("concrete");
            }
        }
        if (free) {
            tree(u, v);
        }
    }
}

void Works::meadow() {
    static constexpr std::array kFlowers{"oxeye_daisy", "dandelion", "cornflower", "poppy"};
    const std::uint64_t seed = rng.bits();
    const BlockId grass = world().id("grass_block[snowy=false]"), moss = world().id("moss_block");
    for (int v = 0; v < depth_; ++v) {
        for (int u = 0; u < length_; ++u) {
            const BlockId ground = get(u, 0, v);
            if ((ground != grass && ground != moss) || get(u, 1, v) != air) {
                continue;
            }
            const double roll = unit_at(seed, u, 0, v);
            if (roll < 0.3) {
                set(u, 1, v, "short_grass");
            } else if (roll < 0.33) {
                set(u, 1, v, kFlowers[hash_at(seed, u / 6, 1, v / 6) % kFlowers.size()]);
            }
        }
    }
}

void Works::lorry(int u, int v, Side nose, Load load, std::string_view colour) {
    // In its own frame v runs from the nose back.
    Works t = part(u, v, nose, 3, 13, 1);
    const std::string body = std::string(colour) + "_concrete";
    const int longest = 12;
    t.box(-1, 1, 0, 1, 1, longest, "polished_blackstone_slab[type=top]");
    for (const int side : {-1, 1}) {
        for (const int at : {1, 5, 9, 11}) {
            t.set(side, 1, at, "coal_block");
        }
    }
    // Cab.
    t.box(-1, 1, 0, 1, 1, 0, body);
    t.set(0, 1, 0, "polished_blackstone");
    t.box(-1, 2, 0, 1, 2, 2, body);
    t.box(-1, 3, 0, 1, 3, 0, "black_stained_glass");
    t.box(-1, 3, 1, 1, 3, 2, body);
    for (const int side : {-1, 1}) {
        t.set(side, 3, 1, "black_stained_glass");
    }
    t.box(-1, 4, 0, 1, 4, 2, body + "_slab[type=bottom]");
    switch (load) {
        case Load::box:
            t.box(-1, 2, 4, 1, 4, longest, rng.chance(0.5) ? "white_concrete" : body);
            t.box(-1, 5, 4, 1, 5, longest, "smooth_stone_slab[type=bottom]");
            t.box(-1, 2, longest, 1, 4, longest, "light_gray_concrete");
            break;
        case Load::tank:
            for (int i = 4; i <= longest; ++i) {
                const std::string_view skin = (i - 4) % 4 == 0 ? "light_gray_concrete" : "white_concrete";
                t.box(-1, 2, i, 1, 3, i, skin);
                t.set(0, 4, i, i % 4 == 2 ? "iron_block" : "smooth_quartz_slab[type=bottom]");
            }
            break;
        case Load::logs:
            for (int i = 4; i <= longest; ++i) {
                for (int a = -1; a <= 1; ++a) {
                    t.set(a, 2, i, t.along("spruce_log", false));
                    t.set(a, 3, i, t.along("spruce_log", false));
                }
                t.set(0, 4, i, t.along("spruce_log", false));
            }
            for (const int i : {4, 8, longest}) {
                t.set(-1, 4, i, "iron_bars");
                t.set(1, 4, i, "iron_bars");
            }
            break;
        case Load::bulk:
            t.walls(-1, 2, 4, 1, 3, longest, body);
            t.box(0, 2, 5, 0, 3, longest - 1, "cobblestone");
            break;
        case Load::flat:
            t.box(-1, 2, 4, 1, 2, longest, "spruce_slab[type=bottom]");
            t.box(-1, 2, 5, 1, 2, 7, "stone_bricks");
            t.box(-1, 2, 9, 1, 3, 11, "bricks");
            break;
    }
}

void Works::car(int u, int v, Side nose, std::string_view colour) const {
    const Works t = part(u, v, nose, 2, 4, 2);
    const std::string body(colour);
    for (int a = 0; a <= 1; ++a) {
        t.set(a, 1, 0, body + "_concrete_slab[type=bottom]");
        t.set(a, 1, 1, body + "_concrete");
        t.set(a, 1, 2, body + "_concrete");
        t.set(a, 1, 3, body + "_concrete_slab[type=bottom]");
        t.set(a, 2, 1, "black_stained_glass");
        t.set(a, 2, 2, t.stair("black_concrete", Side::front));
    }
}

void Works::forklift(int u, int v, Side nose) const {
    const Works t = part(u, v, nose, 1, 4, 3);
    t.set(0, 1, 0, "smooth_stone_slab[type=bottom]");
    t.set(0, 1, 1, "iron_bars");
    t.set(0, 2, 1, "iron_bars");
    t.set(0, 3, 1, "iron_bars");
    t.set(0, 1, 2, "yellow_concrete");
    t.set(0, 2, 2, t.stair("black_concrete", Side::back));
    t.set(0, 1, 3, "yellow_concrete");
    t.set(0, 2, 3, "black_concrete_slab[type=bottom]");
    t.set(0, 2, 0, "barrel[facing=up,open=false]");
}

void Works::excavator(int u, int v, Side nose) const {
    const Works t = part(u, v, nose, 5, 14, 4);
    // Crawler tracks.
    for (const int side : {-2, 2}) {
        t.box(side, 1, 6, side, 1, 11, "polished_blackstone");
        t.set(side, 1, 5, t.stair("polished_blackstone", Side::back, true));
        t.set(side, 1, 12, t.stair("polished_blackstone", Side::front, true));
        t.box(side, 2, 6, side, 2, 11, "polished_blackstone_slab[type=bottom]");
    }
    t.box(-1, 1, 7, 1, 1, 10, "gray_concrete");
    t.box(-1, 2, 7, 1, 2, 10, "gray_concrete");
    // The house, with the cab on its left.
    t.box(-2, 3, 7, 2, 3, 12, "yellow_concrete");
    t.box(0, 4, 8, 2, 4, 12, "yellow_concrete");
    t.box(-2, 4, 10, -1, 4, 12, "yellow_concrete");
    t.box(0, 5, 10, 2, 5, 12, "gray_concrete_slab[type=bottom]");
    t.walls(-2, 4, 7, -1, 5, 9, "light_blue_stained_glass");
    t.box(-2, 6, 7, -1, 6, 9, "yellow_concrete_slab[type=bottom]");
    t.set(2, 5, 9, "polished_blackstone_wall");
    // Boom up, stick down, bucket.
    const std::array<Vec3, 10> arm{Vec3{1, 4, 7}, {1, 5, 6}, {1, 6, 5}, {1, 7, 4}, {1, 8, 3}, {1, 8, 2}, {1, 7, 1}, {1, 6, 1}, {1, 5, 0}, {1, 4, 0}};
    for (const Vec3& p : arm) {
        t.set(p.x, p.y, p.z, "yellow_concrete");
        t.set(p.x, p.y - 1, p.z, p.z > 3 ? "yellow_concrete" : "gray_concrete");
    }
    t.box(0, 2, 0, 2, 2, 1, "gray_concrete");
    t.box(0, 1, 0, 2, 1, 0, t.stair("polished_blackstone", Side::back, true));
    t.box(0, 1, 1, 2, 1, 1, "gray_concrete");
}

void Works::dump_truck(int u, int v, Side nose, const Mix& load) const {
    const Works t = part(u, v, nose, 5, 10, 5);
    for (const int side : {-2, 2}) {
        for (const int at : {1, 6}) {
            t.box(side, 1, at, side, 2, at + 1, "coal_block");
        }
        t.set(side, 1, 8, "coal_block");
        t.set(side, 2, 8, "coal_block");
    }
    t.box(-1, 2, 0, 1, 2, 9, "gray_concrete");
    t.box(-2, 3, 0, 2, 3, 2, "yellow_concrete");
    t.box(-1, 2, 0, 1, 2, 0, "polished_blackstone");
    // Cab on the left, a deck with a rail on the right.
    t.walls(-2, 4, 0, 0, 4, 2, "black_stained_glass");
    t.box(-2, 5, 0, 0, 5, 2, "yellow_concrete");
    t.box(1, 4, 0, 2, 4, 0, "iron_bars");
    // The body, higher at the back of the cab.
    t.box(-2, 3, 3, 2, 3, 9, "yellow_concrete");
    t.walls(-2, 4, 3, 2, 5, 9, "yellow_concrete");
    t.box(-1, 4, 4, 1, 4, 8, load);
    t.box(-1, 5, 4, 1, 5, 7, load);
    t.box(0, 6, 5, 0, 6, 6, load);
    t.box(-2, 6, 2, 2, 6, 3, "yellow_concrete_slab[type=bottom]");
    t.clear(-1, 5, 9, 1, 5, 9);
    t.box(-1, 4, 9, 1, 4, 9, load);
}

void Works::crate_stack(int u, int v) {
    static constexpr std::array kCrates{"barrel[facing=up,open=false]", "spruce_planks", "oak_planks", "barrel[facing=north,open=false]"};
    for (int a = 0; a < 3; ++a) {
        for (int b = 0; b < 2; ++b) {
            const int high = rng.pick(0, 3);
            for (int y = 1; y <= high; ++y) {
                set(u + a, y, v + b, rng.of(kCrates));
            }
        }
    }
}

void Works::container(int u, int y, int v, bool in_u, std::string_view colour) const {
    const int lu = in_u ? 8 : 2, lv = in_u ? 2 : 8;
    const std::string skin = std::string(colour) + "_wool", rib = std::string(colour) + "_concrete";
    for (int a = 0; a <= lu; ++a) {
        for (int b = 0; b <= lv; ++b) {
            const int i = in_u ? a : b;
            const bool corner = (a == 0 || a == lu) && (b == 0 || b == lv);
            for (int h = 0; h < 3; ++h) {
                set(u + a, y + h, v + b, corner ? "gray_concrete" : i % 2 == 0 ? skin : rib);
            }
        }
    }
}

}  // namespace industry
