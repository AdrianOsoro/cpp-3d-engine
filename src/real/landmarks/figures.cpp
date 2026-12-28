#include "real/landmarks/figures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace real::statues {

namespace {

constexpr std::array<std::pair<int, int>, 4> kRound{{{0, 1}, {1, 0}, {0, -1}, {-1, 0}}};

std::string axis_of(Dir d) { return d == Dir::east || d == Dir::west ? "x" : "z"; }

}  // namespace

Vec3 Place::spot(int r, int h, int f) const { return {x + r * dx(right()) + f * dx(out), y + h, z + r * dz(right()) + f * dz(out)}; }
void Place::put(int r, int h, int f, std::string_view block) const { sketch.blocks.insert_or_assign(spot(r, h, f), std::string(block)); }
std::string_view Place::get(int r, int h, int f) const {
    const auto found = sketch.blocks.find(spot(r, h, f));
    return found == sketch.blocks.end() ? std::string_view{} : std::string_view(found->second);
}
Place Place::at(int r, int h, int f) const {
    const Vec3 v = spot(r, h, f);
    return {sketch, v.x, v.y, v.z, out, seed};
}

int Place::courses(int from, std::initializer_list<int> halves, std::string_view stone) const {
    for (const int half : halves) {
        for (int a = -half; a <= half; ++a) {
            for (int b = -half; b <= half; ++b) {
                put(a, from, b, stone);
            }
        }
        ++from;
    }
    return from;
}

std::string Stuff::stairs(Dir up, bool upside_down) const {
    return cut + "_stairs[facing=" + std::string(name_of(up)) + ",half=" + (upside_down ? "top" : "bottom") + ",shape=straight,waterlogged=false]";
}
std::string Stuff::slab(bool top) const { return cut + "_slab[type=" + (top ? "top" : "bottom") + ",waterlogged=false]"; }
std::string Stuff::flat(Dir outward) const { return plate + "[facing=" + std::string(name_of(outward)) + ",half=bottom,open=true,powered=false,waterlogged=false]"; }
std::string Stuff::shelf(bool top) const { return plate + "[facing=north,half=" + (top ? "top" : "bottom") + ",open=false,powered=false,waterlogged=false]"; }
std::string Stuff::bar(Dir along) const {
    return rod.ends_with("_rod") ? rod + "[facing=" + std::string(name_of(along)) + ",powered=false,waterlogged=false]" : rod + "[axis=" + axis_of(along) + ",waterlogged=false]";
}
std::string Stuff::stick() const {
    return rod.ends_with("_rod") ? rod + "[facing=up,powered=false,waterlogged=false]" : rod + "[axis=y,waterlogged=false]";
}

Stuff bronze(std::string_view age) {
    if (age == "dark") {
        return {"polished_blackstone", "polished_blackstone", "polished_blackstone_wall", "dark_oak_trapdoor", "iron_chain", "heavy_core[waterlogged=false]"};
    }
    const std::string of = "waxed_" + std::string(age);
    return {of + "_copper", of + "_cut_copper", age == "exposed" ? "mud_brick_wall" : age == "weathered" ? "polished_tuff_wall" : "prismarine_wall",
            of + "_copper_trapdoor", of + "_lightning_rod", "heavy_core[waterlogged=false]"};
}
const Stuff& marble() {
    static const Stuff kStuff{"smooth_quartz", "smooth_quartz", "diorite_wall", "iron_trapdoor", "iron_chain", "diorite_wall"};
    return kStuff;
}
const Stuff& sandstone() {
    static const Stuff kStuff{"smooth_sandstone", "smooth_sandstone", "sandstone_wall", "birch_trapdoor", "iron_chain", "sandstone_wall"};
    return kStuff;
}
const Stuff& bluestone() {
    static const Stuff kStuff{"polished_andesite", "polished_andesite", "andesite_wall", "iron_trapdoor", "iron_chain", "andesite_wall"};
    return kStuff;
}
Stuff painted(std::string_view colour) {
    return {std::string(colour) + "_concrete", "polished_andesite", "polished_blackstone_wall", "iron_trapdoor", "iron_chain", "heavy_core[waterlogged=false]"};
}

