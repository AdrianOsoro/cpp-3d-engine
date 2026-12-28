// The City of Melbourne's open data (CC BY): buildings with heights, trees, works of art and street furniture. Where both know
// a thing the city's word counts and the map's is dropped, so that nothing stands twice.
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <stdexcept>
#include <unordered_map>

#include "real/import.hpp"

namespace real {
namespace {

// Just enough JSON for one feature of a GeoJSON file.
struct Json {
    enum class Sort { none, number, text, list, object } sort = Sort::none;
    double number = 0;
    std::string text;
    std::vector<Json> list;
    std::vector<std::pair<std::string, Json>> object;

    const Json& operator[](std::string_view key) const {
        static const Json nothing;
        const auto found = std::ranges::find(object, key, &std::pair<std::string, Json>::first);
        return found == object.end() ? nothing : found->second;
    }
    double value(double otherwise = 0) const {
        if (sort == Sort::text) {
            double parsed = otherwise;
            std::from_chars(text.data(), text.data() + text.size(), parsed);
            return parsed;
        }
        return sort == Sort::number ? number : otherwise;
    }
};

class JsonReader {
public:
    explicit JsonReader(std::string_view text) : text_(text) {}
    Json read() {
        if (++depth_ > 40) {
            fail();
        }
        Json out;
        switch (const char c = next(); c) {
            case '{':
                out.sort = Json::Sort::object;
                for (char d = peek(); d != '}'; d = peek()) {
                    if (d == ',') {
                        ++at_;
                        peek();
                    }
                    next();
                    std::string key = quoted();
                    if (next() != ':') {
                        fail();
                    }
                    out.object.emplace_back(std::move(key), read());
                }
                ++at_;
                break;
            case '[':
                out.sort = Json::Sort::list;
                for (char d = peek(); d != ']'; d = peek()) {
                    if (d == ',') {
                        ++at_;
                    }
                    out.list.push_back(read());
                }
                ++at_;
                break;
            case '"':
                out.sort = Json::Sort::text;
                out.text = quoted();
                break;
            case 't': at_ += 3; out.sort = Json::Sort::number; out.number = 1; break;
            case 'f': at_ += 4; out.sort = Json::Sort::number; break;
            case 'n': at_ += 3; break;
            default: {
                --at_;
                out.sort = Json::Sort::number;
                const auto [end, error] = std::from_chars(text_.data() + at_, text_.data() + text_.size(), out.number);
                if (error != std::errc{}) {
                    fail();
                }
                at_ = static_cast<std::size_t>(end - text_.data());
            }
        }
        --depth_;
        return out;
    }

private:
    [[noreturn]] static void fail() { throw std::runtime_error("damaged JSON"); }
    char peek() {
        while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_]))) {
            ++at_;
        }
        if (at_ >= text_.size()) {
            fail();
        }
        return text_[at_];
    }
    char next() {
        const char c = peek();
        ++at_;
        return c;
    }
    std::string quoted() {  // after the opening mark
        std::string out;
        while (true) {
            if (at_ >= text_.size()) {
                fail();
            }
            const char c = text_[at_++];
            if (c == '"') {
                return out;
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (at_ >= text_.size()) {
                fail();
            }
            switch (const char e = text_[at_++]; e) {
                case 'n': case 't': case 'r': out += ' '; break;
                case 'b': case 'f': break;
                case 'u': {
                    unsigned code = 0;
                    if (at_ + 4 > text_.size() || std::from_chars(text_.data() + at_, text_.data() + at_ + 4, code, 16).ec != std::errc{}) {
                        fail();
                    }
                    at_ += 4;
                    if (code < 0x80) {
                        out += static_cast<char>(code);
                    } else if (code < 0x800) {
                        out += static_cast<char>(0xc0 | code >> 6);
                        out += static_cast<char>(0x80 | (code & 0x3f));
                    } else {
                        out += static_cast<char>(0xe0 | code >> 12);
                        out += static_cast<char>(0x80 | (code >> 6 & 0x3f));
                        out += static_cast<char>(0x80 | (code & 0x3f));
                    }
                    break;
                }
                default: out += e;
            }
        }
    }
    std::string_view text_;
    std::size_t at_ = 0;
    int depth_ = 0;
};

