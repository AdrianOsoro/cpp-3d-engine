#include "real/trees.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <numbers>
#include <string>

#include "aussie/plants.hpp"

namespace real {

namespace {

using aussie::Plant;

int near(double v) { return static_cast<int>(std::lround(v)); }

// One kind of European or garden tree.
struct Look {
    std::string_view bark, leaves, more_leaves;
    double broad = 0.45;   // the crown's radius as a share of the height
    double crown = 0.35;   // where the crown begins
    bool pointed = false;
};
constexpr Look kElm{"dark_oak_wood", "oak_leaves", "azalea_leaves", 0.42, 0.28, false};
constexpr Look kPlane{"stripped_birch_wood", "oak_leaves", "birch_leaves", 0.4, 0.3, false};
constexpr Look kOak{"oak_wood", "dark_oak_leaves", "oak_leaves", 0.5, 0.25, false};
constexpr Look kFig{"poplar_wood", "dark_oak_leaves", "jungle_leaves", 0.6, 0.2, false};
constexpr Look kSmall{"oak_wood", "oak_leaves", "azalea_leaves", 0.42, 0.32, false};
constexpr Look kBlossom{"cherry_wood", "cherry_leaves", "cherry_leaves", 0.45, 0.3, false};
constexpr Look kFeathery{"poplar_wood", "azalea_leaves", "acacia_leaves", 0.5, 0.35, false};
constexpr Look kCypress{"spruce_wood", "spruce_leaves", "dark_oak_leaves", 0.14, 0.08, true};
constexpr Look kConifer{"spruce_wood", "spruce_leaves", "spruce_leaves", 0.3, 0.15, true};

// A straight trunk and a crown of several rounded heaps, or a cone.
void grow_broad(World& world, int x, int y, int z, double tall, const Look& look, Rng rng) {
    const std::string tail = "[distance=7,persistent=true,waterlogged=false]";
    const BlockId trunk = world.id(std::string(look.bark) + "[axis=y]");
    const Mix leaves = world.mix({{std::string(look.leaves) + tail, 3}, {std::string(look.more_leaves) + tail, 1}});
    const std::uint64_t seed = rng.bits();
    const double r = std::clamp(tall * look.broad, 1.6, 7.5), from = std::max(2.0, tall * look.crown);
    const int high = near(tall - (look.pointed ? 1 : r * 0.35)), stout = tall > 13 && !look.pointed ? 1 : 0;
    for (int h = 0; h < high; ++h) {
        const int wide = h < high * 0.6 ? stout : 0;
        for (int oz = 0; oz <= wide; ++oz) {
            for (int ox = 0; ox <= wide; ++ox) {
                world.set(x + ox, y + h, z + oz, trunk);
            }
        }
    }
    const auto heap = [&](double cx, double cy, double cz, double rx, double ry) {
        const int out = near(rx) + 1, up = near(ry) + 1;
        for (int oy = -up; oy <= up; ++oy) {
            for (int oz = -out; oz <= out; ++oz) {
                for (int ox = -out; ox <= out; ++ox) {
                    const double d = (ox * ox + oz * oz) / (rx * rx) + oy * oy / (ry * ry);
                    const int px = near(cx) + ox, py = near(cy) + oy, pz = near(cz) + oz;
                    if (py >= y + 2 && d < 0.75 + 0.45 * unit_at(seed, px, py, pz)) {
                        world.set_if_air(px, py, pz, leaves.at(px, py, pz));
                    }
                }
            }
        }
    };
    if (look.pointed) {
        for (double h = from; h <= tall; h += 1) {
            const double t = (h - from) / std::max(1.0, tall - from);
            heap(x, y + h, z, std::max(0.8, r * std::sin((0.25 + 0.75 * t) * std::numbers::pi) + 0.5), 1);
        }
        return;
    }
    const double middle = y + (from + tall) / 2, up = (tall - from) / 2, start = rng.range(0, 2 * std::numbers::pi);
    heap(x, middle, z, r * 0.8, up);
    constexpr int kHeaps = 5;
    for (int i = 0; i < kHeaps; ++i) {
        const double a = start + i * 2.4;  // the golden angle keeps them apart
        heap(x + std::cos(a) * r * 0.5, middle + rng.range(-0.35, 0.45) * up, z + std::sin(a) * r * 0.5, r * 0.55, up * 0.6);
    }
}

void grow_palm(World& world, int x, int y, int z, double tall, bool broad) {
    const BlockId trunk = world.id("stripped_jungle_wood[axis=y]"), rough = world.id("jungle_wood[axis=y]"), frond = world.id("jungle_leaves[distance=7,persistent=true,waterlogged=false]");
    const int high = near(tall) - 2, reach = broad ? 4 : 3;
    for (int h = 0; h < high; ++h) {
        world.set(x, y + h, z, h % 3 == 0 ? rough : trunk);
    }
    world.set(x, y + high, z, frond);
    for (int oz = -1; oz <= 1; ++oz) {
        for (int ox = -1; ox <= 1; ++ox) {
            const int far = ox == 0 && oz == 0 ? 0 : ox != 0 && oz != 0 ? reach - 1 : reach;
            for (int k = 1; k <= far; ++k) {
                world.set_if_air(x + ox * k, y + high + (k == far ? -1 : k == 1 ? 1 : 0), z + oz * k, frond);
            }
        }
    }
}

bool says(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view word) { return text.contains(word); });
}

}  // namespace