void upper_body(const Place& p, const Stuff& s, Pose pose) {
    const Dir r = p.right();
    p.put(0, 0, 0, s.full);
    p.put(-1, 0, 0, s.flat(opposite(r)));
    p.put(0, 1, 0, s.head);
    switch (pose) {
        case Pose::reaching:
            p.put(1, 0, 0, s.flat(r));
            p.put(0, 0, 1, s.bar(p.out));
            break;
        case Pose::raising:
            p.put(1, 0, 0, s.stairs(opposite(r), true));
            p.put(1, 1, 0, s.stick());
            break;
        case Pose::folded:
            p.put(1, 0, 0, s.flat(r));
            p.put(0, 0, 1, s.flat(p.out));
            break;
        case Pose::walking:
            p.put(1, 0, 0, s.bar(r));
            break;
        default: p.put(1, 0, 0, s.flat(r));
    }
}

void hero(const Place& p, const Stuff& s, Pose pose) {
    p.put(0, 0, 0, s.post);
    p.put(0, 1, 0, s.cut);
    upper_body(p.at(0, 2, 0), s, pose);
}
void person(const Place& p, const Stuff& s, Pose pose) {
    p.put(0, 0, 0, s.post);
    if (pose == Pose::walking) {
        p.put(0, 0, 1, s.shelf(false));
    }
    upper_body(p.at(0, 1, 0), s, pose);
}
void robed(const Place& p, const Stuff& s, Pose pose) {
    p.put(0, 0, 0, s.full);
    p.put(0, 0, -1, s.stairs(p.out));  // the train
    p.put(0, 1, 0, s.cut);
    upper_body(p.at(0, 2, 0), s, pose);
}
void child(const Place& p, const Stuff& s, Pose pose) {
    p.put(0, 0, 0, s.full);
    p.put(0, 1, 0, s.head);
    if (pose == Pose::raising) {
        p.put(1, 0, 0, s.stick());
    }
}
void seated(const Place& p, const Stuff& s) {
    p.put(0, 0, 0, s.full);
    p.put(0, 0, 1, s.stairs(opposite(p.out)));
    p.put(0, 1, 0, s.full);
    p.put(-1, 1, 0, s.flat(opposite(p.right())));
    p.put(1, 1, 0, s.flat(p.right()));
    p.put(0, 2, 0, s.head);
}
void bust(const Place& p, const Stuff& s) {
    p.put(0, 0, 0, s.cut);
    p.put(0, 1, 0, s.head);
}

void rider(const Place& p, const Stuff& s, Pose pose) {
    const Dir r = p.right(), back = opposite(p.out);
    p.put(0, 0, -1, s.post);
    p.put(0, 0, 1, s.post);
    p.put(0, 0, 2, s.stairs(back, true));  // the lifted foreleg
    for (int f = -1; f <= 1; ++f) {
        p.put(0, 1, f, f == 0 ? s.full : s.cut);
    }
    p.put(0, 1, -2, s.flat(back));
    p.put(0, 1, 2, s.stairs(back, true));
    p.put(0, 2, 2, s.cut);                 // the neck
    p.put(0, 2, 3, s.slab(true));          // the head
    p.put(1, 1, 0, s.flat(r));             // the rider's legs
    p.put(-1, 1, 0, s.flat(opposite(r)));
    upper_body(p.at(0, 2, 0), s, pose);
}
void rearing(const Place& p, const Stuff& s) {
    const Dir r = p.right(), back = opposite(p.out);
    p.put(0, 0, -1, s.post);
    p.put(0, 1, -1, s.cut);
    p.put(0, 1, -2, s.flat(back));
    p.put(0, 1, 0, s.stairs(back, true));
    p.put(0, 2, -1, s.stairs(p.out));
    p.put(0, 2, 0, s.full);
    p.put(0, 2, 1, s.cut);
    p.put(0, 1, 1, s.post);
    p.put(0, 3, 1, s.cut);
    p.put(0, 3, 2, s.slab(true));
    p.put(1, 2, 0, s.flat(r));
    p.put(-1, 2, 0, s.flat(opposite(r)));
    upper_body(p.at(0, 3, 0), s, Pose::still);
}

