#include "life/bush_animals.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <set>
#include <string_view>
#include <utility>

#include "aussie/area.hpp"
#include "life/network.hpp"

namespace wildlife {

namespace {

enum class Gait : std::uint8_t { hops, walks, flies, sits };

struct Nature {
    std::string_view name;
    Gait gait;
    double stride;               // blocks in one go
    double seconds;              // that it takes
    double arc;                  // how high it goes on the way
    double least_rest, longest_rest;
    double reach;                // from its home
    int in_a_row;                // hops or steps before it rests, on average
};
constexpr std::array<Nature, kSpecies> kNature{{
    {"kangaroo", Gait::hops, 3.4, 0.6, 1.1, 3, 16, 34, 5},
    {"wallaby", Gait::hops, 2.2, 0.45, 0.7, 2, 11, 20, 4},
    {"koala", Gait::sits, 0, 1, 0, 60, 90, 0, 1},
    {"wombat", Gait::walks, 1.2, 1.1, 0, 3, 14, 14, 5},
    {"emu", Gait::walks, 2.4, 0.9, 0.08, 2, 9, 40, 7},
    {"echidna", Gait::walks, 0.7, 1.2, 0, 2, 9, 9, 5},
    {"kookaburra", Gait::flies, 12, 2.0, 2.5, 12, 40, 26, 1},
    {"cockatoo", Gait::flies, 14, 2.2, 4, 8, 28, 34, 1},
    {"galah", Gait::flies, 10, 1.8, 3, 6, 20, 28, 1},
    {"magpie", Gait::walks, 0.9, 0.4, 0.12, 1, 7, 16, 4},
    {"penguin", Gait::walks, 0.6, 0.5, 0, 2, 9, 12, 7},
}};
const Nature& nature_of(Species species) { return kNature[static_cast<std::size_t>(species)]; }

// Feet stand at y = 0, noses point to +z.
class Body {
public:
    explicit Body(std::string name) { model_.name = std::move(name); }
    // Its middle at x, z, from y0 to y1.
    Body& box(std::string_view block, double x, double z, double y0, double y1, double width, double length) {
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x - width / 2), f(y0), f(z - length / 2), f(width), f(y1 - y0), f(length)});
        return *this;
    }
    // The same on both sides.
    Body& pair(std::string_view block, double x, double z, double y0, double y1, double width, double length) {
        return box(block, x, z, y0, y1, width, length).box(block, -x, z, y0, y1, width, length);
    }
    // Tipped about its own middle; a positive angle lowers the front.
    Body& tipped(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
        const double angle = degrees * std::numbers::pi / 180, s = std::sin(angle), c = std::cos(angle);
        const double cy = height / 2 * c - length / 2 * s, cz = height / 2 * s + length / 2 * c;
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x - width / 2), f(y - cy), f(z - cz), f(width), f(height), f(length), f(std::sin(angle / 2)), 0, 0, f(std::cos(angle / 2))});
        return *this;
    }
    Model done() { return std::move(model_); }

private:
    Model model_;
};

