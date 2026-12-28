#include "metro/kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <utility>

namespace metro {

namespace {

// Three by five letters, top row first.
struct Letter {
    char of;
    std::array<std::string_view, 5> rows;
};
constexpr std::array kLetters{
    Letter{'A', {"###", "# #", "###", "# #", "# #"}}, Letter{'B', {"## ", "# #", "## ", "# #", "## "}}, Letter{'C', {"###", "#  ", "#  ", "#  ", "###"}},
    Letter{'D', {"## ", "# #", "# #", "# #", "## "}}, Letter{'E', {"###", "#  ", "## ", "#  ", "###"}}, Letter{'F', {"###", "#  ", "## ", "#  ", "#  "}},
    Letter{'G', {"###", "#  ", "# #", "# #", "###"}}, Letter{'H', {"# #", "# #", "###", "# #", "# #"}}, Letter{'I', {"###", " # ", " # ", " # ", "###"}},
    Letter{'K', {"# #", "# #", "## ", "# #", "# #"}}, Letter{'L', {"#  ", "#  ", "#  ", "#  ", "###"}}, Letter{'M', {"# #", "###", "###", "# #", "# #"}},
    Letter{'N', {"## ", "# #", "# #", "# #", "# #"}}, Letter{'O', {"###", "# #", "# #", "# #", "###"}}, Letter{'P', {"###", "# #", "###", "#  ", "#  "}},
    Letter{'R', {"###", "# #", "## ", "# #", "# #"}}, Letter{'S', {"###", "#  ", "###", "  #", "###"}}, Letter{'T', {"###", " # ", " # ", " # ", " # "}},
    Letter{'U', {"# #", "# #", "# #", "# #", "###"}}, Letter{'V', {"# #", "# #", "# #", "# #", " # "}}, Letter{'W', {"# #", "# #", "###", "###", "# #"}},
    Letter{'Y', {"# #", "# #", " # ", " # ", " # "}}, Letter{'0', {"###", "# #", "# #", "# #", "###"}}, Letter{'1', {" # ", "## ", " # ", " # ", "###"}},
    Letter{'2', {"###", "  #", "###", "#  ", "###"}}, Letter{'3', {"###", "  #", "###", "  #", "###"}}, Letter{'4', {"# #", "# #", "###", "  #", "  #"}},
    Letter{'5', {"###", "#  ", "###", "  #", "###"}}, Letter{'6', {"###", "#  ", "###", "# #", "###"}}, Letter{'7', {"###", "  #", " # ", " # ", " # "}},
    Letter{'8', {"###", "# #", "###", "# #", "###"}}, Letter{'9', {"###", "# #", "###", "  #", "###"}}};

}  // namespace

Kit Kit::part(int u0, int v0, int u1, int v1, int turned) const {
    const int a = mirrored_ ? width() - 1 - u1 : u0, b = mirrored_ ? width() - 1 - u0 : u1;
    // In a mirrored plot left and right have changed places.
    const int quarter = mirrored_ && turned % 2 != 0 ? turned + 2 : turned;
    Kit inner(*w_, plot_.part(a, v0, b, v1, quarter), y_, spots_, mirrored_);
    inner.only_on_ = only_on_;
    return inner;
}

Kit Kit::raised(int h) const {
    Kit higher = *this;
    higher.y_ += h;
    return higher;
}

Kit Kit::only_on(BlockId floor) const {
    Kit careful = *this;
    careful.only_on_ = floor;
    return careful;
}

Dir Kit::dir(Side side) const {
    if (mirrored_ && (side == Side::left || side == Side::right)) {
        side = across(side);
    }
    return turn(plot_.front, static_cast<int>(side) - 2);
}

bool Kit::furnish(int u, int h, int v, std::string_view state) const {
    if (!empty(u, h, v) || empty(u, h - 1, v) || (only_on_ != air && get(u, 0, v) != only_on_)) {
        return false;
    }
    put(u, h, v, state);
    return true;
}

std::string Kit::facing(std::string_view name, Side side, std::string_view rest) const {
    return std::format("{}[facing={}{}{}]", name, ::name_of(dir(side)), rest.empty() ? "" : ",", rest);
}

std::string Kit::axis(std::string_view name, Side along) const {
    const Dir d = dir(along);
    return std::format("{}[axis={}]", name, d == Dir::east || d == Dir::west ? "x" : "z");
}

void Kit::door(int u, int h, int v, Side in, std::string_view wood, bool right_hinge) const {
    const char* hinge = right_hinge != mirrored_ ? "right" : "left";
    for (const bool upper : {false, true}) {
        put(u, h + (upper ? 1 : 0), v, facing(std::string(wood) + "_door", in, std::format("half={},hinge={},open=false,powered=false", upper ? "upper" : "lower", hinge)));
    }
}

void Kit::bed(int u, int h, int v, Side head, std::string_view colour) const {
    const int hu = u + du(head), hv = v + dv(head);
    if (!empty(u, h, v) || !empty(hu, h, hv) || empty(u, h - 1, v) || empty(hu, h - 1, hv) ||
        (only_on_ != air && (get(u, 0, v) != only_on_ || get(hu, 0, hv) != only_on_))) {
        return;
    }
    put(u, h, v, facing(std::string(colour) + "_bed", head, "part=foot"));
    put(hu, h, hv, facing(std::string(colour) + "_bed", head, "part=head"));
}

void Kit::flight(int u, int h, int v, Side up, int steps, int wide, std::string_view family, bool solid) const {
    const bool along_u = du(up) != 0;
    const std::string step = stairs(family, up), under = stairs(family, across(up), true);
    for (int i = 0; i < steps; ++i) {
        for (int w = 0; w < wide; ++w) {
            const int cu = u + du(up) * i + (along_u ? 0 : w), cv = v + dv(up) * i + (along_u ? w : 0);
            put(cu, h + 1 + i, cv, step);
            for (int k = 2; k <= 5; ++k) {
                put(cu, h + i + k, cv, air);
            }
            if (solid) {
                for (int k = h + 1; k <= h + i; ++k) {
                    put(cu, k, cv, "smooth_stone");
                }
            } else if (i > 0) {
                put(cu, h + i, cv, under);
            }
        }
    }
}

int Kit::stairwell_length(std::span<const int> rises) { return *std::ranges::max_element(rises) + 4; }

void Kit::stairwell(int u, int h, int v, std::span<const int> rises, const Mix& wall, std::string_view step, bool to_roof) const {
    const int length = stairwell_length(rises);
    const int u1 = u + length - 1, lane = v + 3, last = u1 - 2;
    int top = h;
    for (const int rise : rises) {
        top += rise;
    }
    // The shaft, keeping each floor's slab.
    int level = h;
    for (std::size_t n = 0; n < rises.size(); ++n) {
        ring(u, level + 1, v, u1, level + rises[n] - (n + 1 == rises.size() && !to_roof ? 1 : 0), v + 4, wall);
        clear(u + 1, level + 1, v + 1, u1 - 1, level + rises[n] - 1, v + 3);
        level += rises[n];
    }
    constexpr int kHut = 4;
    if (to_roof) {
        ring(u, top + 1, v, u1, top + kHut - 1, v + 4, wall);
        clear(u + 1, top + 1, v + 1, u1 - 1, top + kHut - 1, v + 3);
        box(u, top + kHut, v, u1, top + kHut, v + 4, "smooth_stone");
        put(u1 - 1, top + kHut - 1, v + 1, "lantern[hanging=true]");
    }
    const std::string tread = stairs(step, Side::right);
    level = h;
    for (std::size_t n = 0; n < rises.size(); ++n) {
        const int rise = rises[n], first = last - rise + 1;
        const int arrive = level + rise;
        for (int i = 0; i < rise; ++i) {
            const int cu = first + i;
            // The slab above opens where a climbing head would meet it.
            if (i > rise - 5) {
                put(cu, arrive, lane, air);
            }
        }
        for (int i = 0; i < rise; ++i) {
            put(first + i, level + 1 + i, lane, tread);
            if (n == 0) {
                for (int k = 1; k <= i; ++k) {
                    put(first + i, level + k, lane, wall);
                }
            }
        }
        // A rail beside the open steps and the hole they come up through.
        for (int cu = first; cu <= last; ++cu) {
            put(cu, level + 1, v + 2, "iron_bars");
        }
        for (int cu = std::max(first, last - 3); cu <= last; ++cu) {
            put(cu, arrive + 1, v + 2, "iron_bars");
        }
        put(u1 - 1, level + rise - 1, v + 1, "lantern[hanging=true]");
        level = arrive;
    }
    // Doors, last so that nothing covers them again.
    level = h;
    for (std::size_t n = 0; n <= rises.size(); ++n) {
        if (n == rises.size()) {
            if (to_roof) {
                door(u + 1, level + 1, v, Side::back, "spruce");
                spot("roof", u + 1, level, v - 1);
            }
            break;
        }
        clear(u + 1, level + 1, v, u + 1, level + 2, v);
        level += rises[n];
    }
}

void Kit::tree(int u, int v, Tree kind, std::uint64_t seed, int h) const {
    if (!empty(u, h + 1, v) || !empty(u, h + 6, v)) {
        return;
    }
    put(u, h, v, "grass_block[snowy=false]");
    plant_tree(*w_, x(u, v), y_ + h + 1, z(u, v), kind, Rng(seed));
}

namespace {

// Runs `grow` and takes back whatever it placed that does not hang together with the trunk at x, y, z.
template <typename Grow>
void grow_outdoors(World& world, int x, int y, int z, Grow grow) {
    constexpr int kReach = 10, kTall = 32, kWide = 2 * kReach + 1;
    const auto index = [](int a, int h, int b) { return static_cast<std::size_t>((h * kWide + b) * kWide + a); };
    std::vector<BlockId> before(static_cast<std::size_t>(kWide * kWide * kTall));
    const auto each = [&](auto action) {
        for (int h = 0; h < kTall; ++h) {
            for (int b = 0; b < kWide; ++b) {
                for (int a = 0; a < kWide; ++a) {
                    action(a, h, b);
                }
            }
        }
    };
    const auto look = [&](int a, int h, int b) {
        const int bx = x + a - kReach, bz = z + b - kReach;
        return world.inside(bx, y + h, bz) ? world.get(bx, y + h, bz) : air;
    };
    each([&](int a, int h, int b) { before[index(a, h, b)] = look(a, h, b); });
    grow();
    // Branches may push leaves aside, but not masonry.
    each([&](int a, int h, int b) {
        const BlockId was = before[index(a, h, b)];
        if (was != air && look(a, h, b) != was && !world.state(was).contains("_leaves")) {
            world.set(x + a - kReach, y + h, z + b - kReach, was);
        }
    });
    std::vector<bool> joined(before.size());
    std::vector<std::array<int, 3>> open;
    const auto visit = [&](int a, int h, int b) {
        if (a < 0 || h < 0 || b < 0 || a >= kWide || h >= kTall || b >= kWide || joined[index(a, h, b)] || look(a, h, b) == before[index(a, h, b)]) {
            return;
        }
        joined[index(a, h, b)] = true;
        open.push_back({a, h, b});
    };
    visit(kReach, 0, kReach);
    while (!open.empty()) {
        const auto [a, h, b] = open.back();
        open.pop_back();
        // Corners count, for branches and fronds step diagonally.
        for (int dh = -1; dh <= 1; ++dh) {
            for (int db = -1; db <= 1; ++db) {
                for (int da = -1; da <= 1; ++da) {
                    if (std::abs(da) + std::abs(dh) + std::abs(db) <= 2) {
                        visit(a + da, h + dh, b + db);
                    }
                }
            }
        }
    }
    each([&](int a, int h, int b) {
        if (!joined[index(a, h, b)] && look(a, h, b) != before[index(a, h, b)]) {
            world.set(x + a - kReach, y + h, z + b - kReach, before[index(a, h, b)]);
        }
    });
}

}  // namespace

void plant_tree(World& world, int x, int y, int z, Tree kind, Rng rng) {
    grow_outdoors(world, x, y, z, [&] { grow_tree(world, x, y, z, kind, rng); });
}

namespace {

void raise_palm(World& world, int x, int y, int z, std::uint64_t seed) {
    const BlockId trunk = world.id("stripped_jungle_log[axis=y]"), ringed = world.id("jungle_log[axis=y]"), leaf = world.id("jungle_leaves[persistent=true]");
    const int height = 7 + static_cast<int>(seed % 4);
    for (int h = 0; h < height; ++h) {
        world.set(x, y + h, z, h % 3 == 2 ? ringed : trunk);
    }
    // Fronds arch up, out and down again; the diagonal ones are shorter.
    world.set(x, y + height, z, leaf);
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const bool diagonal = dx != 0 && dz != 0;
            for (int i = 1; (dx != 0 || dz != 0) && i <= (diagonal ? 2 : 4); ++i) {
                const int droop = i == 1 ? 0 : i - (diagonal ? 0 : 1);
                world.set_if_air(x + dx * i, y + height - droop, z + dz * i, leaf);
                if (diagonal || i > 1) {
                    world.set_if_air(x + dx * i, y + height - droop + 1, z + dz * i, leaf);
                }
                if (diagonal) {
                    world.set_if_air(x + dx * i, y + height - droop, z + dz * (i - 1), leaf);
                }
            }
        }
    }
}

}  // namespace

