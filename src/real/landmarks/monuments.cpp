// Statues, fountains, memorials and works of art where the map has them, with their titles.
//
// The monuments of the nineteenth and early twentieth century are drawn one by one after descriptions of the city's
// collection and the heritage register. Works of living or recent artists are not copied: at their places stand shapes of
// our own of the same sort.
#include <array>
#include <cmath>
#include <functional>
#include <string_view>

#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

// A place to build on. `right` and `front` count from the middle as someone standing behind the figure sees it.
struct Place {
    World& world;
    int x, y, z;  // y: the ground
    Dir out;      // the way it looks
    std::uint64_t seed;

    void put(int right, int h, int front, std::string_view block) const {
        const Dir r = turn(out, 1);
        world.set(x + right * dx(r) + front * dx(out), y + h, z + right * dz(r) + front * dz(out), world.id(block));
    }
    Place at(int right, int h, int front) const {
        const Dir r = turn(out, 1);
        return {world, x + right * dx(r) + front * dx(out), y + h, z + right * dz(r) + front * dz(out), out, seed};
    }
    // Courses of masonry, each a square of this half width.
    int courses(int from, std::initializer_list<int> halves, std::string_view stone) const {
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
};

struct Stuff {
    std::string full, cut;  // `cut` has stairs and slabs
};
Stuff bronze(std::string_view age) { return {"waxed_" + std::string(age) + "_copper", "waxed_" + std::string(age) + "_cut_copper"}; }
const Stuff kMarble{"smooth_quartz", "smooth_quartz"};

enum class Pose { still, reaching, holding_up };

void standing(const Place& p, const Stuff& s, Pose pose = Pose::still) {
    const Dir r = turn(p.out, 1);
    p.put(0, 0, 0, s.cut);
    p.put(0, 1, 0, s.full);
    p.put(-1, 1, 0, stair(s.cut, r, true));
    p.put(0, 2, 0, slab(s.cut));
    if (pose == Pose::reaching) {
        p.put(1, 1, 0, s.cut);
        p.put(1, 1, 1, stair(s.cut, opposite(p.out), true));
    } else if (pose == Pose::holding_up) {
        p.put(1, 1, 0, stair(s.cut, opposite(r)));
        p.put(1, 2, 0, s.cut);
    } else {
        p.put(1, 1, 0, stair(s.cut, opposite(r), true));
    }
}

void seated(const Place& p, const Stuff& s) {
    p.put(0, 0, 0, s.full);
    p.put(0, 0, 1, stair(s.cut, opposite(p.out)));
    p.put(0, 1, 0, s.full);
    p.put(0, 2, 0, slab(s.cut));
}

void rider(const Place& p, const Stuff& s) {
    for (const int leg : {-1, 1}) {
        p.put(0, 0, leg, s.cut);
    }
    for (int f = -1; f <= 1; ++f) {
        p.put(0, 1, f, s.full);
    }
    p.put(0, 1, -2, stair(s.cut, p.out, true));
    p.put(0, 2, 2, s.cut);
    p.put(0, 2, 3, slab(s.cut, true));
    p.put(0, 1, 2, stair(s.cut, opposite(p.out), true));
    p.put(0, 2, 0, s.full);
    p.put(0, 3, 0, s.cut);
    p.put(0, 4, 0, slab(s.cut));
}

void plaque(const Place& p, int half, int h, std::string_view title) {
    std::array<std::string, 4> lines;
    constexpr std::size_t kWide = 15;
    std::size_t line = 0;
    while (!title.empty() && line < lines.size()) {
        const std::size_t end = std::min(title.find(' '), title.size());
        std::string word(title.substr(0, std::min(end, kWide)));
        if (!lines[line].empty() && lines[line].size() + 1 + word.size() > kWide && ++line == lines.size()) {
            break;
        }
        lines[line] += (lines[line].empty() ? "" : " ") + word;
        title.remove_prefix(std::min(end + 1, title.size()));
    }
    const Place at = p.at(0, h, half + 1);
    if (at.world.inside(at.x, at.y, at.z)) {
        at.put(0, 0, 0, "dark_oak_wall_sign[facing=" + std::string(name_of(p.out)) + ",waterlogged=false]");
        ::SignText text;
        text.front.lines = lines;
        text.front.ink = Dye::white;
        at.world.write_on(at.x, at.y, at.z, text);
    }
}

void obelisk(const Place& p, std::string_view stone, int high) {
    const int foot = p.courses(1, {2, 1, 1}, stone);
    for (int h = foot; h < foot + high; ++h) {
        p.put(0, h, 0, stone);
    }
    p.put(0, foot + high, 0, "andesite_wall");
}

void bowl_fountain(const Place& p, int radius, int tiers, const std::string& stone) {
    for (int a = -radius; a <= radius; ++a) {
        for (int b = -radius; b <= radius; ++b) {
            const double off = std::hypot(a, b);
            if (off <= radius + 0.3) {
                p.put(a, 0, b, "smooth_stone");
                p.put(a, 1, b, off > radius - 0.8 ? stone : "water[level=0]");
            }
        }
    }
    int h = 1;
    for (int tier = tiers; tier > 0; --tier) {
        p.put(0, h, 0, stone);
        p.put(0, h + 1, 0, stone);
        for (int a = -tier + 1; a < tier; ++a) {
            for (int b = -tier + 1; b < tier; ++b) {
                if (std::abs(a) + std::abs(b) <= tier && tier > 1) {
                    p.put(a, h + 2, b, slab(stone, true));
                }
            }
        }
        p.put(0, h + 2, 0, stone);
        h += 3;
    }
    p.put(0, h, 0, slab(stone));
}

// The monuments with a drawing of their own. `reach` is how far from its middle one needs room.
struct Known {
    std::string_view name;
    int reach;
    std::function<void(const Place&)> draw;
};

const std::vector<Known>& known_ones() {
    static const Stuff kOld = bronze("weathered"), kBrown = bronze("exposed"), kGreen = bronze("oxidized");
    const auto on_plinth = [](std::initializer_list<int> halves, std::string_view stone, const Stuff& s, Pose pose) {
        const std::vector<int> courses(halves);
        return [courses, stone, s, pose](const Place& p) {
            int h = 1;
            for (const int half : courses) {
                h = p.courses(h, {half}, stone);
            }
            standing(p.at(0, h, 0), s, pose);
        };
    };
    static const std::vector<Known> kKnown{
        // Summers, 1865: Burke stands with his arm on the shoulder of Wills, who sits; granite with four reliefs.
        {"Burke and Wills Monument", 2, [](const Place& p) {
             const int h = p.courses(1, {2, 1, 1, 1}, "polished_granite");
             for (const int side : {-1, 1}) {
                 p.put(side, 3, 0, "waxed_exposed_cut_copper");
                 p.put(0, 3, side, "waxed_exposed_cut_copper");
             }
             standing(p.at(0, h, 0), kOld, Pose::still);
             seated(p.at(1, h, 0), kOld);
             p.put(1, h + 1, 1, slab(kOld.cut));  // the journal
         }},
        // Web Gilbert, 1925: Flinders in the bow of a boat that two seamen beach.
        {"Matthew Flinders", 3, [](const Place& p) {
             const int h = p.courses(1, {2, 2, 1}, "polished_granite");
             for (int f = -2; f <= 1; ++f) {
                 p.put(0, h, f, kBrown.cut);
                 for (const int side : {-1, 1}) {
                     p.put(side, h, f, stair(kBrown.cut, turn(p.out, side == 1 ? 3 : 1), true));
                 }
             }
             p.put(0, h, 2, stair(kBrown.cut, opposite(p.out), true));
             p.put(0, h + 1, 2, slab(kBrown.cut));
             standing(p.at(0, h + 1, 0), kBrown);
             for (const int side : {-2, 2}) {
                 p.put(side, 3, -1, kBrown.cut);
                 p.put(side, 4, -1, stair(kBrown.cut, p.out));
                 p.put(side, 5, -1, slab(kBrown.cut));
             }
         }},
        // Before the library, 1887.
        {"Sir Redmond Barry", 1, on_plinth({1, 1, 0, 0}, "polished_granite", kOld, Pose::reaching)},
        // White, 1907: the Queen in Carrara marble, below her four young women and lions, on Harcourt granite.
        {"Queen Victoria Memorial", 4, [](const Place& p) {
             int h = p.courses(1, {4, 3}, "polished_andesite");
             for (const auto& [r, f] : {std::pair{0, 2}, {0, -2}, {2, 0}, {-2, 0}}) {
                 p.put(r, h, f, "polished_andesite");
                 standing(p.at(r, h + 1, f), kMarble);
             }
             for (const int side : {-3, 3}) {
                 p.put(side, h, 3, "smooth_quartz");
                 p.put(side, h, 2, stair("smooth_quartz", p.out));
             }
             h = p.courses(h, {1, 1, 1, 1, 0}, "polished_andesite");
             for (int a = -1; a <= 1; ++a) {
                 p.put(a, h, 0, "smooth_quartz");  // the wide robe
             }
             standing(p.at(0, h + 1, 0), kMarble, Pose::reaching);
             p.put(0, h + 4, 0, "gold_block");
         }},
        // Fremiet's Maid of Orleans with her banner.
        {"Joan of Arc", 3, [](const Place& p) {
             const int h = p.courses(1, {2, 1, 1}, "polished_diorite");
             rider(p.at(0, h, 0), kBrown);
             for (int k = 2; k <= 6; ++k) {
                 p.put(1, h + k, 0, "iron_bars");
             }
             p.put(1, h + 6, -1, kBrown.cut);
         }},
        // Boehm, 1888: the saint strikes down at the dragon under his horse.
        {"St George and the Dragon", 3, [](const Place& p) {
             const int h = p.courses(1, {2, 2, 1}, "polished_granite");
             for (int f = -2; f <= 2; ++f) {
                 p.put(f % 2, h, f, kGreen.cut);
             }
             p.put(1, h + 1, 2, stair(kGreen.cut, p.out));
             rider(p.at(0, h + 1, 0), kOld);
             for (int k = 1; k <= 4; ++k) {
                 p.put(1, h + k + 1, 1, "iron_bars");
             }
         }},
        {"King Edward VII", 3, [](const Place& p) {
             const int h = p.courses(1, {3, 2, 1, 1, 1, 1}, "polished_granite");
             rider(p.at(0, h, 0), kOld);
         }},
        {"Marquis of Linlithgow", 3, [](const Place& p) {
             const int h = p.courses(1, {3, 2, 1, 1, 1}, "polished_andesite");
             rider(p.at(0, h, 0), kGreen);
         }},
        {"Sir John Monash", 3, [](const Place& p) {
             const int h = p.courses(1, {3, 1, 1, 1}, "polished_granite");
             rider(p.at(0, h, 0), kOld);
         }},
        {"Sir William John Clarke", 2, on_plinth({2, 1, 1, 0, 0}, "polished_granite", kOld, Pose::still)},
        {"George Higinbotham", 1, on_plinth({1, 1, 0, 0}, "polished_granite", kOld, Pose::still)},
        {"Robert Burns", 1, on_plinth({1, 1, 0, 0}, "polished_andesite", kGreen, Pose::still)},
        {"Ormond Statue", 1, on_plinth({1, 1, 0, 0}, "polished_granite", kOld, Pose::reaching)},
        {"John Wesley", 1, on_plinth({1, 0, 0}, "polished_diorite", kGreen, Pose::holding_up)},
        {"FitzGibbon", 1, on_plinth({1, 1, 0, 0}, "polished_andesite", kOld, Pose::still)},
        // The poet sits with a book, his saddle under the chair.
        {"Adam Lindsay Gordon", 1, [](const Place& p) {
             const int h = p.courses(1, {1, 1, 0}, "polished_granite");
             p.put(0, h - 1, 1, "polished_granite");
             seated(p.at(0, h, 0), kOld);
         }},
        // The general with his cane and one foot on a broken gun.
        {"General Charles Gordon", 1, [](const Place& p) {
             const int h = p.courses(1, {1, 1, 0, 0}, "polished_andesite");
             standing(p.at(0, h, 0), kOld, Pose::reaching);
             p.put(0, h, 1, slab(kOld.cut));
             p.put(0, h - 1, 1, "polished_andesite");
         }},
        {"Edith Cavell", 1, [](const Place& p) {
             const int h = p.courses(1, {1, 0, 0}, "polished_granite");
             p.put(0, h, 0, "smooth_quartz");
             p.put(0, h + 1, 0, "smooth_quartz_slab[type=bottom,waterlogged=false]");
         }},
        // A granite column with the three eights and a globe on it, 1903.
        {"Eight Hour Day", 2, [](const Place& p) {
             const int h = p.courses(1, {2, 1, 1}, "polished_granite");
             for (int k = h; k < h + 6; ++k) {
                 p.put(0, k, 0, "polished_granite");
             }
             p.put(0, h + 6, 0, "gold_block");
             p.put(0, h + 7, 0, "waxed_weathered_cut_copper");
         }},
        {"Pioneer Monument", 2, [](const Place& p) { obelisk(p, "cut_sandstone", 7); }},
        {"South African War Memorial", 2, [](const Place& p) { obelisk(p, "polished_andesite", 9); }},
        // Bowles: a tall pillar; six men carry a fallen one on their shoulders at its top.
        {"Cenotaph", 2, [](const Place& p) {
             if (p.seed == 0) {
                 return;
             }
             const int h = p.courses(1, {2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, "polished_andesite");
             for (int f = -1; f <= 1; ++f) {
                 p.put(-1, h, f, kGreen.cut);
                 p.put(1, h, f, kGreen.cut);
                 p.put(0, h + 1, f, kGreen.full);
             }
         }},
        {"Eternal Flame", 1, [](const Place& p) {
             p.courses(1, {1}, "polished_andesite");
             p.put(0, 1, 0, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
         }},
        // Hochgurtel, 1880, the largest of the city: three bowls with figures between them.
        {"Exhibition Fountain", 7, [](const Place& p) {
             bowl_fountain(p, 7, 3, "smooth_sandstone");
             for (const auto& [r, f] : {std::pair{0, 3}, {0, -3}, {3, 0}, {-3, 0}}) {
                 p.put(r, 1, f, "smooth_sandstone");
                 standing(p.at(r, 2, f), {"smooth_sandstone", "smooth_sandstone"}, Pose::holding_up);
             }
         }},
        {"French Fountain", 3, [](const Place& p) { bowl_fountain(p, 3, 2, "waxed_oxidized_cut_copper"); }},
        {"Stanford Fountain", 3, [](const Place& p) {
             bowl_fountain(p, 3, 1, "polished_andesite");
             standing(p.at(0, 4, 0), {"polished_andesite", "polished_andesite"}, Pose::holding_up);
         }},
    };
    return kKnown;
}

bool has(std::string_view text, std::initializer_list<std::string_view> words) {
    for (const std::string_view w : words) {
        if (text.contains(w)) {
            return true;
        }
    }
    return false;
}

// Shapes of our own.
void abstract(const Place& p) {
    static constexpr std::array<std::string_view, 6> kColours{"red_concrete", "yellow_concrete", "blue_concrete", "white_concrete", "waxed_weathered_copper", "iron_block"};
    const std::string_view colour = kColours[p.seed % kColours.size()];
    p.courses(0, {1}, "smooth_stone");
    switch (p.seed / 7 % 4) {
        case 0:  // a leaning gate
            for (int h = 1; h <= 4; ++h) {
                p.put(-1, h, 0, colour);
                p.put(1, h, h > 2 ? 1 : 0, colour);
            }
            p.put(0, 5, 0, colour);
            p.put(-1, 5, 0, colour);
            p.put(1, 5, 1, colour);
            break;
        case 1:  // steps round a stem
            for (int h = 1; h <= 5; ++h) {
                constexpr std::array<std::pair<int, int>, 4> kRound{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
                p.put(0, h, 0, "polished_andesite");
                p.put(kRound[static_cast<std::size_t>(h) % 4].first, h, kRound[static_cast<std::size_t>(h) % 4].second, colour);
            }
            break;
        case 2:  // a ring
            p.put(0, 1, 0, "polished_andesite");
            for (const auto& [a, h] : {std::pair{-1, 2}, {0, 2}, {1, 2}, {-1, 3}, {1, 3}, {-1, 4}, {0, 4}, {1, 4}}) {
                p.put(a, h, 0, colour);
            }
            break;
        default:  // three posts of different height
            for (int h = 1; h <= 5; ++h) {
                p.put(0, h, 0, colour);
                if (h <= 3) {
                    p.put(1, h, 1, colour);
                }
                if (h <= 2) {
                    p.put(-1, h, 1, "polished_andesite");
                }
            }
    }
}

int by_sort(const Spot& s) {
    if (has(s.detail, {"mural", "graffiti", "paving", "inlay", "plaque", "window", "art_nouveau", "architecture", "model", "land_art", "bricks", "waterfall", "bandstand", "rotunda", "roof"}) || s.name.contains("Street Art") ||
        s.name.contains("Mural") || s.name.contains("Lane")) {
        return -1;  // nothing that stands on the ground
    }
    return s.kind == SpotKind::fountain ? 2 : 1;
}

void draw_by_sort(const Spot& s, const Place& p) {
    const std::array<std::string, 3> stones{"polished_granite", "polished_andesite", "polished_diorite"};
    const std::string& stone = stones[p.seed / 3 % stones.size()];
    static constexpr std::array<std::string_view, 3> kAges{"exposed", "weathered", "oxidized"};
    const Stuff metal = bronze(kAges[p.seed / 11 % kAges.size()]);
    if (s.kind == SpotKind::fountain) {
        bowl_fountain(p, 2, 1, stone);
    } else if (has(s.detail, {"bust"})) {
        p.courses(1, {0, 0}, stone);
        p.put(0, 3, 0, metal.full);
        p.put(0, 4, 0, slab(metal.cut));
    } else if (has(s.detail, {"cairn", "stone"})) {
        p.courses(1, {1, 1, 0}, "cobblestone");
    } else if (s.kind == SpotKind::memorial || has(s.detail, {"obelisk", "cenotaph", "monument"})) {
        obelisk(p, stone, 3 + static_cast<int>(p.seed / 5 % 3));
    } else if (s.kind == SpotKind::statue && !has(s.detail, {"sculpture"})) {
        p.courses(1, {1, 0}, stone);
        static constexpr std::array kPoses{Pose::still, Pose::reaching, Pose::holding_up};
        standing(p.at(0, 3, 0), metal, kPoses[p.seed / 17 % kPoses.size()]);
    } else {
        abstract(p);
    }
}

}  // namespace

void build_monuments(World& world, const Tile& tile, const Field& field, std::vector<SignText>*) {
    for (const Spot& s : tile.spots) {
        if (s.kind != SpotKind::statue && s.kind != SpotKind::fountain && s.kind != SpotKind::memorial && s.kind != SpotKind::artwork) {
            continue;
        }
        const Known* own = nullptr;
        for (const Known& k : known_ones()) {
            // "Cenotaph" is the name of one and the sort of many.
            if (k.name == "Cenotaph" ? s.name == k.name : s.name.contains(k.name) && s.kind != SpotKind::artwork) {
                own = own == nullptr ? &k : own;
            }
        }
        int reach = own != nullptr ? own->reach : by_sort(s);
        if (reach < 0) {
            continue;
        }
        // The nearest place with room for it.
        const int sx = static_cast<int>(std::floor(s.at.x)), sz = static_cast<int>(std::floor(s.at.z));
        const auto room_at = [&](int x, int z) {
            for (int a = -reach; a <= reach; ++a) {
                for (int b = -reach; b <= reach; ++b) {
                    if (!field.known(x + a, z + b) || field.owner(x + a, z + b) != -1 || field.street(x + a, z + b) <= 0) {
                        return false;
                    }
                }
            }
            return true;
        };
        int x = sx, z = sz;
        double nearest = 1e9;
        constexpr int kMoves = 4;
        for (int a = -kMoves; a <= kMoves; ++a) {
            for (int b = -kMoves; b <= kMoves; ++b) {
                if (const double off = std::hypot(a, b); off < nearest && room_at(sx + a, sz + b)) {
                    nearest = off;
                    x = sx + a;
                    z = sz + b;
                }
            }
        }
        if (nearest > 1e8) {
            continue;
        }
        Dir out = Dir::south;  // it looks to the nearest street
        float street = Field::kFarAway;
        for (const Dir d : all_dirs) {
            if (const float off = field.street(x + (reach + 3) * dx(d), z + (reach + 3) * dz(d)); off < street) {
                street = off;
                out = d;
            }
        }
        const Place p{world, x, ground_y(tile, x, z), z, out, stream_seed(static_cast<std::uint64_t>(s.id), "monument") | 1U};
        // Nothing hangs in the air on a slope.
        for (int a = -reach; a <= reach; ++a) {
            for (int b = -reach; b <= reach; ++b) {
                for (int h = -3; h <= 0; ++h) {
                    if (world.get(x + a, p.y + h, z + b) == air) {
                        world.set(x + a, p.y + h, z + b, world.id("smooth_stone"));
                    }
                }
            }
        }
        if (own != nullptr) {
            own->draw(p);
        } else {
            draw_by_sort(s, p);
        }
        std::string title;
        for (const char c : s.name) {
            if (c != '\'' || title.empty() || title.back() != '\'') {
                title += c;
            }
        }
        if (!title.empty() && title.find_first_not_of("' ") != title.npos) {
            const Dir r = turn(out, 1);
            int half = reach;  // the front of the lowest course
            while (half > 0 && world.get(x + half * dx(out) + 0 * dx(r), p.y + 1, z + half * dz(out)) == air) {
                --half;
            }
            plaque(p, half, 1, title);
        }
    }
}

}  // namespace real::built
