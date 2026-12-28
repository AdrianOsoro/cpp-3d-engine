#include "words/australia.hpp"

#include <array>
#include <cstdlib>
#include <format>

namespace names::australia {

namespace {

constexpr int kReach = 3;  // regions from Melbourne
constexpr std::size_t kAcross = 2 * kReach + 1;

// From north to south, each row from west to east. The old capital keeps its own name. Cities, at every second place, have
// at most nine letters for their gates.
constexpr std::array<std::array<std::string_view, kAcross>, kAcross> kTowns{{
    {"St Arnaud", "Charlton", "Castlemaine", "Heathcote", "Nagambie", "Euroa", "Bright"},
    {"Maryborough", "Ballarat", "Kyneton", "Bendigo", "Seymour", "Benalla", "Mansfield"},
    {"Daylesford", "Gisborne", "Sunbury", "Craigieburn", "Eltham", "Healesville", "Marysville"},
    {"Beaufort", "Melton", "Footscray", "Melbourne", "Chadstone", "", "Warburton"},
    {"Colac", "Werribee", "Williamstown", "St Kilda", "Brighton", "Dandenong", "Warragul"},
    {"Anglesea", "Geelong", "Queenscliff", "Frankston", "Mornington", "Morwell", "Leongatha"},
    {"Lorne", "Torquay", "Portsea", "Sorrento", "Cowes", "Inverloch", "Wonthaggi"},
}};

constexpr std::array<std::string_view, 32> kStreets{"High St", "Station St", "Church St", "Victoria St", "Albert St", "George St", "Park Rd", "Railway Pde",
                                                    "Beach Rd", "Barkly St", "Chapel St", "Queen St", "King St", "Main St", "Wattle St", "Banksia St",
                                                    "Gipps St", "Hotham St", "Napier St", "Nelson St", "Raglan St", "Yarra St", "Myrtle St", "Grey St",
                                                    "Clarke St", "Mitchell St", "Murray St", "Forest Rd", "Bay St", "Bridge St", "Malop St", "Sturt St"};

constexpr std::array<std::string_view, 5> kLoop{"Flinders Street", "Southern Cross", "Flagstaff", "Melbourne Central", "Parliament"};
constexpr std::array<std::string_view, 9> kSandringham{"Richmond", "South Yarra", "Prahran", "Windsor", "Balaclava", "Elsternwick", "Brighton Beach", "Hampton", "Sandringham"};
constexpr std::array<std::string_view, 9> kGlenWaverley{"Richmond", "Burnley", "Kooyong", "Tooronga", "Glen Iris", "Darling", "East Malvern", "Syndal", "Glen Waverley"};
constexpr std::array<std::string_view, 8> kCranbourne{"Richmond", "South Yarra", "Caulfield", "Oakleigh", "Clayton", "Springvale", "Dandenong", "Cranbourne"};
constexpr std::array<std::string_view, 8> kFrankston{"Richmond", "Caulfield", "Moorabbin", "Cheltenham", "Mordialloc", "Chelsea", "Carrum", "Frankston"};
constexpr std::array<std::string_view, 8> kLilydale{"Richmond", "Hawthorn", "Camberwell", "Box Hill", "Blackburn", "Ringwood", "Croydon", "Lilydale"};
constexpr std::array<std::string_view, 6> kWilliamstown{"North Melbourne", "Footscray", "Yarraville", "Newport", "Williamstown Beach", "Williamstown"};
constexpr std::array<std::string_view, 6> kWerribee{"North Melbourne", "Footscray", "Newport", "Laverton", "Hoppers Crossing", "Werribee"};
constexpr std::array<std::string_view, 7> kCraigieburn{"North Melbourne", "Kensington", "Moonee Ponds", "Essendon", "Broadmeadows", "Roxburgh Park", "Craigieburn"};
constexpr std::array<std::string_view, 7> kHurstbridge{"Jolimont", "Clifton Hill", "Ivanhoe", "Heidelberg", "Greensborough", "Eltham", "Hurstbridge"};

const std::array<RailLine, 9> kLines{{{"Sandringham", kSandringham},
                                      {"Glen Waverley", kGlenWaverley},
                                      {"Cranbourne", kCranbourne},
                                      {"Frankston", kFrankston},
                                      {"Lilydale", kLilydale},
                                      {"Williamstown", kWilliamstown},
                                      {"Werribee", kWerribee},
                                      {"Craigieburn", kCraigieburn},
                                      {"Hurstbridge", kHurstbridge}}};

struct Route {
    std::string_view number, name;
};
// Freeways join the cities, so each lies in an even row or column of regions.
Route route(int region_x, int region_z, bool runs_east) {
    if (town(region_x, region_z).empty()) {
        return {};
    }
    const int x = region_x - kMelbourneX, z = region_z - kMelbourneZ;
    // Along the rows, then along the columns, with the roads that really lead between these towns.
    if (runs_east) {
        switch (z) {
            case -2: return {"A300", "Midland Hwy"};
            case 0: return x < 0 ? Route{"M8", "Western Fwy"} : Route{"M1", "Monash Fwy"};
            case 2: return {"M1", "Princes Fwy"};
            default: return {};
        }
    }
    switch (x) {
        case -2: return {"A300", "Midland Hwy"};
        case 0: return z < 0 ? Route{"M79", "Calder Fwy"} : Route{"M11", "Peninsula Link"};
        case 2: return {"M31", "Hume Fwy"};
        default: return {};
    }
}

}  // namespace

std::string_view town(int region_x, int region_z) {
    const int x = region_x - kMelbourneX, z = region_z - kMelbourneZ;
    return std::abs(x) > kReach || std::abs(z) > kReach ? std::string_view() : kTowns[static_cast<std::size_t>(z + kReach)][static_cast<std::size_t>(x + kReach)];
}

std::string street(int region_x, int region_z, int number, bool runs_east) {
    // Odd steps through a list of 32 pass every name once before any returns.
    const auto first = static_cast<std::size_t>((region_x - kMelbourneX + 16) * 7 + (region_z - kMelbourneZ + 16) * 11);
    const std::size_t step = first % 8 * 2 + 1;
    return std::string(kStreets[(first + step * static_cast<std::size_t>(number * 2 + (runs_east ? 1 : 0))) % kStreets.size()]);
}

std::string_view freeway(int region_x, int region_z, bool runs_east) { return route(region_x, region_z, runs_east).number; }
std::string_view freeway_name(int region_x, int region_z, bool runs_east) { return route(region_x, region_z, runs_east).name; }

std::span<const std::string_view> city_loop() { return kLoop; }
std::span<const RailLine> suburban_lines() { return kLines; }

Book guide() {
    return {"Melbourne on foot",
            "A fellow traveller",
            {"Welcome to Melbourne!\n\nThe streets in the middle form a grid. Wide ones and little ones take turns: Collins St, Little Collins St, Bourke St, Little Bourke St.",
             "Trams run along the middle of the wide streets. Swanston St is for trams and people only.\n\nFlinders Street Station stands at the corner of Swanston St, opposite Federation Square.",
             "The Yarra flows past just south of the station. Walk along Southbank, or follow the river east to the sports grounds: the MCG and Melbourne Park.",
             "Good places for a rainy hour: the State Library, the arcades between Bourke St and Collins St, and Queen Victoria Market.\n\nIf the weather is bad, wait a little.",
             "For the beach, go south to St Kilda.\n\nThis is a model, about a third of the true size. Some streets are missing. Sorry if yours is one of them!"}};
}

}  // namespace names::australia
