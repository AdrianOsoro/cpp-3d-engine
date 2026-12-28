// The Australian part of the world: where it is, that the bush runs on across borders, that suburbs can be reached, and
// that its animals behave.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "aussie/area.hpp"
#include "aussie/suburb.hpp"
#include "check.hpp"
#include "country/region.hpp"
#include "life/bush_animals.hpp"
#include "life/life.hpp"

namespace {

void the_area_is_smooth() {
    CHECK(aussie::share(aussie::middle_x(), aussie::middle_z()) == 1);
    CHECK(aussie::share(256, 256) == 0);
    CHECK(!aussie::here(9000, 9000));
    double steepest = 0;
    for (double x = -4000; x < 1000; x += 8) {
        steepest = std::max(steepest, std::abs(aussie::share(x + 8, 100) - aussie::share(x, 100)));
    }
    std::println("the area changes by at most {:.3f} in 8 blocks", steepest);
    CHECK(steepest < 0.12);
}

void suburbs_have_a_way_in() {
    int suburbs = 0, drives = 0;
    for (const std::uint64_t seed : {1, 2, 3}) {
        const Atlas atlas(seed);
        for (int z = -3; z <= 3; ++z) {
            for (int x = -5; x <= 0; ++x) {
                for (const Site& site : sites_in(atlas, x, z)) {
                    if (site.kind != SiteKind::suburb) {
                        continue;
                    }
                    ++suburbs;
                    const auto ways = aussie::drives_of(atlas, site);
                    drives += static_cast<int>(ways.size());
                    if (ways.empty()) {
                        std::println("seed {}: no way into the suburb of {},{}", seed, x, z);
                    }
                    CHECK(!ways.empty());
                    for (const aussie::Drive& d : ways) {
                        // Half a block at a time is as steep as a car can drive.
                        double steepest = 0;
                        for (double t = 1; t < d.length(); ++t) {
                            steepest = std::max(steepest, std::abs(d.level(t) - d.level(t - 1)));
                        }
                        CHECK(steepest <= 0.5);
                    }
                }
            }
        }
    }
    std::println("{} suburbs with {} drives", suburbs, drives);
    CHECK(suburbs >= 6);
}

// A tree that stands across a border is cut in two unless both regions grow it.
void bush_crosses_borders() {
    const Atlas atlas(1);
    World west(-4, -1), east(-3, -1);
    generate_region(west, atlas, 1);
    generate_region(east, atlas, 1);
    const auto leafy = [](const World& w, int x, int y, int z) {
        const auto state = w.state(w.get(x, y, z));
        return state.contains("leaves") || state.contains("_wood");
    };
    int leaves = 0, alone = 0;
    const int border = east.x0();
    for (int z = east.z0() + 30; z < east.z0() + region_size - 30; ++z) {
        for (int y = 72; y < 200; ++y) {
            for (const bool left : {true, false}) {
                const World& mine = left ? west : east;
                const World& other = left ? east : west;
                const int here = left ? border - 1 : border, there = left ? border : border - 1;
                if (!leafy(mine, here, y, z)) {
                    continue;
                }
                ++leaves;
                bool goes_on = false;
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dz2 = -2; dz2 <= 2; ++dz2) {
                        goes_on = goes_on || leafy(other, there, y + dy, z + dz2);
                    }
                }
                alone += goes_on ? 0 : 1;
            }
        }
    }
    std::println("{} blocks of trees at a border, {} with nothing beyond", leaves, alone);
    CHECK(leaves > 100);
    CHECK(alone * 5 < leaves);  // some crowns simply end there
}

void no_european_trees() {
    const Atlas atlas(1);
    World w(-3, 0);
    generate_region(w, atlas, 1);
    int cherries = 0, gums = 0;
    for (int z = w.z0(); z < w.z0() + region_size; ++z) {
        for (int x = w.x0(); x < w.x0() + region_size; ++x) {
            for (int y = sea_level; y < 180; ++y) {
                const auto state = w.state(w.get(x, y, z));
                cherries += state.contains("cherry_leaves") ? 1 : 0;
                gums += state.contains("birch_wood") || state.contains("stripped_pale_oak_wood") ? 1 : 0;
            }
        }
    }
    std::println("{} blocks of gum wood, {} of cherry blossom", gums, cherries);
    CHECK(gums > 2000);
    CHECK(cherries == 0);
}

void animals_behave() {
    Life life(1);
    Answers answers;
    std::map<ThingId, Spot> things;
    std::map<ThingId, std::string> names;
    std::set<std::string> seen;
    double longest = 0;
    std::size_t most = 0;
    // From one bushy region to the next, a while at each place.
    for (int step = 0; step < 4000; ++step) {
        const int stop = step / 1000;
        const double x = -3 * region_size + 120.0 + stop * 60, z = -region_size + 150.0 + stop * 80;
        const double y = life.network().atlas().ground(x, z) + 1;
        const Orders orders = life.step(answers);
        answers = {};
        answers.hour = stop % 2 == 0 ? 18 : 12;
        answers.viewers = {{"walker", {x, y, z}, 0, 0}};
        for (const GroundQuestion& q : orders.questions) {
            const double land = life.network().atlas().ground(q.x + 0.5, q.z + 0.5);
            answers.grounds.push_back({GroundKind::ground, static_cast<float>(std::floor(land) + 1), 0, true, q.reach == 0 ? "birch_wood" : "grass_block"});
        }
        for (const ThingId id : orders.remove) {
            CHECK(things.erase(id) == 1);
            names.erase(id);
        }
        for (const SpawnModel& m : orders.models) {
            CHECK(m.model < life.fleet().models.size());
            CHECK(things.emplace(m.id, m.at).second);
            const std::string& name = life.fleet().models[m.model].name;
            for (const char* animal : {"kangaroo", "wallaby", "koala", "wombat", "emu", "echidna", "kookaburra", "cockatoo", "galah", "magpie", "penguin"}) {
                if (name.starts_with(animal)) {
                    names[m.id] = animal;
                    seen.insert(animal);
                }
            }
            answers.models.push_back(true);
        }
        for (const SpawnMob& m : orders.mobs) {
            CHECK(m.type != "fox" && m.type != "wolf" && m.type != "camel");
            things.emplace(m.id, m.at);
            answers.mobs.push_back(true);
        }
        for (const Step& s : orders.steps) {
            CHECK(things.contains(s.id));
            if (names.contains(s.id)) {
                longest = std::max(longest, std::hypot(s.to.x - things[s.id].x, s.to.z - things[s.id].z));
            }
            things[s.id] = s.to;
            answers.steps.push_back(true);
        }
        for (const Walk& w : orders.walks) {
            things[w.id] = w.to;
            answers.walks.push_back(true);
        }
        for (const ThingId id : orders.where) {
            answers.places.push_back({things.contains(id) ? Presence::there : Presence::gone, things.contains(id) ? things[id] : Spot{}});
        }
        most = std::max(most, names.size());
    }
    std::string list;
    for (const std::string& name : seen) {
        list += " " + name;
    }
    std::println("at most {} animals at a time, longest move {:.2f} in a step:{}", most, longest, list);
    CHECK(seen.size() >= 3);
    CHECK(most <= 48);
    CHECK(longest < 1);
    CHECK(wildlife::make_models().size() == 2 * static_cast<std::size_t>(wildlife::kSpecies));
}

}  // namespace

int main() {
    the_area_is_smooth();
    suburbs_have_a_way_in();
    animals_behave();
    no_european_trees();
    bush_crosses_borders();
}
