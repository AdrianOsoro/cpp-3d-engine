#include "life/cast.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <string_view>

namespace {

constexpr std::array<std::string_view, 9> kSkins{"alex", "ari", "efe", "kai", "makena", "noor", "steve", "sunny", "zuri"};
constexpr std::array<std::string_view, 13> kTrades{"armorer", "butcher", "cartographer", "cleric", "farmer", "fisherman", "fletcher", "leatherworker", "librarian", "mason", "shepherd", "toolsmith", "weaponsmith"};
constexpr std::array<std::string_view, 6> kCarried{"bread", "book", "apple", "paper", "bundle", "clock"};
constexpr std::array<std::string_view, 9> kDogs{"pale", "woods", "ashen", "black", "chestnut", "rusty", "spotted", "striped", "snowy"};
constexpr std::array<std::string_view, 11> kCats{"tabby", "black", "red", "siamese", "british_shorthair", "calico", "persian", "ragdoll", "white", "jellie", "all_black"};

std::string_view folk(Climate climate) { return climate == Climate::dry ? "desert" : climate == Climate::cold ? "snow" : "plains"; }

// A city draws people from everywhere, so not all dress for its own weather.
Being villager(Climate climate, Rng& rng) {
    static constexpr std::array<std::string_view, 5> kAway{"plains", "savanna", "taiga", "desert", "snow"};
    std::string options = std::format("variant={};profession={}", rng.chance(0.6) ? folk(climate) : rng.of(kAway), rng.of(kTrades));
    options += rng.chance(0.08) ? ";baby=true" : std::format(";scale={:.2f}", rng.range(0.9, 1.04));
    return {"villager", std::move(options)};
}

constexpr std::array<std::string_view, 16> kCloth{"b03a2e", "1f4e79", "2e6b3a", "d9a441", "3b3b45", "7a4b8c", "e8e2d4", "8c5a33", "c96f8b", "4fa3a5", "5b6b2f", "d46a28", "22304f", "9aa3ad", "6e2433", "88b5dd"};
constexpr std::array<std::string_view, 6> kTrousers{"2b3a55", "2a2a2e", "6b5b45", "4a5a6a", "8a8577", "3d4a35"};
constexpr std::array<std::string_view, 5> kShoes{"1e1a18", "5a3a22", "e6e6e6", "7a2020", "3a3a3a"};

// No two alike: skin, build, height, and the colours of what they wear.
Being human(Rng& rng, bool may_carry = true) {
    const bool child = rng.chance(0.09);
    std::string options = std::format("variant={}/{};scale={:.2f}", rng.chance(0.5) ? "wide" : "slim", rng.of(kSkins), child ? rng.range(0.58, 0.76) : rng.range(0.9, 1.05));
    if (rng.chance(0.6)) {
        options += std::format(";chest=leather_chestplate#{}", rng.of(kCloth));
    }
    if (rng.chance(0.5)) {
        options += std::format(";legs=leather_leggings#{}", rng.of(kTrousers));
    }
    if (rng.chance(0.55)) {
        options += std::format(";feet=leather_boots#{}", rng.of(kShoes));
    }
    if (rng.chance(0.1)) {
        options += std::format(";head=leather_helmet#{}", rng.of(kCloth));
    }
    if (may_carry && rng.chance(0.3)) {
        options += std::format(";hand={}", rng.of(kCarried));
    }
    return {"mannequin", std::move(options)};
}

Being dog(Rng& rng) { return {"wolf", std::format("variant={}", rng.of(kDogs))}; }
Being cat(Rng& rng) { return {"cat", std::format("variant={}", rng.of(kCats))}; }

std::string_view farm_breed(Climate climate) { return climate == Climate::dry ? "warm" : climate == Climate::cold ? "cold" : "temperate"; }

Band herd(int count, auto make, double reach = 12) {
    Band band;
    band.reach = reach;
    for (int i = 0; i < count; ++i) {
        band.members.push_back(make(i));
    }
    return band;
}

bool is_green(std::string_view block) { return block == "grass_block" || block == "moss_block" || block == "podzol"; }
bool is_sand(std::string_view block) { return block == "sand" || block == "red_sand" || block == "smooth_sandstone"; }

std::optional<Band> in_water(const Surroundings& here, Rng& rng) {
    Band band;
    band.moves = Moves::swims;
    band.least_rest = 0;
    band.longest_rest = 3;
    const int depth = here.ground.depth;
    if (depth < 3) {
        if (here.climate == Climate::cold || !rng.chance(0.5)) {
            return std::nullopt;
        }
        // Frogs sit by ponds and swim across them.
        band = herd(rng.pick(1, 3), [&](int) { return Being{"frog", std::format("variant={}", farm_breed(here.climate))}; }, 6);
        return band;
    }
    if (depth >= 7 && here.climate != Climate::cold && rng.chance(0.3)) {
        for (int i = rng.pick(2, 4); i > 0; --i) {
            band.members.push_back({"dolphin", ""});
        }
        band.reach = 24;
        band.pace = 1.2;
        return band;
    }
    if (rng.chance(0.12) && here.climate != Climate::cold) {
        band.members.push_back({"turtle", ""});
        return band;
    }
    static constexpr std::array<std::string_view, 7> kColours{"orange", "yellow", "light_blue", "white", "lime", "pink", "blue"};
    const bool warm = here.climate == Climate::dry;
    const std::string_view kind = warm ? "tropical_fish" : here.climate == Climate::cold ? "salmon" : rng.chance(0.6) ? "cod" : "salmon";
    for (int i = rng.pick(4, 7); i > 0; --i) {
        band.members.push_back({std::string(kind), warm ? std::format("variant={}", rng.of(kColours)) : ""});
    }
    return band;
}

std::optional<Band> in_the_country(const Surroundings& here, Rng& rng) {
    const std::string breed(farm_breed(here.climate));
    double roll = rng.unit();
    if (here.australian) {
        if (!is_green(here.ground.block)) {
            return std::nullopt;
        }
        // Past the wild animals of Europe: rosellas and lorikeets in the bush, cattle, sheep, hens and horses outside it.
        roll = here.woods > 0.5 ? 0.75 + 0.25 * roll : roll < 0.4 ? roll / 2 : roll < 0.85 ? 0.2 + (roll - 0.4) / 2.05 : 0.55 + (roll - 0.85) * 1.5;
    }
    if (here.climate == Climate::dry && is_sand(here.ground.block)) {
        if (roll < 0.35) {
            return herd(rng.pick(2, 4), [](int) { return Being{"camel", ""}; });
        }
        if (roll < 0.7) {
            return herd(rng.pick(1, 3), [](int) { return Being{"rabbit", "variant=gold"}; });
        }
        return herd(rng.pick(1, 2), [](int) { return Being{"armadillo", ""}; }, 8);
    }
    if (is_sand(here.ground.block)) {
        return roll < 0.5 ? std::optional(herd(rng.pick(1, 3), [](int i) { return Being{"turtle", i == 2 ? "baby=true" : ""}; }, 7)) : std::nullopt;
    }
    if (here.climate == Climate::cold) {
        if (here.woods > 0.4) {
            if (roll < 0.3) {
                return herd(rng.pick(1, 2), [](int) { return Being{"fox", "variant=snow"}; }, 18);
            }
            if (roll < 0.55) {
                return herd(rng.pick(2, 3), [](int) { return Being{"wolf", "variant=ashen"}; }, 18);
            }
        }
        if (roll < 0.7) {
            return herd(rng.pick(2, 4), [](int) { return Being{"rabbit", "variant=white"}; });
        }
        if (roll < 0.85) {
            return herd(rng.pick(2, 4), [](int i) { return Being{"goat", i == 3 ? "baby=true" : ""}; });
        }
        return herd(rng.pick(2, 4), [](int) { return Being{"cow", "variant=cold"}; });
    }
    if (!is_green(here.ground.block)) {
        return std::nullopt;
    }
    if (here.woods > 0.5) {
        if (roll < 0.25) {
            return herd(rng.pick(1, 2), [](int) { return Being{"fox", "variant=red"}; }, 18);
        }
        if (roll < 0.5) {
            // The game has no deer. Slender brown horses at two thirds of the size come closest.
            return herd(rng.pick(2, 4), [](int i) { return Being{"horse", i == 0 ? "variant=brown;scale=0.72" : i == 3 ? "variant=chestnut;scale=0.6;baby=true" : "variant=chestnut;scale=0.64"}; }, 18);
        }
        if (roll < 0.75) {
            return herd(rng.pick(2, 4), [](int) { return Being{"rabbit", "variant=brown"}; });
        }
        Band birds = herd(rng.pick(2, 4), [&](int) {
            static constexpr std::array<std::string_view, 5> kPlumage{"red", "blue", "green", "cyan", "gray"};
            return Being{"parrot", std::format("variant={}", rng.of(kPlumage))};
        }, 16);
        birds.moves = Moves::flies;
        return birds;
    }
    if (roll < 0.2) {
        return herd(rng.pick(3, 6), [&](int i) { return Being{"cow", std::format("variant={}{}", breed, i == 5 ? ";baby=true" : "")}; });
    }
    if (roll < 0.42) {
        static constexpr std::array<std::string_view, 6> kFleece{"white", "white", "white", "light_gray", "black", "brown"};
        return herd(rng.pick(3, 7), [&](int i) { return Being{"sheep", std::format("variant={}{}", rng.of(kFleece), i >= 5 ? ";baby=true" : "")}; });
    }
    if (roll < 0.55) {
        return herd(rng.pick(2, 4), [&](int i) { return Being{"pig", std::format("variant={}{}", breed, i == 3 ? ";baby=true" : "")}; }, 8);
    }
    if (roll < 0.68) {
        return herd(rng.pick(3, 5), [&](int i) { return Being{"chicken", std::format("variant={}{}", breed, i == 4 ? ";baby=true" : "")}; }, 7);
    }
    if (roll < 0.78) {
        static constexpr std::array<std::string_view, 5> kCoats{"brown", "chestnut", "black", "white", "creamy"};
        return herd(rng.pick(2, 4), [&](int) { return Being{"horse", std::format("variant={}", rng.of(kCoats))}; }, 18);
    }
    if (roll < 0.84) {
        return herd(rng.pick(2, 4), [](int) { return Being{"goat", ""}; });
    }
    if (roll < 0.9) {
        return herd(rng.pick(2, 3), [](int) { return Being{"rabbit", "variant=brown"}; });
    }
    Band bees = herd(rng.pick(2, 4), [](int) { return Being{"bee", ""}; }, 8);
    bees.moves = Moves::flies;
    return bees;
}

}  // namespace