void animal(const Place& p, const Stuff& s, const Animal& kind) {
    const int back = -(kind.length - 1) / 2, front = back + kind.length - 1;
    const int body = kind.tall ? 1 : 0;
    if (kind.tall) {
        p.put(0, 0, back, s.post);
        p.put(0, 0, front, s.post);
    }
    for (int f = back; f <= front; ++f) {
        p.put(0, body, f, f == 0 ? s.full : s.cut);
    }
    if (kind.tail) {
        p.put(0, body, back - 1, s.bar(p.out));
    }
    if (kind.tall) {
        p.put(0, body + 1, front, s.cut);
        p.put(0, body + 1, front + 1, s.slab(true));
    } else {
        p.put(0, body + 1, front, kind.mane ? s.full : s.slab());
        p.put(0, body, front + 1, s.slab(true));
    }
    if (kind.ears && kind.mane) {
        p.put(0, body + 2, front, s.shelf(false));
    }
}
void bird(const Place& p, const Stuff& s, int high) {
    const Dir r = p.right();
    for (int h = 0; h < high; ++h) {
        p.put(0, h, 0, h == 0 ? s.post : s.full);
    }
    p.put(0, high, 0, s.head);
    p.put(0, 1, -1, s.stairs(p.out, true));
    for (const int side : {-1, 1}) {
        const Dir away = side == 1 ? r : opposite(r);
        p.put(side, high - 1, 0, s.stairs(away, true));
        p.put(side, high, 0, s.flat(away));
    }
}
void fish(const Place& p, const Stuff& s) {
    p.put(0, 0, 0, s.post);
    p.put(0, 1, -1, s.cut);
    p.put(0, 1, 0, s.full);
    p.put(0, 1, 1, s.stairs(opposite(p.out), true));
    p.put(0, 1, -2, s.flat(opposite(p.out)));
    p.put(0, 2, 0, s.stairs(p.out));
}

void obelisk(const Place& p, std::string_view stone, int high) {
    const int foot = p.courses(0, {2, 1, 1}, stone);
    for (int h = foot; h < foot + high; ++h) {
        p.put(0, h, 0, stone);
    }
    p.put(0, foot + high, 0, "andesite_wall");
}

void basin(const Place& p, int radius, const std::string& stone) {
    for (int a = -radius; a <= radius; ++a) {
        for (int b = -radius; b <= radius; ++b) {
            if (const double off = std::hypot(a, b); off <= radius + 0.3) {
                p.put(a, -1, b, stone);
                // The rim is what has no other column of the round beyond it on one of its sides.
                bool rim = false;
                for (const auto& [r, f] : kRound) {
                    rim |= std::hypot(a + r, b + f) > radius + 0.3;
                }
                p.put(a, 0, b, rim ? stone : "water[level=0]");
            }
        }
    }
}
void bowls(const Place& p, int tiers, const std::string& stone, int from) {
    int h = from;
    for (int tier = tiers; tier > 0; --tier) {
        p.put(0, h, 0, stone);
        p.put(0, h + 1, 0, stone);
        for (int a = -tier; a <= tier; ++a) {
            for (int b = -tier; b <= tier; ++b) {
                if (std::hypot(a, b) <= tier + 0.3 && (a != 0 || b != 0)) {
                    p.put(a, h + 1, b, stone + "_slab[type=top,waterlogged=false]");
                }
            }
        }
        h += 2;
    }
    p.put(0, h, 0, stone + "_slab[type=bottom,waterlogged=false]");
}

void rotunda(const Place& p, int radius, int high, const std::string& stone, const std::string& roof) {
    const auto inside = [&](int a, int b) { return std::hypot(a, b) <= radius + 0.3; };
    for (int a = -radius; a <= radius; ++a) {
        for (int b = -radius; b <= radius; ++b) {
            if (!inside(a, b)) {
                continue;
            }
            p.put(a, -1, b, stone);
            const bool rim = !inside(a + 1, b) || !inside(a - 1, b) || !inside(a, b + 1) || !inside(a, b - 1);
            if (rim && (std::abs(a) == radius) != (std::abs(b) == radius) && (std::abs(a) == 1 || std::abs(b) == 1)) {
                for (int h = 0; h < high; ++h) {
                    p.put(a, h, b, "quartz_pillar[axis=y]");
                }
            }
            p.put(a, high, b, stone);
            for (int h = 1; h <= radius; ++h) {
                const double wide = std::sqrt(std::max(0.0, (radius + 0.3) * (radius + 0.3) - h * h * 1.0));
                if (std::hypot(a, b) <= wide && (std::hypot(a, b) > wide - 1.5 || h == radius)) {
                    p.put(a, high + h, b, roof);
                }
            }
        }
    }
}

