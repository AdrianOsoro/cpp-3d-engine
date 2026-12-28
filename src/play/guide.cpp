#include "play/guide.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <numbers>

#include "core/noise.hpp"
#include "country/sites.hpp"

namespace play {

namespace {

std::string made_up(std::uint64_t roll, std::span<const std::string_view> first, std::span<const std::string_view> last) {
    return std::string(first[roll % first.size()]) + std::string(last[roll / first.size() % last.size()]);
}

struct SiteName {
    std::string_view sort, name;
};
SiteName name_of_site(SiteKind kind) {
    switch (kind) {
        case SiteKind::airport: return {"airport", "Airport"};
        case SiteKind::seaport: return {"seaport", "Container port"};
        case SiteKind::airfield: return {"airfield", "Flying club"};
        case SiteKind::rail_yard: return {"rail yard", "Rail yard"};
        case SiteKind::power_station: return {"power station", "Power station"};
        case SiteKind::wind_farm: return {"wind farm", "Wind farm"};
        case SiteKind::solar_farm: return {"solar farm", "Solar farm"};
        case SiteKind::quarry: return {"quarry", "Quarry"};
        case SiteKind::factory: return {"factory", "Factory"};
        case SiteKind::warehouses: return {"warehouses", "Warehouses"};
        case SiteKind::sawmill: return {"sawmill", "Sawmill"};
        case SiteKind::oil_works: return {"oil works", "Oil works"};
        case SiteKind::theme_park: return {"theme park", "Theme park"};
        case SiteKind::zoo: return {"zoo", "Zoo"};
        case SiteKind::golf_course: return {"golf course", "Golf course"};
        case SiteKind::ski_resort: return {"ski resort", "Ski slopes"};
        case SiteKind::race_track: return {"race track", "Race track"};
        case SiteKind::festival: return {"festival", "Festival ground"};
        case SiteKind::castle_ruin: return {"ruin", "Ruined castle"};
        case SiteKind::monastery: return {"monastery", "Monastery"};
        case SiteKind::camp_site: return {"camp site", "Camp site"};
        default: return {"sight", "Landmark"};  // a kind that came later
    }
}

}  // namespace

std::string city_name(std::uint64_t seed, int region_x, int region_z) {
    static constexpr std::array<std::string_view, 13> kFirst{"Larch", "Brim", "Corra", "Vale", "Ostin", "Mere", "Silver", "Harrow", "Linden", "Alder", "Tarn", "Quill", "Sorrel"};
    static constexpr std::array<std::string_view, 11> kLast{"ford", "haven", "mouth", "bridge", "gate", "port", "minster", "field", "crest", "holm", "stead"};
    return made_up(hash_at(stream_seed(seed, "city names"), region_x, 0, region_z), kFirst, kLast);
}

std::string village_name(std::uint64_t seed, int region_x, int region_z) {
    static constexpr std::array<std::string_view, 17> kFirst{"Little ", "Upper ", "Lower ", "Old ", "Long ", "Nether ", "Cold ", "Green ", "Mill ", "Church ", "Stony ", "Apple ", "Goose ", "Fern ", "Honey ", "Otter ", "Bell "};
    static constexpr std::array<std::string_view, 13> kLast{"Wick", "Thorpe", "Combe", "Barrow", "Hollow", "End", "Green", "Heath", "Croft", "Brook", "Marsh", "Down", "Cross"};
    const std::uint64_t roll = hash_at(stream_seed(seed, "village names"), region_x, 0, region_z);
    const std::string name = made_up(roll, kFirst, kLast);
    return name == "Green Green" ? "Green Meadow" : name;
}

std::vector<KnownPlace> places_near(const Network& network, double x, double z, int regions) {
    const Atlas& atlas = network.atlas();
    std::vector<KnownPlace> places;
    const RegionKey here = region_of(x, z);
    for (int rz = here.second - regions; rz <= here.second + regions; ++rz) {
        for (int rx = here.first - regions; rx <= here.first + regions; ++rx) {
            const double mx = rx * region_size + region_size / 2.0, mz = rz * region_size + region_size / 2.0;
            if (Network::is_old_town({rx, rz})) {
                const double market_x = 240, market_z = 322;
                places.push_back({PlaceKind::capital, "The old capital", "capital", {market_x, atlas.ground(market_x, market_z) + 1, market_z}, 40});
                places.push_back({PlaceKind::landmark, "The royal castle", "castle", {256, 173, 100}, 45});
                places.push_back({PlaceKind::landmark, "The cathedral", "cathedral", {150, 100, 217}, 40});
                places.push_back({PlaceKind::landmark, "The old harbour", "harbour", {250, 66, 432}, 35});
                continue;
            }
            if (const auto city = atlas.city(rx, rz)) {
                const std::string name = city_name(atlas.seed(), rx, rz);
                places.push_back({PlaceKind::city, name, "city", {city->x + 18, city->ground + 1.0, city->z + 18}, 40});
                continue;
            }
            if (const auto village = atlas.village(rx, rz)) {
                places.push_back({PlaceKind::village, village_name(atlas.seed(), rx, rz), "village", {village->x, village->ground + 1, village->z}, 35});
            }
            for (const Site& site : sites_in(atlas, rx, rz)) {
                const SiteName named = name_of_site(site.kind);
                const double sx = site.front == Dir::west ? site.x0 + 4 : site.front == Dir::east ? site.x1 - 4 : (site.x0 + site.x1) / 2.0;
                const double sz = site.front == Dir::north ? site.z0 + 4 : site.front == Dir::south ? site.z1 - 4 : (site.z0 + site.z1) / 2.0;
                places.push_back({PlaceKind::site, std::format("{} of {}", named.name, village_name(atlas.seed(), rx, rz)), std::string(named.sort), {sx, site.ground + 1.0, sz}, 45});
            }
            // A beach: where the land dips to the sea along one of the region's middle lines.
            for (const bool along_x : {true, false}) {
                std::optional<Spot> beach;
                for (int t = 24; t < region_size - 24 && !beach; t += 8) {
                    const double px = along_x ? rx * region_size + t : mx, pz = along_x ? mz : rz * region_size + t;
                    const double ox = along_x ? 16 : 0, oz = along_x ? 0 : 16;
                    const double low = std::min(atlas.ground(px + ox, pz + oz), atlas.ground(px - ox, pz - oz)), at = atlas.ground(px, pz);
                    if (at >= sea_level + 0.5 && at < sea_level + 3 && low < sea_level - 2) {
                        beach = Spot{px, at + 1, pz};
                    }
                }
                if (beach) {
                    places.push_back({PlaceKind::site, std::format("{} beach", village_name(atlas.seed(), rx, rz)), "beach", *beach, 30});
                    break;
                }
            }
        }
    }
    std::ranges::stable_sort(places, {}, [&](const KnownPlace& p) { return std::hypot(p.at.x - x, p.at.z - z); });
    return places;
}

std::string_view direction(double dx, double dz) {
    static constexpr std::array<std::string_view, 8> kNames{"east", "south-east", "south", "south-west", "west", "north-west", "north", "north-east"};
    const double turn = std::atan2(dz, dx) / (std::numbers::pi / 4);
    return kNames[static_cast<std::size_t>((static_cast<int>(std::lround(turn)) + 8) % 8)];
}

std::string way_to(const Spot& from, const Spot& to) {
    const double away = std::hypot(to.x - from.x, to.z - from.z);
    if (away < 12) {
        return "right here";
    }
    const int rounded = away < 100 ? static_cast<int>(std::lround(away / 5)) * 5 : static_cast<int>(std::lround(away / 50)) * 50;
    return std::format("about {} blocks {}", rounded, direction(to.x - from.x, to.z - from.z));
}

std::string_view arrow(const Spot& from, float yaw, const Spot& to) {
    static constexpr std::array<std::string_view, 8> kArrows{"↑", "↗", "→", "↘", "↓", "↙", "←", "↖"};
    const double wanted = yaw_of(to.x - from.x, to.z - from.z);
    const double turn = std::remainder(wanted - yaw, 360.0) / 45;
    return kArrows[static_cast<std::size_t>((static_cast<int>(std::lround(turn)) + 8) % 8)];
}

}  // namespace play
