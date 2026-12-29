// What the map's words mean: https://wiki.openstreetmap.org/wiki/Map_features
#include <algorithm>
#include <cctype>
#include <array>
#include <charconv>
#include <cmath>
#include <utility>

#include "real/import.hpp"

namespace real {
namespace {

using std::string_view;

template <typename Value, std::size_t N>
std::optional<Value> look_up(const std::pair<string_view, Value> (&table)[N], string_view word) {
    for (const auto& [name, value] : table) {
        if (name == word) {
            return value;
        }
    }
    return std::nullopt;
}
bool one_of(string_view word, std::initializer_list<string_view> words) { return std::ranges::find(words, word) != words.end(); }
bool yes(string_view word) { return !word.empty() && word != "no"; }

int whole_in(string_view text) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && value > 0 ? value : 0;
}

constexpr std::pair<string_view, WayKind> kRoads[]{
    {"motorway", WayKind::motorway}, {"trunk", WayKind::trunk}, {"primary", WayKind::primary}, {"secondary", WayKind::secondary},
    {"tertiary", WayKind::tertiary}, {"motorway_link", WayKind::motorway}, {"trunk_link", WayKind::trunk}, {"primary_link", WayKind::primary},
    {"secondary_link", WayKind::secondary}, {"tertiary_link", WayKind::tertiary}, {"unclassified", WayKind::residential},
    {"residential", WayKind::residential}, {"living_street", WayKind::residential}, {"road", WayKind::residential}, {"service", WayKind::service},
    {"busway", WayKind::service}, {"bus_guideway", WayKind::service}, {"pedestrian", WayKind::pedestrian}, {"footway", WayKind::footway},
    {"path", WayKind::footway}, {"cycleway", WayKind::cycleway}, {"steps", WayKind::steps}, {"track", WayKind::track}, {"bridleway", WayKind::track}};
constexpr std::pair<string_view, WayKind> kRails[]{{"rail", WayKind::train}, {"subway", WayKind::train}, {"narrow_gauge", WayKind::train},
    {"preserved", WayKind::train}, {"tram", WayKind::tram}, {"light_rail", WayKind::tram}, {"disused", WayKind::disused_rail}, {"abandoned", WayKind::disused_rail}};

// How fast one may drive where no sign is mapped, and what one lane measures.
struct Usual {
    std::uint8_t speed;
    float lane;
};
Usual usual(WayKind kind) {
    switch (kind) {
        case WayKind::motorway: return {100, 3.6f};
        case WayKind::trunk: return {80, 3.5f};
        case WayKind::primary: case WayKind::secondary: return {60, 3.3f};
        case WayKind::tertiary: return {50, 3.2f};
        case WayKind::residential: return {50, 3.0f};
        case WayKind::track: return {40, 3.5f};
        case WayKind::tram: return {50, 2.9f};
        case WayKind::train: case WayKind::disused_rail: return {80, 3.4f};
        case WayKind::service: case WayKind::laneway: return {20, 3.0f};
        default: return {5, 2.0f};
    }
}
bool for_cars(WayKind kind) { return kind <= WayKind::laneway; }

bool parks(string_view word) { return one_of(word, {"lane", "street_side", "on_kerb", "half_on_kerb", "yes", "parallel", "diagonal", "perpendicular"}); }

constexpr std::pair<string_view, RoofKind> kRoofs[]{{"flat", RoofKind::flat}, {"gabled", RoofKind::gabled}, {"half-hipped", RoofKind::hipped}, {"hipped", RoofKind::hipped},
    {"gambrel", RoofKind::gabled}, {"pyramidal", RoofKind::pyramidal}, {"dome", RoofKind::dome}, {"onion", RoofKind::dome}, {"skillion", RoofKind::skillion},
    {"round", RoofKind::round}, {"cone", RoofKind::spire}, {"spire", RoofKind::spire}, {"saltbox", RoofKind::gabled}, {"mansard", RoofKind::hipped}};

// Metres of a building about which the map says neither height nor storeys.
constexpr std::pair<string_view, float> kUsualHeights[]{{"house", 5.5f}, {"detached", 5.5f}, {"semidetached_house", 5.5f}, {"bungalow", 5}, {"terrace", 7},
    {"residential", 6}, {"apartments", 11}, {"dormitory", 11}, {"hotel", 16}, {"office", 14}, {"commercial", 8}, {"retail", 6}, {"supermarket", 8}, {"kiosk", 3.2f},
    {"industrial", 9}, {"warehouse", 9}, {"hangar", 12}, {"garage", 3}, {"garages", 3}, {"carport", 2.8f}, {"shed", 2.6f}, {"hut", 2.6f}, {"cabin", 3.5f},
    {"roof", 4}, {"school", 6}, {"kindergarten", 4.5f}, {"university", 13}, {"college", 9}, {"hospital", 16}, {"church", 13}, {"cathedral", 28}, {"chapel", 8},
    {"temple", 9}, {"mosque", 10}, {"synagogue", 10}, {"train_station", 6}, {"public", 8}, {"civic", 9}, {"government", 12}, {"parking", 12}, {"stadium", 25},
    {"grandstand", 10}, {"pavilion", 5}, {"sports_hall", 10}, {"sports_centre", 9}, {"farm", 5}, {"barn", 7}, {"farm_auxiliary", 6}, {"greenhouse", 4}, {"stable", 4},
    {"service", 3.2f}, {"toilets", 3}, {"container", 2.6f}, {"static_caravan", 3}, {"houseboat", 4}, {"silo", 14}, {"storage_tank", 12}, {"water_tower", 22}, {"tower", 25}};

constexpr float kStorey = 3.2f;  // metres from floor to floor when only their number is known

string_view first_of(const Tags& tags, std::initializer_list<string_view> keys) {
    for (const auto key : keys) {
        if (const auto value = tags[key]; !value.empty()) {
            return value;
        }
    }
    return {};
}
std::string text(string_view s) { return plain_text(s); }

// Below the ground by every word the map has for it.
bool is_underground(const Tags& tags) {
    if (tags.is("location", "underground") || tags["layer"].starts_with('-')) {
        return true;
    }
    if (const auto level = tags["level"]; level.starts_with('-')) {  // "-1" or "-2;-1", but not "-1;0" and not "-1-2"
        const auto last = level.substr(level.find_last_of(";,") + 1);
        if (last.starts_with('-') && last.find('-', 1) == string_view::npos) {
            return true;
        }
    }
    return tags.has("building:levels:underground") && !tags.is("building:levels:underground", "0") && !tags.has("building:levels") && !tags.has("height") && !tags.has("building:height");
}

}  // namespace

