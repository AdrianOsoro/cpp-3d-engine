#include "real/survey.hpp"

#include <array>
#include <limits>
#include <numbers>
#include <optional>
#include <queue>
#include <tuple>

namespace real {

namespace {

constexpr float kStep = 4;            // between samples of a way
constexpr float kClearance = 7;       // from one roadway to the next above it
constexpr float kGrade = 1 / 6.5f;    // of ramps; steep, so that a ramp ends within the tile's margin
constexpr float kRampReach = kClearance / kGrade;
constexpr float kOverWater = 4;       // a bridge's roadway above the water
constexpr float kTunnelDepth = 7.6f; // room for a tram, a roof, and the surface of what lies above
constexpr float kDry = std::numeric_limits<float>::quiet_NaN();

bool on_foot(const Way& way) { return way.kind == WayKind::footway || way.kind == WayKind::cycleway || way.kind == WayKind::steps || way.kind == WayKind::pier; }

void blur(Field<float>& field, int radius) {
    const int side = field.side();
    std::vector<float> line(static_cast<std::size_t>(side));
    const auto pass = [&](std::size_t start, std::size_t step) {
        auto& cells = field.cells();
        for (int i = 0; i < side; ++i) {
            line[static_cast<std::size_t>(i)] = cells[start + static_cast<std::size_t>(i) * step];
        }
        // Summed afresh for each column: a running sum would round differently in the neighbouring region.
        for (int i = 0; i < side; ++i) {
            float sum = 0;
            for (int k = -radius; k <= radius; ++k) {
                sum += line[static_cast<std::size_t>(std::clamp(i + k, 0, side - 1))];
            }
            cells[start + static_cast<std::size_t>(i) * step] = sum / static_cast<float>(2 * radius + 1);
        }
    };
    for (int i = 0; i < side; ++i) {
        pass(static_cast<std::size_t>(i) * static_cast<std::size_t>(side), 1);
    }
    for (int i = 0; i < side; ++i) {
        pass(static_cast<std::size_t>(i), static_cast<std::size_t>(side));
    }
}

Field<float> lowest_within(const Field<float>& from, int x0, int z0, int radius) {
    Field<float> rows(x0, z0, kMargin, 0), out(x0, z0, kPad, 0);
    for (int z = rows.z0(); z < rows.z0() + rows.side(); ++z) {
        for (int x = x0 - kPad; x < x0 + region_size + kPad; ++x) {
            float low = 1e6f;
            for (int k = -radius; k <= radius; ++k) {
                low = std::min(low, from.near(x + k, z));
            }
            rows.at(x, z) = low;
        }
    }
    for (int z = out.z0(); z < out.z0() + out.side(); ++z) {
        for (int x = out.x0(); x < out.x0() + out.side(); ++x) {
            float low = 1e6f;
            for (int k = -radius; k <= radius; ++k) {
                low = std::min(low, rows.near(x, z + k));
            }
            out.at(x, z) = low;
        }
    }
    return out;
}

void look_at_areas(Survey& s) {
    const Tile& tile = *s.tile;
    s.area = Field<std::int16_t>(s.x0, s.z0, kPad, -1);
    s.built = Field<std::uint8_t>(s.x0, s.z0, kPad, 0);
    s.water = Field<float>(s.x0, s.z0, kPad, kDry);
    Field<float> lowest;
    for (std::size_t i = 0; i < tile.areas.size(); ++i) {
        const Area& area = tile.areas[i];
        const bool water = is_water(area.kind);
        if (water && lowest.empty()) {
            constexpr int kBanks = 14;
            lowest = lowest_within(s.land, s.x0, s.z0, kBanks);
        }
        const float level = area.kind == AreaKind::sea ? 0 : area.level;
        fill_outline(area.outline, s.x0, s.z0, kPad, [&](int x, int z) {
            if (!water) {
                // Lawns are drawn across rivers now and then; islands are holes in the water.
                if (std::isnan(s.water.at(x, z))) {
                    s.area.at(x, z) = static_cast<std::int16_t>(i);
                }
                return;
            }
            s.area.at(x, z) = static_cast<std::int16_t>(i);
            constexpr float kTidal = 2.5f;  // the radar saw the lower Yarra a little too high
            const float low = lowest.at(x, z);
            s.water.at(x, z) = std::round(!std::isnan(level) ? level : low < kTidal ? 0 : low);
        });
    }
    for (const Building& building : tile.buildings) {
        if (building.from < 1) {
            fill_outline(building.outline, s.x0, s.z0, kPad, [&](int x, int z) { s.built.at(x, z) = 1; });
        }
    }
}

void measure_shores(Survey& s) {
    Field<std::uint8_t> wet(s.x0, s.z0, kPad, 0);
    for (std::size_t i = 0; i < wet.cells().size(); ++i) {
        wet.cells()[i] = !std::isnan(s.water.cells()[i]);
    }
    s.to_water = distance_to(wet);
    for (auto& cell : wet.cells()) {
        cell = cell == 0;
    }
    s.from_shore = distance_to(wet);
}

// Its heights are given; everything else makes way for it.
bool has_rail_height(const Course& c) { return !c.way->rail_height.empty(); }

float land_at(const Survey& s, Metres at) { return s.land.near(column(at.x), column(at.z)); }
float water_at(const Survey& s, Metres at) {
    const int x = column(at.x), z = column(at.z);
    return s.water.has(x, z) ? s.water.at(x, z) : kDry;
}

void lay_courses(Survey& s) {
    std::map<std::int64_t, int> storeys_at;  // bits: on the ground, above, below
    const auto bit_of = [](const Course& c) { return c.storey == 0 ? 1 : c.storey > 0 ? 2 : 4; };
    for (const Way& way : s.tile->ways) {
        if (way.points.size() < 2 || way.kind == WayKind::disused_rail) {
            continue;
        }
        Course c;
        c.way = &way;
        c.storey = storey_of(way);
        c.half = c.half_start = c.half_end = std::max(way.width, 1.5f) / 2;
        const auto ground = [&](std::size_t i) { return i < way.ground.size() ? way.ground[i] : land_at(s, way.points[i]); };
        float along = 0;
        for (std::size_t i = 0; i < way.points.size(); ++i) {
            const Metres at = way.points[i];
            if (i > 0) {
                const Metres from = way.points[i - 1];
                const float length = static_cast<float>(distance(from, at));
                const int pieces = std::max(1, static_cast<int>(std::ceil(length / kStep)));
                for (int k = 1; k < pieces; ++k) {
                    const float t = static_cast<float>(k) / static_cast<float>(pieces);
                    const Metres here{std::lerp(from.x, at.x, static_cast<double>(t)), std::lerp(from.z, at.z, static_cast<double>(t))};
                    c.samples.push_back({here, along + length * t, 0, land_at(s, here), 0});
                }
                along += length;
            }
            c.samples.push_back({at, along, i < way.nodes.size() ? way.nodes[i] : 0, land_at(s, at), 0});
        }
        if (along < 0.5f) {
            continue;
        }
        if (c.storey != 0) {
            // A deck is a straight line from bank to bank, whatever the land does below.
            float ends[]{ground(0), ground(way.points.size() - 1)};
            for (const int end : {0, 1}) {
                if (const float water = water_at(s, end == 0 ? way.points.front() : way.points.back()); !std::isnan(water)) {
                    ends[end] = c.storey > 0 ? std::max(ends[end], water + kOverWater) : water;
                }
            }
            for (Sample& sample : c.samples) {
                sample.base = std::lerp(ends[0], ends[1], sample.s / along);
                if (way.kind == WayKind::pier) {
                    const float water = water_at(s, sample.at);
                    sample.base = std::isnan(water) ? land_at(s, sample.at) : water + 1.5f;
                }
            }
        }
        if (has_rail_height(c)) {
            float from = 0;
            std::size_t next = 0;
            for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
                const float length = static_cast<float>(distance(way.points[i], way.points[i + 1]));
                for (; next < c.samples.size() && (c.samples[next].s <= from + length || i + 2 == way.points.size()); ++next) {
                    c.samples[next].base = std::lerp(way.rail_height[i], way.rail_height[i + 1], length > 0 ? std::min(1.f, (c.samples[next].s - from) / length) : 0.f);
                }
                from += length;
            }
        }
        for (const Sample& sample : c.samples) {
            if (sample.node != 0) {
                storeys_at[sample.node] |= bit_of(c);
            }
        }
        s.courses.push_back(std::move(c));
    }
    for (Course& c : s.courses) {
        const auto leaves = [&](const Sample& end) { return end.node != 0 && (storeys_at[end.node] & ~bit_of(c)) != 0; };
        c.flat_start = leaves(c.samples.front());
        c.flat_end = leaves(c.samples.back());
    }
}

struct Place {
    int course, sample;
};
using Meetings = std::map<std::int64_t, std::vector<Place>>;

Meetings find_meetings(const Survey& s) {
    Meetings all;
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        for (std::size_t i = 0; i < s.courses[c].samples.size(); ++i) {
            if (const auto node = s.courses[c].samples[i].node; node != 0) {
                all[node].push_back({static_cast<int>(c), static_cast<int>(i)});
            }
        }
    }
    std::erase_if(all, [](const auto& entry) { return entry.second.size() < 2; });
    return all;
}

