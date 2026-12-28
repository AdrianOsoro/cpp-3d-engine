// Who sells what, and for how much.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "play/ledger.hpp"
#include "play/orders.hpp"

namespace play {

struct Good {
    std::string item;   // what one gets
    std::string label;  // what it is called
    Coins price;
    int count = 1;
    std::string note = {};
};

struct Shop {
    std::string name;
    std::string greeting;
    std::vector<Good> goods;
};

// The shop of whoever has this role: one of the names in core/posts.hpp, or a villager's profession. Empty if they sell
// nothing. `variety` picks among several of the same kind, so that not every stall is alike; the same number always
// gives the same shop.
std::optional<Shop> shop_of(std::string_view role, std::uint64_t variety);
// Every role that sells something.
const std::vector<std::string>& selling_roles();
Menu menu_of(const Shop& shop, const std::string& player, std::uint32_t number, Coins balance);

}  // namespace play