std::string plain_text(string_view s) {
    constexpr string_view kHard = "\u00a0", kNarrow = "\u202f";  // spaces at which no line breaks
    std::string out;
    while (!s.empty()) {
        const std::size_t size = s.starts_with(kHard) ? kHard.size() : s.starts_with(kNarrow) ? kNarrow.size() : 1;
        const bool space = size > 1 || s[0] == ' ' || s[0] == '\t' || s[0] == '\n' || s[0] == '\r';
        if (!space) {
            out += s[0];
        } else if (!out.empty() && out.back() != ' ') {
            out += ' ';
        }
        s.remove_prefix(size);
    }
    if (out.ends_with(' ')) {
        out.pop_back();
    }
    return out;
}

string_view Tags::operator[](string_view key) const {
    for (const osm::Tag& tag : tags_) {
        if (tag.key == key) {
            return tag.value;
        }
    }
    return {};
}

double metres_in(string_view s) {
    double value = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (error != std::errc{} || !(value > 0) || value > 5000) {
        return 0;
    }
    string_view unit(end, static_cast<std::size_t>(s.data() + s.size() - end));
    while (unit.starts_with(' ')) {
        unit.remove_prefix(1);
    }
    if (unit.empty() || unit == "m" || unit == "metres" || unit == "meters") {
        return value;
    }
    return unit == "ft" || unit.starts_with('\'') ? value * 0.3048 : 0;
}

bool runs_backwards(const Tags& tags) { return tags.is("oneway", "-1") || tags.is("oneway", "reverse"); }