Model hopper(Species species, bool active, std::string_view fur, std::string_view belly, double k) {
    Body b(std::format("{} {}", nature_of(species).name, active ? 1 : 0));
    if (active) {
        // Stretched out over the ground, tail and legs behind.
        b.tipped(fur, 0, 0.92 * k, 0, 0.42 * k, 0.44 * k, 0.95 * k, 12);
        b.tipped(fur, 0, 1.18 * k, 0.56 * k, 0.2 * k, 0.24 * k, 0.4 * k, -40);
        b.box(fur, 0, 0.8 * k, 1.3 * k, 1.54 * k, 0.24 * k, 0.4 * k);
        b.pair(fur, 0.07 * k, 0.68 * k, 1.54 * k, 1.78 * k, 0.07 * k, 0.09 * k);
        b.tipped(fur, 0, 0.86 * k, -0.85 * k, 0.15 * k, 0.15 * k, 1.0 * k, 16);
        for (const double side : {-0.2, 0.2}) {
            b.tipped(fur, side * k, 0.55 * k, -0.35 * k, 0.15 * k, 0.24 * k, 0.72 * k, -38);
        }
        b.pair(fur, 0.13 * k, 0.5 * k, 0.5 * k, 0.8 * k, 0.09 * k, 0.1 * k);
    } else {
        b.tipped(fur, 0, 0.82 * k, 0, 0.44 * k, 0.9 * k, 0.46 * k, 18);
        b.tipped(belly, 0, 0.84 * k, 0.17 * k, 0.3 * k, 0.7 * k, 0.2 * k, 18);
        b.box(fur, 0, 0.3 * k, 1.16 * k, 1.42 * k, 0.2 * k, 0.2 * k);
        b.box(fur, 0, 0.42 * k, 1.36 * k, 1.6 * k, 0.24 * k, 0.4 * k);
        b.box("black_concrete", 0, 0.625 * k, 1.42 * k, 1.5 * k, 0.1 * k, 0.03 * k);
        b.pair(fur, 0.08 * k, 0.32 * k, 1.6 * k, 1.86 * k, 0.07 * k, 0.09 * k);
        b.pair(fur, 0.21 * k, 0.0, 0.1 * k, 0.62 * k, 0.15 * k, 0.4 * k);
        b.pair(belly, 0.21 * k, 0.18 * k, 0, 0.1 * k, 0.13 * k, 0.66 * k);
        b.tipped(fur, 0, 0.16 * k, -0.66 * k, 0.16 * k, 0.16 * k, 1.0 * k, -14);
        b.pair(fur, 0.15 * k, 0.4 * k, 0.72 * k, 1.02 * k, 0.09 * k, 0.1 * k);
    }
    return b.done();
}

Model koala(bool) {
    return Body("koala 0")
        .box("light_gray_wool", 0, 0, 0, 0.55, 0.46, 0.42).box("white_wool", 0, 0.19, 0.08, 0.46, 0.26, 0.08)
        .box("light_gray_wool", 0, 0.08, 0.5, 0.9, 0.44, 0.38)
        .pair("light_gray_wool", 0.27, 0.06, 0.68, 0.98, 0.2, 0.1).pair("white_wool", 0.27, 0.11, 0.73, 0.92, 0.11, 0.04)
        .box("black_concrete", 0, 0.29, 0.58, 0.75, 0.1, 0.07).pair("black_concrete", 0.12, 0.275, 0.72, 0.78, 0.05, 0.02)
        .pair("light_gray_wool", 0.2, 0.24, 0.02, 0.17, 0.14, 0.26).pair("light_gray_wool", 0.22, 0.2, 0.3, 0.44, 0.11, 0.26)
        .done();
}

Model wombat(bool active) {
    const double s = active ? 0.07 : 0;
    Body b(std::format("wombat {}", active ? 1 : 0));
    b.box("brown_wool", 0, -0.05, 0.14, 0.64, 0.54, 0.86).box("brown_wool", 0, 0.5, 0.22, 0.6, 0.4, 0.36)
        .box("brown_terracotta", 0, 0.7, 0.26, 0.42, 0.2, 0.06).pair("brown_wool", 0.14, 0.42, 0.6, 0.7, 0.09, 0.06)
        .pair("black_concrete", 0.13, 0.685, 0.45, 0.51, 0.05, 0.02);
    for (const double side : {-1.0, 1.0}) {
        b.box("brown_terracotta", 0.17 * side, 0.24 + s * side, 0, 0.16, 0.15, 0.17).box("brown_terracotta", 0.17 * side, -0.32 - s * side, 0, 0.16, 0.15, 0.17);
    }
    return b.done();
}

Model emu(bool active) {
    const double s = active ? 0.24 : 0.02;
    Body b(std::format("emu {}", active ? 1 : 0));
    b.tipped("brown_wool", 0, 1.12, -0.05, 0.56, 0.54, 0.96, 8).tipped("gray_wool", 0, 1.0, -0.5, 0.42, 0.44, 0.34, 34)
        .tipped("gray_wool", 0, 1.56, 0.5, 0.13, 0.72, 0.14, 12).box("black_wool", 0, 0.6, 1.84, 2.02, 0.18, 0.24)
        .box("gray_concrete", 0, 0.76, 1.87, 1.93, 0.08, 0.12).pair("light_blue_concrete", 0.07, 0.52, 1.66, 1.84, 0.03, 0.1);
    b.box("gray_terracotta", 0.14, s, 0, 0.9, 0.08, 0.09).box("gray_terracotta", -0.14, -s, 0, 0.9, 0.08, 0.09);
    b.box("gray_terracotta", 0.14, s + 0.07, 0, 0.05, 0.16, 0.26).box("gray_terracotta", -0.14, -s + 0.07, 0, 0.05, 0.16, 0.26);
    return b.done();
}