// Reads the features one by one, so that a large file does not have to stand in memory as a tree.
void each_feature(const std::filesystem::path& path, const std::function<void(const Json&)>& use) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot open " + path.string());
    }
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    std::size_t at = text.find('[', text.find("\"features\""));
    int depth = 0;
    std::size_t start = 0;
    bool quoted = false;
    try {
        if (at == std::string::npos) {
            throw std::runtime_error("no features");
        }
        for (++at; at < text.size(); ++at) {
            const char c = text[at];
            if (quoted) {
                at += c == '\\';
                quoted = c != '"';
            } else if (c == '"') {
                quoted = true;
            } else if (c == '{') {
                start = depth++ == 0 ? at : start;
            } else if (c == '}') {
                if (--depth == 0) {
                    use(JsonReader(std::string_view(text).substr(start, at + 1 - start)).read());
                }
            } else if (c == ']' && depth == 0) {
                return;
            }
        }
        throw std::runtime_error("the file ends too early");
    } catch (const std::runtime_error& problem) {
        throw std::runtime_error(path.string() + ": " + problem.what());
    }
}

Metres to_place(const Json& pair) {
    const Metres p = Projection::to_blocks({pair.list.at(1).value(), pair.list.at(0).value()});
    return {std::round(p.x * 100) / 100, std::round(p.z * 100) / 100};
}
Line to_line(const Json& list) {
    Line line;
    for (const Json& pair : list.list) {
        line.push_back(to_place(pair));
    }
    return line;
}
Outline to_outline(const Json& polygon) {
    Outline outline;
    for (const Json& list : polygon.list) {
        Line ring = to_line(list);
        if (ring.size() > 1 && distance(ring.front(), ring.back()) < 0.02) {
            ring.pop_back();
        }
        if (ring.size() < 3) {
            continue;
        }
        (&list == &polygon.list.front() ? outline.outer : outline.holes.emplace_back()) = std::move(ring);
    }
    return outline;
}

std::string lower(std::string_view s) {
    std::string out(s);
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}
bool has(std::string_view text, std::string_view word) { return text.find(word) != std::string_view::npos; }

// ---- buildings ----

struct Structure {
    std::vector<std::uint32_t> rows;  // in `rows` below
    float top = 0;
    std::size_t widest = 0;           // the row with the largest outline
    std::map<std::uint32_t, int> over;  // buildings of the map standing on it, and how much of them
    bool dropped = false;
};

RoofKind roof_of(std::string_view word) {
    return word == "Flat" ? RoofKind::flat : word == "Hip" ? RoofKind::hipped : word == "Gable" ? RoofKind::gabled : word == "Pyramid" ? RoofKind::pyramidal
        : word == "Shed" ? RoofKind::skillion : RoofKind::unknown;
}