void grow_palm(World& world, int x, int y, int z, std::uint64_t seed) {
    grow_outdoors(world, x, y, z, [&] { raise_palm(world, x, y, z, seed); });
}

void Kit::palm(int u, int v, std::uint64_t seed, int h) const {
    if (empty(u, h + 1, v) && empty(u, h + 6, v)) {
        put(u, h, v, "grass_block[snowy=false]");
        grow_palm(*w_, x(u, v), y_ + h + 1, z(u, v), seed);
    }
}

void Kit::lamp(int u, int v, int height) const {
    put(u, 1, v, "polished_deepslate_wall");
    box(u, 2, v, u, height - 1, v, "iron_bars");
    put(u, height, v, "sea_lantern");
    put(u, height + 1, v, "smooth_stone_slab[type=bottom]");
}

void Kit::bench(int u, int h, int v, Side back, std::string_view family) const {
    const bool along_u = du(back) == 0;
    for (int i = 0; i < 2; ++i) {
        furnish(u + (along_u ? i : 0), h, v + (along_u ? 0 : i), stairs(family, back));
    }
}

int Kit::text_width(std::string_view words) { return static_cast<int>(words.size()) * 4 - 1; }

void Kit::text(int u, int h, int v, std::string_view words, std::string_view block) const {
    const BlockId paint = id(block);
    const int length = text_width(words);
    for (std::size_t n = 0; n < words.size(); ++n) {
        const auto letter = std::ranges::find(kLetters, words[n], &Letter::of);
        if (letter == kLetters.end()) {
            continue;
        }
        for (int row = 0; row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if (letter->rows[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] == '#') {
                    const int at = static_cast<int>(n) * 4 + column;
                    put(mirrored_ ? u + length - 1 - at : u + at, h + 4 - row, v, paint);  // a mirrored plot still reads left to right
                }
            }
        }
    }
}

