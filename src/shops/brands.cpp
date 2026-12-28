#include "shops/brands.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

namespace shops {

namespace {

constexpr std::array kSupermarket{
    Good{"Loaf of bread", "bread", 350}, Good{"Bananas", "yellow_dye", 390}, Good{"Pink Lady apples", "apple", 490}, Good{"Potatoes 2 kg", "potato", 500},
    Good{"Carrots 1 kg", "carrot", 220}, Good{"Beetroot", "beetroot", 250}, Good{"Watermelon", "melon_slice", 450}, Good{"Pumpkin", "pumpkin", 400},
    Good{"Mushrooms", "brown_mushroom", 380}, Good{"Milk 2 L", "milk_bucket", 310}, Good{"Free-range eggs", "egg", 620}, Good{"Beef mince", "beef", 900},
    Good{"Pork chops", "porkchop", 1100}, Good{"Chicken breast", "chicken", 1050}, Good{"Lamb chops", "mutton", 1800}, Good{"Salmon", "salmon", 1300},
    Good{"Honey", "honey_bottle", 700}, Good{"Sugar", "sugar", 200}, Good{"Biscuits", "cookie", 350}, Good{"Barbecue chicken", "cooked_chicken", 1200}};
constexpr std::array kDiscount{
    Good{"T-shirt", "leather_chestplate", 800}, Good{"Track pants", "leather_leggings", 1500}, Good{"Doona cover", "white_wool", 3500}, Good{"Table lamp", "lantern", 1900},
    Good{"Storage tub", "barrel", 900}, Good{"Candle", "candle", 500}, Good{"Football", "slime_ball", 1200}, Good{"Kettle", "cauldron", 2500}, Good{"Picture frame", "painting", 700},
    Good{"Pot plant", "azalea", 1200}, Good{"Teddy bear", "brown_wool", 1000}};
constexpr std::array kDepartment{
    Good{"Perfume", "potion", 12900}, Good{"Wool coat", "leather_chestplate", 34900}, Good{"Silk scarf", "pink_wool", 9900}, Good{"Leather boots", "leather_boots", 24900},
    Good{"Bed linen", "white_wool", 17900}, Good{"Crystal vase", "glass_bottle", 8900}, Good{"Gold watch", "clock", 59900}, Good{"Dinner set", "bowl", 19900}, Good{"Rug", "red_carpet", 29900}};
constexpr std::array kElectronics{
    Good{"Record", "music_disc_cat", 4500}, Good{"Headphones", "note_block", 29900}, Good{"Television", "black_stained_glass_pane", 89900}, Good{"Laptop", "heavy_weighted_pressure_plate", 149900},
    Good{"Speaker", "jukebox", 19900}, Good{"Camera", "spyglass", 79900}, Good{"Game", "music_disc_blocks", 7900}};
constexpr std::array kChemist{
    Good{"Sunscreen SPF 50+", "honey_bottle", 1400}, Good{"Cough syrup", "potion", 1200}, Good{"Vitamins", "glistering_melon_slice", 1900}, Good{"Bandages", "paper", 500},
    Good{"Shampoo", "glass_bottle", 800}, Good{"Hay fever tablets", "sugar", 1300}};
constexpr std::array kBakery{
    Good{"Vanilla slice", "cake", 580}, Good{"Meat pie", "pumpkin_pie", 620}, Good{"Sausage roll", "baked_potato", 480}, Good{"High-top loaf", "bread", 450}, Good{"Lamington", "cookie", 420}, Good{"Finger bun", "bread", 380}};
constexpr std::array kButcher{
    Good{"Beef sausages", "beef", 1200}, Good{"Porterhouse steak", "beef", 2800}, Good{"Lamb leg", "mutton", 3200}, Good{"Pork belly", "porkchop", 2400}, Good{"Whole chicken", "chicken", 1300}, Good{"Rabbit", "rabbit", 2200}};
constexpr std::array kGreengrocer{
    Good{"Apples", "apple", 400}, Good{"Carrots", "carrot", 200}, Good{"Potatoes", "potato", 300}, Good{"Beetroot", "beetroot", 250}, Good{"Watermelon", "melon_slice", 350}, Good{"Mushrooms", "red_mushroom", 500}, Good{"Raspberries", "sweet_berries", 450}};
constexpr std::array kNewsagent{Good{"Newspaper", "paper", 400}, Good{"Magazine", "book", 950}, Good{"Birthday card", "map", 600}, Good{"Pen", "feather", 300}, Good{"Exercise book", "writable_book", 250}};
constexpr std::array kBottleShop{
    Good{"Slab of beer", "barrel", 5900}, Good{"Yarra Valley pinot noir", "potion", 3200}, Good{"Barossa shiraz", "potion", 2800}, Good{"Cider", "honey_bottle", 600}, Good{"Bag of ice", "ice", 450}};
constexpr std::array kPhones{Good{"Phone", "recovery_compass", 119900}, Good{"Phone case", "leather", 3900}, Good{"Charger", "redstone_torch", 2900}, Good{"SIM card", "paper", 200}};
constexpr std::array kBooks{Good{"Novel", "book", 2499}, Good{"Atlas", "map", 5999}, Good{"Diary", "writable_book", 1999}, Good{"Picture book", "knowledge_book", 1899}};
constexpr std::array kClothes{Good{"Shirt", "leather_chestplate", 4900}, Good{"Jeans", "leather_leggings", 7900}, Good{"Hat", "leather_helmet", 2900}, Good{"Jumper", "white_wool", 6900}};
constexpr std::array kShoes{Good{"Runners", "leather_boots", 15900}, Good{"School shoes", "leather_boots", 8900}, Good{"Football boots", "iron_boots", 12900}, Good{"Laces", "string", 500}};
constexpr std::array kJewellery{Good{"Gold ring", "gold_nugget", 89900}, Good{"Diamond ring", "diamond", 399900}, Good{"Opal pendant", "prismarine_crystals", 129900}, Good{"Watch", "clock", 34900}, Good{"Emerald earrings", "emerald", 159900}};
constexpr std::array kOptometrist{Good{"Glasses", "spyglass", 19900}, Good{"Sunglasses", "tinted_glass", 14900}, Good{"Contact lenses", "glass_pane", 4500}};
constexpr std::array kBank{Good{"Cash", "emerald", 5000}, Good{"Coins", "gold_nugget", 100}};
constexpr std::array kPost{Good{"Stamp", "paper", 170}, Good{"Padded bag", "leather", 250}, Good{"Parcel box", "bundle", 400}, Good{"Express post", "feather", 1395}};
constexpr std::array kHair{Good{"Haircut", "shears", 4500}, Good{"Colour", "pink_dye", 12000}, Good{"Hair gel", "slime_ball", 1800}};
constexpr std::array kSushi{Good{"Salmon and avocado roll", "salmon", 420}, Good{"Teriyaki chicken roll", "cooked_chicken", 400}, Good{"Tuna roll", "cooked_cod", 400}, Good{"Seaweed salad", "dried_kelp", 550}, Good{"Miso soup", "mushroom_stew", 350}};
constexpr std::array kKebab{Good{"Lamb kebab", "cooked_mutton", 1500}, Good{"Chicken kebab", "cooked_chicken", 1450}, Good{"Halal snack pack", "baked_potato", 1700}, Good{"Falafel wrap", "bread", 1300}};
constexpr std::array kCoffee{Good{"Flat white", "milk_bucket", 520}, Good{"Long black", "honey_bottle", 480}, Good{"Hot chocolate", "cocoa_beans", 550}, Good{"Banana bread", "bread", 650}, Good{"Muffin", "cookie", 550}};
constexpr std::array kJuice{Good{"Mango smoothie", "honey_bottle", 990}, Good{"Watermelon crush", "melon_slice", 890}, Good{"Berry smoothie", "sweet_berries", 990}, Good{"Carrot and ginger", "golden_carrot", 890}};
constexpr std::array kDoughnuts{Good{"Hot jam doughnut", "cookie", 250}, Good{"Cinnamon doughnut", "bread", 220}, Good{"Box of six", "cake", 1300}};
constexpr std::array kBurgers{Good{"Cheeseburger", "bread", 550}, Good{"Beef burger", "cooked_beef", 950}, Good{"Hot chips", "baked_potato", 450}, Good{"Thickshake", "milk_bucket", 580}, Good{"Soft-serve cone", "snowball", 100}};
constexpr std::array kChicken{Good{"Fried chicken", "cooked_chicken", 1295}, Good{"Chips and gravy", "baked_potato", 595}, Good{"Chicken burger", "bread", 995}, Good{"Coleslaw", "beetroot_soup", 395}};
constexpr std::array kNoodles{Good{"Pho", "rabbit_stew", 1700}, Good{"Laksa", "suspicious_stew", 1800}, Good{"Fried rice", "mushroom_stew", 1500}, Good{"Dumplings", "cooked_porkchop", 1400}};
constexpr std::array kPizza{Good{"Margherita", "pumpkin_pie", 1800}, Good{"Capricciosa", "pumpkin_pie", 2100}, Good{"Garlic bread", "bread", 700}, Good{"Gelato", "snowball", 600}};
constexpr std::array kFishAndChips{Good{"Flake", "cooked_cod", 950}, Good{"Minimum chips", "baked_potato", 500}, Good{"Potato cake", "cookie", 170}, Good{"Dim sim", "cooked_porkchop", 180}, Good{"Calamari rings", "cooked_salmon", 900}};
constexpr std::array kMilkBar{Good{"Icy pole", "blue_ice", 280}, Good{"Bag of mixed lollies", "sweet_berries", 200}, Good{"Pint of milk", "milk_bucket", 260}, Good{"Newspaper", "paper", 400}, Good{"Meat pie", "pumpkin_pie", 550}, Good{"Loaf of bread", "bread", 420}};
constexpr std::array kOpShop{Good{"Old jumper", "white_wool", 600}, Good{"Second-hand novel", "book", 200}, Good{"Teapot", "flower_pot", 400}, Good{"Record", "music_disc_far", 300}, Good{"Vase", "decorated_pot", 500}, Good{"Belt", "leather", 300}};
constexpr std::array kHardware{Good{"Hammer", "iron_axe", 1890}, Good{"Shovel", "iron_shovel", 2490}, Good{"Decking boards", "oak_planks", 890}, Good{"Paint 4 L", "bucket", 5490}, Good{"Bricks", "brick", 120}, Good{"Garden hose", "lead", 2990}, Good{"Barbecue", "campfire", 39900}, Good{"Bag of screws", "iron_nugget", 780}};
constexpr std::array kOffice{Good{"Ream of paper", "paper", 650}, Good{"Desk chair", "oak_stairs", 14900}, Good{"Notebook", "writable_book", 390}, Good{"Ink cartridge", "ink_sac", 3900}, Good{"Printer", "dispenser", 11900}, Good{"Pens", "feather", 450}};
constexpr std::array kServo{Good{"Unleaded 91", "lava_bucket", 189}, Good{"Sausage roll", "baked_potato", 450}, Good{"Iced coffee", "milk_bucket", 500}, Good{"Bag of ice", "ice", 500}, Good{"Chips", "potato", 400}, Good{"Map of Victoria", "map", 1200}};
constexpr std::array kToys{Good{"Building blocks", "bricks", 5900}, Good{"Teddy bear", "brown_wool", 2900}, Good{"Kite", "phantom_membrane", 1900}, Good{"Toy boat", "oak_boat", 1500}, Good{"Fireworks", "firework_rocket", 990}};
constexpr std::array kCinema{Good{"Adult ticket", "paper", 2350}, Good{"Popcorn", "wheat_seeds", 950}, Good{"Choc top", "cookie", 700}, Good{"Soft drink", "potion", 650}};
constexpr std::array kPub{Good{"Pot of beer", "honey_bottle", 700}, Good{"Chicken parma", "cooked_chicken", 2600}, Good{"Steak and chips", "cooked_beef", 3400}, Good{"Lemon squash", "potion", 550}, Good{"Sticky date pudding", "cake", 1400}};
constexpr std::array kClub{Good{"Sunday roast", "cooked_mutton", 2200}, Good{"Pot of beer", "honey_bottle", 600}, Good{"Anzac biscuit", "cookie", 300}, Good{"Raffle ticket", "paper", 200}};
constexpr std::array kSausages{Good{"Sausage in bread", "cooked_beef", 350}, Good{"Sausage with onion", "cooked_porkchop", 350}, Good{"Can of soft drink", "potion", 200}};
constexpr std::array kNursery{Good{"Lemon tree", "oak_sapling", 3990}, Good{"Azalea", "flowering_azalea", 1490}, Good{"Potting mix", "coarse_dirt", 890}, Good{"Tulips", "red_tulip", 690}, Good{"Fern", "fern", 1290}, Good{"Seeds", "wheat_seeds", 350}};

using enum Trade;
constexpr std::array kBrands{
    Brand{"Coles", "COLES", supermarket, "red_concrete", "white_concrete", "red_wool"},
    Brand{"Woolworths", "WOOLWORTHS", supermarket, "green_concrete", "white_concrete", "lime_wool"},
    Brand{"ALDI", "ALDI", supermarket, "blue_concrete", "white_concrete", "orange_concrete"},
    Brand{"Kmart", "KMART", discount, "white_concrete", "red_concrete", "blue_concrete"},
    Brand{"Target", "TARGET", discount, "red_concrete", "white_concrete", "white_wool"},
    Brand{"Big W", "BIG W", discount, "blue_concrete", "white_concrete", "light_blue_concrete"},
    Brand{"Myer", "MYER", department, "black_concrete", "white_concrete", "light_gray_wool"},
    Brand{"David Jones", "DAVID JONES", department, "white_concrete", "black_concrete", "black_wool"},
    Brand{"JB Hi-Fi", "JB HI-FI", electronics, "yellow_concrete", "black_concrete", "yellow_wool"},
    Brand{"Chemist Warehouse", "CHEMIST", chemist, "blue_concrete", "yellow_concrete", "red_concrete"},
    Brand{"Priceline", "PRICELINE", chemist, "pink_concrete", "white_concrete", "pink_wool"},
    Brand{"Bakers Delight", "BAKER", bakery, "orange_terracotta", "white_concrete", "brown_terracotta"},
    Brand{"Tasman Butchers", "BUTCHER", butcher, "red_terracotta", "white_concrete", "white_concrete"},
    Brand{"Green Grocer", "FRUIT", greengrocer, "green_terracotta", "yellow_concrete", "lime_concrete"},
    Brand{"Newsagency", "NEWS", newsagent, "light_blue_concrete", "white_concrete", "yellow_concrete"},
    Brand{"Liquorland", "LIQUOR", bottle_shop, "black_concrete", "orange_concrete", "red_concrete"},
    Brand{"BWS", "BWS", bottle_shop, "orange_concrete", "white_concrete", "green_concrete"},
    Brand{"Dan Murphy's", "DAN MURPHY'S", bottle_shop, "green_terracotta", "white_concrete", "green_wool"},
    Brand{"Telstra", "TELSTRA", phones, "light_blue_concrete", "white_concrete", "orange_concrete"},
    Brand{"Optus", "OPTUS", phones, "cyan_concrete", "yellow_concrete", "yellow_concrete"},
    Brand{"Dymocks", "BOOKS", books, "red_terracotta", "white_concrete", "red_wool"},
    Brand{"Cotton On", "COTTON ON", clothes, "white_concrete", "black_concrete", "gray_wool"},
    Brand{"Country Road", "COUNTRY RD", clothes, "light_gray_concrete", "black_concrete", "brown_wool"},
    Brand{"Uniqlo", "UNIQLO", clothes, "red_concrete", "white_concrete", "red_wool"},
    Brand{"Rebel", "REBEL", clothes, "black_concrete", "red_concrete", "red_wool"},
    Brand{"Athlete's Foot", "SHOES", shoes, "blue_concrete", "white_concrete", "red_wool"},
    Brand{"Michael Hill", "RINGS", jewellery, "black_concrete", "yellow_concrete", "blue_wool"},
    Brand{"Specsavers", "SPECS", optometrist, "green_concrete", "white_concrete", "lime_concrete"},
    Brand{"ANZ", "ANZ", bank, "blue_concrete", "white_concrete", "light_blue_concrete"},
    Brand{"Commonwealth Bank", "BANK", bank, "yellow_concrete", "black_concrete", "yellow_wool"},
    Brand{"Australia Post", "POST", post_office, "red_concrete", "white_concrete", "red_wool"},
    Brand{"Just Cuts", "HAIR", hairdresser, "purple_concrete", "white_concrete", "magenta_concrete"},
    Brand{"Sushi Hub", "SUSHI", sushi, "black_concrete", "red_concrete", "red_concrete"},
    Brand{"Ali Baba Kebabs", "KEBAB", kebab, "orange_concrete", "white_concrete", "yellow_concrete"},
    Brand{"Coffee Club", "COFFEE", coffee, "brown_concrete", "white_concrete", "brown_wool"},
    Brand{"Boost Juice", "BOOST", juice, "lime_concrete", "white_concrete", "orange_concrete"},
    Brand{"Donut King", "DONUTS", doughnuts, "pink_concrete", "white_concrete", "magenta_concrete"},
    Brand{"McDonald's", "MCDONALD'S", burgers, "red_concrete", "yellow_concrete", "yellow_concrete"},
    Brand{"Hungry Jack's", "HUNGRY JACK'S", burgers, "red_concrete", "yellow_concrete", "blue_concrete"},
    Brand{"KFC", "KFC", chicken, "red_concrete", "white_concrete", "red_wool"},
    Brand{"Noodle Box", "NOODLES", noodles, "red_terracotta", "yellow_concrete", "red_concrete"},
    Brand{"La Porchetta", "PIZZA", pizza, "green_concrete", "white_concrete", "red_concrete"},
    Brand{"Fish and Chips", "FISH & CHIPS", fish_and_chips, "blue_terracotta", "white_concrete", "light_blue_concrete"},
    Brand{"Milk Bar", "MILK BAR", milk_bar, "blue_concrete", "white_concrete", "yellow_concrete"},
    Brand{"Vinnies", "OP SHOP", op_shop, "blue_concrete", "white_concrete", "blue_wool"},
    Brand{"Salvos", "SALVOS", op_shop, "red_concrete", "white_concrete", "red_wool"},
    Brand{"Bunnings", "BUNNINGS", hardware, "green_concrete", "white_concrete", "red_concrete"},
    Brand{"Officeworks", "OFFICEWORKS", office_goods, "blue_concrete", "white_concrete", "red_concrete"},
    Brand{"Ampol", "AMPOL", servo, "blue_concrete", "white_concrete", "red_concrete"},
    Brand{"BP", "BP", servo, "green_concrete", "yellow_concrete", "lime_concrete"},
    Brand{"Toyworld", "TOYS", toys, "yellow_concrete", "red_concrete", "light_blue_concrete"},
    Brand{"Village Cinemas", "CINEMA", cinema, "black_concrete", "yellow_concrete", "red_wool"},
    Brand{"Pub", "HOTEL", pub, "green_terracotta", "yellow_concrete", "brown_terracotta"},
    Brand{"RSL", "RSL", club, "blue_concrete", "yellow_concrete", "red_concrete"},
    Brand{"Sausage Sizzle", "SAUSAGES", sausages, "red_concrete", "white_concrete", "yellow_concrete"},
    Brand{"Garden Centre", "NURSERY", nursery, "green_concrete", "white_concrete", "lime_concrete"}};

}  // namespace

std::span<const Good> goods_of(Trade trade) {
    switch (trade) {
        case supermarket: return kSupermarket;
        case discount: return kDiscount;
        case department: return kDepartment;
        case electronics: return kElectronics;
        case chemist: return kChemist;
        case bakery: return kBakery;
        case butcher: return kButcher;
        case greengrocer: return kGreengrocer;
        case newsagent: return kNewsagent;
        case bottle_shop: return kBottleShop;
        case phones: return kPhones;
        case books: return kBooks;
        case clothes: return kClothes;
        case shoes: return kShoes;
        case jewellery: return kJewellery;
        case optometrist: return kOptometrist;
        case bank: return kBank;
        case post_office: return kPost;
        case hairdresser: return kHair;
        case sushi: return kSushi;
        case kebab: return kKebab;
        case coffee: return kCoffee;
        case juice: return kJuice;
        case doughnuts: return kDoughnuts;
        case burgers: return kBurgers;
        case chicken: return kChicken;
        case noodles: return kNoodles;
        case pizza: return kPizza;
        case fish_and_chips: return kFishAndChips;
        case milk_bar: return kMilkBar;
        case op_shop: return kOpShop;
        case hardware: return kHardware;
        case office_goods: return kOffice;
        case servo: return kServo;
        case toys: return kToys;
        case cinema: return kCinema;
        case pub: return kPub;
        case club: return kClub;
        case sausages: return kSausages;
        case nursery: return kNursery;
    }
    return {};
}

std::span<const Brand> all_brands() { return kBrands; }

const Brand& brand(std::string_view name) {
    const auto found = std::ranges::find(kBrands, name, &Brand::name);
    if (found == kBrands.end()) {
        throw std::invalid_argument("no such shop: " + std::string(name));
    }
    return *found;
}

const Brand* brand_of_post(std::string_view post) {
    const auto colon = post.find(": ");
    if (colon == post.npos) {
        return nullptr;
    }
    post.remove_prefix(colon + 2);
    const auto found = std::ranges::find_if(kBrands, [&](const Brand& b) { return post.starts_with(b.name) && (post.size() == b.name.size() || post[b.name.size()] == ' '); });
    return found == kBrands.end() ? nullptr : &*found;
}

}  // namespace shops