std::optional<Way> way_from(const Tags& tags, WayGaps& gaps) {
    Way way;
    gaps = {};
    const auto road = tags["highway"], rail = tags["railway"];
    if (yes(tags["indoor"]) || tags.is("area", "yes")) {
        return std::nullopt;
    }
    if (const auto kind = look_up(kRoads, road)) {
        way.kind = *kind;
    } else if (const auto track = look_up(kRails, rail)) {
        way.kind = *track;
    } else if (tags.is("man_made", "pier")) {
        way.kind = WayKind::pier;
    } else {
        return std::nullopt;
    }
    if (way.kind == WayKind::service && one_of(tags["service"], {"alley", "laneway"})) {
        way.kind = WayKind::laneway;
    }
    way.name = text(tags["name"]);
    way.route = text(tags["ref"]);
    if (way.kind == WayKind::train || way.kind == WayKind::tram) {
        way.route.clear();  // track numbers mean nothing here
    }
    way.bridge = yes(tags["bridge"]);
    way.tunnel = yes(tags["tunnel"]) && !tags.is("tunnel", "building_passage");
    const auto layer = tags["layer"];
    int level = 0;
    if (std::from_chars(layer.data(), layer.data() + layer.size(), level).ec == std::errc{} && std::abs(level) < 20) {
        way.layer = static_cast<std::int8_t>(level);
    } else {
        way.layer = static_cast<std::int8_t>(way.bridge ? 1 : way.tunnel ? -1 : 0);
    }
    way.roundabout = one_of(tags["junction"], {"roundabout", "circular"});
    const bool link = road.ends_with("_link"), backwards = runs_backwards(tags);
    way.one_way = one_of(tags["oneway"], {"yes", "true", "1"}) || backwards || way.roundabout ||
                  (tags["oneway"].empty() && way.kind == WayKind::motorway);
    const auto surface = tags["surface"];
    const bool rough = one_of(surface, {"unpaved", "gravel", "fine_gravel", "compacted", "dirt", "earth", "ground", "grass", "sand", "mud", "woodchips", "pebblestone", "clay", "rock", "granular"});
    way.paved = surface.empty() ? way.kind != WayKind::track && road != "path" : !rough;

    const auto normal = usual(way.kind);
    way.speed = normal.speed;
    if (road == "unclassified" && tags["maxspeed"].empty() && tags["sidewalk"].empty() && tags["lit"].empty()) {
        way.speed = 60;
    }
    if (const int speed = whole_in(tags["maxspeed"]); speed > 0 && speed <= 130) {
        way.speed = static_cast<std::uint8_t>(speed);
    }

    const int lanes = std::min(whole_in(tags["lanes"]), 16);
    if (for_cars(way.kind) || way.kind == WayKind::track) {
        gaps.lanes = lanes == 0;
        if (way.one_way) {
            const int usual_lanes = way.kind <= WayKind::trunk && !link ? 2 : 1;
            way.lanes = static_cast<std::uint8_t>(lanes > 0 ? lanes : usual_lanes);
        } else {
            int back = std::min(whole_in(tags["lanes:backward"]), 8), forward = std::min(whole_in(tags["lanes:forward"]), 8);
            if (forward == 0 && back == 0) {
                const int all = lanes > 0 ? lanes : (way.kind == WayKind::laneway || way.kind == WayKind::track || (way.kind == WayKind::service && !tags["service"].empty())) ? 1
                    : way.kind == WayKind::trunk ? 4 : 2;
                back = all / 2, forward = all - back;
            } else if (forward == 0) {
                forward = std::max(1, lanes - back);
            } else if (back == 0) {
                back = std::max(1, lanes - forward);
            }
            way.lanes = static_cast<std::uint8_t>(forward), way.lanes_back = static_cast<std::uint8_t>(back);
        }
        // The map lists the lanes from the left as one drives, in each direction.
        way.turn_lanes = text(first_of(tags, {"turn:lanes:forward", "turn:lanes"}));
        way.turn_lanes_back = text(tags["turn:lanes:backward"]);
        if (backwards) {
            way.turn_lanes = text(first_of(tags, {"turn:lanes:backward", "turn:lanes"}));
            way.turn_lanes_back.clear();
        }
        for (const auto key : {"parking:both", "parking:lane:both"}) {
            if (tags.has(key)) {
                gaps.parking = false;
                way.parking_left = way.parking_right = parks(tags[key]);
            }
        }
        for (const auto key : {"parking:left", "parking:lane:left"}) {
            if (tags.has(key)) {
                gaps.parking = false;
                way.parking_left = parks(tags[key]);
            }
        }
        for (const auto key : {"parking:right", "parking:lane:right"}) {
            if (tags.has(key)) {
                gaps.parking = false;
                way.parking_right = parks(tags[key]);
            }
        }
    }

    // A footpath that the map draws as a way of its own must not be built a second time along the road.
    const auto side = [](string_view word) { return word == "yes" || word == "both"; };
    if (const auto walk = first_of(tags, {"sidewalk", "footway:both"}); !walk.empty()) {
        gaps.left = gaps.right = false;
        way.footpath_left = side(walk) || walk == "left";
        way.footpath_right = side(walk) || walk == "right";
    }
    if (const auto both = tags["sidewalk:both"]; !both.empty()) {
        gaps.left = gaps.right = false;
        way.footpath_left = way.footpath_right = side(both);
    }
    if (const auto left = tags["sidewalk:left"]; !left.empty()) {
        gaps.left = false, way.footpath_left = side(left);
    }
    if (const auto right = tags["sidewalk:right"]; !right.empty()) {
        gaps.right = false, way.footpath_right = side(right);
    }
    if (!for_cars(way.kind) || way.kind == WayKind::motorway || way.kind == WayKind::laneway || way.kind == WayKind::service || link || way.tunnel) {
        if (gaps.left) {
            way.footpath_left = false;
        }
        if (gaps.right) {
            way.footpath_right = false;
        }
        gaps.left = gaps.right = false;
    }
    if (backwards) {
        std::swap(way.footpath_left, way.footpath_right);
        std::swap(way.parking_left, way.parking_right);
        std::swap(gaps.left, gaps.right);
    }
    gaps.pavement = tags.is("footway", "sidewalk");

    way.width = static_cast<float>(metres_in(first_of(tags, {"width:carriageway", "width", "est_width"})));
    gaps.width = way.width < 0.5f || way.width > 80;
    if (gaps.width) {
        switch (way.kind) {
            case WayKind::pedestrian: way.width = 6; break;
            case WayKind::footway: way.width = gaps.pavement ? 2.2f : 2; break;
            case WayKind::cycleway: way.width = 2.6f; break;
            case WayKind::steps: way.width = 2.4f; break;
            case WayKind::pier: way.width = 4; break;
            case WayKind::laneway: way.width = 4; break;
            case WayKind::service:
                way.width = tags["service"] == "driveway" ? 3 : static_cast<float>(std::max(1, way.lanes + way.lanes_back)) * 3;
                break;
            case WayKind::tram: case WayKind::train: case WayKind::disused_rail: way.width = normal.lane; break;
            default: way.width = static_cast<float>(way.lanes + way.lanes_back) * normal.lane + (way.kind == WayKind::motorway && !link ? 4 : 0);
        }
    }
    return way;
}