// Amounts for every sample of every way, which spread along the network and shrink with the distance.
class Spread {
public:
    explicit Spread(const Survey& s, bool ground_only = false, bool fixed_rails = true) : s_(s), ground_only_(ground_only), fixed_rails_(fixed_rails) {
        for (const Course& c : s.courses) {
            best_.emplace_back(c.samples.size(), 0.f);
        }
    }
    void offer(std::size_t c, std::size_t i, float amount) {
        if (amount > best_[c][i] + 1e-4f && !(ground_only_ && s_.courses[c].storey != 0) && !(fixed_rails_ && has_rail_height(s_.courses[c]))) {
            best_[c][i] = amount;
            open_.push({amount, c, i});
        }
    }
    // Carriageways that overlap, as where one leaves another for an underpass, go up and down together until they are apart.
    void run(const Meetings& meetings, float grade, const std::map<std::pair<std::size_t, std::size_t>, std::vector<std::pair<Place, float>>>& beside = {}) {
        while (!open_.empty()) {
            const auto [amount, c, i] = open_.top();
            open_.pop();
            if (amount < best_[c][i]) {
                continue;
            }
            const Course& course = s_.courses[c];
            constexpr float kStairs = 0.5f;
            const float lost = course.way->kind == WayKind::steps ? std::max(grade, kStairs) : grade;
            if (i > 0) {
                offer(c, i - 1, amount - (course.samples[i].s - course.samples[i - 1].s) * lost);
            }
            if (i + 1 < course.samples.size()) {
                offer(c, i + 1, amount - (course.samples[i + 1].s - course.samples[i].s) * lost);
            }
            if (const auto found = beside.find({c, i}); found != beside.end()) {
                for (const auto& [p, along] : found->second) {
                    offer(static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample), amount - along * grade);
                }
            }
            if (const auto found = meetings.find(course.samples[i].node); found != meetings.end()) {
                for (const Place& p : found->second) {
                    offer(static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample), amount);
                }
            }
        }
    }
    float at(std::size_t c, std::size_t i) const { return best_[c][i]; }

private:
    struct Step {
        float amount;
        std::size_t course, sample;
        bool operator<(const Step& other) const { return std::tie(amount, course, sample) < std::tie(other.amount, other.course, other.sample); }
    };
    const Survey& s_;
    bool ground_only_, fixed_rails_;
    std::vector<std::vector<float>> best_;
    std::priority_queue<Step> open_;
};

bool is_street(const Way& way) { return sort_of(way) == Sort::road && !is_motorway(way); }

// Which samples of other ways lie right beside each sample, at how great a distance along it. Carriageways, tracks and
// footpaths of one street are ways of their own in the map, but one surface in truth.
using Beside = std::map<std::pair<std::size_t, std::size_t>, std::vector<std::pair<Place, float>>>;
Beside find_beside(const Survey& s) {
    constexpr int kSquare = 16;
    constexpr double kGap = 4, kParallel = 0.85;
    std::map<std::pair<int, int>, std::vector<Place>> squares;
    std::vector<std::vector<Metres>> directions(s.courses.size());
    const auto within = [&](Metres at) { return at.x >= s.x0 - kMargin && at.z >= s.z0 - kMargin && at.x < s.x0 + region_size + kMargin && at.z < s.z0 + region_size + kMargin; };
    const auto joins = [](const Course& c) { return sort_of(*c.way) != Sort::train && c.way->kind != WayKind::pier && c.way->kind != WayKind::steps; };
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        for (std::size_t i = 0; i < s.courses[c].samples.size(); ++i) {
            const Sample& sample = s.courses[c].samples[i];
            directions[c].push_back(within(sample.at) ? s.courses[c].ahead(sample.s) : Metres{});
            if (within(sample.at) && joins(s.courses[c])) {
                squares[{column(sample.at.x / kSquare), column(sample.at.z / kSquare)}].push_back({static_cast<int>(c), static_cast<int>(i)});
            }
        }
    }
    Beside beside;
    for (const auto& [square, places] : squares) {
        for (const Place& place : places) {
            const auto c = static_cast<std::size_t>(place.course), i = static_cast<std::size_t>(place.sample);
            const Course& course = s.courses[c];
            const Metres here = course.samples[i].at, ahead = directions[c][i];
            std::map<int, std::pair<double, int>> nearest;  // on each other way
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto found = squares.find({square.first + dx, square.second + dz});
                    for (std::size_t k = 0; found != squares.end() && k < found->second.size(); ++k) {
                        const Place& p = found->second[k];
                        const auto o = static_cast<std::size_t>(p.course), n = static_cast<std::size_t>(p.sample);
                        const Course& other = s.courses[o];
                        const double d = distance(here, other.samples[n].at);
                        if (o == c || other.storey != course.storey || d >= course.half + other.half + kGap) {
                            continue;
                        }
                        const bool overlap = sort_of(*course.way) == Sort::road && sort_of(*other.way) == Sort::road && d < course.half + other.half + 1;
                        if (!overlap && std::abs(ahead.x * directions[o][n].x + ahead.z * directions[o][n].z) < kParallel) {
                            continue;
                        }
                        const auto [known, added] = nearest.try_emplace(p.course, d, p.sample);
                        if (!added && std::pair(d, p.sample) < known->second) {
                            known->second = {d, p.sample};
                        }
                    }
                }
            }
            for (const auto& [other, best] : nearest) {
                const Metres there = s.courses[static_cast<std::size_t>(other)].samples[static_cast<std::size_t>(best.second)].at;
                const auto along = static_cast<float>(std::abs((there.x - here.x) * ahead.x + (there.z - here.z) * ahead.z));
                if (along <= kStep) {
                    beside[{c, i}].push_back({{other, best.second}, along});
                }
            }
        }
    }
    return beside;
}

