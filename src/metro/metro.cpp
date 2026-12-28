#include "metro/metro.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "core/connect.hpp"
#include "core/settle.hpp"
#include "metro/houses.hpp"
#include "metro/layout.hpp"
#include "metro/looks.hpp"
#include "metro/pets.hpp"
#include "metro/places.hpp"
#include "metro/tower.hpp"

namespace metro {

namespace {

class City {
public:
    City(World& world, const Atlas& atlas, std::vector<Spot>* spots)
        : w_(world), atlas_(atlas), site_(*atlas.city(world.x0() / region_size, world.z0() / region_size)), y_(site_.ground), spots_(spots),
          blocks_(city_blocks(site_, atlas.seed())), looks_(looks_of(world, site_.character, atlas.climate(site_.x, site_.z))) {}

    void build() {
        ground();
        streets();
        for (const CityBlock& block : blocks_) {
            build_block(block);
        }
        street_furniture();
        trim_trees();
        clear_bays();
        weed();
        settle_plants(w_);
        connect_blocks(w_);
    }

private:
    // Coordinates here count from the region's corner, and heights from the pavement.
    void set(int x, int h, int z, BlockId block) { w_.set(w_.x0() + x, y_ + h, w_.z0() + z, block); }
    void set(int x, int h, int z, std::string_view state) { set(x, h, z, w_.id(state)); }
    void set(int x, int h, int z, const char* state) { set(x, h, z, w_.id(state)); }
    void set(int x, int h, int z, const Mix& mix) { set(x, h, z, mix.at(w_.x0() + x, y_ + h, w_.z0() + z)); }
    BlockId get(int x, int h, int z) const { return w_.get(w_.x0() + x, y_ + h, w_.z0() + z); }

    void ground() {
        const BlockId bedrock = w_.id("bedrock"), stone = w_.id("stone"), dirt = w_.id("dirt"), water = w_.id("water[level=0]");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int top = static_cast<int>(atlas_.ground(w_.x0() + x + 0.5, w_.z0() + z + 0.5));
                for (int y = bottom_y; y <= std::min(top, y_); ++y) {
                    w_.set(w_.x0() + x, y, w_.z0() + z, y == bottom_y ? bedrock : y > y_ - 4 ? dirt : stone);
                }
                for (int y = top + 1; y <= sea_level; ++y) {
                    w_.set(w_.x0() + x, y, w_.z0() + z, water);
                }
                set(x, 0, z, looks_.lawn);
            }
        }
    }