std::optional<Building> building_from(const Tags& tags, double area) {
    auto sort = tags["building"];
    const auto part = tags["building:part"];
    Building b;
    if (sort.empty() || sort == "no") {
        if (yes(part)) {
            b.part = true;
            sort = part;
        } else if (tags.is("railway", "platform") || tags.is("public_transport", "platform")) {
            sort = "platform";
        } else if (one_of(tags["man_made"], {"storage_tank", "silo", "water_tower", "tower", "chimney", "gasometer", "lighthouse"})) {
            sort = tags["man_made"];
        } else {
            return std::nullopt;
        }
    }
    if (one_of(sort, {"construction", "demolished", "ruins", "proposed", "razed"}) || is_underground(tags)) {
        return std::nullopt;
    }
    if (sort == "yes") {  // other words say more
        if (tags.is("amenity", "place_of_worship")) {
            sort = "church";
        } else if (const auto use = first_of(tags, {"amenity", "tourism", "leisure"}); one_of(use, {"school", "university", "hospital", "library", "theatre", "cinema", "hotel", "museum", "toilets",
                       "police", "fire_station", "townhall", "parking", "kindergarten", "college", "sports_centre", "stadium", "grandstand", "pavilion"})) {
            sort = use;
        } else if (tags.has("shop")) {
            sort = "retail";
        } else if (tags.has("office")) {
            sort = "office";
        }
    }
    b.sort = text(sort);
    b.house_number = text(tags["addr:housenumber"]);
    b.street = text(tags["addr:street"]);
    b.material = text(first_of(tags, {"building:material", "building:cladding"}));
    b.colour = text(first_of(tags, {"building:colour", "building:color"}));
    b.roof_colour = text(first_of(tags, {"roof:colour", "roof:color"}));
    b.roof = look_up(kRoofs, tags["roof:shape"]).value_or(RoofKind::unknown);
    // The name of a private house may be that of the people in it.
    const bool home = one_of(sort, {"house", "detached", "semidetached_house", "bungalow", "residential", "terrace", "garage", "garages", "shed", "carport", "farm", "hut", "cabin"});
    if (!home || tags.has("historic") || tags.has("heritage") || tags.has("tourism") || tags.has("amenity") || tags.has("shop")) {
        b.name = text(tags["name"]);
    }

    double storeys = metres_in(tags["building:levels"]);
    const double under_roof = metres_in(tags["roof:levels"]);
    storeys = storeys > 200 ? 0 : storeys;
    b.storeys = static_cast<std::uint16_t>(std::ceil(storeys + under_roof));
    b.height = static_cast<float>(metres_in(first_of(tags, {"height", "building:height"})));
    // Many heights in the map are really the roof's height above the sea: a house of 36 m, a shop of two storeys and 65 m.
    const bool lofty = one_of(sort, {"tower", "chimney", "church", "cathedral", "silo", "water_tower", "stadium", "lighthouse", "temple", "mosque"});
    const bool believed = lofty || (storeys > 0 ? b.height < static_cast<float>(b.storeys) * 6 + 10 : home ? b.height < 14 : b.height < 20 || area > 400);
    if (b.height > 0 && b.height < 400 && believed) {
        b.height_measured = true;
    } else if (storeys > 0) {
        b.height = static_cast<float>(storeys + 0.7 * under_roof) * kStorey + (sort == "platform" ? 0.0f : 0.8f);
    } else if (sort == "platform") {
        b.height = 1;
    } else if (const auto usual_height = look_up(kUsualHeights, sort)) {
        b.height = *usual_height;
    } else {
        b.height = area < 30 ? 2.8f : area < 60 ? 3.5f : area < 450 ? 5.5f : 7.5f;  // sheds, garages, houses, halls
    }
    b.from = static_cast<float>(metres_in(first_of(tags, {"min_height", "building:min_height"})));
    if (b.from == 0) {
        b.from = static_cast<float>(metres_in(first_of(tags, {"building:min_level", "min_level"}))) * kStorey;
    }
    if (sort == "roof" && b.from == 0) {
        b.from = std::max(b.height - 0.6f, 0.0f);  // open below
    }
    if (b.from >= b.height) {
        b.height_measured = false;
        b.height = b.from + kStorey;
    }
    return b;
}