// Tram tracks in a road lie level with its lanes.
void find_street_tracks(Survey& s, const Beside& beside) {
    for (const auto& [place, others] : beside) {
        Course& c = s.courses[place.first];
        if (c.way->kind == WayKind::tram) {
            c.samples[place.second].in_road = std::ranges::any_of(others, [&](const auto& other) { return is_street(*s.courses[static_cast<std::size_t>(other.first.course)].way); });
        }
    }
}

// The decks of one bridge lie level with each other. Near its ends a deck may rise above its own height only as fast as a ramp does, or it would meet the ground with a step.
template <typename Inside>
void level_neighbours(Survey& s, const Beside& beside, Inside inside) {
    std::vector<std::vector<float>> most_of(s.courses.size());
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        for (std::size_t i = 0; i < s.courses[c].samples.size(); ++i) {
            most_of[c].push_back(s.courses[c].storey > 0 ? s.courses[c].samples[i].base + inside(c, i) * kGrade : 0);
        }
    }
    constexpr int kRounds = 4;  // across as many ways as lie side by side on a wide bridge
    for (int round = 0; round < kRounds; ++round) {
        std::vector<std::pair<std::pair<std::size_t, std::size_t>, float>> higher;
        for (const auto& [place, others] : beside) {
            const Course& c = s.courses[place.first];
            float most = c.samples[place.second].base;
            for (const auto& [other, along] : others) {
                most = std::max(most, s.courses[static_cast<std::size_t>(other.course)].samples[static_cast<std::size_t>(other.sample)].base);
            }
            most = std::min(most, most_of[place.first][place.second]);
            if (c.storey > 0 && most > c.samples[place.second].base && !has_rail_height(c)) {
                higher.emplace_back(place, most);
            }
        }
        for (const auto& [place, base] : higher) {
            s.courses[place.first].samples[place.second].base = base;
        }
    }
}