void add_buildings(MapData& map, const std::filesystem::path& file) {
    constexpr int kSamples = 60;
    std::vector<Building> rows;
    std::map<std::array<int, 2>, std::vector<std::uint32_t>> by_place;  // rows by the metre in which their middle lies
    std::map<std::string, Structure> structures;  // by the city's number: the order must not depend on anything else
    each_feature(file, [&](const Json& feature) {
        const Json& p = feature["properties"];
        const std::string& type = p["footprint_type"].text;
        if (type == "Bridge" || type == "Tunnel" || type == "Jetty" || type == "Ramp") {
            ++map.count["city: bridges, ramps and jetties left to the map"];
            return;
        }
        const double ground = p["structure_min_elevation"].value(), low = p["footprint_min_elevation"].value(ground), high = p["footprint_max_elevation"].value(low);
        const Json& shape = feature["geometry"];
        for (std::size_t piece = 0; piece < (shape["type"].text == "MultiPolygon" ? shape["coordinates"].list.size() : 1); ++piece) {
            Building b;
            b.outline = to_outline(shape["type"].text == "MultiPolygon" ? shape["coordinates"].list[piece] : shape["coordinates"]);
            b.id = kFromCity + static_cast<std::int64_t>(p["objectid"].value()) + static_cast<std::int64_t>(piece) * kNextPiece;
            b.from = static_cast<float>(std::max(0.0, low - ground)), b.height = static_cast<float>(high - ground);
            if (b.outline.outer.size() < 3 || b.height - b.from < 0.3f) {
                ++map.count["city: building parts without height left out"];
                continue;
            }
            b.height_measured = true;
            b.roof = roof_of(p["roof_type"].text);
            b.sort = type == "Tram Stop" ? "tram_stop" : type == "Train Platform" ? "platform" : type.ends_with("Toilet") ? "toilets" : "yes";
            if (type == "Structure" && b.from < 0.1f) {
                const Metres centre = centre_of(b.outline.outer);
                map.feet.push_back({to_cell(Projection::to_degrees(centre)), static_cast<float>(ground)});
            }
            // Some rows come twice, a few with slightly different heights: one body on one outline is built once.
            const Metres middle = centre_of(b.outline.outer);
            const double area = area_of(b.outline);
            auto& twins = by_place[{static_cast<int>(std::floor(middle.x)), static_cast<int>(std::floor(middle.z))}];
            const auto twin = std::ranges::find_if(twins, [&](std::uint32_t i) {
                return distance(centre_of(rows[i].outline.outer), middle) < 0.3 && std::abs(area_of(rows[i].outline) - area) < 0.01 * area &&
                       std::min(rows[i].height, b.height) - std::max(rows[i].from, b.from) > 0.5f;
            });
            if (twin != twins.end()) {
                rows[*twin].from = std::min(rows[*twin].from, b.from), rows[*twin].height = std::max(rows[*twin].height, b.height);
                ++map.count["city: building parts listed twice"];
                continue;
            }
            twins.push_back(static_cast<std::uint32_t>(rows.size()));
            Structure& s = structures[p["structure_id"].text];
            s.top = std::max(s.top, b.height);
            s.rows.push_back(static_cast<std::uint32_t>(rows.size()));
            rows.push_back(std::move(b));
        }
    });
    std::vector<Structure*> of_row(rows.size());
    Finder finder;
    for (auto& [number, s] : structures) {
        double most = 0;
        for (const std::uint32_t row : s.rows) {
            of_row[row] = &s;
            finder.add(box_of(rows[row].outline.outer), row);
            rows[row].part = s.rows.size() > 1;
            if (const double area = area_of(rows[row].outline); area > most) {
                most = area, s.widest = row;
            }
        }
    }
    finder.finish();

    std::vector<bool> drop(map.buildings.size());
    for (std::uint32_t i = 0; i < map.buildings.size(); ++i) {
        Building& b = map.buildings[i];
        const auto near = finder.near(box_of(b.outline.outer));
        if (near.empty()) {
            continue;
        }
        const auto places = samples(b.outline, kSamples);
        std::map<Structure*, int, decltype([](const Structure* a, const Structure* c) { return a->rows[0] < c->rows[0]; })> hits;
        int covered = 0;
        for (const Metres p : places) {
            std::set<Structure*> here;
            for (const std::uint32_t row : near) {
                if (!here.contains(of_row[row]) && inside(rows[row].outline, p)) {
                    here.insert(of_row[row]);
                }
            }
            covered += !here.empty();
            for (Structure* s : here) {
                ++hits[s];
            }
        }
        const auto share = [&](int n) { return static_cast<double>(n) / static_cast<double>(places.size()); };
        if (share(covered) < 0.4) {
            continue;
        }
        float top = 0;
        for (const auto& [s, n] : hits) {
            top = share(n) > 0.1 ? std::max(top, s->top) : top;
        }
        // The city measured in 2018 to 2023. A tower far higher than anything measured there has been built since.
        if (!b.part && b.storeys > 0 && static_cast<float>(b.storeys) * 3 > 1.5f * top + 15) {
            ++map.count["buildings newer than the city's survey"];
            for (const auto& [s, n] : hits) {
                const auto on_it = samples(rows[s->widest].outline, kSamples);
                const auto within = std::ranges::count_if(on_it, [&](Metres p) { return inside(b.outline, p); });
                s->dropped = s->dropped || within * 2 > static_cast<long>(on_it.size());
            }
            continue;
        }
        drop[i] = true;
        ++map.count["buildings of the map replaced by the city's"];
        for (const auto& [s, n] : hits) {
            s->over[i] = static_cast<int>(share(n) * std::min(area_of(b.outline), 1e6));
        }
    }
    Finder kept;
    for (std::uint32_t i = 0; i < map.buildings.size(); ++i) {
        if (!drop[i]) {
            kept.add(box_of(map.buildings[i].outline.outer), i);
        }
    }
    kept.finish();
    std::vector<Building> added;
    for (auto& [number, s] : structures) {
        const Building& widest = rows[s.widest];
        if (!s.dropped && s.over.empty()) {  // does it stand inside a building that stays?
            const auto places = samples(widest.outline, kSamples);
            const auto near = kept.near(box_of(widest.outline.outer));
            const auto within = std::ranges::count_if(places, [&](Metres p) { return std::ranges::any_of(near, [&](std::uint32_t i) { return inside(map.buildings[i].outline, p); }); });
            s.dropped = within * 10 > static_cast<long>(places.size()) * 6;
        }
        if (s.dropped) {
            ++map.count["city: structures that the map shows replaced"];
            continue;
        }
        const Building* like = nullptr;
        int most = 0;
        for (const auto& [i, share] : s.over) {
            // A named building tells more than the shed beside it.
            if (const int worth = share * (map.buildings[i].name.empty() ? 1 : 2); worth > most) {
                most = worth, like = &map.buildings[i];
            }
        }
        for (const std::uint32_t row : s.rows) {
            Building b = std::move(rows[row]);
            if (like) {
                b.sort = b.sort == "yes" ? like->sort : b.sort;
                b.name = like->name, b.house_number = like->house_number, b.street = like->street;
                b.material = like->material, b.colour = like->colour, b.roof_colour = like->roof_colour;
                b.storeys = s.rows.size() == 1 ? like->storeys : std::uint16_t{0};
                if (b.sort == "roof" && s.rows.size() == 1) {  // the city measured its top as if walls stood under it
                    b.from = std::max(0.0f, b.height - 0.6f);
                }
            }
            added.push_back(std::move(b));
        }
    }
    map.count["city: building parts used"] = static_cast<long>(added.size());
    map.count["city: structures"] = static_cast<long>(structures.size());
    std::vector<Building> all;
    all.reserve(map.buildings.size() + added.size());
    for (std::size_t i = 0; i < map.buildings.size(); ++i) {
        if (!drop[i]) {
            all.push_back(std::move(map.buildings[i]));
        }
    }
    std::ranges::move(added, std::back_inserter(all));
    map.buildings = std::move(all);
}