namespace {
// A park or reserve whose ground the map does not tell. A guess: what its name says, and otherwise open bush with scattered
// trees. Whatever is mapped more finely inside it lies on top.
std::optional<Area> park_from(const Tags& tags) {
    constexpr std::pair<string_view, AreaKind> kWords[]{{"grassland", AreaKind::grass}, {"grasslands", AreaKind::grass}, {"plain", AreaKind::grass}, {"plains", AreaKind::grass},
        {"wetland", AreaKind::wetland}, {"wetlands", AreaKind::wetland}, {"swamp", AreaKind::wetland}, {"marsh", AreaKind::wetland}, {"heath", AreaKind::heath}, {"heathland", AreaKind::heath}, {"heathlands", AreaKind::heath},
        {"desert", AreaKind::heath}, {"coast", AreaKind::heath}, {"coastal", AreaKind::heath}, {"foreshore", AreaKind::heath}, {"forest", AreaKind::forest}, {"forests", AreaKind::forest}, {"woodland", AreaKind::forest}};
    Area area;
    area.name = text(tags["name"]);
    area.kind = AreaKind::scrub;
    area.sport = "open bush";
    bool told = false;
    std::string word;
    for (const char c : area.name + " ") {
        if (std::isalpha(static_cast<unsigned char>(c))) {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            continue;
        }
        if (word == "marine") {
            return std::nullopt;  // under the sea
        }
        if (const auto kind = look_up(kWords, word); kind && !told) {
            area.kind = *kind, area.sport.clear(), told = true;
        }
        word.clear();
    }
    if (!told && !tags["leaf_type"].empty()) {
        area.kind = AreaKind::forest, area.sport.clear();
    }
    return area;
}
}  // namespace