// Lifts bridges over what they cross and sinks tunnels, with ramps along every way that is joined to them.
void set_levels(Survey& s, const Meetings& meetings) {
    const Beside beside = find_beside(s);
    find_street_tracks(s, beside);
    if (std::ranges::all_of(s.courses, [](const Course& c) { return c.storey == 0 && !has_rail_height(c); })) {
        return;
    }
    // How far along decks and tunnels the nearest end on the ground is, counted down from the longest ramp.
    constexpr float kFar = 60;
    Spread from_ground(s, false, false);
    for (const auto& [node, places] : meetings) {
        const auto storey = [&](const Place& p) { return s.courses[static_cast<std::size_t>(p.course)].storey; };
        if (std::ranges::any_of(places, [&](const Place& p) { return storey(p) == 0; })) {
            // Where only stairs come up, the deck need not come down: they reach it at its full height.
            const bool stairs = std::ranges::all_of(places, [&](const Place& p) { return storey(p) != 0 || s.courses[static_cast<std::size_t>(p.course)].way->kind == WayKind::steps; });
            for (const Place& p : places) {
                if (storey(p) != 0) {
                    from_ground.offer(static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample), stairs && storey(p) > 0 ? kFar - kRampReach : kFar);
                }
            }
        }
    }
    from_ground.run(meetings, 1);
    level_neighbours(s, beside, [&](std::size_t c, std::size_t i) { return kFar - from_ground.at(c, i); });

    // Pieces of all ways in squares of the map, to find what crosses what.
    constexpr int kSquare = 16;
    std::map<std::pair<int, int>, std::vector<Place>> squares;
    const auto within = [&](Metres at) { return at.x >= s.x0 - kMargin && at.z >= s.z0 - kMargin && at.x < s.x0 + region_size + kMargin && at.z < s.z0 + region_size + kMargin; };
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        for (std::size_t i = 0; i + 1 < s.courses[c].samples.size(); ++i) {
            const Metres at = s.courses[c].samples[i].at;
            if (within(at) && s.courses[c].way->kind != WayKind::pier) {
                squares[{column(at.x / kSquare), column(at.z / kSquare)}].push_back({static_cast<int>(c), static_cast<int>(i)});
            }
        }
    }
    const auto crossed = [](Metres a, Metres b, Metres c, Metres d) {
        const auto side = [](Metres p, Metres q, Metres r) { return (q.x - p.x) * (r.z - p.z) - (q.z - p.z) * (r.x - p.x); };
        return side(a, b, c) * side(a, b, d) <= 0 && side(c, d, a) * side(c, d, b) <= 0;
    };
    Spread up(s), down(s);
    std::vector<Place> below;  // where a road on the ground passes under a deck
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        const Course& course = s.courses[c];
        if (course.storey == 0 || course.way->kind == WayKind::pier) {
            continue;
        }
        const auto need = [&](std::size_t i, float level) { up.offer(c, i, std::min(level - course.samples[i].base, 2 * kClearance)); };
        for (std::size_t i = 0; i < course.samples.size(); ++i) {
            const Sample& here = course.samples[i];
            if (!within(here.at)) {
                continue;
            }
            const float inside = kFar - from_ground.at(c, i), water = water_at(s, here.at);
            if (course.storey < 0) {
                constexpr float kBed = 6;
                const float roof = std::isnan(water) ? land_at(s, here.at) : water - kBed;
                const float depth = (on_foot(*course.way) ? 5.f : kTunnelDepth) + (course.storey < -1 ? std::min(8.f, inside / 5) : 0);
                down.offer(c, i, here.base - (roof - depth));
                continue;
            }
            if (!std::isnan(water)) {
                need(i, water + kOverWater);
            } else if (!on_foot(*course.way) && inside >= kRampReach) {
                need(i, land_at(s, here.at) + kClearance);  // a viaduct
            } else if (inside >= kRampReach) {
                // A long footbridge that runs over the edge of a road without ever crossing its middle.
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const auto found = squares.find({column(here.at.x / kSquare) + dx, column(here.at.z / kSquare) + dz});
                        for (std::size_t k = 0; found != squares.end() && k < found->second.size(); ++k) {
                            const Place& p = found->second[k];
                            const Course& other = s.courses[static_cast<std::size_t>(p.course)];
                            if (other.storey == 0 && sort_of(*other.way) == Sort::road && distance(here.at, other.samples[static_cast<std::size_t>(p.sample)].at) < other.half + course.half) {
                                need(i, land_at(s, here.at) + kClearance);
                                below.push_back(p);
                            }
                        }
                    }
                }
            }
            if (i + 1 == course.samples.size()) {
                continue;
            }
            const Metres there = course.samples[i + 1].at;
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto found = squares.find({column(here.at.x / kSquare) + dx, column(here.at.z / kSquare) + dz});
                    if (found == squares.end()) {
                        continue;
                    }
                    for (const Place& p : found->second) {
                        const Course& other = s.courses[static_cast<std::size_t>(p.course)];
                        const Sample &a = other.samples[static_cast<std::size_t>(p.sample)], &b = other.samples[static_cast<std::size_t>(p.sample) + 1];
                        const auto joined = [&](const Sample& mine) { return mine.node != 0 && (mine.node == a.node || mine.node == b.node); };
                        if (other.storey < 0 || other.storey >= course.storey || joined(here) || joined(course.samples[i + 1]) || !crossed(here.at, there, a.at, b.at)) {
                            continue;
                        }
                        const float level = has_rail_height(other) ? a.base + kClearance : land_at(s, here.at) + kClearance * static_cast<float>(1 + other.storey);
                        if (other.storey == 0 && (sort_of(*other.way) == Sort::road || other.way->kind == WayKind::tram)) {
                            below.push_back(p);
                            below.push_back({p.course, p.sample + 1});
                        }
                        for (std::size_t k = 0; k < course.samples.size(); ++k) {
                            if (std::abs(course.samples[k].s - here.s - kStep / 2) <= other.half + kStep) {
                                need(k, level);
                            }
                        }
                    }
                }
            }
        }
    }
    // Tracks that the map puts below the ground may lie hardly lower than the streets above them: those streets are decks in truth.
    // They climb until a train and the roof over it fit below.
    constexpr float kOverTrain = 6;
    for (const Course& track : s.courses) {
        for (std::size_t i = 0; i + 1 < track.samples.size() && track.storey < 0 && has_rail_height(track); ++i) {
            const Sample &here = track.samples[i], &there = track.samples[i + 1];
            for (int dz = -1; dz <= 1 && within(here.at); ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto found = squares.find({column(here.at.x / kSquare) + dx, column(here.at.z / kSquare) + dz});
                    for (std::size_t k = 0; found != squares.end() && k < found->second.size(); ++k) {
                        const auto c = static_cast<std::size_t>(found->second[k].course), at = static_cast<std::size_t>(found->second[k].sample);
                        const Course& street = s.courses[c];
                        const Sort sort = sort_of(*street.way);
                        if (street.storey != 0 || (sort != Sort::road && sort != Sort::lane && sort != Sort::tram) || !crossed(here.at, there.at, street.samples[at].at, street.samples[at + 1].at)) {
                            continue;
                        }
                        for (std::size_t n = 0; n < street.samples.size(); ++n) {
                            if (std::abs(street.samples[n].s - street.samples[at].s - kStep / 2) <= track.half + kStep) {
                                up.offer(c, n, std::max(here.base, there.base) + kOverTrain - land_at(s, street.samples[n].at));
                            }
                        }
                    }
                }
            }
        }
    }
    // A street beside one that climbs to a deck stays low where it passes under that deck: a wall stands between the two. The
    // stretch without a link is so long that what still comes round its ends has run out below the deck. The map often cuts a road
    // in pieces right at a bridge, so the stretch goes on through the ways that carry the same road.
    // A freeway has a slip road on each side that climbs to the bridge from far away; it stays low until those have come down. That
    // is as far as every region sees beyond its own edge, so that both sides of a border find the same.
    std::map<std::pair<std::size_t, std::size_t>, float> low;  // and how much of the stretch is left there
    std::priority_queue<std::tuple<float, std::size_t, std::size_t>> ahead;
    for (const Place& p : below) {
        // The same for tram tracks of their own beside a path that climbs; those in a street go with its lanes.
        const Course& course = s.courses[static_cast<std::size_t>(p.course)];
        const bool apart = is_motorway(*course.way) || (course.way->kind == WayKind::tram && !course.samples[static_cast<std::size_t>(p.sample)].in_road);
        ahead.emplace(apart ? static_cast<float>(kMargin) : kRampReach / 2, static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample));
    }
    while (!ahead.empty()) {
        const auto [left, c, i] = ahead.top();
        ahead.pop();
        if (left < 0 || !low.try_emplace({c, i}, left).second) {
            continue;
        }
        const Course& course = s.courses[c];
        if (i > 0) {
            ahead.emplace(left - (course.samples[i].s - course.samples[i - 1].s), c, i - 1);
        }
        if (i + 1 < course.samples.size()) {
            ahead.emplace(left - (course.samples[i + 1].s - course.samples[i].s), c, i + 1);
        }
        if (const auto found = meetings.find(course.samples[i].node); found != meetings.end()) {
            for (const Place& p : found->second) {
                const Course& other = s.courses[static_cast<std::size_t>(p.course)];
                if (other.storey == 0 && other.way->kind == course.way->kind && other.way->name == course.way->name) {
                    ahead.emplace(left, static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample));
                }
            }
        }
    }
    Beside level = beside;
    for (auto& [place, others] : level) {
        std::erase_if(others, [&](const auto& other) {
            const std::pair there{static_cast<std::size_t>(other.first.course), static_cast<std::size_t>(other.first.sample)};
            return low.contains(place) != low.contains(there);
        });
    }
    up.run(meetings, kGrade, level);
    // Between two ramps close to each other, as on the short links at a bridge's end, a road goes straight across and does not dip.
    constexpr float kDip = 30, kRaised = 3;
    std::vector<std::tuple<std::size_t, std::size_t, float>> across;
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        const std::vector<Sample>& samples = s.courses[c].samples;
        for (std::size_t i = 0; i < samples.size() && s.courses[c].storey == 0; ++i) {
            for (std::size_t j = i + 1; j < samples.size() && samples[j].s - samples[i].s <= kDip && !low.contains({c, i}) && !low.contains({c, j}); ++j) {
                const float a = up.at(c, i), b = up.at(c, j);
                for (std::size_t k = i + 1; k < j && std::min(a, b) >= kRaised; ++k) {
                    if (const float straight = std::lerp(a, b, (samples[k].s - samples[i].s) / (samples[j].s - samples[i].s)); straight > up.at(c, k) + 0.1f) {
                        across.emplace_back(c, k, straight);
                    }
                }
            }
        }
    }
    for (const auto& [c, k, straight] : across) {
        up.offer(c, k, straight);
    }
    up.run(meetings, kGrade, level);
    down.run(meetings, kGrade, beside);
    // The deck starts at the map's own height of the land; the smoothed land that the road follows may differ a little. The
    // roads on the ground make up for it as a ramp does, on through the ways they join.
    Spread fill(s, true), cut(s, true);
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        const Course& course = s.courses[c];
        const Way& way = *course.way;
        if (course.storey != 0 || way.ground.empty()) {
            continue;
        }
        const auto meet = [&](std::size_t i, float ground, Metres at) {
            if (within(at)) {
                fill.offer(c, i, ground - land_at(s, at));
                cut.offer(c, i, land_at(s, at) - ground);
            }
        };
        if (course.flat_start) {
            meet(0, way.ground.front(), way.points.front());
        }
        if (course.flat_end) {
            meet(course.samples.size() - 1, way.ground.back(), way.points.back());
        }
    }
    // At a level crossing the street comes to the rails.
    for (const auto& [node, places] : meetings) {
        const auto rail = std::ranges::find_if(places, [&](const Place& p) { return has_rail_height(s.courses[static_cast<std::size_t>(p.course)]) && s.courses[static_cast<std::size_t>(p.course)].storey == 0; });
        if (rail == places.end()) {
            continue;
        }
        const Sample& there = s.courses[static_cast<std::size_t>(rail->course)].samples[static_cast<std::size_t>(rail->sample)];
        for (const Place& p : places) {
            if (within(there.at)) {
                fill.offer(static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample), there.base - land_at(s, there.at));
                cut.offer(static_cast<std::size_t>(p.course), static_cast<std::size_t>(p.sample), land_at(s, there.at) - there.base);
            }
        }
    }
    fill.run(meetings, kGrade, beside);
    cut.run(meetings, kGrade, beside);
    for (std::size_t c = 0; c < s.courses.size(); ++c) {
        Course& course = s.courses[c];
        for (std::size_t i = 0; i < course.samples.size(); ++i) {
            if (has_rail_height(course)) {
                // On the ground everybody adds `raise` to the land.
                course.samples[i].raise = course.storey == 0 ? course.samples[i].base - land_at(s, course.samples[i].at) : 0;
                continue;
            }
            course.samples[i].raise = up.at(c, i) - down.at(c, i) + (course.storey == 0 ? fill.at(c, i) - cut.at(c, i) : 0);
        }
        // A path that comes down from a bridge and ends without meeting another is on the ground there, if need be as steep as stairs.
        constexpr float kSteepPath = 0.5f;
        for (const bool at_end : {false, true}) {
            const Sample& end = at_end ? course.samples.back() : course.samples.front();
            if (course.storey != 0 || !on_foot(*course.way) || meetings.contains(end.node) || !within(end.at)) {
                continue;
            }
            const auto most = [&](const Sample& p) { return std::abs(p.s - end.s) * kSteepPath; };
            // Too short even for stairs: it stays joined to what it meets.
            if (std::ranges::any_of(course.samples, [&](const Sample& p) { return meetings.contains(p.node) && p.raise > most(p); })) {
                continue;
            }
            for (Sample& p : course.samples) {
                p.raise = std::min(p.raise, most(p));
            }
        }
    }
}