// ---- trees, works of art, furniture ----

float tree_height(const Json& p) {
    if (const double thick = p["diameter_breast_height"].value(); thick > 0) {  // cm; a curve that fits street and park trees roughly
        return static_cast<float>(1.3 + 24 * (1 - std::exp(-0.018 * std::min(thick, 250.0))));
    }
    const std::string& age = p["age_description"].text;
    return age == "Mature" ? 9 : age == "Semi-mature" ? 6 : 3;
}

std::vector<std::string> words_of(std::string_view name) {
    std::vector<std::string> words(1);
    for (const char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            words.back() += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!words.back().empty() && c != '\'') {
            words.emplace_back();
        }
    }
    std::erase_if(words, [](const std::string& w) { return w.size() < 2 || w == "the" || w == "of" || w == "and" || w == "memorial" || w == "statue" || w == "fountain" || w == "drinking" || w == "to" || w == "sir"; });
    std::ranges::sort(words);
    words.erase(std::unique(words.begin(), words.end()), words.end());
    return words;
}
// "John Batman" and "Statue of John Batman" are one; "Statue" alone says nothing.
bool same_name(std::string_view a, std::string_view b) {
    const auto one = words_of(a), two = words_of(b);
    if (one.empty() || two.empty()) {
        return false;
    }
    std::vector<std::string> both;
    std::ranges::set_intersection(one, two, std::back_inserter(both));
    return both.size() * 5 >= std::min(one.size(), two.size()) * 4 && (both.size() > 1 || both[0].size() > 4);
}

