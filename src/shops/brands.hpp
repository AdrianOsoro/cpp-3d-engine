// The shops people in Melbourne know: their names, colours and trades, and what each trade sells, all as plain data.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace shops {

enum class Trade : std::uint8_t {
    supermarket, discount, department, electronics, chemist, bakery, butcher, greengrocer, newsagent, bottle_shop, phones, books, clothes, shoes, jewellery,
    optometrist, bank, post_office, hairdresser, sushi, kebab, coffee, juice, doughnuts, burgers, chicken, noodles, pizza, fish_and_chips, milk_bar, op_shop,
    hardware, office_goods, servo, toys, cinema, pub, club, sausages, nursery
};

struct Good {
    std::string_view name;
    std::string_view item;  // what it is in the player's hands
    int cents;              // Australian, made up but likely
};
std::span<const Good> goods_of(Trade trade);

struct Brand {
    std::string_view name;    // on small signs, and in "work: NAME ..." and "queue: NAME ..."
    std::string_view letters; // on the shop front, in capitals
    Trade trade;
    std::string_view board, paint, accent;  // full blocks: the sign, its letters, and a second colour for the fittings
};
std::span<const Brand> all_brands();
const Brand& brand(std::string_view name);  // throws if there is none
// Finds the shop that a "work: ..." or "queue: ..." place belongs to; null if it is none of these.
const Brand* brand_of_post(std::string_view post);

}  // namespace shops
