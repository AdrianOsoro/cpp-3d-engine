#include "detail/trees.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace nature {

namespace {

struct Spot {
    double x, y, z;
};

class Grower {
public:
    Grower(World& world, int x, int y, int z, Rng rng) : w_(world), x_(x), y_(y), z_(z), rng_(rng), seed_(rng_.bits()) {}

    void grow(WildTree kind) {
        switch (kind) {
            case WildTree::old_oak: broad("oak", "oak", rng_.pick(6, 9), 5.2, 5, 2.9, 0); break;
            case WildTree::beech: beech(); break;
            case WildTree::giant_oak: broad("oak", "oak", rng_.pick(13, 17), 9, 9, 4.1, 1); break;
            case WildTree::tall_birch: birch(rng_.pick(12, 17)); break;
            case WildTree::young_birch: birch(rng_.pick(6, 9)); break;
            case WildTree::scots_pine: scots_pine(); break;
            case WildTree::dark_spruce: spruce(rng_.pick(14, 22), 4.4, 0); break;
            case WildTree::giant_spruce: spruce(rng_.pick(30, 38), 6.6, 1); break;
            case WildTree::small_spruce: spruce(rng_.pick(5, 9), 2.7, 0); break;
            case WildTree::blossom: broad("cherry", "cherry", rng_.pick(5, 7), 4.4, 5, 2.7, 0); break;
            case WildTree::maple_red: broad("dark_oak", "red_poplar", rng_.pick(6, 9), 3.6, 4, 2.7, 0); break;
            case WildTree::maple_orange: broad("dark_oak", "orange_poplar", rng_.pick(6, 9), 3.6, 4, 2.7, 0); break;
            case WildTree::maple_yellow: broad("poplar", "yellow_poplar", rng_.pick(6, 9), 3.4, 4, 2.6, 0); break;
            case WildTree::poplar: poplar(); break;
            case WildTree::jungle: jungle(rng_.pick(10, 16), 0); break;
            case WildTree::giant_jungle: jungle(rng_.pick(25, 32), 1); break;
            case WildTree::bamboo: bamboo(); break;
            case WildTree::dead: dead(); break;
            case WildTree::shrub: shrub("oak"); break;
            case WildTree::juniper: shrub("spruce"); break;
            case WildTree::willow: willow(); break;
            case WildTree::alder: alder(); break;
        }
    }

private:
    BlockId leaves(std::string_view wood) { return w_.id(std::string(wood) + "_leaves[persistent=true]"); }
    BlockId log(std::string_view wood, char axis = 'y') { return w_.id(std::string(wood) + "_log[axis=" + axis + "]"); }

    void crown(const Spot& at, double across, double high, BlockId leaf, double ragged = 0.45) {
        const std::uint64_t own = seed_ ^ static_cast<std::uint64_t>(++crowns_);
        for (int y = static_cast<int>(at.y - high) - 1; y <= static_cast<int>(at.y + high) + 1; ++y) {
            for (int z = static_cast<int>(at.z - across) - 1; z <= static_cast<int>(at.z + across) + 1; ++z) {
                for (int x = static_cast<int>(at.x - across) - 1; x <= static_cast<int>(at.x + across) + 1; ++x) {
                    const double a = (x - at.x) / across, b = (y - at.y) / high, c = (z - at.z) / across;
                    // Flatter below than above, as crowns are.
                    const double d = a * a + c * c + b * b * (b < 0 ? 1.7 : 1.0);
                    if (d < 0.62 || d < 0.75 + ragged * unit_at(own, x, y, z)) {
                        w_.set_if_air(x, y, z, leaf);
                    }
                }
            }
        }
    }

    // A branch or trunk from one spot to another, each block lying along it.
    void limb(const Spot& from, const Spot& to, std::string_view wood, bool thick = false) {
        const double lx = to.x - from.x, ly = to.y - from.y, lz = to.z - from.z;
        const double longest = std::max({std::abs(lx), std::abs(ly), std::abs(lz), 1.0});
        const char axis = std::abs(ly) >= std::max(std::abs(lx), std::abs(lz)) * 0.8 ? 'y' : std::abs(lx) > std::abs(lz) ? 'x' : 'z';
        const BlockId block = log(wood, axis);
        const int steps = static_cast<int>(longest * 1.5) + 1;
        for (int i = 0; i <= steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int x = static_cast<int>(std::lround(from.x + lx * t)), y = static_cast<int>(std::lround(from.y + ly * t)), z = static_cast<int>(std::lround(from.z + lz * t));
            w_.set(x, y, z, block);
            if (thick) {
                w_.set(x + 1, y, z, block);
                w_.set(x, y, z + 1, block);
                w_.set(x + 1, y, z + 1, block);
            }
        }
    }