    void streets() {
        const BlockId white = w_.id("white_concrete"), yellow = w_.id("yellow_concrete"), kerb = w_.id("polished_andesite"), grass = w_.id("grass_block[snowy=false]");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const StreetHere ns = street_at(x, z), ew = street_at(z, x);
                const bool road_ns = ns.on_road(), road_ew = ew.on_road();
                if (!ns.on_street() && !ew.on_street()) {
                    continue;
                }
                if (road_ns == road_ew) {
                    set(x, 0, z, road_ns ? looks_.asphalt : looks_.pavement);
                    continue;
                }
                const StreetHere& street = road_ns ? ns : ew;
                const StreetHere& other = road_ns ? ew : ns;
                const int a = std::abs(street.off), along = road_ns ? z : x;
                const int beyond = std::abs(other.off) - (other.boulevard ? kBoulevard : kRoad);  // from the crossing's edge
                const Mix dash = along % 8 < 5 ? Mix(yellow) : looks_.asphalt;
                if (beyond >= 1 && beyond <= 3) {
                    set(x, 0, z, a % 2 == 0 ? Mix(white) : looks_.asphalt);  // zebra crossing
                } else if (beyond == 4 && a != 0) {
                    set(x, 0, z, white);  // stop line
                } else if (!street.boulevard) {
                    set(x, 0, z, a == 0 ? dash : looks_.asphalt);
                } else if (a == 0 && beyond > 4) {
                    set(x, 0, z, grass);
                    set(x, 1, z, along % 24 == 0 ? "polished_deepslate_wall" : along % 7 == 3 ? "flowering_azalea_leaves[persistent=true]" : "azalea_leaves[persistent=true]");
                } else {
                    set(x, 0, z, a == 1 ? Mix(yellow) : (a == 6 && along % 9 < 4) || a == 10 ? Mix(white) : a > 10 ? Mix(kerb) : looks_.asphalt);
                }
            }
        }
    }

    void build_block(const CityBlock& block) {
        const Kit kit(w_, block.plot, y_, spots_);
        const std::uint64_t seed = block.seed;
        switch (block.use) {
            case BlockUse::plaza: build_plaza(kit, looks_, seed); break;
            case BlockUse::towers: towers(kit, seed, block.i > 1 && block.i < 4 && block.k > 1 && block.k < 4); break;
            case BlockUse::flats: flats(kit, seed); break;
            case BlockUse::park:
                build_park(kit, looks_, seed);
                if (const auto dogs = pets::dog_park_in(block)) {
                    pets::build_dog_park(Kit(w_, *dogs, y_, spots_), seed);
                }
                break;
            case BlockUse::school: build_school(kit, looks_, seed); break;
            case BlockUse::mall: build_mall(kit, looks_, seed); break;
            case BlockUse::car_park: build_car_park(kit, looks_, seed); break;
            case BlockUse::hospital: build_hospital(kit, looks_, seed); break;
            case BlockUse::emergency: build_emergency(kit, looks_, seed); break;
            case BlockUse::supermarket: build_supermarket(kit, looks_, seed); break;
            case BlockUse::fuel: build_fuel_station(kit, looks_, seed); break;
            case BlockUse::hotel: build_hotel(kit, looks_, seed); break;
            case BlockUse::library: build_library(kit, looks_, seed); break;
            case BlockUse::station: build_station(kit, looks_, seed); break;
            case BlockUse::construction: build_construction(kit, looks_, seed); break;
            case BlockUse::industry: build_industry(kit, looks_, seed); break;
            case BlockUse::worship: build_worship(kit, looks_, seed); break;
            case BlockUse::stadium: build_stadium(kit, looks_, seed); break;
            case BlockUse::houses:
            case BlockUse::cottages: houses(kit, block); break;
            default: build_outskirts(kit, looks_, block.use, seed); break;
        }
    }

    // Every tower takes the next look and a shape its neighbours do not have.
    void tower(const Kit& plot, int floors, Inside inside, bool shops, bool balconies, Rng& rng, bool open_behind = true) {
        const std::vector<TowerLook>& all = inside == Inside::offices ? looks_.towers : looks_.flats;
        std::size_t& next = inside == Inside::offices ? next_tower_ : next_flats_;
        const TowerLook& look = all[next % all.size()];
        const Crown crown = look.crowns[(next / all.size()) % look.crowns.size()];
        ++next;
        static constexpr std::array kTall{Outline::stepped, Outline::box, Outline::podium, Outline::chamfered, Outline::notched, Outline::round};
        static constexpr std::array kLow{Outline::box, Outline::notched, Outline::ell, Outline::box, Outline::chamfered};
        const bool tall = floors > 12;
        const Outline outline = tall ? kTall[next_outline_++ % kTall.size()] : kLow[next_outline_++ % kLow.size()];
        const int most = (top_y - 40 - y_) / kStorey;
        build_tower(plot, {std::min(floors, most), outline, inside, shops, balconies, crown, open_behind}, look, Rng(rng.bits()));
    }

    void towers(const Kit& kit, std::uint64_t seed, bool centre) {
        Rng rng(seed);
        const int width = kit.width(), depth = kit.depth();
        kit.box(0, 0, 0, width - 1, 0, depth - 1, looks_.pavement);
        const int floors = centre ? rng.pick(30, 42) : rng.pick(16, 28);
        if (rng.chance(centre ? 0.7 : 0.4)) {
            const int in = rng.pick(5, 7);
            tower(kit.part(in, in, width - 1 - in, depth - 1 - in), floors, Inside::offices, rng.chance(0.4), false, rng);
        } else if (depth >= width) {
            // One behind the other, each facing its own street, with a court between.
            const int half = depth / 2;
            tower(kit.part(6, 4, width - 7, half - 3), floors, Inside::offices, true, false, rng);
            tower(kit.part(8, half + 3, width - 9, depth - 5, 2), floors * rng.pick(5, 8) / 10, Inside::flats, true, true, rng);
        } else {
            const int half = width / 2;
            tower(kit.part(4, 8, half - 3, depth - 9, 3), floors, Inside::offices, true, false, rng);
            tower(kit.part(half + 3, 6, width - 5, depth - 7, 1), floors * rng.pick(5, 8) / 10, Inside::flats, true, true, rng);
        }
        for (const int u : {2, width / 3, width - width / 3, width - 3}) {
            for (const int v : {2, depth - 3}) {
                if (looks_.character == Character::sandstone) {
                    kit.palm(u, v, rng.bits());
                } else {
                    kit.tree(u, v, looks_.character == Character::garden ? Tree::cherry : Tree::birch, rng.bits());
                }
            }
        }
    }

    void flats(const Kit& kit, std::uint64_t seed) {
        Rng rng(seed);
        const int width = kit.width(), depth = kit.depth();
        if (width > 45 && depth > 40 && rng.chance(0.5)) {
            // Two long blocks with a garden between them, or one before a garden where the plot is shallow.
            constexpr int kDeep = 18;
            const bool two = depth > 47;
            tower(kit.part(2, 3, width - 3, 2 + kDeep), two ? rng.pick(4, 7) : rng.pick(6, 9), Inside::flats, true, true, rng);
            if (two) {
                tower(kit.part(2, depth - 3 - kDeep, width - 3, depth - 4, 2), rng.pick(5, 9), Inside::flats, false, true, rng);
            } else {
                playground(kit, width / 2 - 8, depth - 13, width / 2 + 8, depth - 4);
            }
            const int a = kDeep + 4, b = two ? depth - kDeep - 5 : depth - 15;
            kit.box(1, 0, (a + b) / 2, width - 2, 0, (a + b) / 2 + 1, looks_.pavement);
            for (int u = 4; u < width - 3; u += 6) {
                kit.tree(u, b - 1, rng.chance(0.5) ? Tree::cherry : Tree::oak, rng.bits());
                kit.bench(u + 2, 1, (a + b) / 2 - 1, Side::front);
            }
            return;
        }
        // Four buildings round a shared garden, no two of one height.
        const int half_u = width / 2 - 1, half_v = depth / 2 - 1;
        int floors = rng.pick(3, 5);
        for (int n = 0; n < 4; ++n) {
            const int u0 = n % 2 == 0 ? 1 : width - 1 - half_u + 1, v0 = n < 2 ? 2 : depth - half_v;
            tower(kit.part(u0, v0, u0 + half_u - 2, v0 + half_v - 3, n < 2 ? 0 : 2), floors, Inside::flats, rng.chance(0.6), rng.chance(0.7), rng, false);
            floors = 3 + (floors - 3 + rng.pick(1, 3)) % 6;
        }
    }

    void houses(const Kit& kit, const CityBlock& block) {
        if (block.use == BlockUse::cottages) {
            // Fields begin behind the last gardens.
            build_outskirts(kit.part(0, 35, kit.width() - 1, kit.depth() - 1), looks_, BlockUse::wood, block.seed);
        }
        std::size_t style = static_cast<std::size_t>(block.seed % looks_.houses.size());
        int number = 0;
        for (const HousePlot& house : house_plots(block)) {
            const Kit plot(w_, house.plot, y_, spots_, house.mirrored);
            const pets::Trade trade = pets::trade_of(pet_trades_, block, number++, blocks_);
            if (trade == pets::Trade::shop) {
                pets::build_pet_shop(plot, looks_, house.seed);
            } else if (trade == pets::Trade::vet) {
                pets::build_vet(plot, looks_, house.seed);
            } else {
                build_villa(plot, looks_.houses[style++ % looks_.houses.size()], house.seed);
                pets::build_home(plot, pets::home_pet(block, house), std::min(16, plot.depth() - 5) + 1);
            }
            for (int v = -(kKerb - kRoad); v < 0; ++v) {
                for (int u = 1; u <= 4; ++u) {
                    plot.put(u, 0, v, "light_gray_concrete");  // the drive crosses the pavement
                }
            }
        }
    }

    bool on_pavement(int x, int z) const {
        const std::string& state = w_.state(get(x, 0, z));
        // Drives and bus bays cut through the pavement; nothing may stand in them.
        return get(x, 1, z) == air && state != "minecraft:gray_concrete" && state != "minecraft:cyan_terracotta" && state != "minecraft:light_gray_concrete";
    }

    // Whether something can stand here: open ground, or a fence or hedge that it takes the place of.
    bool clear_edge(int x, int z) {
        const std::string &above = w_.state(get(x, 1, z)), &ground = w_.state(get(x, 0, z));
        if (ground.contains("water") || ground.contains("dirt_path") || ground.contains("gray_concrete") || ground.contains("cyan_terracotta") || get(x, 2, z) != air) {
            return false;
        }
        const bool fence = above.contains("_fence") || above.contains("_wall") || above.contains("iron_bars") || above.contains("azalea_leaves");
        if (fence && !above.contains("gate")) {
            set(x, 1, z, air);
        }
        return get(x, 1, z) == air;
    }

    void street_furniture() {
        for (const StreetLine& street : street_lines()) {
            // All three rows of the pavement stay free: things stand on the kerb of the boulevard, or at the edge of the blocks.
            const int row = street.boulevard ? kBoulevard : street.kerb() + 1;
            for (int along = street.from + 6; along < street.to - 4; along += 11) {
                const int from_crossing = std::abs((along + kBlock / 2) / kBlock * kBlock - along);
                if (from_crossing < 19 && along > kFirst - 19 && along < kLast + 19) {
                    continue;
                }
                for (const int side : {-1, 1}) {
                    for (const bool ns : {true, false}) {
                        const int x = ns ? street.line + side * row : along, z = ns ? along : street.line + side * row;
                        const int px = ns ? street.line + side * (street.road() + 1) : x, pz = ns ? z : street.line + side * (street.road() + 1);
                        if (!on_pavement(px, pz) || !clear_edge(x, z)) {
                            continue;
                        }
                        const int turn = along / 11 % 4;
                        const Dir over = ns ? (side > 0 ? Dir::west : Dir::east) : (side > 0 ? Dir::north : Dir::south);
                        if (turn % 2 == 0) {
                            lamp(x, z, over);
                        } else if (street.boulevard || turn == 1) {
                            street_tree(x, z);
                        } else {
                            const std::uint64_t kind = hash_at(stream_seed(atlas_.seed(), "kerbside"), x, 0, z) % 4;
                            if (kind == 0) {
                                set(x, 1, z, "red_concrete");  // a hydrant
                                set(x, 2, z, "red_concrete_slab[type=bottom]");
                            } else if (kind == 1) {
                                set(x, 1, z, "cauldron");
                            } else if (kind == 2) {
                                set(x, 1, z, "blue_concrete");  // a letter box
                                set(x, 2, z, "blue_concrete_slab[type=bottom]");
                            } else {
                                w_.set(w_.x0() + x, y_ + 1, w_.z0() + z, w_.id(std::string("spruce_stairs[facing=") + std::string(::name_of(over)) + ",half=bottom]"));
                            }
                        }
                    }
                }
            }
        }
        for (const StreetLine& ns : street_lines()) {
            for (const StreetLine& ew : street_lines()) {
                traffic_lights(ns, ew);
            }
        }
    }

    // Cuts branches back from the roads, so that a bus passes under them.
    void trim_trees() {
        constexpr int kHeadroom = 5;
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const StreetHere ns = street_at(x, z), ew = street_at(z, x);
                const bool hedge = (ns.boulevard && ns.off == 0) || (ew.boulevard && ew.off == 0);
                if ((!ns.on_road() && !ew.on_road()) || hedge) {
                    continue;
                }
                for (int h = 1; h <= kHeadroom; ++h) {
                    const std::string& state = w_.state(get(x, h, z));
                    if (state.contains("_leaves") || state.contains("_log")) {
                        set(x, h, z, air);
                    }
                }
            }
        }
    }

    // Street trees reach into the open decks of the car park and over other bays.
    void clear_bays() {
        for (const ParkingBay& bay : parking_bays(site_, atlas_.seed())) {
            const bool along_x = bay.heading == Dir::east || bay.heading == Dir::west;
            const double half_x = (along_x ? bay.length : bay.width) / 2.0, half_z = (along_x ? bay.width : bay.length) / 2.0;
            for (int x = static_cast<int>(std::floor(bay.x - half_x + 0.01)); x < bay.x + half_x - 0.01; ++x) {
                for (int z = static_cast<int>(std::floor(bay.z - half_z + 0.01)); z < bay.z + half_z - 0.01; ++z) {
                    for (int h = 0; h < 4; ++h) {
                        const int y = static_cast<int>(bay.y) + h;
                        if (w_.state(w_.get(x, y, z)).contains("_leaves")) {
                            w_.set(x, y, z, air);
                        }
                    }
                }
            }
        }
    }

    // Takes away flowers and grass where a play surface or a deck was laid under them later: they would pop off.
    void weed() {
        static constexpr std::array kSmall{"short_grass", "fern", "poppy", "dandelion", "allium", "azure_bluet", "oxeye_daisy", "cornflower", "lily_of_the_valley", "tulip"};
        static constexpr std::array kSoil{"grass_block", "dirt", "podzol", "moss_block", "mud"};
        std::vector<bool> small, soil;
        for (const std::string& state : w_.palette().states()) {
            const auto named = [&](std::string_view part) { return state.contains(part); };
            small.push_back(std::ranges::any_of(kSmall, named) && !named("potted_"));
            soil.push_back(std::ranges::any_of(kSoil, named) && !named("dirt_path"));
        }
        for (int h = 1; h < top_y - y_; ++h) {
            for (int z = 0; z < region_size; ++z) {
                for (int x = 0; x < region_size; ++x) {
                    if (small[get(x, h, z)] && !soil[get(x, h - 1, z)] && !small[get(x, h - 1, z)]) {
                        set(x, h, z, air);
                    }
                }
            }
        }
    }

    // Traffic lights at each corner. src/life lays changing lamps over blocks 4 to 6 of these posts.
    void traffic_lights(const StreetLine& ns, const StreetLine& ew) {
        for (const int sx : {-1, 1}) {
            for (const int sz : {-1, 1}) {
                const int x = ns.line + sx * (ns.road() + 1), z = ew.line + sz * (ew.road() + 1);
                set(x, 1, z, "polished_deepslate_wall");
                set(x, 2, z, "iron_bars");
                set(x, 3, z, "iron_bars");
                const bool go = sx == sz;
                set(x, 4, z, go ? "lime_concrete" : "black_concrete");
                set(x, 5, z, "black_concrete");
                set(x, 6, z, go ? "black_concrete" : "red_concrete");
                set(x, 7, z, "smooth_stone_slab[type=bottom]");
            }
        }
    }

    void street_tree(int x, int z) {
        if (get(x, 6, z) != air || get(x, 4, z) != air) {
            return;
        }
        set(x, 0, z, "grass_block[snowy=false]");
        const std::uint64_t own = hash_at(stream_seed(atlas_.seed(), "street trees"), x, site_.region_x, z);
        if (looks_.character == Character::sandstone) {
            grow_palm(w_, w_.x0() + x, y_ + 1, w_.z0() + z, own);
            return;
        }
        const Tree kind = looks_.character == Character::garden ? Tree::cherry : looks_.character == Character::brick ? Tree::oak : Tree::birch;
        plant_tree(w_, w_.x0() + x, y_ + 1, w_.z0() + z, kind, Rng(own));
    }

    void lamp(int x, int z, Dir over) {
        if (get(x, 6, z) != air) {
            return;
        }
        const std::string_view post = looks_.character == Character::sandstone ? "sandstone_wall" : looks_.character == Character::garden ? "birch_fence" : "polished_deepslate_wall";
        const std::string_view arm = looks_.character == Character::garden ? "birch_fence" : "iron_bars";
        set(x, 1, z, post);
        for (int h = 2; h <= 6; ++h) {
            set(x, h, z, arm);
        }
        set(x, 7, z, "smooth_stone_slab[type=bottom]");
        set(x + dx(over), 7, z + dz(over), "smooth_stone_slab[type=bottom]");
        set(x + dx(over), 6, z + dz(over), "sea_lantern");
    }

    World& w_;
    const Atlas& atlas_;
    CitySite site_;
    int y_;
    std::vector<Spot>* spots_;
    std::vector<CityBlock> blocks_;
    CityLooks looks_;
    pets::Trades pet_trades_ = pets::trades(blocks_);
    std::size_t next_tower_ = 0, next_flats_ = 0, next_outline_ = 0;
};

}  // namespace

}  // namespace metro

void generate_metro(World& world, const Atlas& atlas, std::vector<metro::Spot>* spots) { metro::City(world, atlas, spots).build(); }