bool is_art(SpotKind kind) { return kind == SpotKind::statue || kind == SpotKind::fountain || kind == SpotKind::memorial || kind == SpotKind::artwork; }

SpotKind art_kind(std::string_view words, SpotKind otherwise) {
    const auto w = lower(words);
    if (has(w, "drinking")) {
        return SpotKind::drinking_fountain;
    }
    if (has(w, "statue") || has(w, "bust")) {
        return SpotKind::statue;
    }
    if (has(w, "fountain") || has(w, "waterfall")) {
        return SpotKind::fountain;
    }
    if (has(w, "memorial") || has(w, "monument") || has(w, "cenotaph") || has(w, "cairn")) {
        return SpotKind::memorial;
    }
    return otherwise;
}

void add_art(MapData& map, const std::filesystem::path& folder) {
    std::vector<Spot> art;
    // The files list many works twice, under names and at places that differ a little.
    const auto add = [&](Spot spot) {
        for (Spot& old : art) {
            const double apart = distance(old.at, spot.at);
            if (apart < 2.5 || (apart < 80 && same_name(old.name, spot.name))) {
                if (old.kind == SpotKind::artwork || (old.kind == SpotKind::memorial && spot.kind == SpotKind::statue)) {
                    old.kind = spot.kind;
                }
                old.name = old.name.empty() ? spot.name : old.name;
                ++map.count["works of art listed twice"];
                return;
            }
        }
        art.push_back(std::move(spot));
    };
    each_feature(folder / "outdoor-artworks.geojson", [&](const Json& f) {
        const Json& p = f["properties"];
        if (f["geometry"]["coordinates"].list.size() == 2) {
            add({kFromCity + static_cast<std::int64_t>(p["asset_id"].value()), art_kind(p["object_type"].text, SpotKind::artwork), to_place(f["geometry"]["coordinates"]), plain_text(p["title"].text), lower(p["object_type"].text), 0});
        }
    });
    std::int64_t number = kFromCity + (1LL << 40);
    each_feature(folder / "public-artworks-fountains-and-monuments.geojson", [&](const Json& f) {
        const Json& p = f["properties"];
        const std::string& sort = p["asset_type"].text;
        const auto otherwise = sort == "Monument" ? SpotKind::memorial : sort == "Fountain" ? SpotKind::fountain : SpotKind::artwork;
        ++number;
        if (f["geometry"]["coordinates"].list.size() == 2) {
            const std::string words = lower(p["structure"].text);
            add({number, otherwise == SpotKind::fountain ? otherwise : has(words, "statue") || has(words, "bust") ? SpotKind::statue : otherwise, to_place(f["geometry"]["coordinates"]), plain_text(p["name"].text), lower(sort), 0});
        }
    });
    each_feature(folder / "public-memorials-and-sculptures.geojson", [&](const Json& f) {
        const Json& p = f["properties"];
        const std::string& words = p["description"].text;
        ++number;
        if (f["geometry"]["coordinates"].list.size() == 2 && !has(words, "Window")) {
            const auto dash = words.rfind(" - ");
            const std::string last = dash == std::string::npos ? words : words.substr(dash + 3);
            add({number, art_kind(last, SpotKind::artwork), to_place(f["geometry"]["coordinates"]), plain_text(p["title"].text), lower(last), 0});
        }
    });
    map.count["city: works of art, fountains and memorials"] = static_cast<long>(art.size());
    map.count["works of art of the map that the city lists"] = static_cast<long>(std::erase_if(map.spots, [&](const Spot& s) {
        return (is_art(s.kind) || s.kind == SpotKind::drinking_fountain) && std::ranges::any_of(art, [&](const Spot& a) {
            const double apart = distance(a.at, s.at);
            return apart < 4 || (apart < 80 && same_name(a.name, s.name));
        });
    }));
    std::ranges::move(art, std::back_inserter(map.spots));
}

