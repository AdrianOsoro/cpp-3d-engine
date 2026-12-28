#include "building/culture.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

#include "building/culture_kit.hpp"
#include "country/atlas.hpp"

namespace culture {

std::string_view name_of(Culture culture) {
    static constexpr std::array<std::string_view, 11> kNames{"timber", "log", "coast", "desert", "canal", "slate", "stilt", "garden", "hillside", "prairie", "eco"};
    return kNames[static_cast<std::size_t>(culture)];
}

std::string_view name_of(Role role) {
    static constexpr std::array<std::string_view, 9> kNames{"hut", "cottage", "house", "large house", "rich house", "inn", "shop", "workshop", "hall"};
    return kNames[static_cast<std::size_t>(role)];
}

namespace {

constexpr double kProvince = 1700;  // a bit over three regions

// The land round Melbourne has builders of its own (src/aussie). These numbers are those of aussie/area.hpp: the middle of
// the city's region, and how far its land reaches with its border at its widest.
constexpr double kMelbourneX = (-2 + 0.5) * region_size, kMelbourneZ = (0 + 0.5) * region_size;
constexpr double kAustralia = 4.6 * region_size;

struct Province {
    int i, k;
};

// Provinces are the cells round points that are scattered over a grid, so their borders run in no particular direction.
Province province_at(std::uint64_t seed, double x, double z) {
    const int ci = static_cast<int>(std::floor(x / kProvince)), ck = static_cast<int>(std::floor(z / kProvince));
    Province best{ci, ck};
    double nearest = 1e18;
    for (int i = ci - 1; i <= ci + 1; ++i) {
        for (int k = ck - 1; k <= ck + 1; ++k) {
            const double px = (i + 0.15 + 0.7 * unit_at(seed, i, 1, k)) * kProvince, pz = (k + 0.15 + 0.7 * unit_at(seed, i, 2, k)) * kProvince;
            const double away = std::hypot(px - x, pz - z);
            if (away < nearest) {
                nearest = away, best = {i, k};
            }
        }
    }
    return best;
}

}  // namespace

Culture culture_at(const Atlas& atlas, double x, double z) {
    if (std::hypot(x - kMelbourneX, z - kMelbourneZ) < kAustralia) {
        return Culture::timber;
    }
    const std::uint64_t seed = stream_seed(atlas.seed(), "cultures");
    // The climate of the surroundings: single places flicker where two climates meet.
    int dry = 0, cold = 0, wet = 0;
    double low = 1e9, high = -1e9, sum = 0;
    constexpr double kApart = 90;
    for (int i = -2; i <= 2; ++i) {
        for (int k = -2; k <= 2; ++k) {
            const Climate climate = atlas.climate(x + i * 30, z + k * 30);
            dry += climate == Climate::dry ? 1 : 0;
            cold += climate == Climate::cold ? 1 : 0;
            const double h = atlas.ground(x + i * kApart, z + k * kApart);
            wet += h < sea_level + 1 ? 1 : 0;
            low = std::min(low, h), high = std::max(high, h), sum += h;
        }
    }
    const bool by_sea = wet >= 2, steep = high - low > 34, lowland = sum / 25 < sea_level + 14;
    struct Share {
        Culture culture;
        double weight;
    };
    std::vector<Share> shares;
    if (cold > 12) {
        shares = {{Culture::log, 5}, {Culture::slate, steep ? 2.5 : 1.0}, {Culture::timber, 1}, {Culture::eco, 0.6}};
    } else if (dry > 12) {
        shares = {{Culture::desert, 5}, {Culture::coast, by_sea ? 4.0 : 0.6}, {Culture::hillside, steep ? 3.0 : 0.8}, {Culture::prairie, steep ? 0.4 : 1.5}};
    } else {
        shares = {{Culture::timber, 1.4}, {Culture::canal, lowland ? 2.4 : 0.8}, {Culture::slate, steep ? 2.6 : 1.0}, {Culture::garden, 1.8}, {Culture::hillside, steep ? 2.0 : 0.6},
                  {Culture::prairie, steep ? 0.4 : 1.8}, {Culture::eco, 1.2}, {Culture::stilt, by_sea || lowland ? 1.8 : 0.1}, {Culture::coast, by_sea ? 2.4 : 0.1}};
    }
    // Each province has one lot of its own for every culture, so that neighbouring villages on slightly different land
    // still agree most of the time.
    const Province home = province_at(seed, x, z);
    Culture best = shares.front().culture;
    double most = -1;
    for (const Share& share : shares) {
        const double luck = unit_at(seed, home.i, 10 + static_cast<int>(share.culture), home.k);
        const double score = std::pow(luck, 1 / share.weight);
        if (score > most) {
            most = score, best = share.culture;
        }
    }
    return best;
}

Size lot_size(Culture culture, Role role, Rng& rng) {
    Size size{};
    switch (role) {
        case Role::hut: size = {rng.pick(9, 10), rng.pick(9, 11)}; break;
        case Role::cottage: size = {rng.pick(11, 13), rng.pick(11, 12)}; break;
        case Role::house: size = {rng.pick(12, 14), rng.pick(12, 14)}; break;
        case Role::large_house: size = {rng.pick(15, 17), rng.pick(14, 16)}; break;
        case Role::rich_house: size = {rng.pick(18, 20), rng.pick(17, 19)}; break;
        case Role::inn: size = {17, 16}; break;
        case Role::shop: size = {rng.pick(11, 13), 13}; break;
        case Role::workshop: size = {rng.pick(12, 14), 13}; break;
        case Role::hall: size = {17, 20}; break;
    }
    if (culture == Culture::canal && role != Role::hall) {
        size.width = std::max(9, size.width - 3);  // narrow fronts
    }
    if (culture == Culture::stilt || (culture == Culture::desert && role != Role::hut && role != Role::shop)) {
        size.depth += 2;  // stairs up to the deck, or a court
    }
    return size;
}

Role any_role(Rng& rng) {
    const double roll = rng.unit();
    return roll < 0.16 ? Role::hut : roll < 0.44 ? Role::cottage : roll < 0.72 ? Role::house : roll < 0.84 ? Role::large_house : roll < 0.9 ? Role::rich_house : roll < 0.95 ? Role::shop : Role::workshop;
}

Built build(World& world, const Lot& lot, Culture culture, Role role, std::uint64_t seed) {
    constexpr int kLeast = 9;
    if (lot.width() < kLeast || lot.depth() < kLeast) {
        throw std::invalid_argument(std::format("a lot of {} by {} is too small for a {} {}", lot.width(), lot.depth(), name_of(culture), name_of(role)));
    }
    // Large plans need large lots; a smaller lot gets the largest house that fits it.
    const auto fits = [&](int width, int depth) { return lot.width() >= width && lot.depth() >= depth; };
    if (role == Role::hall && !fits(15, 13)) {
        role = Role::inn;
    }
    if ((role == Role::rich_house && !fits(16, 15)) || (role == Role::inn && !fits(14, 13))) {
        role = Role::large_house;
    }
    if (role == Role::large_house && !fits(14, 13)) {
        role = Role::house;
    }
    if ((role == Role::house || role == Role::shop || role == Role::workshop) && !fits(culture == Culture::canal ? 9 : 10, 11)) {
        role = Role::cottage;
    }
    if (role == Role::cottage && !fits(9, 10)) {
        role = Role::hut;
    }
    switch (culture) {
        case Culture::log: return build_log(world, lot, role, seed);
        case Culture::coast: return build_coast(world, lot, role, seed);
        case Culture::desert: return build_desert(world, lot, role, seed);
        case Culture::canal: return build_canal(world, lot, role, seed);
        case Culture::slate: return build_slate(world, lot, role, seed);
        case Culture::stilt: return build_stilt(world, lot, role, seed);
        case Culture::garden: return build_garden(world, lot, role, seed);
        case Culture::hillside: return build_hillside(world, lot, role, seed);
        case Culture::prairie: return build_prairie(world, lot, role, seed);
        case Culture::eco: return build_eco(world, lot, role, seed);
        case Culture::timber: break;
    }
    throw std::invalid_argument("timber houses are built by build_house");
}

Manners manners_of(World& w, Culture culture) {
    switch (culture) {
        case Culture::log: return {"spruce_fence", w.mix({{"gravel", 2}, {"cobblestone", 2}, {"coarse_dirt", 1}}), "spruce_fence", "lantern[hanging=false]"};
        case Culture::coast: return {"diorite_wall", w.mix({{"calcite", 2}, {"smooth_quartz", 1}, {"polished_diorite", 1}}), "diorite_wall", "lantern[hanging=false]"};
        case Culture::desert: return {"mud_brick_wall", w.mix({{"cut_sandstone", 2}, {"smooth_sandstone", 2}, {"packed_mud", 1}}), "mud_brick_wall", "lantern[hanging=false]"};
        case Culture::canal: return {"iron_bars", w.mix({{"bricks", 4}, {"granite", 1}, {"stone_bricks", 1}}), "polished_deepslate_wall", "lantern[hanging=false]"};
        case Culture::slate: return {"cobblestone_wall", w.mix({{"cobblestone", 2}, {"andesite", 2}, {"gravel", 1}, {"mossy_cobblestone", 1}}), "cobblestone_wall", "lantern[hanging=false]"};
        case Culture::stilt: return {"bamboo_fence", w.mix({{"packed_mud", 2}, {"coarse_dirt", 1}, {"jungle_planks", 1}}), "bamboo_fence", "lantern[hanging=false]"};
        case Culture::garden: return {"bamboo_fence", w.mix({{"stone", 2}, {"polished_andesite", 1}, {"gravel", 1}}), "andesite_wall", "lantern[hanging=false]"};
        case Culture::hillside: return {"stone_brick_wall", w.mix({{"terracotta", 2}, {"bricks", 1}, {"granite", 1}}), "iron_bars", "lantern[hanging=false]"};
        case Culture::prairie: return {"birch_fence", w.mix({{"dirt_path", 3}, {"coarse_dirt", 2}, {"gravel", 1}}), "oak_fence", "lantern[hanging=false]"};
        case Culture::eco: return {"birch_fence", w.mix({{"smooth_stone", 2}, {"light_gray_concrete", 1}, {"gravel", 1}}), "polished_andesite_slab[type=double]", "sea_lantern"};
        case Culture::timber: break;
    }
    return {"oak_fence", w.mix({{"cobblestone", 4}, {"stone_bricks", 2}, {"andesite", 2}, {"gravel", 1}, {"mossy_cobblestone", 1}}), "oak_fence", "lantern[hanging=false]"};
}

}  // namespace culture