    // Trunks and roots reach down to the ground on a slope.
    void foot(int x, int z, BlockId block, int most = 5) {
        for (int k = 1; k <= most && w_.inside(x, y_ - k, z) && is_soft(w_.get(x, y_ - k, z)); ++k) {
            w_.set(x, y_ - k, z, block);
        }
    }
    bool is_soft(BlockId id) const { return id == air || w_.state(id) == "minecraft:short_grass" || w_.state(id) == "minecraft:fern"; }

    void roots(std::string_view wood, int width, double chance) {
        const BlockId bark = w_.id(std::string(wood) + "_wood[axis=y]");
        for (int side = -1; side <= width + 1; ++side) {
            for (const auto& [x, z] : {std::pair{side, -1}, {side, width + 1}, {-1, side}, {width + 1, side}}) {
                const bool corner = (x < 0 || x > width) && (z < 0 || z > width);
                if (corner || unit_at(seed_, x, 7, z) > chance) {
                    continue;
                }
                const int high = unit_at(seed_, x, 8, z) < 0.35 ? 2 : 1;
                for (int k = 0; k < high; ++k) {
                    w_.set(x_ + x, y_ + k, z_ + z, bark);
                }
                foot(x_ + x, z_ + z, bark);
            }
        }
    }

    // Spreading limbs that each carry their own cloud of leaves; `wide` is 1 for a trunk of two by two.
    void broad(std::string_view wood, std::string_view leaf_name, int height, double reach, int limbs, double cloud, int wide) {
        const BlockId leaf = leaves(leaf_name), trunk = log(wood);
        const double lean_x = wide != 0 ? 0 : rng_.range(-0.16, 0.16), lean_z = wide != 0 ? 0 : rng_.range(-0.16, 0.16);
        const Spot base{x_ + 0.0, y_ + 0.0, z_ + 0.0};
        const Spot top{x_ + lean_x * height, y_ + height - 1.0, z_ + lean_z * height};
        limb(base, top, wood, wide != 0);
        for (int i = 0; i <= wide; ++i) {
            for (int k = 0; k <= wide; ++k) {
                foot(x_ + i, z_ + k, trunk);
            }
        }
        roots(wood, wide, wide != 0 ? 0.8 : 0.3);
        const double turn = rng_.range(0, 6.28);
        for (int i = 0; i < limbs; ++i) {
            const double angle = turn + i * 2 * std::numbers::pi / limbs + rng_.range(-0.3, 0.3);
            const double out = reach * rng_.range(0.6, 1.0);
            const double from = height * rng_.range(0.5, 0.95);
            const Spot start{lerp(base.x, top.x, from / height), y_ + from, lerp(base.z, top.z, from / height)};
            const Spot elbow{start.x + std::cos(angle) * out * 0.55, start.y + rng_.range(0.8, 2.2), start.z + std::sin(angle) * out * 0.55};
            const Spot end{start.x + std::cos(angle + 0.25) * out, elbow.y + rng_.range(0.3, 2.0) + wide, start.z + std::sin(angle + 0.25) * out};
            limb(start, elbow, wood);
            limb(elbow, end, wood);
            const double size = cloud * rng_.range(0.8, 1.1);
            crown({end.x, end.y + 0.7, end.z}, size, size * 0.68, leaf);
        }
        crown({top.x, top.y + 1.8, top.z}, cloud * 1.12, cloud * 0.85, leaf);
    }

    // Smooth grey trunks, bare up to a high dome of leaves.
    void beech() {
        const int height = rng_.pick(11, 16);
        const Spot top{x_ + rng_.range(-1, 1), y_ + height - 1.0, z_ + rng_.range(-1, 1)};
        limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, "pale_oak");
        foot(x_, z_, log("pale_oak"));
        roots("pale_oak", 0, 0.45);
        const BlockId leaf = leaves("oak");
        const double turn = rng_.range(0, 6.28);
        for (int i = 0; i < 5; ++i) {
            const double angle = turn + i * 1.257, out = rng_.range(2.0, 3.7);
            const Spot end{top.x + std::cos(angle) * out, top.y + rng_.range(-3.6, 0.6), top.z + std::sin(angle) * out};
            limb({top.x, end.y - 2.2, top.z}, end, "pale_oak");
            crown({end.x, end.y + 0.8, end.z}, rng_.range(2.3, 3.0), rng_.range(1.6, 2.1), leaf);
        }
        crown({top.x, top.y + 1.5, top.z}, 3.0, 2.4, leaf);
    }