void Kit::note_building(int u0, int v0, int u1, int v1, std::string_view what) const {
    const int ax = x(u0, v0), az = z(u0, v0), bx = x(u1, v1), bz = z(u1, v1);
    w_->notes().building(std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), y_, std::string(what));
}

void Kit::spot(std::string name, int u, int h, int v) const {
    w_->notes().place(x(u, v), y_ + h + 1, z(u, v), name);
    if (spots_ != nullptr) {
        spots_->push_back({std::move(name), x(u, v), y_ + h + 1, z(u, v)});
    }
}

namespace {

// Calls f(u, v, outwards, along, length) for every cell of a rectangle's walls; corners come up once for each side.
template <typename Each>
void round_walls(int u0, int v0, int u1, int v1, Each f) {
    for (int u = u0; u <= u1; ++u) {
        f(u, v0, Side::front, u - u0, u1 - u0 + 1);
        f(u, v1, Side::back, u - u0, u1 - u0 + 1);
    }
    for (int v = v0; v <= v1; ++v) {
        f(u0, v, Side::left, v - v0, v1 - v0 + 1);
        f(u1, v, Side::right, v - v0, v1 - v0 + 1);
    }
}

// Bays are spread evenly between the corners, so both ends of a wall look the same.
bool pier_at(int along, int length, int bay) {
    const int bays = std::max(1, static_cast<int>(std::lround(static_cast<double>(length - 1) / bay)));
    for (int n = 0; n <= bays; ++n) {
        if (along == n * (length - 1) / bays) {
            return true;
        }
    }
    return false;
}

}  // namespace