std::optional<Area> area_from(const Tags& tags) {
    constexpr std::pair<string_view, AreaKind> kNatural[]{{"wood", AreaKind::forest}, {"scrub", AreaKind::scrub}, {"heath", AreaKind::heath}, {"grassland", AreaKind::grass},
        {"wetland", AreaKind::wetland}, {"beach", AreaKind::beach}, {"shingle", AreaKind::beach}, {"sand", AreaKind::sand}, {"dune", AreaKind::sand},
        {"bare_rock", AreaKind::bare_rock}, {"scree", AreaKind::bare_rock}};
    constexpr std::pair<string_view, AreaKind> kLanduse[]{{"grass", AreaKind::grass}, {"meadow", AreaKind::grass}, {"village_green", AreaKind::grass}, {"flowerbed", AreaKind::garden},
        {"forest", AreaKind::forest}, {"recreation_ground", AreaKind::park}, {"farmland", AreaKind::farmland}, {"farmyard", AreaKind::farmland}, {"plant_nursery", AreaKind::farmland},
        {"allotments", AreaKind::garden}, {"orchard", AreaKind::orchard}, {"vineyard", AreaKind::vineyard}, {"cemetery", AreaKind::cemetery}, {"railway", AreaKind::railway_land},
        {"industrial", AreaKind::industrial}, {"port", AreaKind::industrial}, {"commercial", AreaKind::commercial}, {"retail", AreaKind::commercial}, {"residential", AreaKind::residential},
        {"quarry", AreaKind::quarry}, {"landfill", AreaKind::quarry}, {"basin", AreaKind::lake}, {"reservoir", AreaKind::lake}, {"winter_sports", AreaKind::snowfield}};
    constexpr std::pair<string_view, AreaKind> kLeisure[]{{"park", AreaKind::park}, {"dog_park", AreaKind::park}, {"garden", AreaKind::garden}, {"pitch", AreaKind::pitch}, {"golf_course", AreaKind::golf},
        {"playground", AreaKind::playground}, {"swimming_pool", AreaKind::swimming_pool}};
    constexpr std::pair<string_view, AreaKind> kAmenity[]{{"parking", AreaKind::parking}, {"grave_yard", AreaKind::cemetery}, {"school", AreaKind::school}, {"kindergarten", AreaKind::school},
        {"college", AreaKind::school}, {"university", AreaKind::school}, {"hospital", AreaKind::hospital}};
    Area area;
    const auto natural = tags["natural"];
    std::optional<AreaKind> kind;
    if (yes(tags["tunnel"]) || yes(tags["indoor"]) || tags.is("location", "underground")) {
        return std::nullopt;
    }
    if (natural == "water" || tags.is("waterway", "riverbank") || tags.is("waterway", "dock")) {
        const auto name = tags["name"];
        const bool runs = one_of(tags["water"], {"river", "stream", "canal", "ditch", "drain", "rapids", "stream_pool", "oxbow"}) || tags.is("waterway", "riverbank") ||
                          name.ends_with(" River") || name.ends_with(" Creek");
        kind = runs ? AreaKind::river : AreaKind::lake;
    }
    kind = kind ? kind : look_up(kLeisure, tags["leisure"]);
    kind = kind ? kind : look_up(kNatural, natural);
    kind = kind ? kind : look_up(kAmenity, tags["amenity"]);
    kind = kind ? kind : look_up(kLanduse, tags["landuse"]);
    if (kind == AreaKind::parking && one_of(tags["parking"], {"underground", "multi-storey", "rooftop", "lane"})) {
        return std::nullopt;
    }
    if (!kind) {
        const auto paved = tags["highway"];
        if ((paved == "pedestrian" || (tags.is("area", "yes") && one_of(paved, {"footway", "path", "service", "living_street"}))) || tags.is("place", "square") || tags.is("man_made", "pier") ||
            one_of(tags["aeroway"], {"apron", "runway", "taxiway", "helipad"})) {
            kind = AreaKind::plaza;
        } else if (tags.is("boundary", "national_park") || tags.is("leisure", "nature_reserve")) {
            return park_from(tags);
        } else if (tags.is("historic", "mine") || tags.is("disused:landuse", "quarry") || tags.is("abandoned:landuse", "quarry")) {
            kind = AreaKind::quarry;  // the pit is still there
        } else if (one_of(tags["tourism"], {"zoo", "theme_park"})) {
            kind = AreaKind::park;
        } else if (tags.is("golf", "bunker")) {
            kind = AreaKind::sand;
        } else if (one_of(tags["golf"], {"green", "fairway", "tee"})) {
            kind = AreaKind::grass;
        } else {
            return std::nullopt;
        }
    }
    area.kind = *kind;
    area.name = text(tags["name"]);
    if (area.kind == AreaKind::swimming_pool || area.kind == AreaKind::residential) {
        area.name = area.kind == AreaKind::residential ? area.name : std::string{};
    }
    area.sport = text(tags["sport"]);
    return area;
}

std::optional<MapLine> line_from(const Tags& tags) {
    constexpr std::pair<string_view, LineKind> kBarrier[]{{"fence", LineKind::fence}, {"wall", LineKind::wall}, {"retaining_wall", LineKind::wall}, {"hedge", LineKind::hedge}};
    constexpr std::pair<string_view, LineKind> kPower[]{{"line", LineKind::power_line}, {"minor_line", LineKind::street_power_line}};
    MapLine line;
    auto kind = look_up(kBarrier, tags["barrier"]);
    kind = kind ? kind : look_up(kPower, tags["power"]);
    if (!kind) {
        kind = tags.is("natural", "cliff") ? std::optional(LineKind::cliff) : tags.is("man_made", "embankment") ? std::optional(LineKind::embankment) :
               tags.is("waterway", "dam") ? std::optional(LineKind::dam_wall) : std::nullopt;
    }
    if (!kind || tags.is("location", "underground") || yes(tags["indoor"]) || yes(tags["tunnel"])) {
        return std::nullopt;
    }
    line.kind = *kind;
    line.height = static_cast<float>(std::clamp(metres_in(tags["height"]), 0.0, 300.0));
    if (tags.has("barrier")) {
        line.detail = tags.is("barrier", "retaining_wall") ? "retaining_wall" : text(first_of(tags, {"fence_type", "wall", "material"}));
    }
    if (line.kind == LineKind::dam_wall) {
        line.name = text(tags["name"]);
    }
    return line;
}

std::optional<Pole> pole_from(const Tags& tags) {
    if (!tags.is("power", "tower") && !tags.is("power", "pole")) {
        return std::nullopt;
    }
    Pole pole;
    pole.kind = tags.is("power", "tower") ? PoleKind::tower : PoleKind::pole;
    pole.height = static_cast<float>(std::clamp(metres_in(tags["height"]), 0.0, 300.0));
    return pole;
}

