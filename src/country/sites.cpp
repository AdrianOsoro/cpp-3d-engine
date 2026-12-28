#include "country/sites.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

#include "country/resort.hpp"
#include "country/special.hpp"
#include "country/wonders.hpp"

namespace {

enum class Size : std::uint8_t { huge, large, medium, small };

struct Offer {
    SiteKind kind;
    Size size;
    enum class Needs : std::uint8_t { anything, sea, cold, warm, dry } needs;
};

using Needs = Offer::Needs;
constexpr std::array kOffers{
    Offer{SiteKind::airport, Size::huge, Needs::anything},      Offer{SiteKind::race_track, Size::huge, Needs::anything},
    Offer{SiteKind::golf_course, Size::huge, Needs::warm},      Offer{SiteKind::seaport, Size::large, Needs::sea},
    Offer{SiteKind::rail_yard, Size::large, Needs::anything},   Offer{SiteKind::power_station, Size::large, Needs::anything},
    Offer{SiteKind::factory, Size::large, Needs::anything},     Offer{SiteKind::theme_park, Size::large, Needs::anything},
    Offer{SiteKind::zoo, Size::large, Needs::warm},             Offer{SiteKind::ski_resort, Size::medium, Needs::cold},
    Offer{SiteKind::oil_works, Size::large, Needs::anything},   Offer{SiteKind::airfield, Size::large, Needs::anything},
    Offer{SiteKind::wind_farm, Size::medium, Needs::anything},  Offer{SiteKind::solar_farm, Size::medium, Needs::warm},
    Offer{SiteKind::quarry, Size::medium, Needs::anything},     Offer{SiteKind::warehouses, Size::medium, Needs::anything},
    Offer{SiteKind::festival, Size::medium, Needs::warm},       Offer{SiteKind::monastery, Size::medium, Needs::anything},
    Offer{SiteKind::sawmill, Size::small, Needs::anything},     Offer{SiteKind::castle_ruin, Size::small, Needs::anything},
    Offer{SiteKind::camp_site, Size::small, Needs::warm},
    Offer{SiteKind::christmas_town, Size::medium, Needs::cold}, Offer{SiteKind::stone_circle, Size::small, Needs::anything},
    Offer{SiteKind::oasis_town, Size::medium, Needs::dry},      Offer{SiteKind::tree_village, Size::medium, Needs::warm},
    Offer{SiteKind::university, Size::large, Needs::anything},  Offer{SiteKind::botanical_garden, Size::medium, Needs::warm},
};

struct Wish {
    Size size;
    int length, width;
    int unevenness;  // the most the land may rise or fall across it
};
// In the order in which they get land.
constexpr std::array kWishes{Wish{Size::huge, 300, 130, 46}, Wish{Size::large, 180, 120, 38}, Wish{Size::medium, 110, 90, 30},
                             Wish{Size::medium, 110, 90, 30}, Wish{Size::small, 60, 60, 18}, Wish{Size::small, 60, 60, 18}};

constexpr int kStep = 8;           // between places that are tried, and between points that are measured
constexpr int kBorder = 10;        // from the region's edge
constexpr int kApart = 14;         // between two sites
constexpr double kRoadMargin = 8;  // beyond a road's own width
constexpr double kVillageRadius = 50;
constexpr double kLongestDrive = 170;
constexpr int kQuay = sea_level + 2;

struct Box {
    int x0, z0, x1, z1;
    bool near(double x, double z, double margin) const { return x > x0 - margin && x < x1 + margin && z > z0 - margin && z < z1 + margin; }
};

class Finder {
public:
    Finder(const Atlas& atlas, int region_x, int region_z)
        : atlas_(atlas), rx_(region_x), rz_(region_z), roads_(atlas.roads(region_x, region_z)), built_(atlas.built_up(region_x, region_z)), village_(atlas.village(region_x, region_z)) {
        keep_off_coast();
        for (int z = 0; z < kCells; ++z) {
            for (int x = 0; x < kCells; ++x) {
                height_[index(x, z)] = atlas.ground(rx_ * region_size + x * kStep + 0.5, rz_ * region_size + z * kStep + 0.5);
            }
        }
    }

    std::vector<Site> find(std::span<const SiteKind> offered) {
        Rng rng(hash_at(stream_seed(atlas_.seed(), "sites"), rx_, 0, rz_));
        std::vector<Site> sites;
        // A wonder comes first, in the place that was found for it when nothing else was there.
        if (const auto wonder = wonder_of_region(atlas_, rx_, rz_); wonder && std::ranges::contains(offered, wonder->kind)) {
            taken_.push_back({wonder->x0, wonder->z0, wonder->x1, wonder->z1});
            sites.push_back(*wonder);
        }
        for (const Wish& wish : kWishes) {
            const std::uint64_t own = rng.bits();
            std::optional<Site> site = place(wish);
            if (site && choose_kind(*site, wish.size, offered, sites, own)) {
                site->seed = own;
                taken_.push_back({site->x0, site->z0, site->x1, site->z1});
                sites.push_back(*site);
            }
        }
        return sites;
    }