void storey(const Kit& kit, int u0, int v0, int u1, int v1, int h, int height, const Shell& shell) {
    const BlockId glass = kit.id(shell.glass), pier = kit.id(shell.pier), band = kit.id(shell.band), base = kit.id(shell.base);
    kit.box(u0 + 1, h, v0 + 1, u1 - 1, h, v1 - 1, shell.floor);
    kit.clear(u0 + 1, h + 1, v0 + 1, u1 - 1, h + height - 1, v1 - 1);
    kit.ring(u0, h, v0, u1, h, v1, band);
    round_walls(u0, v0, u1, v1, [&](int u, int v, Side out, int along, int length) {
        const bool solid = pier_at(along, length, shell.bay);
        for (int k = 1; k < height; ++k) {
            const bool window = !solid && k > shell.sill && k < height - 1;
            if (window) {
                kit.put(u, h + k, v, glass);
            } else if (h == 0 && k == 1) {
                kit.put(u, h + k, v, base);
            } else {
                kit.put(u, h + k, v, shell.wall);
            }
        }
        const int ou = u + du(out), ov = v + dv(out);
        for (int k = 0; k < height; ++k) {
            if (kit.empty(ou, h + k, ov)) {
                if (solid) {
                    kit.put(ou, h + k, ov, pier);
                } else if (k == 0 && h > 0) {
                    kit.put(ou, h + k, ov, kit.stairs(shell.trim, across(out), true));
                } else if (k == shell.sill && shell.sill > 0) {
                    kit.put(ou, h + k, ov, kit.stairs(shell.trim, across(out), true));
                }
            }
        }
    });
}

