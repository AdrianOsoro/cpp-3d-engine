#include "life/street_looks.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <format>
#include <string>

#include "life/traffic.hpp"

namespace {

constexpr std::array<std::string_view, 9> kSkins{"alex", "ari", "efe", "kai", "makena", "noor", "steve", "sunny", "zuri"};
constexpr std::array<std::string_view, 12> kCloth{"b03a2e", "1f4e79", "2e6b3a", "d9a441", "3b3b45", "7a4b8c", "e8e2d4", "8c5a33", "c96f8b", "4fa3a5", "22304f", "6e2433"};
constexpr std::array<std::string_view, 6> kTrousers{"2b3a55", "2a2a2e", "6b5b45", "4a5a6a", "8a8577", "3d4a35"};
constexpr std::array<std::string_view, 5> kShirts{"35506e", "7b4a2f", "4c7a34", "5b3a6e", "8a2f3a"};
constexpr std::array<std::string_view, 9> kDogs{"pale", "woods", "ashen", "black", "chestnut", "rusty", "spotted", "striped", "snowy"};

}  // namespace

Being dressed_as(Dress dress, Rng& rng, std::string_view in_hand) {
    std::string text = std::format("variant={}/{};scale={:.2f}", rng.chance(0.5) ? "wide" : "slim", rng.of(kSkins), rng.range(0.9, 1.04));
    const auto wear = [&](std::string_view head, std::string_view chest, std::string_view legs, std::string_view feet) {
        for (const auto& [slot, item, colour] : {std::tuple{"head", "leather_helmet", head}, {"chest", "leather_chestplate", chest}, {"legs", "leather_leggings", legs}, {"feet", "leather_boots", feet}}) {
            if (!colour.empty()) {
                text += std::format(";{}={}#{}", slot, item, colour);
            }
        }
    };
    switch (dress) {
        case Dress::plain: wear(rng.chance(0.1) ? rng.of(kCloth) : "", rng.chance(0.65) ? rng.of(kCloth) : "", rng.chance(0.55) ? rng.of(kTrousers) : "", rng.chance(0.5) ? "3a2a20" : ""); break;
        case Dress::keeper: wear("", rng.of(kShirts), "2a2a2e", ""); break;
        case Dress::barista: wear("", "3a2a20", "1d1d20", ""); break;
        case Dress::waiter: wear("", "1d1d20", "1d1d20", "1d1d20"); break;
        case Dress::cook: wear("f4f4f0", "f4f4f0", "2a2a2e", ""); break;
        case Dress::busker: wear("3b2b45", "8c2f4a", "2b3a55", "1e1a18"); break;
        case Dress::police: wear("16213c", "1d2f57", "16213c", "101010"); break;
        case Dress::cleaner: wear("", "ff7a00", "2c3a58", "151515"); break;
    }
    if (!in_hand.empty()) {
        text += std::format(";hand={}", in_hand);
    }
    return {"mannequin", std::move(text)};
}

Being some_dog(Rng& rng) { return {"wolf", std::format("variant={};scale={:.2f}", rng.of(kDogs), rng.range(0.65, 1))}; }

bool out_of_sight(const Scene& scene, const Spot& at, double reach) {
    return scene.may_appear(at) && scene.may_appear({at.x - reach, at.y, at.z}) && scene.may_appear({at.x + reach, at.y, at.z}) && scene.may_appear({at.x, at.y, at.z - reach}) && scene.may_appear({at.x, at.y, at.z + reach});
}

bool among_vehicles(const Scene& scene, const Spot& at) {
    constexpr double kSize = 0.4, kMargin = 0.2, kFar = 24;
    const Body me{at, 0, 1, 0, kSize, kSize};
    return std::ranges::any_of(scene.traffic.vehicles(), [&](const Vehicle& v) {
        const Bodies b = scene.traffic.bodies(v);
        return std::hypot(b.vehicle.middle.x - at.x, b.vehicle.middle.z - at.z) < kFar && (touch(b.vehicle, me, kMargin) || (b.trailer && touch(*b.trailer, me, kMargin)));
    });
}
