#include <array>

#include "words/labels.hpp"
#include "words/letters.hpp"
#include "words/signs.hpp"

namespace {

// Beside the door first, then further along the wall.
constexpr std::array kBeside{2, -2, 3, -3, 4, -4, 1, -1};

template <typename Hang>
bool along_wall(int x, int z, Dir street, Hang hang) {
    const Dir right = right_of_reader(street);
    for (const int i : kBeside) {
        if (hang(x + dx(right) * i, z + dz(right) * i)) {
            return true;
        }
    }
    return false;
}

void sign_over(World& world, int x, int y, int z, Dir street, std::string_view name, const SignLook& look) {
    for (const int h : {2, 3}) {
        if (along_wall(x, z, street, [&](int sx, int sz) { return shop_sign(world, sx, y + h, sz, street, name, look); })) {
            return;
        }
    }
}

void plate(World& world, int x, int y, int z, Dir street, const Lines& lines, const SignLook& look) {
    along_wall(x, z, street, [&](int sx, int sz) { return hang_sign(world, sx, y + 1, sz, street, lines, look); });
}

}  // namespace

void label_house(World& world, Trade trade, int x, int y, int z, Dir street, std::uint64_t place) {
    using names::Shop;
    Rng rng(mix_bits(place ^ 0x601));
    const SignLook painted{"spruce", Dye::white, true};
    switch (trade) {
        case Trade::tavern:
            sign_over(world, x, y, z, street, names::inn(place), {"dark_oak", Dye::yellow, true});
            plate(world, x, y, z, street, {"Rooms, soup", "and songs", "Landlord:", names::family_name(place)}, painted);
            break;
        case Trade::merchant: {
            static constexpr std::array kWares{Shop::bakery, Shop::books, Shop::tailor, Shop::herbs, Shop::candles, Shop::pottery, Shop::general, Shop::tea, Shop::maps, Shop::fish};
            const Shop kind = rng.of(kWares);
            sign_over(world, x, y, z, street, names::shop(place, kind), painted);
            break;
        }
        case Trade::workshop: {
            static constexpr std::array kCrafts{Shop::smith, Shop::carpenter, Shop::brewer, Shop::tools, Shop::pottery};
            sign_over(world, x, y, z, street, names::shop(place, rng.of(kCrafts)), {"oak", Dye::black, false});
            break;
        }
        case Trade::warehouse:
        case Trade::netloft:
            if (rng.chance(0.6)) {
                plate(world, x, y, z, street, {names::family_name(place), trade == Trade::netloft ? "nets & ropes" : "stores", "Mind the step"}, painted);
            }
            break;
        case Trade::townhouse:
        case Trade::mansion:
            if (rng.chance(0.3)) {
                plate(world, x, y, z, street, {names::given_name(place), names::family_name(place), rng.chance(0.4) ? "Please knock" : ""}, {"oak", Dye::black, false});
            }
            break;
        default: break;
    }
}

void label_shop(World& world, int x, int y, int z, Dir street, std::uint64_t place, names::Shop kind, int letters_y) {
    const std::string name = names::shop(place, kind);
    sign_over(world, x, y, z, street, name, night_sign());
    Rng rng(mix_bits(place ^ 0x602));
    plate(world, x, y, z, street, {"Open", rng.chance(0.5) ? "8 - 20" : "9 - 18", rng.chance(0.3) ? "Closed at noon" : "Welcome!"}, night_sign());
    if (letters_y == 0) {
        return;
    }
    // Letters need a flat wall behind them and nothing in front of it.
    const std::string_view word = names::word_for(kind);
    const int width = letters_width(word);
    const Dir right = right_of_reader(street);
    const int wx = x - dx(right) * (width / 2), wz = z - dz(right) * (width / 2);
    for (int i = 0; i < width; ++i) {
        for (int h = 0; h < kLetterHeight; ++h) {
            const int lx = wx + dx(right) * i, lz = wz + dz(right) * i;
            const BlockId front = world.get(lx, letters_y + h, lz);
            // Window sills and trims may be covered; other things in the way may not.
            const bool trim = front != air && world.state(front).contains("_stairs");
            if ((front != air && !trim) || world.get(lx - dx(street), letters_y + h, lz - dz(street)) == air) {
                return;
            }
        }
    }
    static constexpr std::array<std::string_view, 5> kPaints{"white_concrete", "yellow_concrete", "red_concrete", "light_blue_concrete", "orange_concrete"};
    big_letters(world, wx, letters_y, wz, street, word, Mix(world.id(rng.of(kPaints))));
}

void label_stall(World& world, int x, int y, int z, Dir street, std::uint64_t place) {
    static constexpr std::array<std::string_view, 12> kOffers{"Fresh today", "Two for three", "Try before you buy", "Best in town", "No haggling", "Haggling welcome",
                                                              "Last ones!", "Straight from the farm", "Ask for more", "Half price at dusk", "Good as new", "Mind the goose"};
    Lines lines{names::given_name(place) + "'s stall"};
    for (std::string& line : wrapped(kOffers[static_cast<std::size_t>(mix_bits(place ^ 0x603) % kOffers.size())])) {
        lines.push_back(std::move(line));
    }
    hang_sign(world, x, y, z, street, lines, {"oak", Dye::black, false});
}
