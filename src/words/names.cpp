#include "words/names.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>

#include "core/noise.hpp"
#include "country/atlas.hpp"
#include "words/australia.hpp"

namespace names {

namespace {

using Words = std::initializer_list<std::string_view>;

template <typename List>
std::string_view pick(const List& list, std::uint64_t number) {
    return list[static_cast<std::size_t>(number % std::size(list))];
}

constexpr std::array<std::string_view, 48> kTownStems{
    "alder", "amber", "aspen", "bell", "bramble", "bright", "cinder", "clover", "copper", "corn", "dapple", "dusk",
    "elder", "ember", "fennel", "fern", "finch", "flint", "gander", "glimmer", "gold", "gorse", "hare", "hazel",
    "heather", "heron", "hollow", "ivory", "juniper", "kestrel", "lark", "linden", "maple", "marsh", "meadow", "mellow",
    "misty", "moss", "otter", "pebble", "plover", "quill", "raven", "rowan", "sorrel", "swallow", "thistle", "willow"};
constexpr std::array<std::string_view, 25> kVillageEnds{"wick", "mere", "stead", "combe", "thorpe", "bourne", "garth", "croft", "dell", "hurst", "beck", "fold", "holt",
                                                        "mead", "brook", "den", "well", "gate", "barrow", "hythe", "rigg", "cote", "march", "lea", "nook"};
constexpr std::array<std::string_view, 27> kCityStems{"alder", "amber", "arden", "bel", "brack", "cal", "cor", "dun", "elm", "gal", "har", "ister", "kel", "lor",
                                                      "mar", "mir", "nor", "pel", "quin", "ros", "sel", "tal", "ulver", "val", "wester", "yar", "zel"};
constexpr std::array<std::string_view, 17> kCityEnds{"port", "mont", "haven", "minster", "dale", "bridge", "gard", "mouth", "vale", "burg", "ford", "stad", "wyn", "moor", "cross", "field", "reach"};

std::string capitalised(std::string text) {
    text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    return text;
}

// Joins two parts without three equal letters in a row or the same syllable twice.
std::string joined(std::string_view stem, std::string_view end) {
    std::string out(stem);
    if (out.back() == end.front()) {
        out.pop_back();
    }
    return capitalised(out + std::string(end));
}

// Combinations that happen to be real towns.
constexpr std::array<std::string_view, 12> kReal{"Belmont", "Dunbridge", "Corbridge", "Selby", "Goldthorpe", "Cornwell", "Brightwell", "Willowbrook", "Marshgate", "Maplestead", "Westerdale", "Rosmoor"};

// Walks through all combinations in such steps that neighbouring regions are far apart in the list, and a repeat comes only
// far away. `count` must have no factor in common with the steps, which are primes larger than any used here.
std::size_t place_in_list(std::uint64_t seed, int region_x, int region_z, std::size_t count) {
    constexpr std::int64_t kStepX = 100'003, kStepZ = 15'485'863;
    const auto n = static_cast<std::int64_t>(count);
    const auto start = static_cast<std::int64_t>(seed % count);
    const std::int64_t at = (start + (region_x * kStepX) % n + (region_z * kStepZ) % n) % n;
    return static_cast<std::size_t>((at + n) % n);
}

// All names of cities that are short enough for a gate.
const std::vector<std::string>& city_names() {
    static const std::vector<std::string> all = [] {
        std::vector<std::string> out;
        for (const std::string_view end : kCityEnds) {
            for (const std::string_view stem : kCityStems) {
                if (std::string name = joined(stem, end); static_cast<int>(name.size()) <= kMostCityLetters && !std::ranges::contains(kReal, name)) {
                    out.push_back(std::move(name));
                }
            }
        }
        return out;
    }();
    return all;
}

const std::vector<std::string>& village_names() {
    static const std::vector<std::string> all = [] {
        std::vector<std::string> out;
        for (const std::string_view end : kVillageEnds) {
            for (const std::string_view stem : kTownStems) {
                if (std::string name = joined(stem, end); !std::ranges::contains(kReal, name)) {
                    out.push_back(std::move(name));
                }
            }
        }
        return out;
    }();
    return all;
}

int area(int value, int size) { return static_cast<int>(std::floor(static_cast<double>(value) / size)); }

}  // namespace

std::uint64_t seed_of(std::uint64_t world_seed) { return stream_seed(world_seed, "atlas"); }

std::string city(std::uint64_t seed, int region_x, int region_z) {
    if (australia::is_here(region_x, region_z)) {
        return std::string(australia::town(region_x, region_z));
    }
    const auto& all = city_names();
    // Cities stand at every second region only.
    return all[place_in_list(stream_seed(seed, "city names"), region_x / 2, region_z / 2, all.size())];
}

std::string village(std::uint64_t seed, int region_x, int region_z) {
    if (australia::is_here(region_x, region_z)) {
        return std::string(australia::town(region_x, region_z));
    }
    const auto& all = village_names();
    return all[place_in_list(stream_seed(seed, "village names"), region_x, region_z, all.size())];
}

std::string settlement(const Atlas& atlas, int region_x, int region_z) {
    if (atlas.city(region_x, region_z)) {
        return city(atlas.seed(), region_x, region_z);
    }
    return atlas.village(region_x, region_z) ? village(atlas.seed(), region_x, region_z) : std::string();
}

std::string feature(std::uint64_t seed, Feature kind, int x, int z) {
    struct Kind {
        int size;  // of the area with one name
        std::vector<std::string_view> forms;  // {} is the word
    };
    static const std::array<Kind, 10> kKinds{{
        {640, {"River {}", "{} River", "{} Water", "River {}"}},
        {256, {"{} Lake", "Lake {}", "{} Tarn", "{} Mere"}},
        {384, {"Mount {}", "{} Peak", "{} Fell", "{} Pike", "The {} Horn"}},
        {384, {"{} Wood", "{} Forest", "{} Copse", "The {} Weald"}},
        {384, {"{} Valley", "{} Dale", "{} Glen"}},
        {384, {"{} Bay", "Bay of {}", "{} Sound"}},
        {256, {"{} Beach", "{} Sands", "{} Strand"}},
        {256, {"Cape {}", "{} Point", "{} Head"}},
        {256, {"{} Island", "Isle of {}", "{} Holm"}},
        {384, {"{} Moor", "{} Heath", "{} Down"}},
    }};
    static constexpr std::array<std::string_view, 40> kWords{
        "Silver", "Otter", "Heron", "Swift", "Hollow", "Whisper", "Falcon", "Winter", "Marten", "Larch", "Badger", "Copper", "Mist", "Raven",
        "Amber", "Wander", "Thunder", "Lantern", "Kettle", "Morrow", "Sable", "Tansy", "Bracken", "Cobble", "Drift", "Eider", "Fable", "Gosling",
        "Harrier", "Juniper", "Kelder", "Lorn", "Mirren", "Nettle", "Osprey", "Pippin", "Quarrel", "Rushy", "Sorrel", "Tarrow"};
    const Kind& k = kKinds[static_cast<std::size_t>(kind)];
    const std::uint64_t h = hash_at(stream_seed(seed, "features"), area(x, k.size), static_cast<int>(kind), area(z, k.size));
    const std::string_view word = pick(kWords, h >> 20);
    return std::vformat(pick(k.forms, h), std::make_format_args(word));
}

std::string street(std::uint64_t seed, int region_x, int region_z, int number, bool runs_east) {
    if (australia::is_here(region_x, region_z)) {
        return australia::street(region_x, region_z, number, runs_east);
    }
    static constexpr std::array<std::string_view, 32> kWords{"Maple", "Orchard", "Station", "Mill", "Harbour", "Garden", "Chestnut", "Market", "Observatory", "Fountain", "Juniper",
                                                             "Museum", "River", "Lantern", "Poplar", "Theatre", "Bakers", "Canal", "Acacia", "Foundry", "Sunset", "Library",
                                                             "Copper", "Weavers", "Magnolia", "College", "Tower", "Meadow", "Printers", "Violet", "Bridge", "Academy"};
    // Steps with an odd length pass every word once before any returns, so all streets of a city differ.
    const std::uint64_t h = hash_at(stream_seed(seed, "streets"), region_x, 0, region_z);
    const std::uint64_t step = (h >> 8) | 1;
    const auto index = static_cast<std::uint64_t>(number * 2 + (runs_east ? 1 : 0));
    return std::format("{} {}", pick(kWords, h + index * step), runs_east ? "Street" : "Avenue");
}

std::string lane(std::uint64_t seed, int number) {
    static constexpr std::array<std::string_view, 30> kWords{"Candle", "Goose", "Tanner", "Cobbler", "Pudding", "Lantern", "Thimble", "Barrel", "Pepper", "Ropewalk",
                                                             "Whistle", "Crooked", "Honey", "Needle", "Bellows", "Pigeon", "Saddle", "Mustard", "Quill", "Farthing",
                                                             "Salt", "Weaver", "Ladle", "Friar", "Turnip", "Button", "Chimney", "Magpie", "Kettle", "Ribbon"};
    static constexpr std::array<std::string_view, 7> kForms{"Lane", "Row", "Street", "Walk", "Way", "Passage", "Hill"};
    // 7 shares no factor with 30, so all lanes of a town differ until every word has been used.
    const std::uint64_t h = stream_seed(seed, "lanes");
    return std::format("{} {}", pick(kWords, h % 1000 + static_cast<std::uint64_t>(number) * 7), pick(kForms, h / 1000 % 1000 + static_cast<std::uint64_t>(number)));
}

int freeway_number(int region_x, int region_z, bool runs_east) {
    // A road is named after the row or column of cities it joins; zigzag turns ... -1, 0, 1 ... into 1, 0, 2 ...
    const int line = (runs_east ? region_z : region_x) / 2;
    const int counted = line < 0 ? -2 * line - 1 : 2 * line;
    return runs_east ? 2 * counted + 2 : 2 * counted + 1;
}

std::string freeway(int region_x, int region_z, bool runs_east) {
    const std::string_view real = australia::freeway(region_x, region_z, runs_east);
    return real.empty() ? std::format("F{}", freeway_number(region_x, region_z, runs_east)) : std::string(real);
}

std::string given_name(std::uint64_t seed) {
    static constexpr std::array<std::string_view, 48> kGiven{
        "Ada", "Alwin", "Anneke", "Barnaby", "Bettina", "Bram", "Cedric", "Clementine", "Corwin", "Dagny", "Dorian", "Edda", "Elowen", "Emeric", "Fenna", "Finn",
        "Gerrit", "Greta", "Hollis", "Ida", "Imre", "Isolde", "Jorin", "Juno", "Kasper", "Leopold", "Linnea", "Ludo", "Mabel", "Marek", "Mira", "Nell",
        "Odette", "Olin", "Oswin", "Petra", "Quentin", "Rosalind", "Rufus", "Saskia", "Silas", "Tilda", "Tobias", "Ulla", "Verity", "Wendel", "Yara", "Zelda"};
    return std::string(pick(kGiven, mix_bits(seed ^ 0x91)));
}

std::string family_name(std::uint64_t seed) {
    static constexpr std::array<std::string_view, 32> kFront{"Fern", "Thistle", "Copper", "Barley", "Puddle", "Candle", "Bramble", "Winter", "Butter", "Clover", "Pepper",
                                                             "Honey", "Larks", "Moss", "Apple", "Rook", "Tumble", "Velvet", "Cobble", "Dandy", "Hazel", "Feather",
                                                             "Gable", "Lantern", "Marrow", "Nettle", "Otter", "Pebble", "Quill", "Russet", "Sparrow", "Wicker"};
    static constexpr std::array<std::string_view, 20> kBack{"whistle", "button", "foot", "thwaite", "worth", "pot", "sby", "wright", "bottom", "low",
                                                            "wick", "shanks", "kettle", "berry", "stone", "leaf", "mantle", "comb", "bridge", "song"};
    return joined(pick(kFront, mix_bits(seed ^ 0x92)), pick(kBack, mix_bits(seed ^ 0x93)));
}

std::string person(std::uint64_t seed) { return given_name(seed) + " " + family_name(seed); }

std::uint64_t at(std::uint64_t seed, int x, int y, int z) { return hash_at(stream_seed(seed, "named places"), x, y, z); }

Shop any_modern_shop(std::uint64_t place) {
    constexpr auto kModern = static_cast<std::uint64_t>(Shop::pottery) + 1;
    return static_cast<Shop>(mix_bits(place ^ 0x94) % kModern);
}

std::string shop(std::uint64_t place, Shop kind) {
    static const std::array<std::vector<std::string_view>, 25> kTrades{{
        {"Bakery", "Bread & Buns", "Pastry Shop"},
        {"Books", "Bookshop", "Books & Maps"},
        {"Tools", "Hardware", "Nuts & Bolts"},
        {"Groceries", "Corner Shop", "Fruit & Veg"},
        {"Flowers", "Florist", "Garden Shop"},
        {"Clothes", "Coats & Hats", "Shoes"},
        {"Cafe", "Coffee House", "Tea & Cake"},
        {"Music", "Strings & Keys", "Records"},
        {"Fish", "Fresh Fish", "Fish & Chips"},
        {"Toys", "Toys & Games", "Kites & Tops"},
        {"Tea", "Tea Room", "Leaf & Pot"},
        {"Lamps", "Lights", "Lamp Shop"},
        {"Maps", "Maps & Globes", "Travel Shop"},
        {"Bicycles", "Bikes & Bells", "Cycle Repairs"},
        {"Pharmacy", "Chemist", "Health Shop"},
        {"Pottery", "Pots & Plates", "Ceramics"},
        {"Smithy", "Forge", "Blacksmith"},
        {"Carpenter", "Joinery", "Chairs & Chests"},
        {"Tailor", "Cloth & Thread", "Fine Coats"},
        {"Brewery", "Ale Store", "Barrels"},
        {"Herbs", "Roots & Herbs", "Apothecary"},
        {"Candles", "Wax & Wick", "Chandler"},
        {"General Store", "Wares", "Goods & Gear"},
        {"Radio & TV", "Gadgets", "Wires & Plugs"},
        {"Furniture", "Sofas & Beds", "Tables"},
    }};
    static constexpr std::array<std::string_view, 24> kMoods{"Blue", "Merry", "Little", "Old", "Golden", "Quiet", "Green", "Corner",
                                                             "Lucky", "Copper", "Honest", "Busy", "Sunny", "Tidy", "Crooked", "Humble",
                                                             "Early", "Gentle", "Red", "Silver", "Brave", "Singing", "Northern", "Patient"};
    static constexpr std::array<std::string_view, 20> kThings{"Kettle", "Lantern", "Magpie", "Button", "Teapot", "Fox", "Acorn", "Feather", "Anchor", "Hedgehog",
                                                              "Umbrella", "Pocket", "Pigeon", "Biscuit", "Compass", "Thimble", "Otter", "Ladder", "Walnut", "Whistle"};
    const std::string_view trade = pick(kTrades[static_cast<std::size_t>(kind)], mix_bits(place ^ 0x95));
    constexpr std::size_t kLongest = 8;  // letters of an owner's name that fit on a hanging sign, with 's
    if (const std::string owner = family_name(place); mix_bits(place ^ 0x96) % 4 != 0 && owner.size() <= kLongest) {
        return std::format("{}'s {}", owner, trade);
    }
    return std::format("{} {} {}", pick(kMoods, mix_bits(place ^ 0x97)), pick(kThings, mix_bits(place ^ 0x98)), trade);
}

std::string_view word_for(Shop kind) {
    static constexpr std::array<std::string_view, 25> kShort{"BREAD", "BOOKS", "TOOLS", "FRUIT", "ROSES", "SHOES", "CAFE", "MUSIC", "FISH", "TOYS", "TEA", "LAMPS",
                                                             "MAPS", "BIKES", "PHARMACY", "POTS", "SMITH", "CHAIRS", "CLOTH", "ALE", "HERBS", "WAX", "WARES", "RADIO", "SOFAS"};
    return kShort[static_cast<std::size_t>(kind)];
}

std::string inn(std::uint64_t place) {
    static constexpr std::array<std::string_view, 24> kHow{"Prancing", "Sleepy", "Laughing", "Golden", "Crooked", "Wandering", "Thirsty", "Drowsy", "Dancing", "One-Eyed", "Silver", "Winking",
                                                           "Jolly", "Gallant", "Muddy", "Red", "Snoring", "Humming", "Runaway", "Weary", "Painted", "Lost", "Whistling", "Speckled"};
    static constexpr std::array<std::string_view, 24> kWhat{"Badger", "Goose", "Barrel", "Miller", "Heron", "Boar", "Tankard", "Giant", "Mule", "Moon", "Trout", "Fiddler",
                                                            "Lantern", "Owl", "Shepherd", "Kettle", "Dragon", "Pilgrim", "Hare", "Sailor", "Toad", "Stag", "Ferret", "Hen"};
    return std::format("The {} {}", pick(kHow, mix_bits(place ^ 0x99)), pick(kWhat, mix_bits(place ^ 0x9a)));
}

std::string station(std::string_view town, std::uint64_t place) {
    static constexpr std::array<std::string_view, 8> kWhich{"Central", "Parkside", "Old Mill", "Riverside", "North Gate", "South Cross", "Junction", "Gardens"};
    return std::format("{} {}", town, pick(kWhich, mix_bits(place ^ 0x9b)));
}

}  // namespace names