Model echidna(bool active) {
    Body b(std::format("echidna {}", active ? 1 : 0));
    b.box("black_wool", 0, 0, 0.05, 0.3, 0.34, 0.5).box("brown_wool", 0, -0.02, 0.28, 0.36, 0.24, 0.36).box("black_concrete", 0, 0.35, 0.09, 0.14, 0.05, 0.22);
    // Pale tips of the spines.
    for (int i = 0; i < 6; ++i) {
        b.tipped("smooth_sandstone", (i % 3 - 1) * 0.12, 0.35, i < 3 ? 0.08 : -0.12, 0.04, 0.17, 0.04, i < 3 ? -20 : -42);
    }
    return b.pair("black_wool", 0.16, active ? 0.18 : 0.12, 0, 0.08, 0.09, 0.12).done();
}

struct Plumage {
    std::string_view back, breast, head, crest, beak;
    double size;
};

Model bird(Species species, bool active, const Plumage& p) {
    const double k = p.size;
    Body b(std::format("{} {}", nature_of(species).name, active ? 1 : 0));
    if (active) {
        b.box(p.back, 0, 0, 0.16 * k, 0.4 * k, 0.24 * k, 0.6 * k).box(p.breast, 0, 0.06 * k, 0.12 * k, 0.17 * k, 0.2 * k, 0.4 * k)
            .box(p.head, 0, 0.4 * k, 0.22 * k, 0.46 * k, 0.22 * k, 0.24 * k).box(p.beak, 0, 0.56 * k, 0.28 * k, 0.36 * k, 0.08 * k, 0.12 * k)
            .pair(p.back, 0.44 * k, 0, 0.32 * k, 0.38 * k, 0.66 * k, 0.32 * k).box(p.back, 0, -0.45 * k, 0.24 * k, 0.3 * k, 0.2 * k, 0.36 * k);
    } else {
        b.tipped(p.back, 0, 0.4 * k, -0.03 * k, 0.28 * k, 0.56 * k, 0.26 * k, 22).tipped(p.breast, 0, 0.4 * k, 0.08 * k, 0.24 * k, 0.44 * k, 0.12 * k, 22)
            .box(p.head, 0, 0.16 * k, 0.6 * k, 0.86 * k, 0.26 * k, 0.28 * k).box(p.beak, 0, 0.35 * k, 0.66 * k, 0.75 * k, 0.09 * k, 0.13 * k)
            .tipped(p.back, 0, 0.16 * k, -0.3 * k, 0.16 * k, 0.06 * k, 0.42 * k, -34).pair("gray_concrete", 0.07 * k, 0.02 * k, 0, 0.16 * k, 0.04 * k, 0.05 * k)
            .pair("black_concrete", 0.135 * k, 0.2 * k, 0.73 * k, 0.78 * k, 0.02 * k, 0.05 * k);
        if (!p.crest.empty()) {
            b.tipped(p.crest, 0, 0.92 * k, 0.06 * k, 0.08 * k, 0.2 * k, 0.1 * k, -32);
        }
    }
    return b.done();
}

Model penguin(bool active) {
    const double s = active ? 0.05 : 0;
    return Body(std::format("penguin {}", active ? 1 : 0))
        .box("blue_terracotta", 0, -0.02, 0.05, 0.42, 0.24, 0.2).box("white_concrete", 0, 0.08, 0.07, 0.38, 0.18, 0.04)
        .box("blue_terracotta", 0, 0.01, 0.42, 0.58, 0.18, 0.2).box("black_concrete", 0, 0.14, 0.47, 0.51, 0.05, 0.09)
        .pair("blue_terracotta", 0.15 + s, 0, 0.14, 0.4, 0.04, 0.12).box("pink_terracotta", 0.06, 0.05 + s, 0, 0.05, 0.08, 0.14).box("pink_terracotta", -0.06, 0.05 - s, 0, 0.05, 0.08, 0.14)
        .done();
}

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
float yaw_towards(const Spot& from, const Spot& to) { return static_cast<float>(std::atan2(-(to.x - from.x), to.z - from.z) * 180 / std::numbers::pi); }