// Adds the city's small things and drops the map's of the same kind that stand this close to one of them.
void add_over(MapData& map, std::vector<Spot> added, double close, const std::string& what) {
    Finder finder;
    for (std::uint32_t i = 0; i < added.size(); ++i) {
        finder.add(Box{added[i].at.x, added[i].at.z, added[i].at.x, added[i].at.z}, i);
    }
    finder.finish();
    map.count[what + " of the map that the city lists"] = static_cast<long>(std::erase_if(map.spots, [&](const Spot& s) {
        return std::ranges::any_of(finder.near(s.at, close), [&](std::uint32_t i) { return added[i].kind == s.kind && distance(added[i].at, s.at) < close; });
    }));
    map.count["city: " + what] = static_cast<long>(added.size());
    std::ranges::move(added, std::back_inserter(map.spots));
}

void add_trees(MapData& map, const std::filesystem::path& file) {
    std::vector<Spot> trees;
    each_feature(file, [&](const Json& f) {
        const Json &p = f["properties"], &at = p["geolocation"];
        if (at.sort == Json::Sort::object) {
            const Metres m = Projection::to_blocks({at["lat"].value(), at["lon"].value()});
            trees.push_back({kFromCity + (2LL << 40) + static_cast<std::int64_t>(p["com_id"].value()), SpotKind::tree, {std::round(m.x * 100) / 100, std::round(m.z * 100) / 100}, {},
                             plain_text(p["scientific_name"].text), std::round(tree_height(p) * 10) / 10});
        }
    });
    add_over(map, std::move(trees), 3.5, "trees");
}

void add_furniture(MapData& map, const std::filesystem::path& file) {
    std::vector<Spot> things;
    each_feature(file, [&](const Json& f) {
        const Json& p = f["properties"];
        const std::string& type = p["type"].text;
        SpotKind kind;
        if (type == "Seat" || type == "Picnic Setting") {
            kind = SpotKind::bench;
        } else if (type == "Litter Bin") {
            kind = SpotKind::bin;
        } else if (type == "Bollard") {
            kind = SpotKind::bollard;
        } else if (type == "Bicycle Rails" || type == "Hoop") {
            kind = SpotKind::bicycle_stand;
        } else if (type == "Drinking Fountain") {
            kind = SpotKind::drinking_fountain;
        } else {
            return;  // planter boxes, tree guards, barbecues: tile.hpp has no word for them
        }
        const Json& geometry = f["geometry"]["coordinates"];
        if (geometry.list.size() == 2) {
            things.push_back({kFromCity + (3LL << 40) + static_cast<std::int64_t>(p["assetid"].value()), kind, to_place(geometry), {}, type == "Picnic Setting" ? "picnic_table" : lower(p["colourscheme"].text), 0});
        }
    });
    add_over(map, std::move(things), 4, "street furniture");
}