double turn_between(double a, double b) { return std::abs(std::remainder(a - b, 2 * std::numbers::pi)); }

std::vector<Junction> find_junctions(Survey& s, const Meetings& meetings) {
    std::vector<Junction> all;
    for (const auto& [node, places] : meetings) {
        Junction j;
        j.node = node;
        for (const Place& p : places) {
            const Course& c = s.courses[static_cast<std::size_t>(p.course)];
            if (sort_of(*c.way) != Sort::road) {
                continue;
            }
            const Sample& here = c.samples[static_cast<std::size_t>(p.sample)];
            j.at = here.at;
            j.roundabout = j.roundabout || c.way->roundabout;
            for (const int outward : {-1, 1}) {
                const float room = outward > 0 ? c.length() - here.s : here.s;
                constexpr float kLook = 8;
                if (room > 0.5f) {
                    const Metres far = c.at(here.s + static_cast<float>(outward) * std::min(room, kLook)).at;
                    j.arms.push_back({p.course, here.s, outward, std::atan2(far.z - j.at.z, far.x - j.at.x), 0, false, false});
                }
            }
        }
        if (j.arms.size() == 2 && j.arms[0].course != j.arms[1].course) {
            // One road goes on as another way: its width changes gently.
            const auto course = [&](const Arm& arm) -> Course& { return s.courses[static_cast<std::size_t>(arm.course)]; };
            const float middle = (course(j.arms[0]).half + course(j.arms[1]).half) / 2;
            for (const Arm& arm : j.arms) {
                (arm.outward > 0 ? course(arm).half_start : course(arm).half_end) = middle;
            }
        }
        if (j.arms.size() >= 3) {
            j.cluster = static_cast<int>(all.size());
            all.push_back(std::move(j));
        }
    }
    return all;
}

using Stops = std::map<int, std::vector<std::pair<float, int>>>;  // the junctions on each course

// Divided roads cross at two or four nodes close together, which are one junction to those who drive.
Stops join_junctions(Survey& s) {
    const auto first_of = [&](int j) {
        while (s.junctions[static_cast<std::size_t>(j)].cluster != j) {
            j = s.junctions[static_cast<std::size_t>(j)].cluster;
        }
        return j;
    };
    Stops along;
    for (std::size_t j = 0; j < s.junctions.size(); ++j) {
        for (const Arm& arm : s.junctions[j].arms) {
            along[arm.course].emplace_back(arm.s, static_cast<int>(j));
        }
    }
    for (auto& [course, stops] : along) {
        std::ranges::sort(stops);
        stops.erase(std::unique(stops.begin(), stops.end()), stops.end());
        for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
            Junction &a = s.junctions[static_cast<std::size_t>(stops[i].second)], &b = s.junctions[static_cast<std::size_t>(stops[i + 1].second)];
            const auto divided = [&](const Junction& j) { return std::ranges::any_of(j.arms, [&](const Arm& arm) { return s.courses[static_cast<std::size_t>(arm.course)].way->one_way; }); };
            constexpr float kDivided = 26, kClose = 10;
            if (&a == &b || a.roundabout || b.roundabout || stops[i + 1].first - stops[i].first > (divided(a) && divided(b) ? kDivided : kClose)) {
                continue;
            }
            for (Arm& arm : a.arms) {
                arm.inner = arm.inner || (arm.course == course && arm.s == stops[i].first && arm.outward > 0);
            }
            for (Arm& arm : b.arms) {
                arm.inner = arm.inner || (arm.course == course && arm.s == stops[i + 1].first && arm.outward < 0);
            }
            const int one = first_of(stops[i].second), two = first_of(stops[i + 1].second);
            s.junctions[static_cast<std::size_t>(std::max(one, two))].cluster = std::min(one, two);
        }
    }
    for (std::size_t j = 0; j < s.junctions.size(); ++j) {
        s.junctions[j].cluster = first_of(static_cast<int>(j));
    }
    return along;
}

constexpr double kLightsReach = 32;  // lights stand at the node or at the stop lines, up to this far from it

std::vector<Metres> find_lights(Survey& s) {
    std::vector<Metres> alone;
    for (const Spot& spot : s.tile->spots) {
        if (spot.kind != SpotKind::signals) {
            continue;
        }
        int nearest = -1;
        double best = kLightsReach;
        for (std::size_t j = 0; j < s.junctions.size(); ++j) {
            if (const double d = distance(s.junctions[j].at, spot.at); d < best) {
                best = d;
                nearest = static_cast<int>(j);
            }
        }
        if (nearest >= 0) {
            s.junctions[static_cast<std::size_t>(s.junctions[static_cast<std::size_t>(nearest)].cluster)].lights = true;
        } else {
            alone.push_back(spot.at);
        }
    }
    for (Junction& j : s.junctions) {
        j.lights = !j.roundabout && s.junctions[static_cast<std::size_t>(j.cluster)].lights;
    }
    return alone;
}