Stroller pick_stroller(Setting setting, Climate climate, Rng& rng) {
    Stroller s{{}, {}, rng.chance(0.12) ? rng.range(2, 2.6) : rng.range(0.95, 1.75)};  // some are in a hurry
    switch (setting) {
        case Setting::city:
            s.who = rng.chance(0.75) ? human(rng) : villager(climate, rng);
            if (rng.chance(0.1)) {
                s.followers.push_back(dog(rng));
            }
            break;
        case Setting::old_town:
            if (rng.chance(0.14)) {
                s.who = {"mannequin", "variant=wide/steve;head=iron_helmet;chest=iron_chestplate;legs=iron_leggings;feet=iron_boots;hand=iron_sword;offhand=shield"};
                s.pace = 1.1;
            } else {
                s.who = villager(climate, rng);
                if (rng.chance(0.08)) {
                    s.followers.push_back(rng.chance(0.5) ? dog(rng) : Being{"donkey", ""});
                }
            }
            break;
        case Setting::country:
            if (rng.chance(0.35)) {
                static constexpr std::array<std::string_view, 4> kCoats{"creamy", "white", "brown", "gray"};
                s.who = {"wandering_trader", ""};
                for (int i = rng.pick(1, 2); i > 0; --i) {
                    s.followers.push_back({"trader_llama", std::format("variant={}", rng.of(kCoats))});
                }
            } else if (rng.chance(0.5)) {
                s.who = human(rng, false);
                s.who.options += rng.chance(0.5) ? ";hand=stick" : ";hand=filled_map";
                if (rng.chance(0.3)) {
                    s.followers.push_back(dog(rng));
                }
            } else {
                s.who = villager(climate, rng);
            }
            break;
    }
    return s;
}