std::optional<Spot> spot_from(const Tags& tags) {
    constexpr std::pair<string_view, SpotKind> kHighway[]{{"traffic_signals", SpotKind::signals}, {"stop", SpotKind::stop_sign}, {"give_way", SpotKind::give_way_sign},
        {"crossing", SpotKind::crossing}, {"bus_stop", SpotKind::bus_stop}, {"street_lamp", SpotKind::lamp}};
    constexpr std::pair<string_view, SpotKind> kRailway[]{{"tram_stop", SpotKind::tram_stop}, {"station", SpotKind::station}, {"halt", SpotKind::station},
        {"subway_entrance", SpotKind::station_entrance}, {"train_station_entrance", SpotKind::station_entrance}};
    constexpr std::pair<string_view, SpotKind> kAmenity[]{{"restaurant", SpotKind::food}, {"cafe", SpotKind::food}, {"fast_food", SpotKind::food}, {"bar", SpotKind::food}, {"pub", SpotKind::food},
        {"ice_cream", SpotKind::food}, {"food_court", SpotKind::food}, {"biergarten", SpotKind::food}, {"bench", SpotKind::bench}, {"waste_basket", SpotKind::bin}, {"recycling", SpotKind::bin},
        {"drinking_water", SpotKind::drinking_fountain}, {"bicycle_parking", SpotKind::bicycle_stand}, {"post_box", SpotKind::letterbox}, {"fuel", SpotKind::fuel}, {"bank", SpotKind::bank},
        {"school", SpotKind::school}, {"kindergarten", SpotKind::school}, {"college", SpotKind::school}, {"university", SpotKind::school}, {"hospital", SpotKind::hospital},
        {"police", SpotKind::police}, {"fire_station", SpotKind::fire_station}, {"library", SpotKind::library}, {"place_of_worship", SpotKind::place_of_worship}, {"toilets", SpotKind::toilets},
        {"fountain", SpotKind::fountain}, {"cinema", SpotKind::shop}, {"theatre", SpotKind::shop}, {"pharmacy", SpotKind::shop}, {"post_office", SpotKind::shop}};
    constexpr std::pair<string_view, SpotKind> kMade[]{{"lighthouse", SpotKind::lighthouse}, {"windmill", SpotKind::windmill}, {"windpump", SpotKind::windmill}, {"tower", SpotKind::tower},
        {"mast", SpotKind::tower}, {"communications_tower", SpotKind::tower}, {"water_tower", SpotKind::tower}, {"chimney", SpotKind::tower}};
    Spot spot;
    const auto found = [&](std::optional<SpotKind> kind, string_view detail) {
        if (kind) {
            spot.kind = *kind;
            spot.detail = text(detail);
        }
        return kind.has_value();
    };
    if (yes(tags["indoor"]) && tags["name"].empty()) {
        return std::nullopt;
    }
    if (tags.is("natural", "tree")) {
        spot.kind = SpotKind::tree;
        spot.detail = text(first_of(tags, {"species:en", "species", "taxon", "genus", "leaf_type"}));
        spot.size = static_cast<float>(metres_in(tags["height"]));
        return spot;
    }
    const auto art = tags["artwork_type"], memorial = tags["memorial"];
    if (tags.is("tourism", "artwork")) {
        spot.kind = one_of(art, {"statue", "bust"}) ? SpotKind::statue : art == "fountain" ? SpotKind::fountain : SpotKind::artwork;
        spot.detail = text(art);
    } else if (one_of(tags["historic"], {"memorial", "monument"})) {
        spot.kind = one_of(memorial, {"statue", "bust"}) ? SpotKind::statue : SpotKind::memorial;
        spot.detail = text(memorial.empty() ? tags["historic"] : memorial);
        if (one_of(memorial, {"plaque", "stolperstein", "ghost_bike", "bench"})) {
            return std::nullopt;  // small ones that mostly remember private people
        }
    } else if (tags.is("man_made", "statue") || tags.is("memorial", "statue")) {
        spot.kind = SpotKind::statue;
    } else if (found(look_up(kRailway, tags["railway"]), tags["network"]) || found(look_up(kHighway, tags["highway"].substr(0, tags["highway"].find(';'))), first_of(tags, {"crossing", "direction"})) ||
               found(look_up(kAmenity, tags["amenity"]), first_of(tags, {"cuisine", "religion", "amenity"})) || found(look_up(kMade, tags["man_made"]), first_of(tags, {"tower:type", "man_made"}))) {
    } else if (tags.is("power", "generator") && tags.is("generator:source", "wind")) {
        spot.kind = SpotKind::windmill, spot.detail = "wind_turbine";
    } else if (tags.is("barrier", "bollard")) {
        spot.kind = SpotKind::bollard;
    } else if (yes(tags["shop"]) && !tags.is("shop", "vacant")) {
        spot.kind = SpotKind::shop, spot.detail = text(tags["shop"]);
    } else if (tags.is("natural", "peak")) {
        spot.kind = SpotKind::peak, spot.detail = text(tags["ele"]);
    } else if (one_of(tags["place"], {"city", "town", "suburb", "village", "hamlet", "locality", "neighbourhood", "island", "islet"}) && tags.has("name")) {
        spot.kind = SpotKind::place_name, spot.detail = text(tags["place"]);
    } else if (tags.has("name")) {
        // Known places without a kind of their own. In a house: a shop, whose detail says what it is. Out in the country: the
        // name of a place. Practices, offices and farms are left out, for many bear the name of a private person.
        constexpr string_view kInHouse[]{"hotel", "motel", "hostel", "museum", "gallery", "aquarium", "attraction", "sports_centre", "fitness_centre", "bowling_alley", "stadium", "ice_rink", "community_centre",
            "clinic", "townhall", "courthouse", "childcare", "veterinary", "car_wash", "events_venue", "arts_centre", "nightclub", "conference_centre", "winery", "brewery", "distillery"};
        constexpr string_view kOutside[]{"camp_site", "caravan_site", "viewpoint", "picnic_site", "wilderness_hut", "zoo", "theme_park", "cape", "bay", "saddle", "cave_entrance", "waterfall", "beach", "ruins", "mine", "wreck",
            "rest_area", "aerodrome", "marina", "marketplace", "showground", "nature_reserve"};
        for (const string_view value : {tags["tourism"], tags["leisure"], tags["amenity"], tags["craft"], tags["natural"], tags["waterway"], tags["historic"], tags["highway"], tags["aeroway"]}) {
            if (std::ranges::contains(kInHouse, value)) {
                spot.kind = SpotKind::shop, spot.detail = text(value);
                break;
            }
            if (std::ranges::contains(kOutside, value)) {
                spot.kind = SpotKind::place_name, spot.detail = text(value);
                break;
            }
        }
        if (spot.detail.empty()) {
            return std::nullopt;
        }
    } else {
        return std::nullopt;
    }
    if (one_of(tags["tourism"], {"hotel", "motel", "hostel", "museum", "gallery", "attraction", "aquarium"}) && spot.kind == SpotKind::shop) {
        spot.detail = text(tags["tourism"]);
    }
    spot.name = text(tags["name"]);
    spot.size = static_cast<float>(metres_in(tags["height"]));
    return spot;
}