void ceiling_lights(const Kit& kit, int u0, int v0, int u1, int v1, int h, int every) {
    for (int v = v0 + 2 + (v1 - v0 - 4) % every / 2; v <= v1 - 2; v += every) {
        for (int u = u0 + 2 + (u1 - u0 - 4) % every / 2; u <= u1 - 2; u += every) {
            if (!kit.empty(u, h, v) && kit.empty(u, h - 1, v)) {
                kit.put(u, h, v, "sea_lantern");
            }
        }
    }
}

void flat_roof(const Kit& kit, int u0, int v0, int u1, int v1, int h, const Shell& shell, std::string_view surface) {
    kit.box(u0, h, v0, u1, h, v1, surface);
    kit.ring(u0, h, v0, u1, h, v1, shell.band);
    ceiling_lights(kit, u0, v0, u1, v1, h);
    round_walls(u0, v0, u1, v1, [&](int u, int v, Side out, int along, int length) {
        kit.put(u, h + 1, v, pier_at(along, length, shell.bay) ? Mix(kit.id(shell.pier)) : shell.wall);
        const int ou = u + du(out), ov = v + dv(out);
        if (kit.empty(ou, h, ov)) {
            kit.put(ou, h, ov, kit.stairs(shell.trim, across(out), true));
        }
    });
    for (const auto& [u, v] : {std::pair{u0, v0}, std::pair{u1, v0}, std::pair{u0, v1}, std::pair{u1, v1}}) {
        kit.put(u, h + 2, v, kit.id(shell.band));
    }
}