// Without lights, the most important pair of arms that lie in line has the right of way.
void choose_through(const Survey& s, Junction& j) {
    const auto way = [&](const Arm& arm) -> const Way& { return *s.courses[static_cast<std::size_t>(arm.course)].way; };
    const auto rank = [&](const Arm& arm) { return way(arm).roundabout ? -20 : static_cast<int>(way(arm).kind); };
    Arm *one = nullptr, *two = nullptr;
    auto best = std::tuple(1000, 0.0, std::int64_t{0});
    for (std::size_t a = 0; a < j.arms.size(); ++a) {
        for (std::size_t b = a + 1; b < j.arms.size(); ++b) {
            Arm &first = j.arms[a], &second = j.arms[b];
            const double turn = turn_between(first.angle, second.angle);
            constexpr double kInLine = 2.3;
            if (turn < kInLine && !(way(first).roundabout && way(second).roundabout)) {
                continue;
            }
            const auto score = std::tuple(rank(first) + rank(second), -turn, std::min(way(first).id, way(second).id));
            if (score < best) {
                best = score;
                one = &first;
                two = &second;
            }
        }
    }
    if (one != nullptr) {
        one->through = two->through = true;
    }
}

// Where each arm's own piece of roadway begins, beyond the roadways of the others.
void measure_mouths(const Survey& s, Junction& j) {
    for (Arm& arm : j.arms) {
        const double own = s.courses[static_cast<std::size_t>(arm.course)].half;
        for (const Arm& other : j.arms) {
            const double turn = turn_between(arm.angle, other.angle);
            constexpr double kStraight = 2.8, kMost = 36;
            if (&other == &arm || turn > kStraight) {
                continue;
            }
            const double half = s.courses[static_cast<std::size_t>(other.course)].half, sine = std::sin(turn);
            const double reach = turn > std::numbers::pi / 2 ? half / std::max(sine, 0.5) : (half + own * std::cos(turn)) / std::max(sine, 0.12);
            arm.mouth = std::max(arm.mouth, static_cast<float>(std::min(reach + 1, kMost)));
        }
    }
}

void plan_mouths(Survey& s, const Junction& j, const Stops& along) {
    for (const Arm& arm : j.arms) {
        if (arm.through) {
            continue;
        }
        Course& c = s.courses[static_cast<std::size_t>(arm.course)];
        const float room = arm.outward > 0 ? c.length() - arm.s : arm.s;
        const auto put = [&](float gap) { return arm.s + static_cast<float>(arm.outward) * gap; };
        Mouth m;
        m.node = j.node;
        m.outward = arm.outward;
        float open = std::min(arm.mouth, room);
        if (arm.inner) {
            open = room;  // up to the next node of the same junction
            for (const auto& [at, other] : along.at(arm.course)) {
                if ((at - arm.s) * static_cast<float>(arm.outward) > 0.1f) {
                    open = std::min(open, std::abs(at - arm.s));
                }
            }
        } else {
            const bool arrives = (!c.way->one_way || arm.outward < 0) && !is_motorway(*c.way);
            if (j.lights) {
                constexpr float kWalk = 6;
                m.walk = room > open + kWalk + 2 && !is_motorway(*c.way);
                const float line = open + (m.walk ? kWalk : 1);
                if (arrives && room > line + 1) {
                    m.hold = Hold::lights;
                    m.stop = put(line);
                }
                open = std::min(room, line);
            } else if (arrives && room > open + 2) {
                const Metres line = c.at(put(open)).at;
                const bool sign = std::ranges::any_of(s.tile->spots, [&](const Spot& spot) { return spot.kind == SpotKind::stop_sign && distance(spot.at, line) < 9; });
                m.hold = sign ? Hold::stop : Hold::give_way;
                open += 0.5f;
                m.stop = put(open);
            }
        }
        m.from = std::min(arm.s, put(open));
        m.to = std::max(arm.s, put(open));
        c.mouths.push_back(m);
    }
}

void plan_walks(Survey& s, const std::vector<Metres>& lone_lights) {
    for (const Spot& spot : s.tile->spots) {
        const bool lone = spot.kind == SpotKind::signals;
        if ((spot.kind != SpotKind::crossing && !lone) || spot.detail.contains("unmarked")) {
            continue;
        }
        const bool lights = lone || spot.detail.contains("signals") || std::ranges::any_of(lone_lights, [&](Metres at) { return distance(at, spot.at) < 12; });
        if (std::ranges::any_of(s.junctions, [&](const Junction& j) { return distance(j.at, spot.at) < (j.lights ? kLightsReach : 8.0); })) {
            continue;
        }
        double best = 5;
        Course* on = nullptr;
        float at = 0;
        for (Course& c : s.courses) {
            if (sort_of(*c.way) != Sort::road) {
                continue;
            }
            for (const Sample& sample : c.samples) {
                if (const double d = distance(sample.at, spot.at); d < best) {
                    best = d;
                    on = &c;
                    at = sample.s;
                }
            }
        }
        if (on != nullptr && std::ranges::none_of(on->walks, [&](const Walk& w) { return std::abs(w.s - at) < 14; })) {
            on->walks.push_back({at, lights});
        }
    }
}

