#include "play/trade.hpp"

#include <algorithm>
#include <format>
#include <map>

namespace play {

namespace {

using Shops = std::vector<Shop>;

const std::map<std::string, Shops, std::less<>>& catalogue() {
    static const std::map<std::string, Shops, std::less<>> kShops = [] {
        std::map<std::string, Shops, std::less<>> s;
        const Shop bakery{"Bakery", "Straight from the oven.", {{"bread", "Warm loaf", 3}, {"cookie", "Oat biscuits", 2, 4}, {"pumpkin_pie", "Pumpkin pie", 5}, {"cake", "Birthday cake", 12}, {"bread", "Bag of rolls", 8, 3}}};
        const Shop butcher{"Butcher", "Cut this morning.", {{"cooked_beef", "Roast beef", 7}, {"cooked_porkchop", "Pork chop", 6}, {"cooked_chicken", "Roast chicken", 5}, {"cooked_mutton", "Mutton", 5}, {"rabbit_stew", "Rabbit stew", 6}}};
        const Shop greens{"Fruit and vegetables", "All picked today.", {{"apple", "Crisp apples", 2, 2}, {"carrot", "Bunch of carrots", 2, 4}, {"melon_slice", "Melon slices", 2, 4}, {"sweet_berries", "Bowl of berries", 3, 6}, {"baked_potato", "Baked potato", 3}, {"beetroot", "Beetroots", 2, 4}}};
        const Shop fish{"Fishmonger", "It was swimming at dawn.", {{"cooked_cod", "Grilled cod", 4}, {"cooked_salmon", "Smoked salmon", 6}, {"dried_kelp", "Seaweed crisps", 2, 4}, {"fishing_rod", "Fishing rod", 15}}};
        const Shop flowers{"Flowers", "For someone special?", {{"poppy", "Poppies", 2, 3}, {"cornflower", "Cornflowers", 2, 3}, {"sunflower", "Sunflower", 3}, {"pink_tulip", "Pink tulips", 3, 3}, {"peony", "Peony", 4}, {"flower_pot", "Flower pot", 2}}};
        const Shop grill{"Grill", "Sauce with that?", {{"cooked_beef", "Burger", 6}, {"cooked_chicken", "Chicken wrap", 5}, {"baked_potato", "Loaded potato", 4}, {"cooked_porkchop", "Hot dog", 4}, {"honey_bottle", "Lemonade", 2}}};
        const Shop noodles{"Noodle stand", "Careful, it is hot.", {{"mushroom_stew", "Mushroom noodles", 5}, {"suspicious_stew", "Spicy noodles", 6, 1, "The cook will not say what is in it"}, {"cooked_salmon", "Salmon skewer", 5}, {"honey_bottle", "Iced tea", 2}}};
        const Shop ice{"Ice cream", "One scoop or two?", {{"snowball", "Vanilla scoop", 2}, {"sweet_berries", "Berry sundae", 4}, {"cookie", "Ice cream sandwich", 3}, {"honey_bottle", "Milkshake", 3}}};
        const Shop kiosk{"Kiosk", "Papers, snacks, odds and ends.", {{"paper", "Newspaper", 1}, {"cookie", "Chocolate biscuits", 2, 3}, {"apple", "Apple", 1}, {"honey_bottle", "Fizzy drink", 2}, {"map", "Blank map", 6}, {"filled_map", "Picture postcard", 2}}};
        const Shop general{"General store", "If we lack it, you do not need it.", {{"torch", "Torches", 3, 8}, {"bread", "Sliced bread", 3}, {"bucket", "Bucket", 6}, {"string", "String", 2, 4}, {"compass", "Compass", 10}, {"clock", "Alarm clock", 12}, {"lantern", "Lantern", 6}, {"shears", "Scissors", 5}}};
        const Shop cafe{"Cafe", "Take any table you like.", {{"honey_bottle", "Coffee", 2}, {"cake", "Whole cheesecake", 12}, {"cookie", "Cookies", 2, 3}, {"bread", "Toasted sandwich", 4}, {"pumpkin_pie", "Slice of pie", 4}}};
        const Shop restaurant{"Restaurant", "May I recommend the salmon?", {{"cooked_salmon", "Salmon in butter", 9}, {"cooked_beef", "Steak and chips", 11}, {"beetroot_soup", "Beetroot soup", 6}, {"mushroom_stew", "Mushroom risotto", 8}, {"pumpkin_pie", "Dessert of the day", 5}, {"honey_bottle", "Elderflower water", 3}}};
        const Shop bar{"Bar", "What will it be?", {{"honey_bottle", "Ginger ale", 3}, {"potion", "Glass of water", 1}, {"baked_potato", "Crisps", 2}, {"cooked_chicken", "Chicken wings", 5}}};
        const Shop tavern{"Tavern", "Sit by the fire, traveller.", {{"honey_bottle", "Mead", 3}, {"rabbit_stew", "Rabbit stew", 5}, {"bread", "Bread and cheese", 3}, {"cooked_mutton", "Leg of mutton", 6}}};
        const Shop chemist{"Pharmacy", "Get well soon.", {{"honey_bottle", "Cough syrup", 5}, {"paper", "Plasters", 2, 2}, {"glow_berries", "Vitamins", 4, 4}, {"glistering_melon_slice", "Tonic", 8}}};
        const Shop hotel{"Hotel", "Welcome. How long will you stay?", {{"tripwire_hook", "Room key, single", 20, 1, "Sleep in any free room"}, {"tripwire_hook", "Room key, suite", 45, 1, "The top floor, with a view"}, {"bread", "Breakfast", 5}, {"paper", "Postcard of the hotel", 1}}};
        const Shop cinema{"Tickets", "Next showing starts soon.", {{"paper", "Cinema ticket", 8}, {"paper", "Matinee ticket", 5}, {"cookie", "Popcorn", 3, 4}, {"honey_bottle", "Large lemonade", 3}}};
        const Shop rides{"Rides", "Hold on tight!", {{"paper", "Ride ticket", 3}, {"paper", "Five rides", 12, 5}, {"pink_wool", "Candy floss", 2}, {"apple", "Toffee apple", 2}}};
        const Shop bookshop{"Books", "Quietly, please.", {{"book", "Paperback novel", 5}, {"writable_book", "Notebook and pen", 7}, {"map", "Atlas page", 6}, {"paper", "Writing paper", 2, 6}}};
        const Shop smithy{"Smithy", "Good iron lasts a lifetime.", {{"iron_axe", "Woodcutter's axe", 24}, {"iron_shovel", "Shovel", 16}, {"shears", "Shears", 10}, {"iron_chain", "Chain", 6, 2}}};
        const Shop tailor{"Tailor", "That colour suits you.", {{"leather_chestplate", "Leather jacket", 18}, {"leather_boots", "Walking boots", 12}, {"leather_helmet", "Cap", 8}, {"white_wool", "Woollen blanket", 6, 2}}};
        const Shop mason{"Stonemason", "Mind your toes.", {{"flower_pot", "Clay pot", 2}, {"decorated_pot", "Painted jar", 9}, {"brick", "Bricks", 4, 8}}};
        const Shop fletcher{"Fletcher", "Straight as a rule.", {{"bow", "Hunting bow", 20}, {"arrow", "Arrows", 4, 8}, {"feather", "Quill", 1}}};
        const Shop maps{"Maps", "Every road, and most of the paths.", {{"map", "Blank map", 6}, {"compass", "Compass", 10}, {"spyglass", "Spyglass", 18}, {"paper", "Paper", 2, 6}}};
        s["baker"] = {bakery};
        s["butcher"] = {butcher};
        s["greengrocer"] = {greens};
        s["farmer"] = {greens};
        s["fisherman"] = s["fisher"] = {fish};
        s["florist"] = {flowers};
        s["vendor"] = {grill, noodles, kiosk, greens, ice};
        s["grill_cook"] = {grill, noodles};
        s["ice_cream_seller"] = {ice};
        s["keeper"] = {general, bookshop, tailor, kiosk};
        s["cashier"] = {general, cafe};
        s["wandering_trader"] = {maps, general, flowers};
        s["cook"] = s["waiter"] = {restaurant, cafe};
        s["barkeeper"] = {bar, tavern};
        s["pharmacist"] = {chemist};
        s["receptionist"] = {hotel};
        s["attendant"] = {rides, cinema};
        s["librarian"] = {bookshop};
        s["smith"] = s["armorer"] = s["toolsmith"] = s["weaponsmith"] = {smithy};
        s["leatherworker"] = s["shepherd"] = {tailor};
        s["mason"] = {mason};
        s["fletcher"] = {fletcher};
        s["cartographer"] = {maps};
        return s;
    }();
    return kShops;
}

}  // namespace

std::optional<Shop> shop_of(std::string_view role, std::uint64_t variety) {
    const auto found = catalogue().find(role);
    if (found == catalogue().end()) {
        return std::nullopt;
    }
    return found->second[variety % found->second.size()];
}

const std::vector<std::string>& selling_roles() {
    static const std::vector<std::string> kRoles = [] {
        std::vector<std::string> roles;
        for (const auto& [role, shops] : catalogue()) {
            roles.push_back(role);
        }
        return roles;
    }();
    return kRoles;
}

Menu menu_of(const Shop& shop, const std::string& player, std::uint32_t number, Coins balance) {
    Menu menu{player, number, std::format("{} - you have {} coins", shop.name, balance), {}};
    for (const Good& g : shop.goods) {
        std::string note = std::format("{} {}{}", g.price, g.price == 1 ? "coin" : "coins", g.price > balance ? " - too dear for you" : "");
        if (!g.note.empty()) {
            note += "\n" + g.note;
        }
        menu.choices.push_back({g.item, g.count > 1 ? std::format("{} x {}", g.count, g.label) : g.label, std::move(note)});
    }
    menu.choices.push_back({"oak_sign", "Just a chat", "Free of charge"});
    return menu;
}

}  // namespace play
