#include "life/outings.hpp"

#include <array>
#include <format>
#include <string_view>

namespace pets {

namespace {

constexpr std::array<std::string_view, 9> kCoats{"pale", "woods", "ashen", "black", "chestnut", "rusty", "spotted", "striped", "snowy"};
constexpr std::array<std::string_view, 11> kCats{"tabby", "black", "red", "siamese", "british_shorthair", "calico", "persian", "ragdoll", "white", "jellie", "all_black"};
constexpr std::array<std::string_view, 5> kPlumage{"red", "blue", "green", "cyan", "gray"};
constexpr std::array<std::string_view, 9> kCollars{"red", "blue", "lime", "yellow", "orange", "pink", "purple", "light_blue", "black"};
constexpr std::array<std::string_view, 9> kSkins{"alex", "ari", "efe", "kai", "makena", "noor", "steve", "sunny", "zuri"};
constexpr std::array<std::string_view, 8> kBright{"e4572e", "17bebb", "ffc914", "76b041", "d81e5b", "3066be", "f4f4f4", "9b5de5"};
constexpr std::array<std::string_view, 8> kQuiet{"6b5b45", "7a6f5d", "4a5a6a", "8c5a33", "5b6b2f", "6e2433", "9aa3ad", "22304f"};

std::string skin(Rng& rng) { return std::format("variant={}/{}", rng.chance(0.5) ? "wide" : "slim", rng.of(kSkins)); }

}  // namespace

std::string dog_options(double size, bool puppy, Rng& rng) {
    return std::format("variant={};collar={};{}", rng.of(kCoats), rng.of(kCollars), puppy ? "baby=true" : std::format("scale={:.2f}", size));
}

std::string cat_options(bool kitten, Rng& rng) {
    return std::format("variant={};collar={}{}", rng.of(kCats), rng.of(kCollars), kitten ? ";baby=true" : "");
}

std::string parrot_options(Rng& rng) { return std::format("variant={}", rng.of(kPlumage)); }

std::string person_options(double scale, Rng& rng) {
    std::string options = std::format("{};scale={:.2f};chest=leather_chestplate#{}", skin(rng), scale, rng.chance(0.4) ? rng.of(kBright) : rng.of(kQuiet));
    if (rng.chance(0.7)) {
        options += std::format(";legs=leather_leggings#{}", rng.of(kQuiet));
    }
    if (rng.chance(0.7)) {
        options += std::format(";feet=leather_boots#{}", rng.of(kQuiet));
    }
    return options;
}

std::optional<Outing> pick_outing(Setting setting, double hour, bool raining, int share, Rng& rng) {
    const double chance = share / 100.0 * (is_day(hour) ? 1 : 0.12) * (raining ? 0.15 : 1);
    if (!rng.chance(chance)) {
        return std::nullopt;
    }
    Outing out;
    out.person = person_options(rng.range(0.92, 1.05), rng);
    out.pace = rng.range(1.1, 1.6);
    const auto add_dog = [&](double size, bool puppy = false) { out.pets.push_back({"wolf", dog_options(size, puppy, rng)}); };
    const double roll = rng.unit();
    if (setting == Setting::country && roll < 0.35) {
        static constexpr std::array<std::string_view, 6> kHorses{"brown", "chestnut", "black", "white", "creamy", "dark_brown"};
        const bool pony = rng.chance(0.5);
        out.pace = 1.1;
        out.pets.push_back({"horse", std::format("variant={};scale={:.2f}", rng.of(kHorses), pony ? 0.68 : 1.0), Manner::led});
        if (pony && rng.chance(0.7)) {
            out.pets.back().rider = person_options(rng.range(0.55, 0.65), rng);
        }
        return out;
    }
    if (roll < 0.12) {  // a jogger, in bright clothes
        out.person = std::format("{};scale={:.2f};chest=leather_chestplate#{};feet=leather_boots#{}", skin(rng), rng.range(0.92, 1.03), rng.of(kBright), rng.of(kBright));
        out.pace = rng.range(2.5, 3);
        add_dog(rng.range(0.9, 1.05));
    } else if (roll < 0.26) {  // someone old with a stick and a small dog
        out.person = std::format("{};scale={:.2f};chest=leather_chestplate#{};legs=leather_leggings#{};head=leather_helmet#{};hand=stick", skin(rng), rng.range(0.86, 0.93), rng.of(kQuiet), rng.of(kQuiet), rng.of(kQuiet));
        out.pace = rng.range(0.65, 0.85);
        add_dog(rng.range(0.55, 0.68));
    } else if (roll < 0.38) {  // a child with a puppy
        out.person = person_options(rng.range(0.6, 0.74), rng);
        out.pace = rng.range(1, 1.3);
        add_dog(1, true);
    } else if (roll < 0.45) {  // a dog walker with three
        out.person += ";head=leather_helmet#" + std::string(rng.of(kBright));
        out.pace = rng.range(1.1, 1.3);
        add_dog(1);
        add_dog(rng.range(0.75, 0.9));
        add_dog(rng.range(0.58, 0.7));
    } else if (roll < 0.5) {
        const double height = rng.range(0.92, 1.05);
        out.person = person_options(height, rng);
        out.pets.push_back({"parrot", parrot_options(rng), Manner::shoulder, 1.42 * height});
    } else {
        add_dog(rng.range(0.7, 1.08));
        if (rng.chance(0.1)) {
            add_dog(rng.range(0.6, 0.9));
        }
    }
    return out;
}

}  // namespace pets