void rockery(const Place& p, int radius, int high) {
    static constexpr std::array<std::string_view, 3> kRocks{"basalt[axis=y]", "cobbled_deepslate", "andesite"};
    for (int a = -radius; a <= radius; ++a) {
        for (int b = -radius; b <= radius; ++b) {
            const double off = std::hypot(a, b);
            const int top = static_cast<int>(std::lround(high * (1 - off / (radius + 0.8)) + unit_at(p.seed, a, 0, b) * 0.8));
            for (int h = 0; h < top; ++h) {
                p.put(a, h, b, kRocks[hash_at(p.seed, a, h, b) % kRocks.size()]);
            }
        }
    }
}

void abstract(const Place& p) {
    static constexpr std::array<std::string_view, 6> kColours{"red_concrete", "yellow_concrete", "blue_concrete", "white_concrete", "waxed_weathered_copper", "iron_block"};
    const std::string_view colour = kColours[p.seed % kColours.size()];
    p.courses(0, {1}, "polished_andesite");
    switch (p.seed / 7 % 8) {
        case 0:  // a leaning gate
            for (int h = 1; h <= 4; ++h) {
                p.put(-1, h, 0, colour);
                p.put(1, h, h > 2 ? 1 : 0, colour);
            }
            p.put(0, 5, 0, colour);
            p.put(-1, 5, 0, colour);
            p.put(1, 5, 0, colour);
            p.put(1, 5, 1, colour);
            p.put(1, 2, 1, colour);
            break;
        case 1:  // steps round a stem
            for (int h = 1; h <= 5; ++h) {
                const auto& [r, f] = kRound[static_cast<std::size_t>(h) % 4];
                p.put(0, h, 0, "polished_andesite");
                p.put(r, h, f, colour);
            }
            break;
        case 2:  // a ring
            p.put(0, 1, 0, "polished_andesite");
            for (const auto& [a, h] : {std::pair{-1, 2}, {0, 2}, {1, 2}, {-1, 3}, {1, 3}, {-1, 4}, {0, 4}, {1, 4}}) {
                p.put(a, h, 0, colour);
            }
            break;
        case 3:  // a blade that leans over
            for (int h = 1; h <= 6; ++h) {
                p.put(h > 4 ? 1 : 0, h, 0, colour);
                p.put(h > 4 ? 0 : -1, h, 0, h == 4 || h == 5 ? colour : std::string_view("polished_andesite"));
            }
            break;
        case 4:  // boulders that balance on each other
            for (int h = 1; h <= 5; ++h) {
                const bool wide = h != 2 && h != 5;
                p.put(0, h, 0, h % 2 == 0 ? std::string_view("polished_tuff") : colour);
                if (wide) {
                    p.put(h == 4 ? -1 : 1, h, 0, colour);
                    p.put(0, h, h == 1 ? -1 : 1, colour);
                }
            }
            break;
        case 5:  // a post with bands of colour
            for (int h = 1; h <= 6; ++h) {
                p.put(0, h, 0, kColours[(p.seed / 64 + static_cast<std::uint64_t>(h / 2)) % kColours.size()]);
            }
            p.put(-1, 5, 0, colour);
            p.put(1, 5, 0, colour);
            break;
        case 6:  // an arch one can look through
            for (int h = 1; h <= 3; ++h) {
                p.put(-1, h, 0, colour);
                p.put(1, h, 0, colour);
            }
            for (int r = -1; r <= 1; ++r) {
                p.put(r, 4, 0, colour);
            }
            p.put(0, 5, 0, "polished_andesite");
            break;
        default:  // three posts of different height
            for (int h = 1; h <= 5; ++h) {
                p.put(0, h, 0, colour);
                if (h <= 3) {
                    p.put(1, h, -1, colour);
                }
                if (h <= 2) {
                    p.put(-1, h, 1, "polished_andesite");
                }
            }
    }
}

}  // namespace real::statues