    std::optional<Site> dry_place(const Wish& wish) {
        dry_only_ = true;
        return place(wish);
    }

private:
    static constexpr int kCells = region_size / kStep;
    static std::size_t index(int x, int z) { return static_cast<std::size_t>(z) * kCells + static_cast<std::size_t>(x); }

    // Resorts and lighthouses come first: a beach cannot lie anywhere else. Their lanes are roads like any other.
    void keep_off_coast() {
        constexpr int kSlope = 17;  // with kApart, clear of the land that is levelled round them
        constexpr int kLighthouse = 24;
        const Coast coast = find_coast(atlas_, rx_, rz_);
        for (const Resort& resort : coast.resorts) {
            std::erase_if(roads_, [&](const auto& road) { return in_the_way(resort, *road); });
        }
        for (const Resort& resort : coast.resorts) {
            const int ax = resort.wx(0, resort.sea_end), az = resort.wz(0, resort.sea_end);
            const int bx = resort.wx(resort.length - 1, resort.back), bz = resort.wz(resort.length - 1, resort.back);
            taken_.push_back({std::min(ax, bx) - kSlope, std::min(az, bz) - kSlope, std::max(ax, bx) + kSlope, std::max(az, bz) + kSlope});
            roads_.push_back(resort.lane);
        }
        if (coast.lighthouse) {
            const Lighthouse& light = *coast.lighthouse;
            taken_.push_back({light.x - kLighthouse, light.z - kLighthouse, light.x + kLighthouse, light.z + kLighthouse});
        }
    }

    // The most level place for this size, whichever way round it lies.
    std::optional<Site> place(const Wish& wish) const {
        std::optional<Site> best;
        double least = std::numeric_limits<double>::max();
        for (const bool turned : {false, true}) {
            const int width = turned ? wish.width : wish.length, depth = turned ? wish.length : wish.width;
            for (int z = kBorder; z + depth < region_size - kBorder; z += kStep) {
                for (int x = kBorder; x + width < region_size - kBorder; x += kStep) {
                    double cost = 0;
                    if (auto site = judge(x, z, width, depth, wish.unevenness, cost); site && cost < least) {
                        least = cost;
                        best = site;
                    }
                }
            }
        }
        return best;
    }

    std::optional<Site> judge(int x, int z, int width, int depth, int unevenness, double& cost) const {
        const Box box{rx_ * region_size + x, rz_ * region_size + z, rx_ * region_size + x + width - 1, rz_ * region_size + z + depth - 1};
        double low = std::numeric_limits<double>::max(), high = 0, sum = 0;
        int wet = 0, count = 0;
        for (int cz = z / kStep; cz <= (z + depth) / kStep; ++cz) {
            for (int cx = x / kStep; cx <= (x + width) / kStep; ++cx) {
                const double h = height_[index(cx, cz)];
                low = std::min(low, h);
                high = std::max(high, h);
                sum += h;
                wet += h <= sea_level ? 1 : 0;
                ++count;
            }
        }
        const double water = static_cast<double>(wet) / count;
        const bool by_sea = !dry_only_ && water > 0.25 && water < 0.55;
        if ((wet > 0 && !by_sea) || high - std::max(low, sea_level * 1.0) > unevenness || (!by_sea && low < sea_level + 3)) {
            return {};
        }
        if (village_ && box.near(village_->x, village_->z, kVillageRadius)) {
            return {};
        }
        for (const Footprint& other : built_) {
            if (box.x0 - kApart <= other.x1 && box.x1 + kApart >= other.x0 && box.z0 - kApart <= other.z1 && box.z1 + kApart >= other.z0) {
                return {};
            }
        }
        for (const Box& other : taken_) {
            if (box.x0 - kApart <= other.x1 && box.x1 + kApart >= other.x0 && box.z0 - kApart <= other.z1 && box.z1 + kApart >= other.z0) {
                return {};
            }
        }
        Site site{};
        double nearest = kLongestDrive;
        for (const auto& road : roads_) {
            const double margin = half_width_of(road->kind) + kRoadMargin;
            if (road->x1 < box.x0 - kLongestDrive || road->x0 > box.x1 + kLongestDrive || road->z1 < box.z0 - kLongestDrive || road->z0 > box.z1 + kLongestDrive) {
                continue;
            }
            for (std::size_t i = 0; i < road->points.size(); i += 3) {
                const RoadPoint& p = road->points[i];
                if (box.near(p.x, p.z, margin)) {
                    return {};
                }
                // A drive joins an ordinary road, on the ground and within this region.
                if ((road->kind != RoadKind::paved && road->kind != RoadKind::dirt) || p.carried != Carried::ground ||
                    std::floor(p.x / region_size) != rx_ || std::floor(p.z / region_size) != rz_) {
                    continue;
                }
                // A wonder's drive must also be able to climb to that road, or down to it.
                constexpr double kDriveGrade = 0.3, kDriveSlack = 4;
                if (dry_only_ && std::abs(p.height - sum / count) > kDriveSlack + kDriveGrade * std::max({box.x0 - p.x, p.x - box.x1, box.z0 - p.z, p.z - box.z1, 0.0})) {
                    continue;
                }
                const double off_x = std::max({box.x0 - p.x, p.x - box.x1, 0.0}), off_z = std::max({box.z0 - p.z, p.z - box.z1, 0.0});
                if (const double away = std::hypot(off_x, off_z); away < nearest) {
                    nearest = away;
                    site.front = off_x > off_z ? (p.x < box.x0 ? Dir::west : Dir::east) : (p.z < box.z0 ? Dir::north : Dir::south);
                    site.road_x = p.x;
                    site.road_z = p.z;
                    site.road_height = p.height;
                }
            }
        }
        if (nearest >= kLongestDrive) {
            return {};
        }
        cost = (high - low) + nearest * 0.15;
        site.x0 = box.x0;
        site.z0 = box.z0;
        site.x1 = box.x1;
        site.z1 = box.z1;
        site.by_sea = by_sea;
        site.ground = by_sea ? kQuay : static_cast<int>(std::lround(sum / count));
        return site;
    }