void draw_ways(Survey& s, bool only_streets = false) {
    s.storeys[0];
    for (std::size_t index = 0; index < s.courses.size(); ++index) {
        const Course& c = s.courses[index];
        const Sort sort = sort_of(*c.way);
        if (only_streets && (sort != Sort::road || c.storey != 0)) {
            continue;
        }
        const float reach = sort == Sort::road || sort == Sort::train ? 14.f : sort == Sort::lane ? 4.f : 3.f;
        Field<Near>* field = nullptr;
        const int low_x = s.x0 - kPad, low_z = s.z0 - kPad, high_x = s.x0 + region_size + kPad - 1, high_z = s.z0 + region_size + kPad - 1;
        const double wide = std::max({c.half, c.half_start, c.half_end}) + reach;
        for (std::size_t i = 0; i + 1 < c.samples.size(); ++i) {
            const Sample &a = c.samples[i], &b = c.samples[i + 1];
            const double length = distance(a.at, b.at);
            const int x_from = std::max(low_x, column(std::min(a.at.x, b.at.x) - wide)), x_to = std::min(high_x, column(std::max(a.at.x, b.at.x) + wide));
            const int z_from = std::max(low_z, column(std::min(a.at.z, b.at.z) - wide)), z_to = std::min(high_z, column(std::max(a.at.z, b.at.z) + wide));
            if (length < 1e-6 || x_from > x_to || z_from > z_to) {
                continue;
            }
            if (field == nullptr) {
                field = &s.storeys[c.storey].sorts[sort];
                if (field->empty()) {
                    *field = Field<Near>(s.x0, s.z0, kPad, Near{});
                }
            }
            const double ux = (b.at.x - a.at.x) / length, uz = (b.at.z - a.at.z) / length;
            // Nothing of a way lies behind a square end, also not the round shoulders of its next pieces.
            const bool square_start = c.flat_start && a.s < 2 * wide, square_end = c.flat_end && c.length() - b.s < 2 * wide;
            const Metres first = c.samples.front().at, last = c.samples.back().at, start_way = c.ahead(0), end_way = c.ahead(c.length());
            for (int z = z_from; z <= z_to; ++z) {
                for (int x = x_from; x <= x_to; ++x) {
                    const double px = x + 0.5 - a.at.x, pz = z + 0.5 - a.at.z;
                    const double t = px * ux + pz * uz, across = pz * ux - px * uz;  // z points south, so this is positive on the right
                    if ((square_start && (x + 0.5 - first.x) * start_way.x + (z + 0.5 - first.z) * start_way.z < -0.5) ||
                        (square_end && (x + 0.5 - last.x) * end_way.x + (z + 0.5 - last.z) * end_way.z > 0.5)) {
                        continue;
                    }
                    const double on = std::clamp(t, 0.0, length), off = std::hypot(across, t - on);
                    if (off > wide) {
                        continue;
                    }
                    const float along = a.s + static_cast<float>(on), out = static_cast<float>(off) - c.half_at(along);
                    Near& near = field->at(x, z);
                    near.out = std::min(near.out, out);
                    float key = out + (t < 0 || t > length ? 0.01f : 0.f);
                    // Within a junction the road that goes on keeps its lines.
                    constexpr float kGivesWay = 3;
                    if (sort == Sort::road && key < near.key && c.mouth_at(along) != nullptr) {
                        key += kGivesWay;
                    }
                    // The round end of a wide road reaches far over the narrow ways that go on from it, and those may already dive or climb.
                    const bool beyond_end = (a.s < 2 * wide && (x + 0.5 - first.x) * start_way.x + (z + 0.5 - first.z) * start_way.z < 0) ||
                                            (c.length() - b.s < 2 * wide && (x + 0.5 - last.x) * end_way.x + (z + 0.5 - last.z) * end_way.z > 0);
                    if (sort == Sort::road && beyond_end && key < 0) {
                        key *= 0.001f;
                    }
                    if (key < near.key) {
                        near = {key, near.out, static_cast<float>(across < 0 ? -off : off), along, static_cast<int>(index)};
                    }
                }
            }
        }
    }
}

void find_islands(Survey& s) {
    s.island = Field<std::uint8_t>(s.x0, s.z0, kPad, 0);
    // A ring may be drawn as several ways, each beginning where another ends.
    std::map<std::int64_t, const Way*> from;
    for (const Way& way : s.tile->ways) {
        if (way.roundabout && way.points.size() >= 2 && !way.nodes.empty()) {
            from[way.nodes.front()] = &way;
        }
    }
    while (!from.empty()) {
        const std::int64_t start = from.begin()->first;
        Outline ring;
        std::int64_t node = start;
        while (true) {
            const auto next = from.find(node);
            if (next == from.end()) {
                break;
            }
            const Way& way = *next->second;
            ring.outer.insert(ring.outer.end(), way.points.begin(), way.points.end() - 1);
            node = way.nodes.back();
            from.erase(next);
        }
        if (node == start && ring.outer.size() >= 3) {
            fill_outline(ring, s.x0, s.z0, kPad, [&](int x, int z) {
                const Near* road = s.storeys[0].find(Sort::road, x, z);
                s.island.at(x, z) = road == nullptr || road->out > 0;
            });
        }
    }
}

// Rounds the corners of junctions: a wheel cannot turn at a point.
void round_corners(Survey& s) {
    Field<std::uint8_t> road(s.x0, s.z0, kPad, 0), free(s.x0, s.z0, kPad, 0);
    for (int z = road.z0(); z < road.z0() + road.side(); ++z) {
        for (int x = road.x0(); x < road.x0() + road.side(); ++x) {
            const Near* near = s.storeys[0].find(Sort::road, x, z);
            road.at(x, z) = near != nullptr && near->out <= 0;
        }
    }
    constexpr float kWheel = 4.5f, kMostReach = 21;
    s.beyond_road = distance_to(road);
    for (std::size_t i = 0; i < free.cells().size(); ++i) {
        free.cells()[i] = s.beyond_road.cells()[i] >= kWheel;
    }
    const Field<float> to_free = distance_to(free);
    bool changed = false;
    for (const Junction& j : s.junctions) {
        if (j.roundabout) {
            continue;
        }
        float reach = 0;
        for (const Arm& arm : j.arms) {
            reach = std::max(reach, std::min(arm.mouth + 5, kMostReach));
        }
        for (int z = column(j.at.z - reach); z <= column(j.at.z + reach); ++z) {
            for (int x = column(j.at.x - reach); x <= column(j.at.x + reach); ++x) {
                if (road.has(x, z) && road.at(x, z) == 0 && to_free.at(x, z) >= kWheel && s.island.at(x, z) == 0 && distance({x + 0.5, z + 0.5}, j.at) < reach) {
                    road.at(x, z) = 1;
                    changed = true;
                }
            }
        }
    }
    if (changed) {
        s.beyond_road = distance_to(road);
    }
}

}  // namespace

bool is_water(AreaKind kind) { return kind == AreaKind::sea || kind == AreaKind::lake || kind == AreaKind::river || kind == AreaKind::swimming_pool; }

bool is_country_road(const Way& way) { return sort_of(way) == Sort::road && !is_motorway(way) && way.speed >= 80; }
bool is_motorway(const Way& way) { return way.kind == WayKind::motorway || (way.kind == WayKind::trunk && way.speed >= 80); }

int storey_of(const Way& way) {
    const int layer = way.layer;
    // Inside car parks and shops many ways have a layer and are no bridges. A walk as wide as a street that lies above the ground is
    // one, though the map forgets to say so for the middle of the William Barak Bridge.
    const bool bridge = way.bridge || (way.kind == WayKind::pedestrian && layer > 0 && !way.tunnel);
    return way.kind == WayKind::pier ? 1 : bridge ? std::max(1, layer) : way.tunnel && layer < 0 ? layer : 0;
}

Sort sort_of(const Way& way) {
    switch (way.kind) {
        case WayKind::service:
        case WayKind::laneway:
        case WayKind::track: return Sort::lane;
        case WayKind::pedestrian:
        case WayKind::footway:
        case WayKind::cycleway:
        case WayKind::steps:
        case WayKind::pier: return Sort::path;
        case WayKind::tram: return Sort::tram;
        case WayKind::train:
        case WayKind::disused_rail: return Sort::train;
        default: return Sort::road;
    }
}

float Course::half_at(float s) const {
    constexpr float kTaper = 12;
    float wide = half;
    if (s < kTaper && half_start != half) {
        wide = std::lerp(half_start, half, static_cast<float>(smooth(s / kTaper)));
    }
    if (const float left = length() - s; left < kTaper && half_end != half) {
        wide = std::lerp(half_end, wide, static_cast<float>(smooth(std::max(0.f, left) / kTaper)));
    }
    return wide;
}