bool is_earth(std::string_view block) {
    static constexpr std::array kEarth{"grass_block", "podzol", "coarse_dirt", "dirt", "rooted_dirt", "packed_mud", "red_sand", "sand", "moss_block", "soul_soil", "mud"};
    return std::ranges::any_of(kEarth, [&](std::string_view e) { return block.contains(e); });
}

constexpr double kCell = 56, kSeen = 88, kForgotten = 124;
constexpr std::size_t kMostNear = 18, kMostInAll = 48;

}  // namespace

std::vector<Model> make_models() {
    std::vector<Model> all;
    for (int i = 0; i < kSpecies; ++i) {
        for (const bool active : {false, true}) {
            switch (const auto species = static_cast<Species>(i)) {
                case Species::kangaroo: all.push_back(hopper(species, active, "brown_wool", "smooth_sandstone", 1)); break;
                case Species::wallaby: all.push_back(hopper(species, active, "gray_wool", "brown_terracotta", 0.62)); break;
                case Species::koala: all.push_back(koala(active)); break;
                case Species::wombat: all.push_back(wombat(active)); break;
                case Species::emu: all.push_back(emu(active)); break;
                case Species::echidna: all.push_back(echidna(active)); break;
                case Species::kookaburra: all.push_back(bird(species, active, {"brown_terracotta", "white_wool", "white_wool", "brown_wool", "gray_concrete", 0.8})); break;
                case Species::cockatoo: all.push_back(bird(species, active, {"white_concrete", "white_concrete", "white_concrete", "yellow_concrete", "black_concrete", 0.85})); break;
                case Species::galah: all.push_back(bird(species, active, {"light_gray_concrete", "pink_concrete", "pink_concrete", "pink_wool", "white_concrete", 0.65})); break;
                case Species::magpie: all.push_back(bird(species, active, {"black_concrete", "black_concrete", "black_concrete", "", "light_gray_concrete", 0.7})); break;
                case Species::penguin: all.push_back(penguin(active)); break;
            }
        }
    }
    // The magpie's white nape and shoulders.
    for (Model& model : all) {
        if (model.name == "magpie 0") {
            model.parts.push_back({"white_concrete", -0.1f, 0.4f, -0.09f, 0.2f, 0.14f, 0.12f});
        } else if (model.name == "magpie 1") {
            model.parts.push_back({"white_concrete", -0.3f, 0.27f, -0.06f, 0.6f, 0.02f, 0.12f});
        }
    }
    return all;
}

void add_models(std::vector<Model>& models) {
    for (Model& model : make_models()) {
        models.push_back(std::move(model));
    }
}

Group group_for(const Habitat& h, double roll) {
    const bool dusk = h.hour < 7.5 || h.hour > 17, night = h.hour < 5 || h.hour > 20;
    if (h.shore) {
        return dusk ? Group{Species::penguin, 3, 7} : Group{Species::penguin, 0, 0};
    }
    if (h.dryness > 0.55) {
        return roll < 0.3 ? Group{Species::kangaroo, 2, 5} : roll < 0.5 ? Group{Species::emu, 2, 4} : roll < 0.65 ? Group{Species::galah, 3, 6} : roll < 0.75 ? Group{Species::echidna, 1, 1} : Group{Species::emu, 0, 0};
    }
    if (h.woods > 0.47) {
        if (roll < 0.2) {
            return {Species::koala, 1, 2};
        }
        return roll < 0.38 ? Group{Species::wallaby, 1, 3} : roll < 0.52 ? Group{Species::kookaburra, 1, 2} : roll < 0.62 && !night ? Group{Species::cockatoo, 2, 5}
               : roll < 0.74 && dusk ? Group{Species::wombat, 1, 2} : roll < 0.8 ? Group{Species::echidna, 1, 1} : Group{Species::koala, 0, 0};
    }
    return roll < 0.38 ? Group{Species::kangaroo, 3, 7} : roll < 0.5 ? Group{Species::magpie, 1, 3} : roll < 0.6 && !night ? Group{Species::galah, 3, 7} : roll < 0.7 && !night ? Group{Species::cockatoo, 3, 6}
           : roll < 0.78 && dusk ? Group{Species::wombat, 1, 2} : Group{Species::kangaroo, 0, 0};
}