std::string growth_of(const Tags& tags, AreaKind kind) {
    const auto word = [](string_view value) {
        std::string small = text(value.substr(0, value.find(';')));
        std::ranges::transform(small, small.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
        return small == "yes" || small == "no" || small == "unknown" ? std::string{} : small;
    };
    if (kind == AreaKind::farmland) {
        return word(tags["crop"]);
    }
    if (kind == AreaKind::wetland) {
        return word(tags["wetland"]);
    }
    if (kind != AreaKind::forest) {
        return {};
    }
    const auto name = tags["name"];
    const auto named = [&](string_view genus) { return std::ranges::any_of(std::array{tags["genus"], tags["species"], tags["taxon"]}, [&](string_view v) { return v.starts_with(genus); }); };
    if (tags.is("leaf_type", "needleleaved") || named("Pinus")) {
        return "pine";
    }
    // Many plantations are blue gum; where the map says so, or only that the trees have broad leaves, they are no pines.
    const bool planted = tags.has("planted") || tags.has("plantation") || name.contains("Plantation");
    if (tags.is("leaf_type", "broadleaved") || named("Eucalyptus")) {
        return planted ? "eucalypt" : "";
    }
    const auto pine = name.find("Pine");  // but not Pineapple
    return name.contains("Plantation") || (pine != name.npos && !name.substr(pine).starts_with("Pinea")) ? "pine" : "";
}

std::optional<Spot> nameless_from(const Tags& tags) {
    if (tags.has("name")) {
        return std::nullopt;
    }
    for (const string_view value : {tags["tourism"], tags["natural"], tags["waterway"]}) {
        if (one_of(value, {"viewpoint", "picnic_site", "camp_site", "waterfall", "cave_entrance"})) {
            Spot spot;
            spot.kind = SpotKind::place_name, spot.detail = text(value), spot.size = static_cast<float>(metres_in(tags["height"]));
            return spot;
        }
    }
    return std::nullopt;
}

}  // namespace real