std::optional<Band> pick_band(const Surroundings& here, Rng& rng) {
    const Ground& g = here.ground;
    if (g.kind == GroundKind::water) {
        return in_water(here, rng);
    }
    if (g.kind != GroundKind::ground) {
        return std::nullopt;
    }
    Band people;
    people.people = true;
    people.pace = 0.6;
    if (here.setting == Setting::country) {
        if (g.block == "farmland") {
            people.members.push_back({"villager", std::format("variant={};profession=farmer;hand=iron_hoe", folk(here.climate))});
            people.reach = 7;
            return people;
        }
        if (!g.open_sky) {
            if (is_green(g.block) || is_sand(g.block)) {
                return std::nullopt;
            }
            people.members.push_back(villager(here.climate, rng));  // someone at home
            people.reach = 5;
            return people;
        }
        return in_the_country(here, rng);
    }
    if (!g.open_sky) {
        // Shoppers, clerks and people at home.
        for (int i = rng.pick(1, 3); i > 0; --i) {
            // Mannequins cannot find their own way, so indoors everyone is a villager.
            people.members.push_back(villager(here.climate, rng));
        }
        people.reach = 7;
        people.longest_rest = 25;
        return people;
    }
    const double roll = rng.unit();
    if (is_green(g.block) || is_sand(g.block)) {
        if (roll < 0.5) {
            for (int i = rng.pick(1, 3); i > 0; --i) {
                people.members.push_back(villager(here.climate, rng));
            }
            return people;
        }
        if (roll < 0.62) {
            return herd(1, [&](int) { return dog(rng); });
        }
        if (roll < 0.76) {
            return herd(1, [&](int) { return cat(rng); });
        }
        if (is_green(g.block) && roll < 0.86) {
            return herd(rng.pick(1, 3), [](int) { return Being{"rabbit", "variant=salt_and_pepper"}; });
        }
        if (is_green(g.block) && here.climate != Climate::cold) {
            Band birds = herd(rng.pick(1, 3), [&](int) { return rng.chance(0.5) ? Being{"parrot", "variant=green"} : Being{"parrot", "variant=gray"}; }, 14);
            birds.moves = Moves::flies;
            return birds;
        }
        return std::nullopt;
    }
    if (roll < 0.3) {
        people.members.push_back(villager(here.climate, rng));
        return people;
    }
    if (here.setting == Setting::old_town && roll < 0.6) {
        return herd(rng.pick(1, 3), [&](int) { return rng.chance(0.7) ? Being{"chicken", "variant=temperate"} : Being{"pig", "variant=temperate"}; }, 7);
    }
    if (roll < 0.75) {
        return herd(1, [&](int) { return rng.chance(0.6) ? cat(rng) : dog(rng); });
    }
    return std::nullopt;
}

bool suits(Moves moves, bool people, const Ground& g) {
    if (moves == Moves::swims) {
        return g.kind == GroundKind::water && g.depth >= 2;
    }
    if (g.kind != GroundKind::ground) {
        return false;
    }
    if (moves == Moves::flies) {
        return g.open_sky;
    }
    static constexpr std::array<std::string_view, 16> kNoPlaceToStand{"fence", "wall", "leaves", "glass", "iron_bars", "lantern", "cactus", "campfire", "magma", "hopper", "cauldron", "chest", "table", "bed", "composter", "barrel"};
    if (std::ranges::any_of(kNoPlaceToStand, [&](std::string_view word) { return g.block.contains(word); })) {
        return false;
    }
    return people || g.block != "farmland";
}
