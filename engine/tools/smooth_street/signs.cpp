// Only data: what the signs say. Nothing else in the street holds a real name that one could read there.
#include "engine/tools/smooth_street/signs.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

namespace street {

namespace {

struct Sign {
    std::string_view key, words;
};
constexpr std::array<Sign, 17> kSigns{{
    {"station", "FLINDERS STREET STATION"},
    {"pub south", "YOUNG & JACKSON"},
    {"pub east", "PRINCE'S BRIDGE HOTEL"},
    {"pub high", "YOUNG & JACKSONS"},
    {"pub year", "EST. 1875"},
    {"pub side", "HOTEL"},
    {"square", "FED SQUARE"},
    {"bridge", "PRINCES BRIDGE"},
    {"street along", "FLINDERS ST"},
    {"street across", "SWANSTON ST"},
    {"stop west", "STOP 5 SWANSTON ST"},
    {"tram west", "WATERFRONT CITY"},
    {"tram north", "EAST COBURG"},
    {"tram south", "GLEN IRIS"},
    {"stop south", "STOP 13 FEDERATION SQUARE"},
    {"station side", "FLINDERS STREET STATION"},
    {"board", "MELBOURNE"},
}};

}  // namespace

std::string_view sign(std::string_view key) {
    const auto found = std::ranges::find(kSigns, key, &Sign::key);
    if (found == kSigns.end()) {
        throw std::invalid_argument("no sign is called '" + std::string(key) + "'");
    }
    return found->words;
}

}  // namespace street