void BushAnimals::look_round(Scene& scene) {
    std::set<std::pair<int, int>> taken;
    for (const auto& [number, animal] : animals_) {
        taken.insert(animal.cell);
    }
    for (const auto& [number, waiting] : waiting_) {
        taken.insert(waiting.cell);
    }
    std::erase_if(tried_, [&](const auto& entry) { return entry.second < scene.time; });
    for (const Viewer& viewer : scene.viewers) {
        const auto near = static_cast<std::size_t>(std::ranges::count_if(animals_, [&](const auto& a) { return distance(a.second.at, viewer.at) < kForgotten; }));
        if (near >= kMostNear || animals_.size() + waiting_.size() >= kMostInAll) {
            continue;
        }
        const int cx = static_cast<int>(std::floor(viewer.at.x / kCell)) + rng_.pick(-2, 2), cz = static_cast<int>(std::floor(viewer.at.z / kCell)) + rng_.pick(-2, 2);
        const std::pair cell{cx, cz};
        if (taken.contains(cell) || tried_.contains(cell)) {
            continue;
        }
        Rng own(hash_at(seed_, cx, 0, cz));
        const Spot home{(cx + own.range(0.2, 0.8)) * kCell, 0, (cz + own.range(0.2, 0.8)) * kCell};
        const double from_viewer = distance(home, viewer.at);
        if (from_viewer > kSeen || from_viewer < 22) {
            continue;
        }
        tried_[cell] = scene.time + 25;
        const double ground = scene.network.atlas().ground(home.x, home.z);
        if (!aussie::here(home.x, home.z) || !scene.is_built(home.x, home.z) || ground < sea_level) {
            continue;
        }
        const Habitat habitat{aussie::woods(home.x, home.z), aussie::dryness(home.x, home.z), ground, ground < sea_level + 5, scene.hour};
        const Group group = group_for(habitat, own.unit());
        const int size = group.least == 0 ? 0 : own.pick(group.least, group.most);
        const bool high = nature_of(group.species).gait == Gait::flies || group.species == Species::koala;
        for (int i = 0; i < size; ++i) {
            const int spread = i == 0 ? 0 : 5, number = next_++;
            waiting_[number] = {group.species, cell, home};
            // Birds and koalas start on the highest bough.
            scene.ask({static_cast<int>(home.x) + own.pick(-spread, spread), static_cast<int>(std::lround(ground)), static_cast<int>(home.z) + own.pick(-spread, spread), high ? 0 : 6}, number);
        }
        taken.insert(cell);
    }
}

void BushAnimals::heard(Scene& scene, int tag, const GroundQuestion& question, const Ground& ground) {
    const Spot spot{question.x + 0.5, ground.height, question.z + 0.5};
    if (const auto waiting = waiting_.find(tag); waiting != waiting_.end()) {
        const Waiting w = waiting->second;
        waiting_.erase(waiting);
        const Gait gait = nature_of(w.species).gait;
        const bool up_a_tree = ground.block.contains("wood") || ground.block.contains("log") || ground.block.contains("leaves");
        const bool suits = ground.kind == GroundKind::ground && (w.species == Species::koala ? up_a_tree : gait == Gait::flies ? up_a_tree || is_earth(ground.block) : is_earth(ground.block));
        if (!suits || !scene.may_appear(spot)) {
            return;
        }
        Animal a{scene.take_ids(1), w.species, spot, spot, spot, w.home, rng_.range(-180, 180), rng_.range(0.5, 6)};
        a.cell = w.cell;
        a.changed = steps_;
        scene.orders.models.push_back({a.id, static_cast<std::uint16_t>(first_model_ + 2 * static_cast<int>(w.species)), a.at, static_cast<float>(a.yaw), 0});
        animals_.emplace(tag, a);
        return;
    }
    const auto found = animals_.find(tag);
    if (found == animals_.end()) {
        return;
    }
    Animal& a = found->second;
    a.asked = false;
    const Nature& nature = nature_of(a.species);
    const bool bird = nature.gait == Gait::flies;
    const bool good = ground.kind == GroundKind::ground && (bird || (is_earth(ground.block) && std::abs(ground.height - a.at.y) <= 1.3)) && distance(spot, a.home) <= nature.reach + 3;
    if (!good) {
        a.rest = 0.4;
        return;
    }
    a.from = a.at;
    a.to = spot;
    a.yaw = yaw_towards(a.at, spot);
    a.moving = 1e-6;
    a.takes = nature.seconds * std::max(0.5, distance(spot, a.at) / nature.stride);
    show(scene, a, true);
}