void grand_entrance(const Kit& kit, int u, int v, int h, const Shell& shell, int canopy) {
    const BlockId frame = kit.id(shell.band), glass = kit.id("glass");
    kit.box(u - 3, h + 1, v - 1, u + 3, h + 5, v - 1, air);
    for (int i = -3; i <= 3; ++i) {
        for (int k = 1; k <= 4; ++k) {
            kit.put(u + i, h + k, v, std::abs(i) == 3 || k == 4 ? frame : k == 3 || std::abs(i) == 2 ? glass : air);
        }
        if (canopy > 0) {
            for (int out = 1; out <= canopy; ++out) {
                kit.put(u + i, h + 4, v - out, out == canopy || std::abs(i) == 3 ? frame : kit.id(i == 0 && out % 2 == 1 ? "sea_lantern" : "smooth_quartz_slab[type=top]"));
            }
        }
    }
    kit.door(u - 1, h + 1, v, Side::back, shell.wood);
    kit.door(u, h + 1, v, Side::back, shell.wood, true);
    kit.door(u + 1, h + 1, v, Side::back, shell.wood, true);
    if (canopy > 2) {
        for (const int side : {-3, 3}) {
            kit.box(u + side, h + 1, v - canopy, u + side, h + 3, v - canopy, "iron_bars");
        }
    }
}

int corridor_building(const Kit& kit, const Wing& wing, const Shell& shell, std::string_view name, const std::function<void(const Room&)>& fit) {
    const auto [u0, v0, u1, v1, rises, room_width, front_rows] = wing;
    kit.note_building(u0, v0, u1, v1, name);
    int top = 0;
    for (const int rise : rises) {
        storey(kit, u0, v0, u1, v1, top, rise, shell);
        top += rise;
    }
    flat_roof(kit, u0, v0, u1, v1, top, shell);
    const int hall = v0 + front_rows + 1;   // wall between the front rooms and the corridor
    const int back = hall + 4;              // wall between the corridor and the back rooms
    const int middle = (u0 + u1) / 2;
    const int length = Kit::stairwell_length(rises);
    const int stair = middle - length / 2;
    kit.stairwell(stair, 0, back, rises, kit.id(shell.inner), "polished_andesite", true);

    // Rooms are laid out from the middle outwards, so the hall is central and the stairs come up opposite it.
    const auto cut = [&](int from, int to) {
        std::vector<std::pair<int, int>> spans;
        const int count = std::max(1, static_cast<int>(std::lround(static_cast<double>(to - from + 2) / (room_width + 1))));
        for (int n = 0; n < count; ++n) {
            spans.emplace_back(from + n * (to - from + 2) / count, from + (n + 1) * (to - from + 2) / count - 2);
        }
        return spans;
    };
    const int hall_half = std::max(3, room_width / 2);
    std::vector<std::pair<int, int>> front = cut(u0 + 1, middle - hall_half - 2);
    const std::size_t hall_index = front.size();
    front.emplace_back(middle - hall_half, middle + hall_half);
    for (const auto& s : cut(middle + hall_half + 2, u1 - 1)) {
        front.push_back(s);
    }
    std::vector<std::pair<int, int>> rear = cut(u0 + 1, stair - 1);
    for (const auto& s : cut(stair + length, u1 - 1)) {
        rear.push_back(s);
    }

    int h = 0;
    for (int floor = 0; floor < static_cast<int>(rises.size()); ++floor) {
        const int rise = rises[static_cast<std::size_t>(floor)];
        const auto wall = [&](int a, int b, int c, int d) {
            for (int v = b; v <= d; ++v) {
                for (int u = a; u <= c; ++u) {
                    for (int k = 1; k < rise; ++k) {
                        const bool stair_door = v == back && u == stair + 1 && k <= 2;
                        if (kit.empty(u, h + k, v) && !stair_door) {
                            kit.put(u, h + k, v, shell.inner);
                        }
                    }
                }
            }
        };
        const auto fill_row = [&](const std::vector<std::pair<int, int>>& spans, int a, int b, int door_v, bool at_front) {
            for (std::size_t n = 0; n < spans.size(); ++n) {
                const auto [s0, s1] = spans[n];
                const bool is_hall = at_front && n == hall_index && floor == 0;
                const int door_u = (s0 + s1) / 2;
                if (!is_hall) {
                    kit.door(door_u, h + 1, door_v, at_front ? Side::front : Side::back, shell.wood);
                    kit.spot(std::format("{} floor {} room", name, floor), door_u, h, at_front ? door_v - 1 : door_v + 1);
                    fit({s0, a, s1, b, h, rise, floor, static_cast<int>(n), at_front, door_u});
                }
            }
        };
        wall(u0 + 1, hall, u1 - 1, hall);
        wall(u0 + 1, back, u1 - 1, back);
        for (const auto& [s0, s1] : front) {
            wall(s1 + 1, v0 + 1, s1 + 1, hall - 1);
        }
        for (const auto& [s0, s1] : rear) {
            if (s1 + 1 != stair && s1 + 1 < u1) {
                wall(s1 + 1, back + 1, s1 + 1, v1 - 1);
            }
        }
        // The space behind the stairs belongs to the room on its left; close it on the right.
        if (back + 5 <= v1 - 1) {
            wall(stair + length - 1, back + 5, stair + length - 1, v1 - 1);
        }
        if (floor == 0) {
            kit.clear(middle - 2, h + 1, hall, middle + 2, h + 3, hall);
        }
        fill_row(front, v0 + 1, hall - 1, hall, true);
        fill_row(rear, back + 1, v1 - 1, back, false);
        ceiling_lights(kit, u0 + 1, hall - 1, u1 - 1, back + 1, h + rise, 6);
        ceiling_lights(kit, u0, v0, u1, v1, h + rise);
        for (int u = u0 + 4; u < u1 - 2; u += 9) {
            kit.furnish(u, h + 1, hall + 1, u % 2 == 0 ? "potted_fern" : "potted_azalea_bush");
        }
        h += rise;
    }
    grand_entrance(kit, middle, v0, 0, shell);
    // The reception desk, along one side of the hall with a place behind it.
    const int desk = middle + hall_half - 1;
    for (int v = v0 + 2; v <= hall - 2; ++v) {
        kit.clear(desk, 1, v, desk + 1, 2, v);
        kit.put(desk, 1, v, "dark_oak_planks");
    }
    kit.put(desk, 2, v0 + 2, "lantern[hanging=false]");
    const int clerk = (v0 + hall) / 2;
    kit.spot(std::format("work: {} reception", name), desk + 1, 0, clerk);
    kit.spot(std::format("queue: {} reception", name), desk - 1, 0, clerk);
    kit.spot(std::format("{} hall", name), middle, 0, v0 + 2);
    return top;
}