    void birch(int height) {
        const Spot top{x_ + rng_.range(-1.2, 1.2), y_ + height - 1.0, z_ + rng_.range(-1.2, 1.2)};
        limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, "birch");
        foot(x_, z_, log("birch"));
        const BlockId leaf = leaves("birch");
        const int tiers = height / 3;
        for (int i = 0; i < tiers; ++i) {
            const double t = static_cast<double>(i) / tiers, angle = rng_.range(0, 6.28);
            const double y = top.y + 1.2 - t * height * 0.62;
            const double cx = lerp(top.x, x_, t * 0.62) + std::cos(angle) * 0.9, cz = lerp(top.z, z_, t * 0.62) + std::sin(angle) * 0.9;
            crown({cx, y, cz}, 1.3 + 1.1 * std::sin((t * 0.8 + 0.12) * std::numbers::pi), 1.5, leaf, 0.6);
        }
    }

    // A tall bare trunk under a flat, uneven crown.
    void scots_pine() {
        const int height = rng_.pick(14, 21);
        const Spot top{x_ + rng_.range(-1.8, 1.8), y_ + height - 1.0, z_ + rng_.range(-1.8, 1.8)};
        limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, "spruce");
        foot(x_, z_, log("spruce"));
        const BlockId leaf = leaves("spruce");
        const int limbs = rng_.pick(3, 5);
        const double turn = rng_.range(0, 6.28);
        for (int i = 0; i < limbs; ++i) {
            const double angle = turn + i * 6.283 / limbs, out = rng_.range(1.6, 3.2), low = rng_.range(0, height * 0.32);
            const double t = 1 - low / height;
            const Spot start{lerp(x_, top.x, t), top.y - low - 1, lerp(z_, top.z, t)};
            const Spot end{start.x + std::cos(angle) * out, start.y + 1.6, start.z + std::sin(angle) * out};
            limb(start, end, "spruce");
            crown({end.x, end.y + 0.6, end.z}, rng_.range(1.9, 2.6), 1.15, leaf);
        }
        crown({top.x, top.y + 0.9, top.z}, 2.6, 1.6, leaf);
        // A few dead stubs lower down.
        for (int i = 0; i < 2; ++i) {
            const Dir d = all_dirs[rng_.pick(0, 3)];
            const int h = rng_.pick(height / 4, height / 2);
            const double t = static_cast<double>(h) / height;
            w_.set_if_air(static_cast<int>(std::lround(lerp(x_, top.x, t))) + dx(d), y_ + h, static_cast<int>(std::lround(lerp(z_, top.z, t))) + dz(d),
                          log("spruce", dx(d) != 0 ? 'x' : 'z'));
        }
    }

    // Drooping tiers down to near the ground.
    void spruce(int height, double widest, int wide) {
        const BlockId leaf = leaves("spruce"), trunk = log("spruce");
        const double mid = wide * 0.5;
        const int bare = wide != 0 ? height / 5 : rng_.pick(1, 3);
        const int reach = static_cast<int>(widest) + 1;
        int tier = 0;
        for (int h = height + 2; h >= bare; --h, ++tier) {
            const double t = static_cast<double>(height + 2 - h) / (height + 2 - bare);
            const int beat = tier % 4;
            const double r = (0.4 + (widest - 0.4) * std::pow(t, 0.8)) * (beat == 0 ? 0.5 : beat == 1 ? 0.72 : beat == 2 ? 0.9 : 1.06);
            for (int oz = -reach; oz <= reach + wide; ++oz) {
                for (int ox = -reach; ox <= reach + wide; ++ox) {
                    const double angle = std::atan2(oz - mid, ox - mid);
                    // Boughs stick out in some directions and leave gaps in others.
                    const double bough = 0.82 + 0.3 * noise2(seed_, std::cos(angle) * 2.2 + h * 0.13 + 50, std::sin(angle) * 2.2 + 50);
                    if (std::hypot(ox - mid, oz - mid) < r * bough + 0.3 * unit_at(seed_, ox, h, oz)) {
                        w_.set_if_air(x_ + ox, y_ + h, z_ + oz, leaf);
                    }
                }
            }
        }
        for (int i = 0; i <= wide; ++i) {
            for (int k = 0; k <= wide; ++k) {
                for (int h = 0; h < height - (i + k) * 2; ++h) {
                    w_.set(x_ + i, y_ + h, z_ + k, trunk);
                }
                foot(x_ + i, z_ + k, trunk);
            }
        }
        if (wide != 0) {
            roots("spruce", wide, 0.75);
        }
    }

    void poplar() {
        const int height = rng_.pick(12, 19);
        const BlockId leaf = leaves(rng_.chance(0.7) ? "yellow_poplar" : "orange_poplar");
        for (int h = 2; h <= height + 1; ++h) {
            const double t = static_cast<double>(h - 2) / (height - 1);
            const double r = 0.5 + 1.75 * std::pow(std::sin(std::min(1.0, t * 0.92 + 0.12) * std::numbers::pi), 0.7);
            for (int oz = -2; oz <= 2; ++oz) {
                for (int ox = -2; ox <= 2; ++ox) {
                    if (std::hypot(ox, oz) < r + 0.5 * unit_at(seed_, ox, h, oz) - 0.2) {
                        w_.set_if_air(x_ + ox, y_ + h, z_ + oz, leaf);
                    }
                }
            }
        }
        for (int h = 0; h < height - 1; ++h) {
            w_.set(x_, y_ + h, z_, log("poplar"));
        }
        foot(x_, z_, log("poplar"));
    }

    void jungle(int height, int wide) {
        const BlockId leaf = leaves("jungle");
        const Spot top{x_ + 0.0, y_ + height - 1.0, z_ + 0.0};
        limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, "jungle", wide != 0);
        for (int i = 0; i <= wide; ++i) {
            for (int k = 0; k <= wide; ++k) {
                foot(x_ + i, z_ + k, log("jungle"));
            }
        }
        roots("jungle", wide, wide != 0 ? 0.9 : 0.4);
        const int limbs = wide != 0 ? 7 : 3;
        for (int i = 0; i < limbs; ++i) {
            const double angle = i * 2.4 + rng_.range(0, 0.8), out = wide != 0 ? rng_.range(3.5, 6.5) : rng_.range(1.5, 2.8);
            const double y = top.y - (wide != 0 ? i * 2.3 : i * 1.2);
            const Spot end{top.x + std::cos(angle) * out, y + 1, top.z + std::sin(angle) * out};
            limb({top.x, y - 1, top.z}, end, "jungle");
            crown({end.x, end.y + 0.8, end.z}, wide != 0 ? 3.0 : 2.3, 1.4, leaf);
        }
        crown({top.x, top.y + 1.4, top.z}, wide != 0 ? 4.4 : 3.1, wide != 0 ? 2.2 : 1.8, leaf);
        // Creepers down the trunk.
        for (const Dir d : all_dirs) {
            const std::string vine = "vine[" + std::string(name_of(opposite(d))) + "=true]";
            const int across = rng_.pick(0, wide), from = rng_.pick(2, height / 2), to = std::min(height - 4, from + rng_.pick(2, height / 2));
            for (int h = from; h <= to; ++h) {
                const int ox = dx(d) != 0 ? (dx(d) > 0 ? wide + 1 : -1) : across, oz = dz(d) != 0 ? (dz(d) > 0 ? wide + 1 : -1) : across;
                w_.set_if_air(x_ + ox, y_ + h, z_ + oz, w_.id(vine));
            }
        }
    }

    // A clump; every stem has its full growth.
    void bamboo() {
        const BlockId stem = w_.id("bamboo[age=1,leaves=none,stage=1]"), small = w_.id("bamboo[age=1,leaves=small,stage=1]"), large = w_.id("bamboo[age=1,leaves=large,stage=1]");
        for (int oz = -2; oz <= 2; ++oz) {
            for (int ox = -2; ox <= 2; ++ox) {
                if (unit_at(seed_, ox, 0, oz) > 0.42) {
                    continue;
                }
                const int gx = x_ + ox, gz = z_ + oz;
                int y = y_ + 2;
                while (y > y_ - 3 && w_.get(gx, y - 1, gz) == air) {
                    --y;
                }
                const BlockId under = w_.get(gx, y - 1, gz);
                if (under == air || w_.get(gx, y, gz) != air || !holds_bamboo(under)) {
                    continue;
                }
                const int height = 8 + static_cast<int>(unit_at(seed_, ox, 1, oz) * 7);
                for (int h = 0; h < height; ++h) {
                    w_.set_if_air(gx, y + h, gz, h >= height - 2 ? large : h == height - 3 ? small : stem);
                }
            }
        }
    }
    bool holds_bamboo(BlockId id) const {
        const std::string& state = w_.state(id);
        return state.starts_with("minecraft:grass_block") || state.starts_with("minecraft:podzol") || state == "minecraft:moss_block" || state == "minecraft:coarse_dirt" ||
               state == "minecraft:dirt" || state == "minecraft:rooted_dirt";
    }

    void dead() {
        const int height = rng_.pick(5, 10);
        const Spot top{x_ + rng_.range(-1.2, 1.2), y_ + height - 1.0, z_ + rng_.range(-1.2, 1.2)};
        const std::string_view wood = rng_.chance(0.5) ? "stripped_spruce" : "spruce";
        limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, wood);
        foot(x_, z_, log(wood));
        const int limbs = rng_.pick(1, 3);
        for (int i = 0; i < limbs; ++i) {
            const double angle = rng_.range(0, 6.28), t = rng_.range(0.45, 0.9);
            const Spot start{lerp(x_, top.x, t), y_ + height * t, lerp(z_, top.z, t)};
            limb(start, {start.x + std::cos(angle) * 2.3, start.y + 1.6, start.z + std::sin(angle) * 2.3}, wood);
        }
    }

    void shrub(std::string_view wood) {
        crown({x_ + 0.0, y_ + 0.3, z_ + 0.0}, rng_.range(1.0, 1.7), rng_.range(0.9, 1.5), leaves(wood), 0.7);
        w_.set(x_, y_, z_, log(wood));
        foot(x_, z_, log(wood));
    }

    void willow() {
        const int height = rng_.pick(6, 8);
        const Spot top{x_ + rng_.range(-1.5, 1.5), y_ + height - 1.0, z_ + rng_.range(-1.5, 1.5)};
        limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, "mangrove");
        foot(x_, z_, log("mangrove"));
        roots("mangrove", 0, 0.5);
        const BlockId leaf = leaves("mangrove");
        for (int i = 0; i < 5; ++i) {
            const double angle = i * 1.257 + rng_.range(-0.3, 0.3), out = rng_.range(2.2, 3.4);
            const Spot end{top.x + std::cos(angle) * out, top.y + 0.8, top.z + std::sin(angle) * out};
            limb(top, end, "mangrove");
            crown({end.x, end.y + 0.6, end.z}, 2.2, 1.5, leaf);
            // Hanging twigs.
            for (int k = 0; k < 7; ++k) {
                const int hx = static_cast<int>(std::lround(end.x + rng_.range(-2.2, 2.2))), hz = static_cast<int>(std::lround(end.z + rng_.range(-2.2, 2.2)));
                const int length = rng_.pick(2, 5);
                for (int h = 0; h < length; ++h) {
                    if (static_cast<int>(end.y) - h > y_) {
                        w_.set_if_air(hx, static_cast<int>(end.y) - h, hz, leaf);
                    }
                }
            }
        }
        crown({top.x, top.y + 1.6, top.z}, 3.0, 1.8, leaf);
    }

    // Several thin stems from one root, as by water.
    void alder() {
        const BlockId leaf = leaves("dark_oak");
        const int stems = rng_.pick(2, 3);
        for (int i = 0; i < stems; ++i) {
            const double angle = i * 6.283 / stems + rng_.range(0, 1);
            const int height = rng_.pick(6, 9);
            const Spot top{x_ + std::cos(angle) * 2.0, y_ + height - 1.0, z_ + std::sin(angle) * 2.0};
            limb({x_ + 0.0, y_ + 0.0, z_ + 0.0}, top, "dark_oak");
            crown({top.x, top.y + 0.4, top.z}, 1.9, 2.4, leaf, 0.6);
        }
        foot(x_, z_, log("dark_oak"));
    }

    World& w_;
    int x_, y_, z_;
    Rng rng_;
    std::uint64_t seed_;
    int crowns_ = 0;
};

}  // namespace

int reach_of(WildTree kind) {
    switch (kind) {
        case WildTree::giant_oak: return 15;
        case WildTree::giant_jungle: return 11;
        case WildTree::old_oak: return 9;
        case WildTree::giant_spruce: return 9;
        case WildTree::blossom:
        case WildTree::beech: return 8;
        case WildTree::poplar:
        case WildTree::shrub:
        case WildTree::juniper:
        case WildTree::bamboo:
        case WildTree::small_spruce: return 4;
        default: return 7;
    }
}

void grow_wild_tree(World& world, int x, int y, int z, WildTree kind, Rng rng) { Grower(world, x, y, z, rng).grow(kind); }

}  // namespace nature