// ---- names of lanes ----

// "CANTERBURY  PL" is Canterbury Place.
std::string full_name(std::string_view label) {
    static const std::map<std::string, std::string> kinds{{"st", "Street"}, {"rd", "Road"}, {"pl", "Place"}, {"la", "Lane"}, {"ln", "Lane"}, {"av", "Avenue"}, {"ave", "Avenue"}, {"pde", "Parade"},
        {"ct", "Court"}, {"cr", "Crescent"}, {"cres", "Crescent"}, {"tce", "Terrace"}, {"dr", "Drive"}, {"al", "Alley"}, {"ally", "Alley"}, {"arc", "Arcade"}, {"bvd", "Boulevard"}, {"blvd", "Boulevard"},
        {"sq", "Square"}, {"wy", "Way"}, {"wlk", "Walk"}, {"hwy", "Highway"}, {"gr", "Grove"}, {"cl", "Close"}, {"prom", "Promenade"}, {"esp", "Esplanade"}, {"mws", "Mews"}, {"qy", "Quay"}, {"gdns", "Gardens"}};
    std::vector<std::string> words(1);
    for (const char c : lower(label)) {
        if (c == ' ') {
            words.emplace_back();
        } else {
            words.back() += c;
        }
    }
    std::erase(words, "");
    std::string name;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const auto kind = kinds.find(words[i]);
        const std::string word = i > 0 && kind != kinds.end() ? kind->second : words[i];
        name += name.empty() ? "" : " ";
        name += static_cast<char>(std::toupper(static_cast<unsigned char>(word[0])));
        name += word.substr(1);
    }
    return name;
}

void add_names(MapData& map, const std::filesystem::path& file) {
    std::vector<std::pair<std::string, Line>> labels;
    Finder finder;
    each_feature(file, [&](const Json& f) {
        const std::string& sort = f["properties"]["mccid_str"].text;
        Line line = to_line(f["geometry"]["coordinates"]);
        if (line.size() > 1 && sort != "Railway_Label" && sort != "Tramway_Label" && !f["properties"]["name"].text.empty()) {
            finder.add(box_of(line), static_cast<std::uint32_t>(labels.size()));
            labels.emplace_back(full_name(f["properties"]["name"].text), std::move(line));
        }
    });
    finder.finish();
    for (Way& way : map.ways) {
        if (!way.name.empty() || way.points.size() < 2 || way.tunnel || way.bridge || (way.kind != WayKind::laneway && way.kind != WayKind::service && way.kind != WayKind::pedestrian && way.kind != WayKind::residential)) {
            continue;
        }
        const Metres middle = along(way.points, length_of(way.points) / 2);
        for (const std::uint32_t i : finder.near(middle, 5)) {
            const auto& [name, line] = labels[i];
            // The label must run along the way, not across its end.
            const double long_way = std::min(length_of(line), length_of(way.points));
            const Metres a = along(way.points, (length_of(way.points) - long_way * 0.6) / 2), b = along(way.points, (length_of(way.points) + long_way * 0.6) / 2);
            if (long_way > 8 && distance_to_line(middle, line) < 4 && distance_to_line(a, line) < 6 && distance_to_line(b, line) < 6) {
                way.name = name;
                ++map.count["lanes named by the city"];
                break;
            }
        }
    }
}

}  // namespace

void add_city(MapData& map, const std::filesystem::path& folder) {
    add_buildings(map, folder / "2023-building-footprints.geojson");
    add_trees(map, folder / "trees-with-species-and-dimensions-urban-forest.geojson");
    add_furniture(map, folder / "street-furniture-including-bollards-bicycle-rails-bins-drinking-fountains-horse-.geojson");
    add_art(map, folder);
    add_names(map, folder / "street-names.geojson");
}

}  // namespace real