void roof_plant(const Kit& kit, int u0, int v0, int u1, int v1, int h, std::uint64_t seed) {
    for (int v = v0 + 3; v + 2 <= v1 - 2; v += 5) {
        for (int u = u0 + 3; u + 4 <= u1 - 2; u += 7) {
            bool free = true;
            for (int b = -1; b <= 3; ++b) {
                for (int a = -1; a <= 5; ++a) {
                    for (int k = 1; k <= 3; ++k) {
                        free = free && kit.empty(u + a, h + k, v + b);
                    }
                    free = free && !kit.empty(u + a, h, v + b);
                }
            }
            const std::uint64_t kind = hash_at(seed, u, 3, v) % 8;
            if (!free || kind == 0) {
                continue;
            }
            // Panels fill the half of the roof that the seed picks; the rest holds machines.
            if ((u < (u0 + u1) / 2) == (seed % 4 < 2)) {
                kit.box(u, h + 1, v, u + 4, h + 1, v + 1, "deepslate_tile_slab[type=bottom]");
            } else if (kind < 4) {
                air_conditioning(kit, u + 1, h, v);
            } else if (kind < 6) {
                kit.box(u, h + 1, v, u + 3, h + 1, v, "light_gray_concrete");  // a duct
                kit.put(u + 3, h + 2, v, "light_gray_concrete");
            } else {
                kit.box(u, h + 1, v, u + 2, h + 1, v + 1, "light_blue_stained_glass");
            }
        }
    }
}

void air_conditioning(const Kit& kit, int u, int h, int v) {
    for (int a = 0; a < 2; ++a) {
        for (int b = 0; b < 2; ++b) {
            kit.furnish(u + a, h + 1, v + b, "iron_block");
            kit.furnish(u + a, h + 2, v + b, kit.facing("iron_trapdoor", Side::front, "half=bottom,open=false"));
        }
    }
}

}  // namespace metro