Sample Course::at(float s) const {
    const auto after = std::ranges::lower_bound(samples, s, {}, &Sample::s);
    if (after == samples.begin()) {
        return samples.front();
    }
    if (after == samples.end()) {
        return samples.back();
    }
    const Sample &a = *(after - 1), &b = *after;
    const float t = (s - a.s) / std::max(1e-6f, b.s - a.s);
    return {{std::lerp(a.at.x, b.at.x, static_cast<double>(t)), std::lerp(a.at.z, b.at.z, static_cast<double>(t))}, s, 0, std::lerp(a.base, b.base, t), std::lerp(a.raise, b.raise, t), t < 0.5f ? a.in_road : b.in_road};
}

Metres Course::ahead(float s) const {
    const Metres a = at(std::max(0.f, s - 1)).at, b = at(std::min(length(), s + 1)).at;
    const double d = std::max(1e-6, distance(a, b));
    return {(b.x - a.x) / d, (b.z - a.z) / d};
}

const Mouth* Course::mouth_at(float s) const {
    for (const Mouth& m : mouths) {
        if (s >= m.from && s <= m.to) {
            return &m;
        }
    }
    return nullptr;
}

const Near* Storey::find(Sort sort, int x, int z) const {
    const auto found = sorts.find(sort);
    if (found == sorts.end() || !found->second.has(x, z)) {
        return nullptr;
    }
    const Near& near = found->second.at(x, z);
    return near.course < 0 ? nullptr : &near;
}

Field<float> distance_to(const Field<std::uint8_t>& marked) {
    constexpr float kFar = 1e4f;
    const int side = marked.side(), pad = (side - region_size) / 2;
    Field<float> out(marked.x0() + pad, marked.z0() + pad, pad, kFar);
    const auto n = static_cast<std::size_t>(side);
    // First along rows, then the lower envelope of parabolas along columns (Felzenszwalb and Huttenlocher).
    for (std::size_t z = 0; z < n; ++z) {
        float run = kFar;
        for (std::size_t x = 0; x < n; ++x) {
            run = marked.cells()[z * n + x] != 0 ? 0 : std::min(kFar, run + 1);
            out.cells()[z * n + x] = run;
        }
        run = kFar;
        for (std::size_t x = n; x-- > 0;) {
            run = marked.cells()[z * n + x] != 0 ? 0 : std::min(kFar, run + 1);
            out.cells()[z * n + x] = std::min(out.cells()[z * n + x], run);
        }
    }
    std::vector<double> f(n), edge(n + 1);
    std::vector<std::size_t> v(n);
    for (std::size_t x = 0; x < n; ++x) {
        for (std::size_t z = 0; z < n; ++z) {
            const double d = out.cells()[z * n + x];
            f[z] = d * d;
        }
        std::size_t k = 0;
        v[0] = 0;
        edge[0] = -1e18;
        edge[1] = 1e18;
        for (std::size_t q = 1; q < n; ++q) {
            const auto meet = [&] {
                const double a = static_cast<double>(q), b = static_cast<double>(v[k]);
                return ((f[q] + a * a) - (f[v[k]] + b * b)) / (2 * a - 2 * b);
            };
            double at = meet();
            while (at <= edge[k]) {
                --k;
                at = meet();
            }
            ++k;
            v[k] = q;
            edge[k] = at;
            edge[k + 1] = 1e18;
        }
        k = 0;
        for (std::size_t q = 0; q < n; ++q) {
            while (edge[k + 1] < static_cast<double>(q)) {
                ++k;
            }
            const double d = static_cast<double>(q) - static_cast<double>(v[k]);
            out.cells()[q * n + x] = static_cast<float>(std::sqrt(d * d + f[v[k]]));
        }
    }
    return out;
}

void fill_outline(const Outline& outline, int x0, int z0, int pad, const std::function<void(int, int)>& cell) {
    const int low_x = x0 - pad, low_z = z0 - pad, side = region_size + 2 * pad;
    std::vector<std::vector<double>> crossings(static_cast<std::size_t>(side));
    // The first row or column whose middle lies at or beyond this place, kept within the field.
    const auto first = [](double v, int low, int high) { return static_cast<int>(std::ceil(std::clamp(v - 0.5, static_cast<double>(low), static_cast<double>(high)))); };
    const auto add = [&](const Line& line) {
        for (std::size_t i = 0; i < line.size(); ++i) {
            Metres a = line[i], b = line[(i + 1) % line.size()];
            if (a.z > b.z) {
                std::swap(a, b);
            }
            for (int z = first(a.z, low_z, low_z + side); z < first(b.z, low_z, low_z + side); ++z) {
                crossings[static_cast<std::size_t>(z - low_z)].push_back(a.x + (b.x - a.x) * (z + 0.5 - a.z) / (b.z - a.z));
            }
        }
    };
    add(outline.outer);
    for (const Line& hole : outline.holes) {
        add(hole);
    }
    for (int row = 0; row < side; ++row) {
        auto& xs = crossings[static_cast<std::size_t>(row)];
        std::ranges::sort(xs);
        for (std::size_t i = 0; i + 1 < xs.size(); i += 2) {
            for (int x = first(xs[i], low_x, low_x + side); x < first(xs[i + 1], low_x, low_x + side); ++x) {
                cell(x, row + low_z);
            }
        }
    }
}

Survey survey_ways(const Tile& tile) {
    Survey s;
    s.tile = &tile;
    s.x0 = tile.region_x * region_size;
    s.z0 = tile.region_z * region_size;
    s.land = Field<float>(s.x0, s.z0, kMargin, 0);
    if (tile.land.size() == s.land.cells().size()) {
        s.land.cells() = tile.land;
    }
    // The tile gives the bed under water that has a level; smoothing would pull the banks down with it.
    for (const Area& area : tile.areas) {
        if (is_water(area.kind)) {
            const float level = area.kind == AreaKind::sea ? 0 : area.level;
            fill_outline(area.outline, s.x0, s.z0, kMargin, [&](int x, int z) {
                if (!std::isnan(level)) {
                    s.land.at(x, z) = std::max(s.land.at(x, z), level + 1);
                }
            });
        }
    }
    constexpr int kSmooth = 4;
    blur(s.land, kSmooth);
    blur(s.land, kSmooth);
    look_at_areas(s);
    lay_courses(s);
    const Meetings meetings = find_meetings(s);
    set_levels(s, meetings);
    s.junctions = find_junctions(s, meetings);
    const Stops along = join_junctions(s);
    const std::vector<Metres> lone_lights = find_lights(s);
    for (Junction& j : s.junctions) {
        if (!j.lights) {
            choose_through(s, j);
        }
        measure_mouths(s, j);
        plan_mouths(s, j, along);
    }
    plan_walks(s, lone_lights);
    return s;
}

Survey survey_streets(const Tile& tile) {
    Survey s = survey_ways(tile);
    draw_ways(s, true);
    return s;
}

Survey survey(const Tile& tile) {
    Survey s = survey_ways(tile);
    measure_shores(s);
    draw_ways(s);
    find_islands(s);
    round_corners(s);
    return s;
}

}  // namespace real