void grow_named(World& world, int x, int y, int z, std::string_view given, double size, Rng rng) {
    std::string name(given);
    std::ranges::transform(name, name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    const double tall = size > 1 ? std::clamp(size, 3.0, 32.0) : rng.range(6, 11);
    const auto broad = [&](const Look& look) { grow_broad(world, x, y, z, tall, look, rng); };
    // The gums know only their own full size, so young ones are the low twisted kind.
    const auto gum = [&](Plant plant) { aussie::grow(world, x, y, z, tall < 9 ? Plant::snow_gum : plant, rng); };
    if (says(name, {"palm", "phoenix", "washingtonia", "cordyline"})) {
        grow_palm(world, x, y, z, std::max(5.0, tall), says(name, {"canar", "phoenix"}));
    } else if (says(name, {"camaldulensis", "red gum"})) {
        gum(Plant::red_gum);
    } else if (says(name, {"sideroxylon", "ironbark"})) {
        gum(Plant::ironbark);
    } else if (says(name, {"citriodora", "maculata", "lemon-scented", "lemon scented", "spotted gum", "papuana"})) {
        gum(Plant::ghost_gum);
    } else if (says(name, {"eucalyptus", "corymbia", "angophora", " gum", "lophostemon", "brush box"})) {
        gum(Plant::blue_gum);
    } else if (says(name, {"norfolk", "araucaria"})) {
        aussie::grow(world, x, y, z, Plant::norfolk_pine, rng);
    } else if (says(name, {"acacia", "wattle"})) {
        aussie::grow(world, x, y, z, Plant::wattle, rng);
    } else if (says(name, {"callistemon", "melaleuca", "bottlebrush", "paperbark"})) {
        aussie::grow(world, x, y, z, tall < 6 ? Plant::bottlebrush : Plant::banksia, rng);
    } else if (says(name, {"banksia"})) {
        aussie::grow(world, x, y, z, Plant::banksia, rng);
    } else if (says(name, {"casuarina", "she-oak", "sheoak", "she oak"})) {
        aussie::grow(world, x, y, z, Plant::she_oak, rng);
    } else if (says(name, {"dicksonia", "cyathea", "tree fern"})) {
        aussie::grow(world, x, y, z, Plant::tree_fern, rng);
    } else if (says(name, {"platanus", "plane"})) {
        broad(kPlane);
    } else if (says(name, {"ulmus", "elm"})) {
        broad(kElm);
    } else if (says(name, {"ficus", "fig"})) {
        broad(kFig);
    } else if (says(name, {"quercus", "oak"})) {
        broad(kOak);
    } else if (says(name, {"cupressus", "cypress"})) {
        broad(kCypress);
    } else if (says(name, {"pinus", "pine", "cedrus", "cedar", "picea", "sequoia", "abies", "agathis", "conifer", "needleleaved"})) {
        broad(kConifer);
    } else if (says(name, {"prunus", "cherry", "plum", "malus", "magnolia", "lagerstroemia"})) {
        broad(kBlossom);
    } else if (says(name, {"jacaranda", "gleditsia", "robinia"})) {
        broad(kFeathery);
    } else {
        broad(tall > 12 ? kElm : kSmall);
    }
}

}  // namespace real