// The other posture is another model, so the old one goes and a new one stands in the same place.
void BushAnimals::show(Scene& scene, Animal& a, bool active) {
    if (a.active == active || a.species == Species::koala) {
        return;
    }
    a.active = active;
    a.changed = steps_;
    scene.orders.remove.push_back(a.id);
    a.id = scene.take_ids(1);
    scene.orders.models.push_back({a.id, static_cast<std::uint16_t>(first_model_ + 2 * static_cast<int>(a.species) + (active ? 1 : 0)), a.at, static_cast<float>(a.yaw), 0});
}

void BushAnimals::move(Scene& scene, Animal& a) {
    const Nature& nature = nature_of(a.species);
    if (a.moving > 0) {
        a.moving = std::min(1.0, a.moving + scene.seconds / a.takes);
        const double t = a.moving, higher = std::max(0.0, a.to.y - a.from.y);
        a.at = {lerp(a.from.x, a.to.x, t), lerp(a.from.y, a.to.y, t) + 4 * t * (1 - t) * (nature.arc + 0.4 * higher), lerp(a.from.z, a.to.z, t)};
        if (t < 1) {
            scene.orders.steps.push_back({a.id, a.at, static_cast<float>(a.yaw), 0});
        } else {
            a.moving = 0;
            const bool goes_on = nature.in_a_row > 1 && rng_.chance(1.0 - 1.0 / nature.in_a_row);
            a.rest = goes_on ? 0.02 : rng_.range(nature.least_rest, nature.longest_rest);
            if (goes_on || !a.active) {
                scene.orders.steps.push_back({a.id, a.at, static_cast<float>(a.yaw), 0});
            } else {
                show(scene, a, false);
            }
        }
        return;
    }
    a.rest -= scene.seconds;
    // Whoever comes close is given room.
    const bool shy = nature.gait != Gait::sits && scene.nearest_viewer(a.at.x, a.at.z) < 5.5;
    if ((a.rest > 0 && !shy) || a.asked || nature.gait == Gait::sits) {
        return;
    }
    double angle = (a.yaw + 90) * std::numbers::pi / 180 + rng_.range(-0.7, 0.7);
    if (shy) {
        const auto close = std::ranges::min_element(scene.viewers, {}, [&](const Viewer& v) { return distance(v.at, a.at); });
        angle = std::atan2(a.at.z - close->at.z, a.at.x - close->at.x) + rng_.range(-0.6, 0.6);
    } else if (distance(a.at, a.home) > nature.reach * 0.7) {
        angle = std::atan2(a.home.z - a.at.z, a.home.x - a.at.x) + rng_.range(-0.5, 0.5);
    } else if (rng_.chance(0.25)) {
        angle = rng_.range(0, 2 * std::numbers::pi);
    }
    const double far = nature.stride * rng_.range(0.75, 1.1);
    a.asked = true;
    const int tag = std::ranges::find_if(animals_, [&](const auto& entry) { return &entry.second == &a; })->first;
    scene.ask({static_cast<int>(std::floor(a.at.x + std::cos(angle) * std::max(1.0, far))), static_cast<int>(std::lround(a.at.y)), static_cast<int>(std::floor(a.at.z + std::sin(angle) * std::max(1.0, far))),
               nature.gait == Gait::flies ? 0 : 2}, tag);
}

void BushAnimals::step(Scene& scene) {
    if (steps_++ == 0) {
        const auto first = std::ranges::find(scene.fleet.models, "kangaroo 0", &Model::name);
        first_model_ = static_cast<std::uint16_t>(first - scene.fleet.models.begin());
    }
    std::erase_if(animals_, [&](const auto& entry) {
        const Animal& a = entry.second;
        if (scene.lost(a.id)) {
            return true;
        }
        // One that was ordered in this very step cannot be taken back in it.
        if (a.changed != steps_ - 1 && scene.nearest_viewer(a.at.x, a.at.z) > kForgotten) {
            scene.orders.remove.push_back(a.id);
            return true;
        }
        return false;
    });
    for (auto& [number, animal] : animals_) {
        move(scene, animal);
    }
    if (steps_ % 5 == 0) {
        look_round(scene);
    }
}

std::string BushAnimals::summary() const { return animals_.empty() ? std::string() : std::format("{} bush animals", animals_.size()); }

}  // namespace wildlife
