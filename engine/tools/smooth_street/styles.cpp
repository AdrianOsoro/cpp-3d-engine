// Only rules and data: what fronts of which age look like here.
#include <algorithm>
#include <array>
#include <optional>

#include "engine/tools/smooth_street/fronts.hpp"
#include "engine/tools/smooth_street/sight.hpp"

namespace street {

namespace {

enum class Age : std::uint8_t { victorian, palazzo, sixties, precast, slits, glass, blue_glass };

// What goes with the age; the walls are chosen after it.
FrontStyle of(Age age) {
    switch (age) {
        case Age::victorian: return {.frame = Stuff::white_paint, .storey = 4.1F, .bay = 2.7F, .wide = 1.25F, .tall = 2.3F, .sill = 0.9F, .deep = 0.3F, .columns = 1, .rows = 2, .sills = true, .strings = true, .pilasters = true, .hoods = true, .arched = 0, .cornice = 0.95F};
        case Age::palazzo: return {.frame = Stuff::dark_steel, .storey = 3.9F, .bay = 3.6F, .wide = 2.3F, .tall = 2.4F, .sill = 0.8F, .deep = 0.38F, .proud = 0.16F, .columns = 3, .rows = 2, .sills = true, .pilasters = true, .cornice = 1.3F, .shops = 5};
        case Age::sixties: return {.frame = Stuff::steel, .storey = 3.5F, .bay = 3, .wide = 2.8F, .tall = 1.75F, .sill = 0.95F, .deep = 0.22F, .columns = 2, .rows = 1, .cornice = 0};
        case Age::precast: return {.frame = Stuff::dark_steel, .storey = 3.6F, .bay = 3, .wide = 1.9F, .tall = 2, .sill = 0.85F, .deep = 0.5F, .columns = 1, .rows = 1, .cornice = 0};
        case Age::slits: return {.between = Stuff::front_dark, .frame = Stuff::dark_steel, .storey = 3.3F, .bay = 2.5F, .wide = 0.95F, .tall = 2.1F, .sill = 0.6F, .deep = 0.45F, .proud = 0.32F, .columns = 1, .rows = 2, .cornice = 0};
        case Age::blue_glass: return {.wall = Stuff::steel, .between = Stuff::tower_blue, .glass = Stuff::tower_blue, .frame = Stuff::dark_steel, .storey = 3.9F, .bay = 1.5F, .wide = 1.42F, .tall = 2.9F, .sill = 0.5F, .deep = 0.12F, .proud = 0.08F, .columns = 1, .rows = 1, .cornice = 0, .shops = 6, .awning = false};
        default: return {.wall = Stuff::dark_steel, .between = Stuff::front_dark, .glass = Stuff::tower_glass, .frame = Stuff::dark_steel, .storey = 3.9F, .bay = 1.6F, .wide = 1.5F, .tall = 2.7F, .sill = 0.7F, .deep = 0.14F, .proud = 0.07F, .columns = 1, .rows = 1, .cornice = 0, .shops = 6, .awning = false};
    }
}
FrontStyle dressed(Age age, Stuff wall, Stuff trim) {
    FrontStyle out = of(age);
    if (age == Age::glass || age == Age::blue_glass) {
        return out;
    }
    out.wall = wall, out.trim = trim;
    if (age != Age::slits) {
        out.between = wall;
    }
    return out;
}

// Those next to the landmarks, by eye from free photographs of the street. Their numbers are the city's.
struct Known {
    std::int64_t structure;
    Age age;
    Stuff wall, trim;
    Stuff frame = Stuff::white_paint;
};
constexpr std::array<Known, 14> kKnown{{
    {809217, Age::victorian, Stuff::front_rose, Stuff::front_cream, Stuff::pub_green},  // next to the corner house, with green windows
    {814052, Age::slits, Stuff::front_white, Stuff::front_white, Stuff::dark_steel},    // the tower behind it: white, with dark slits
    {801339, Age::victorian, Stuff::front_blue, Stuff::front_white},
    {805487, Age::victorian, Stuff::front_brick, Stuff::front_cream},
    {806304, Age::palazzo, Stuff::front_grey, Stuff::front_grey, Stuff::dark_steel},
    {813650, Age::sixties, Stuff::front_cream, Stuff::front_cream},
    {814888, Age::precast, Stuff::front_rose, Stuff::front_rose},
    {811467, Age::palazzo, Stuff::front_cream, Stuff::front_cream, Stuff::dark_steel},  // the Nicholas Building
    {901135, Age::victorian, Stuff::front_cream, Stuff::front_white},
    {809580, Age::victorian, Stuff::front_brick, Stuff::front_cream},                   // beyond the chapter house: red, with pale bands
    {808077, Age::blue_glass, Stuff::steel, Stuff::steel},
    {815573, Age::palazzo, Stuff::front_cream, Stuff::front_cream},
    {806370, Age::victorian, Stuff::front_cream, Stuff::front_cream},                   // the Forum
    {819023, Age::palazzo, Stuff::front_cream, Stuff::front_white, Stuff::dark_steel},
}};

}  // namespace

FrontStyle style_of(std::int64_t structure, double high) {
    if (const auto known = std::ranges::find(kKnown, structure, &Known::structure); known != kKnown.end()) {
        FrontStyle out = dressed(known->age, known->wall, known->trim);
        if (known->age != Age::blue_glass) {
            out.frame = known->frame;
        }
        return out;
    }
    const auto lot = [&](std::uint32_t kind) { return chance(static_cast<std::uint32_t>(structure), 400 + kind); };
    const float r = lot(0);
    const Age age = high < 24 ? (r < 0.68F ? Age::victorian : r < 0.85F ? Age::sixties : Age::palazzo) : high < 48 ? (r < 0.38F ? Age::palazzo : r < 0.60F ? Age::sixties : r < 0.80F ? Age::precast : r < 0.9F ? Age::slits : Age::glass) : (r < 0.30F ? Age::glass : r < 0.55F ? Age::blue_glass : r < 0.80F ? Age::precast : r < 0.9F ? Age::slits : Age::sixties);
    constexpr std::array<Stuff, 8> kOld{Stuff::front_cream, Stuff::front_brick, Stuff::front_white, Stuff::front_grey, Stuff::front_brick, Stuff::front_blue, Stuff::front_rose, Stuff::front_cream};
    constexpr std::array<Stuff, 6> kNew{Stuff::front_concrete, Stuff::front_white, Stuff::front_grey, Stuff::front_rose, Stuff::front_concrete, Stuff::front_cream};
    const bool old = age == Age::victorian || age == Age::palazzo;
    const Stuff wall = old ? kOld[static_cast<std::size_t>(lot(1) * 7.99F)] : kNew[static_cast<std::size_t>(lot(1) * 5.99F)];
    FrontStyle out = dressed(age, wall, wall == Stuff::front_brick || lot(2) < 0.3F ? (lot(3) < 0.6F ? Stuff::front_cream : Stuff::front_white) : wall);
    out.bay *= 0.9F + 0.25F * lot(4), out.storey *= 0.95F + 0.1F * lot(5);
    if (age == Age::victorian) {
        out.arched = lot(6) < 0.35F ? 0 : lot(6) < 0.6F ? 1 : -1, out.hoods = lot(7) < 0.6F, out.pilasters = lot(8) < 0.5F;
    }
    return out;
}

}  // namespace street
