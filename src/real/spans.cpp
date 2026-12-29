#include "real/spans.hpp"

#include <algorithm>
#include <cmath>

#include "real/lanes.hpp"

namespace real {

namespace {

constexpr float kEvery = 40;        // from pole to pole
constexpr double kHigh = 5.5;       // of the wire above the top of the rails
constexpr double kLowest = 4.5;     // room for a tram and its pantograph, and half a block for the rounding of the rails
constexpr double kUnderDeck = 0.2;  // from the wire up to a bridge

struct Point {
    double x, y, z;
};

bool has_wire(const Course& c) { return c.way->kind == WayKind::tram && c.storey >= 0; }

double rail_top(const Survey& s, const Course& c, float at) {
    const Sample p = c.at(at);
    const double level = c.storey == 0 ? s.land.near(column(p.at.x), column(p.at.z)) : p.base;
    return kSea + 1 + level + p.raise - 0.5;  // tracks lie half a block down, as the roadway does
}

// The underside of the lowest deck over rails at this place, or something very high. A deck about as high as the rails lies beside
// them or ahead of them.
double underside(const Survey& s, int storey, int x, int z, double rail) {
    constexpr double kOver = 3;
    constexpr double kThick = 3;  // two blocks, and the roadway half a block down
    double lowest = 1e6;
    for (const auto& [number, map] : s.storeys) {
        for (const Sort sort : {Sort::road, Sort::lane, Sort::tram, Sort::train, Sort::path}) {
            const Near* near = number > storey ? map.find(sort, x, z) : nullptr;
            const float edge = sort == Sort::road ? 4.5f : 1.5f;  // a deck may carry a walkway beside its lanes, and a parapet
            if (near != nullptr && near->course >= 0 && near->out <= edge) {
                const Sample p = s.courses[static_cast<std::size_t>(near->course)].at(near->s);
                const double deck = kSea + 1.0 + p.base + p.raise;
                lowest = deck > rail + kOver ? std::min(lowest, deck - kThick) : lowest;
            }
        }
    }
    return lowest;
}

Point wire_at(const Survey& s, const Course& c, float at) {
    // Low from a little before the bridge until a little after it, so that the climb does not cut its edge.
    constexpr float kBefore = 3;
    const double rail = rail_top(s, c, at);
    double under = 1e6;
    for (const float ahead : {-kBefore, 0.f, kBefore}) {
        const Metres there = c.at(std::clamp(at + ahead, 0.f, c.length())).at;
        under = std::min(under, underside(s, c.storey, column(there.x), column(there.z), rail) - kUnderDeck);
    }
    const Metres p = c.at(at).at;
    return {p.x, std::max(rail + kLowest, std::min(rail + kHigh, under)), p.z};
}

// A house may have a veranda or an awning over the footpath, and no pole goes through that.
bool near_house(const Ground& g, int x, int z) {
    constexpr int kVeranda = 4;
    for (int oz = -kVeranda; oz <= kVeranda; ++oz) {
        for (int ox = -kVeranda; ox <= kVeranda; ++ox) {
            if (g.cover.has(x + ox, z + oz) && g.cover.at(x + ox, z + oz) == Cover::building) {
                return true;
            }
        }
    }
    return false;
}

bool indoors(const Survey& s, const Point& p) {
    constexpr int kWall = 2;  // with the eaves
    for (int oz = -kWall; oz <= kWall; ++oz) {
        for (int ox = -kWall; ox <= kWall; ++ox) {
            const int x = column(p.x) + ox, z = column(p.z) + oz;
            if (s.built.has(x, z) && s.built.at(x, z) != 0) {
                return true;
            }
        }
    }
    return false;
}

// Straight pieces that keep near enough to the wire's course, both sideways and in height.
void add_pieces(const std::vector<Point>& course, std::size_t from, std::size_t to, std::vector<std::size_t>& ends) {
    constexpr double kOff = 0.35, kSag = 0.2;  // less in height, or a tram that comes over a crest has no room
    const Point &a = course[from], &b = course[to];
    const double length = std::max(1e-6, std::hypot(b.x - a.x, b.z - a.z));
    double worst = kOff;
    std::size_t at = from;
    for (std::size_t i = from + 1; i < to; ++i) {
        const Point& p = course[i];
        const double t = std::clamp(((p.x - a.x) * (b.x - a.x) + (p.z - a.z) * (b.z - a.z)) / (length * length), 0.0, 1.0);
        const double off = std::max(std::hypot(p.x - std::lerp(a.x, b.x, t), p.z - std::lerp(a.z, b.z, t)), std::abs(p.y - std::lerp(a.y, b.y, t)) * (kOff / kSag));
        if (off > worst) {
            worst = off;
            at = i;
        }
    }
    if (at != from) {
        add_pieces(course, from, at, ends);
        add_pieces(course, at, to, ends);
        return;
    }
    ends.push_back(to);
}

}  // namespace

std::vector<TramPole> tram_poles(const Survey& s, const Ground& g) {
    std::vector<TramPole> all;
    for (const Course& c : s.courses) {
        for (float at = kEvery / 2; has_wire(c) && at < c.length(); at += kEvery) {
            const Metres p = c.at(at).at, ahead = c.ahead(at);
            if (!g.cover.has(column(p.x), column(p.z)) || std::ranges::any_of(s.junctions, [&](const Junction& j) { return distance(j.at, p) < 20; })) {
                continue;
            }
            const Point wire = wire_at(s, c, at);
            // On the left of its own track, away from the other one.
            for (float out = 2; out < 12; out += 0.5f) {
                const int x = column(p.x + ahead.z * out), z = column(p.z - ahead.x * out);
                if (!g.cover.has(x, z)) {
                    break;
                }
                int foot = 0;
                if (c.storey == 0) {
                    const Cover cover = g.cover.at(x, z);
                    const Near* other = s.storeys.at(0).find(Sort::tram, x, z);
                    if (cover == Cover::building || near_house(g, x, z)) {
                        break;
                    }
                    if ((other != nullptr && std::abs(other->side) < 2) || cover == Cover::water || cover == Cover::road || cover == Cover::lane || cover == Cover::train || cover == Cover::tram) {
                        continue;
                    }
                    foot = g.y_on(x, z);
                } else {
                    const Near* road = s.storeys.at(c.storey).find(Sort::road, x, z);
                    if (out < c.half_at(at) + 1 || (road != nullptr && road->out <= 0.5f)) {
                        continue;
                    }
                    foot = column(rail_top(s, c, at)) + 1;
                }
                const int top = column(wire.y) + 1;
                if (underside(s, c.storey, x, z, rail_top(s, c, at)) > top) {  // otherwise the bridge itself holds the wire
                    all.push_back({x, foot, z, top, wire.x, wire.y, wire.z, c.storey == 0});
                }
                break;
            }
        }
    }
    return all;
}

std::vector<WireSpan> tram_wires(const Survey& s, const Ground& g) {
    std::vector<WireSpan> all;
    const auto add = [&](const Point& a, const Point& b, SpanKind kind) {
        constexpr double kShortest = 0.5;
        const int x = column((a.x + b.x) / 2), z = column((a.z + b.z) / 2);
        if (x >= s.x0 && z >= s.z0 && x < s.x0 + region_size && z < s.z0 + region_size && std::hypot(b.x - a.x, b.y - a.y, b.z - a.z) >= kShortest) {
            all.push_back({a.x, a.y, a.z, b.x, b.y, b.z, kind});
        }
    };
    const auto known = [&](Metres p) { return p.x >= s.x0 - kMargin && p.z >= s.z0 - kMargin && p.x < s.x0 + region_size + kMargin && p.z < s.z0 + region_size + kMargin; };
    for (const Course& c : s.courses) {
        // From one pole's place to the next, whether or not a pole stands there, so that both regions of a border cut alike.
        for (float from = 0; has_wire(c) && from < c.length();) {
            const float next = from == 0 ? kEvery / 2 : from + kEvery, to = next + 1 > c.length() ? c.length() : next;
            if (known(c.at(from).at) && known(c.at(to).at)) {
                constexpr float kStride = 2;
                const int strides = std::max(1, static_cast<int>(std::ceil((to - from) / kStride)));
                std::vector<Point> course;
                for (int i = 0; i <= strides; ++i) {
                    course.push_back(wire_at(s, c, std::lerp(from, to, static_cast<float>(i) / static_cast<float>(strides))));
                }
                // The wire ends at the wall of a depot: inside it hangs from a roof that is not known here.
                for (std::size_t first = 0; first < course.size();) {
                    std::size_t beyond = first;
                    while (beyond < course.size() && !indoors(s, course[beyond])) {
                        ++beyond;
                    }
                    if (beyond > first + 1) {
                        std::vector<std::size_t> ends;
                        add_pieces(course, first, beyond - 1, ends);
                        std::size_t last = first;
                        for (const std::size_t end : ends) {
                            add(course[last], course[end], SpanKind::contact);
                            last = end;
                        }
                    }
                    first = beyond + 1;
                }
            }
            from = to;
        }
    }
    for (const TramPole& p : tram_poles(s, g)) {
        add({p.x + 0.5, p.top + 0.5, p.z + 0.5}, {p.wire_x, p.wire_y, p.wire_z}, SpanKind::holder);
    }
    return all;
}

}  // namespace real
