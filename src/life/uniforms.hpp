// What people in public services wear.
#pragma once

#include <array>
#include <format>
#include <string>
#include <string_view>

#include "life/cast.hpp"

namespace uniforms {

inline constexpr std::array<std::string_view, 9> kSkins{"alex", "ari", "efe", "kai", "makena", "noor", "steve", "sunny", "zuri"};

inline Being dressed(Rng& rng, std::string_view clothes) {
    const bool wide = rng.chance(0.5);
    return {"mannequin", std::format("variant={}/{};{}", wide ? "wide" : "slim", rng.of(kSkins), clothes)};
}
inline Being police(Rng& rng) { return dressed(rng, "head=leather_helmet#16213c;chest=leather_chestplate#1d2f57;legs=leather_leggings#16213c;feet=leather_boots#101010"); }
inline Being firefighter(Rng& rng) { return dressed(rng, "head=golden_helmet;chest=leather_chestplate#b98a2c;legs=leather_leggings#b98a2c;feet=leather_boots#151515"); }
inline Being paramedic(Rng& rng) { return dressed(rng, "chest=leather_chestplate#2f8f52;legs=leather_leggings#1f5c38;feet=leather_boots#101010"); }
inline Being worker(Rng& rng, std::string_view tool) { return dressed(rng, std::format("head=leather_helmet#ffd800;chest=leather_chestplate#ff7a00;legs=leather_leggings#2c3a58{}{}", tool.empty() ? "" : ";hand=", tool)); }
inline Being collector(Rng& rng) { return dressed(rng, "chest=leather_chestplate#ff7a00;legs=leather_leggings#2e4a2e;feet=leather_boots#151515"); }
inline Being postman(Rng& rng) { return dressed(rng, "head=leather_helmet#2c4f9e;chest=leather_chestplate#e0b020;legs=leather_leggings#22304e;hand=paper"); }
inline Being cleaner(Rng& rng) { return dressed(rng, "head=leather_helmet#ffd800;chest=leather_chestplate#3a86c8;legs=leather_leggings#3a86c8;hand=wet_sponge"); }
inline Being gardener(Rng& rng, std::string_view tool) { return dressed(rng, std::format("head=leather_helmet#c8b070;chest=leather_chestplate#4f7d34;legs=leather_leggings#5a4632;hand={}", tool)); }
inline Being inspector(Rng& rng) { return dressed(rng, "head=leather_helmet#30323c;chest=leather_chestplate#30323c;legs=leather_leggings#30323c;hand=book"); }
inline Being warden(Rng& rng) { return dressed(rng, "head=leather_helmet#ffffff;chest=leather_chestplate#d8f020;legs=leather_leggings#22304e"); }
inline Being guard(Rng& rng) { return {"mannequin", std::format("variant=wide/{};head=iron_helmet;chest=iron_chestplate;legs=iron_leggings;feet=iron_boots;hand=iron_spear;offhand=shield", rng.of(kSkins))}; }
inline Being citizen(Rng& rng) {
    static constexpr std::array<std::string_view, 6> kColours{"7a3b3b", "3b5a7a", "6b6b6b", "3f6b4a", "8a6a3a", "5a3f6b"};
    return dressed(rng, std::format("chest=leather_chestplate#{};legs=leather_leggings#{}", rng.of(kColours), rng.chance(0.5) ? "2b3550" : "3a3a3a"));
}

}  // namespace uniforms
