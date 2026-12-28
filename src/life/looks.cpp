#include "life/looks.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>

namespace jobs {

namespace {

// Clothes for a job. Empty means whatever they like; "-" means nothing there.
struct Outfit {
    std::string_view head, chest, legs, feet, hand, offhand;
    std::string_view profession;  // of a villager who does the same; empty if there is none
};

Outfit outfit_of(Role role, Setting setting) {
    const bool city = setting == Setting::city;
    switch (role) {
        case Role::grill_cook:
        case Role::cook: return {"leather_helmet#f4f4f0", "leather_chestplate#f4f4f0", "", "", "iron_shovel", "", "butcher"};
        case Role::baker: return {"leather_helmet#f4f4f0", "leather_chestplate#efe3c8", "", "", "bread", "", "farmer"};
        case Role::barista: return {"-", "leather_chestplate#3a2a20", "leather_leggings#1d1d20", "", "glass_bottle", "", "butcher"};
        case Role::vendor: return {"", "leather_chestplate#b8452f", "", "", "", "", "butcher"};
        case Role::ice_cream_seller: return {"leather_helmet#f7b6cc", "leather_chestplate#f7b6cc", "", "", "snowball", "", ""};
        case Role::florist: return {"-", "leather_chestplate#5f9e4a", "", "", "poppy", "", "shepherd"};
        case Role::greengrocer: return {"", "leather_chestplate#4c7a34", "", "", "apple", "", "farmer"};
        case Role::keeper: return {"-", "leather_chestplate#35506e", "", "", "", "", "librarian"};
        case Role::cashier: return {"-", "leather_chestplate#c23b3b", "leather_leggings#2a2a2e", "", "paper", "", ""};
        case Role::waiter: return {"-", "leather_chestplate#1d1d20", "leather_leggings#1d1d20", "leather_boots#1d1d20", "glass_bottle", "", "butcher"};
        case Role::barkeeper: return {"-", "leather_chestplate#6b3f22", "", "", "glass_bottle", "", "butcher"};
        case Role::receptionist: return {"-", "leather_chestplate#22304f", "leather_leggings#22304f", "", "", "", ""};
        case Role::librarian: return {"-", "leather_chestplate#7a5c3a", "", "", "book", "", "librarian"};
        case Role::pharmacist:
        case Role::doctor: return {"-", "leather_chestplate#ffffff", "leather_leggings#ffffff", "", city ? "paper" : "potion", "", "cleric"};
        case Role::nurse: return {"-", "leather_chestplate#a9dbe6", "leather_leggings#a9dbe6", "leather_boots#ffffff", "", "", "cleric"};
        case Role::scientist: return {"-", "leather_chestplate#ffffff", "", "", "glass_bottle", "writable_book", "cleric"};
        case Role::office_worker: return {"-", "", "leather_leggings#2a2a2e", "leather_boots#1e1a18", "", "", ""};
        case Role::teacher: return {"-", "leather_chestplate#7b4a2f", "", "", "book", "", "librarian"};
        case Role::priest: return {"-", "leather_chestplate#2b2230", "leather_leggings#2b2230", "leather_boots#1e1a18", "book", "", "cleric"};
        case Role::scholar:
        case Role::reader: return {"", "", "", "", "book", "", "librarian"};
        case Role::police: return {"leather_helmet#16233f", "leather_chestplate#1b2b4d", "leather_leggings#16233f", "leather_boots#101010", "", "", ""};
        case Role::guard:
            if (city) {
                return {"leather_helmet#202024", "leather_chestplate#202024", "leather_leggings#202024", "leather_boots#101010", "", "", ""};
            }
            return {"iron_helmet", "chainmail_chestplate", "chainmail_leggings", "iron_boots", "iron_spear", "shield", ""};
        case Role::firefighter: return {"golden_helmet", "leather_chestplate#a8231c", "leather_leggings#2c2c30", "leather_boots#e0c020", "", "", ""};
        case Role::postman: return {"leather_helmet#c8402a", "leather_chestplate#2b4d80", "", "", "paper", "bundle", ""};
        case Role::sweeper: return {"", "leather_chestplate#f07c1a", "leather_leggings#f07c1a", "", "brush", "", ""};
        case Role::driver: return {"leather_helmet#24365c", "leather_chestplate#4b6fa5", "leather_leggings#24365c", "", "", "", "leatherworker"};
        case Role::attendant: return {"leather_helmet#d63a2a", "leather_chestplate#d63a2a", "", "", "", "", ""};
        case Role::steward: return {"-", "leather_chestplate#1f3c6b", "leather_leggings#1f3c6b", "leather_boots#1e1a18", "", "", ""};
        case Role::builder: return {city ? "golden_helmet" : "", "leather_chestplate#ff8a12", "leather_leggings#4a5a6a", "leather_boots#5a3a22", "iron_axe", "", "mason"};
        case Role::farmer: return {"leather_helmet#d8b45a", "leather_chestplate#7a5230", "leather_leggings#4a5d8a", "leather_boots#4a3018", "iron_hoe", "", "farmer"};
        case Role::gardener: return {"leather_helmet#d8b45a", "leather_chestplate#3f7a3a", "", "leather_boots#4a3018", "shears", "", "farmer"};
        case Role::smith: return {"-", "leather_chestplate#4a2f1c", "leather_leggings#2a2a2e", "", "mace", "", "weaponsmith"};
        case Role::mechanic: return {"", "leather_chestplate#35589a", "leather_leggings#35589a", "leather_boots#1e1a18", "iron_shovel", "", ""};
        case Role::factory_worker: return {"golden_helmet", "leather_chestplate#d7e021", "leather_leggings#2b3a55", "", "iron_shovel", "", ""};
        case Role::artisan: return {"-", "leather_chestplate#9a6a3a", "", "", "shears", "", "fletcher"};
        case Role::miner: return {"golden_helmet", "leather_chestplate#5c5148", "leather_leggings#3b3b45", "", "iron_pickaxe", "", "mason"};
        case Role::docker: return {"", city ? "leather_chestplate#d7e021" : "leather_chestplate#3c5a55", "", "leather_boots#1e1a18", "barrel", "", "fisherman"};
        case Role::courier: return {"leather_helmet#e2b01e", "leather_chestplate#e2b01e", "", "", "chest", "", ""};
        case Role::fisher: return {"leather_helmet#d8b45a", "leather_chestplate#4f6b3a", "", "leather_boots#2f3a2a", "fishing_rod", "", ""};
        case Role::sailor: return {"leather_helmet#ffffff", "leather_chestplate#ffffff", "leather_leggings#22304f", "", "", "", "fisherman"};
        case Role::zookeeper: return {"leather_helmet#b09a5a", "leather_chestplate#b09a5a", "leather_leggings#7a6a3a", "", "bucket", "", ""};
        case Role::lifeguard: return {"leather_helmet#d8231c", "leather_chestplate#d8231c", "leather_leggings#d8231c", "-", "", "", ""};
        case Role::bather: return {"-", "-", "leather_leggings#2f8fb5", "-", "-", "", ""};
        case Role::busker: return {"leather_helmet#3b2b45", "leather_chestplate#8c2f4a", "", "", "goat_horn", "", ""};
        case Role::noble: return {"golden_helmet", "leather_chestplate#6e1f5a", "leather_leggings#3b1f45", "", "", "", "cartographer"};
        case Role::tourist: return {"leather_helmet#efe3c8", "", "", "", "filled_map", "", ""};
        case Role::bird_feeder: return {"", "", "", "", "wheat_seeds", "", ""};
        default: return {};
    }
}

// What the staff of well-known shops wear, by a word in the shop's name.
std::string_view shirt_of(std::string_view trade) {
    struct Shop {
        std::string_view part, chest;
    };
    static constexpr std::array<Shop, 14> kShops{{{"Coles", "leather_chestplate#d6111e"}, {"Woolworths", "leather_chestplate#178841"}, {"ALDI", "leather_chestplate#10296b"}, {"Bunnings", "leather_chestplate#0d5c41"},
                                                  {"Kmart", "leather_chestplate#1c1c22"}, {"Target", "leather_chestplate#c8102e"}, {"BIG W", "leather_chestplate#1246a0"}, {"JB Hi-Fi", "leather_chestplate#1c1c1c"},
                                                  {"Officeworks", "leather_chestplate#1b4fa0"}, {"Australia Post", "leather_chestplate#d6111e"}, {"Myer", "leather_chestplate#1c1c22"}, {"Chemist", "leather_chestplate#1f3f94"},
                                                  {"Dan Murphy", "leather_chestplate#1d4a34"}, {"servo", "leather_chestplate#e8d21c"}}};
    const auto found = std::ranges::find_if(kShops, [&](const Shop& s) { return trade.contains(s.part); });
    return found == kShops.end() ? std::string_view{} : found->chest;
}

std::string_view without_colour(std::string_view item) { return item.substr(0, item.find('#')); }

// Replaces or adds one option.
void wear(std::string& options, std::string_view slot, std::string_view item) {
    if (item.empty()) {
        return;
    }
    const std::string key = std::format(";{}=", slot);
    if (const auto start = options.find(key); start != std::string::npos) {
        options.erase(start, options.find(';', start + 1) - start);
    }
    if (item != "-" && !without_colour(item).empty()) {
        options += key + std::string(item);
    }
}

}  // namespace

Being look_of(Role role, std::string_view trade, Setting setting, Climate climate, bool like_a_player, Rng& rng) {
    if (role == Role::pigeon) {
        return {"parrot", std::format("variant=gray;scale={:.2f}", rng.range(0.6, 0.75))};
    }
    const bool child = role == Role::child || role == Role::pupil;
    if (role == Role::pet) {
        static constexpr std::array<std::string_view, 6> kDogs{"pale", "woods", "chestnut", "rusty", "spotted", "striped"};
        return {"wolf", std::format("variant={};scale={:.2f}", rng.of(kDogs), rng.range(0.6, 1))};
    }
    Outfit outfit = outfit_of(role, setting);
    if (const std::string_view colour = shirt_of(trade); !colour.empty() && role != Role::visitor) {
        outfit.chest = colour;
    }
    const bool villager = !like_a_player && !child && setting != Setting::city && (outfit.profession.empty() ? outfit.chest.empty() : true) && rng.chance(0.7);
    if (villager) {
        Being who = people_of(climate, rng);
        if (!outfit.profession.empty()) {
            const auto start = who.options.find("profession=");
            who.options.replace(start, who.options.find(';', start) - start, std::format("profession={}", outfit.profession));
        }
        return who;
    }
    Being who = person_of(child, rng);
    wear(who.options, "head", outfit.head);
    wear(who.options, "chest", outfit.chest);
    wear(who.options, "legs", outfit.legs);
    wear(who.options, "feet", outfit.feet);
    wear(who.options, "hand", outfit.hand);
    wear(who.options, "offhand", outfit.offhand);
    if (role == Role::visitor && rng.chance(0.3)) {
        static constexpr std::array<std::string_view, 4> kBags{"bundle", "red_bundle", "white_bundle", "bundle"};
        wear(who.options, "offhand", rng.of(kBags));
    }
    return who;
}

}  // namespace jobs