    bool choose_kind(Site& site, Size size, std::span<const SiteKind> offered, const std::vector<Site>& before, std::uint64_t own) const {
        const Climate climate = atlas_.climate((site.x0 + site.x1) / 2.0, (site.z0 + site.z1) / 2.0);
        std::vector<SiteKind> choices;
        for (const Offer& offer : kOffers) {
            const bool suits = offer.needs == Needs::anything || offer.needs == Needs::sea ||
                               (offer.needs == Needs::dry ? climate == Climate::dry : (offer.needs == Needs::cold) == (climate == Climate::cold));
            if (offer.size == size && suits && (offer.needs == Needs::sea) == site.by_sea && std::ranges::contains(offered, offer.kind) &&
                !std::ranges::contains(before, offer.kind, &Site::kind) && !(offer.kind >= SiteKind::christmas_town && beside_melbourne(rx_, rz_))) {
                choices.push_back(offer.kind);
            }
        }
        if (choices.empty()) {
            return false;
        }
        // Few regions have room for an airport, and it is what people miss most, so it gets every second chance.
        if (choices.front() == SiteKind::airport && own % 2 == 0) {
            site.kind = SiteKind::airport;
            return true;
        }
        // Going through the kinds in turn from region to region keeps neighbours different; the draw alone would not.
        const auto turn = static_cast<std::size_t>(((rx_ * 5 + rz_ * 3) % 1000 + 1000) % 1000) + own % 2;
        site.kind = choices[turn % choices.size()];
        return true;
    }

    const Atlas& atlas_;
    int rx_, rz_;
    std::vector<std::shared_ptr<const Highway>> roads_;
    std::vector<Footprint> built_;
    std::optional<Village> village_;
    std::array<double, static_cast<std::size_t>(kCells) * kCells> height_{};
    std::vector<Box> taken_;
    bool dry_only_ = false;
};

}  // namespace

std::span<const SiteKind> offered_sites() {
    // Add a kind here once build_site below can build it.
    static const std::vector<SiteKind> kinds{SiteKind::palace, SiteKind::space_centre, SiteKind::observatory, SiteKind::mountain_temple, SiteKind::great_statue};
    // Still to be looked at: christmas_town, stone_circle, oasis_town, tree_village, university, botanical_garden.
    return kinds;
}

std::vector<Site> sites_in(const Atlas& atlas, int region_x, int region_z, std::span<const SiteKind> offered) {
    if (offered.empty() || (region_x == 0 && region_z == 0) || atlas.city(region_x, region_z)) {
        return {};
    }
    return Finder(atlas, region_x, region_z).find(offered);
}

std::optional<Site> roomiest(const Atlas& atlas, int region_x, int region_z, int length, int width, int unevenness) {
    if ((region_x == 0 && region_z == 0) || atlas.city(region_x, region_z)) {
        return {};
    }
    return Finder(atlas, region_x, region_z).dry_place({Size::huge, length, width, unevenness});
}

void build_site(World& world, const Atlas& atlas, const Site& site) {
    switch (site.kind) {
        case SiteKind::mountain_temple: build_mountain_temple(world, atlas, site); break;
        case SiteKind::palace: build_palace(world, atlas, site); break;
        case SiteKind::observatory: build_observatory(world, atlas, site); break;
        case SiteKind::space_centre: build_space_centre(world, atlas, site); break;
        case SiteKind::christmas_town: build_christmas_town(world, atlas, site); break;
        case SiteKind::stone_circle: build_stone_circle(world, atlas, site); break;
        case SiteKind::oasis_town: build_oasis_town(world, atlas, site); break;
        case SiteKind::tree_village: build_tree_village(world, atlas, site); break;
        case SiteKind::university: build_university(world, atlas, site); break;
        case SiteKind::botanical_garden: build_botanical_garden(world, atlas, site); break;
        case SiteKind::great_statue: build_great_statue(world, atlas, site); break;
        default: break;
    }
}
