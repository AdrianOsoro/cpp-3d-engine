// All houses that have no file of their own: the slices that were measured, one on the other, with fronts by rule. How high and wide everything is was measured; what is on it was not.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <ranges>
#include <string>

#include "engine/tools/smooth_street/fronts.hpp"
#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

// These have a file of their own, or none: the last is the building site's shed, see square.cpp, and before it come the roofs of the tram stops.
constexpr std::array<std::int64_t, 15> kElsewhere{804817, 819362, 815722, 806667, 805928, 805929, 816359, 816815, 812338, 817391, 804834, 804835, 803791, 802351, 814434};

constexpr Point kCrossing{3, -12.5};
constexpr double kRich = 210;        // from the crossing: nearer than this, windows have their frames and sills
constexpr float kParapet = 0.85F;

struct StreetWall {  // that stands on the ground and can have a shop
    std::int64_t structure;
    Point from, into;
    std::vector<std::pair<float, std::string>> names;  // where along it, and who is there
};
using ShopWalls = std::vector<StreetWall>;

std::string key_of(Point a, Point b) { return std::format("{:.2f} {:.2f} {:.2f} {:.2f}", a.x, a.z, b.x, b.z); }

// Metres to the kerb of a street with lanes; an alley does not count.
double to_kerb(const Land& land, Point at) {
    double out = 100;
    for (const auto& road : land.roads()) {
        if (road.lanes > 0 && at.x > road.least.x - 30 && at.x < road.most.x + 30 && at.z > road.least.z - 30 && at.z < road.most.z + 30) {
            out = std::min(out, distance_to_line(road.line, false, at) - road.half);
        }
    }
    return out;
}

class Builder {
public:
    Builder(Town& to, const MapCut& cut, const Land& land) : to_(to), land_(land), beside_(cut) {
        for (const Slice& s : cut.slices) {
            if (s.kind == "Structure" && std::ranges::find(kElsewhere, s.structure) == kElsewhere.end()) {
                houses_[s.structure].push_back(&s);
            }
        }
        find_shops(cut);
    }
    void build() {
        for (const auto& [structure, slices] : houses_) {
            const double away = std::ranges::min(slices | std::views::transform([](const Slice* s) { return length(middle_of(s->outline) - kCrossing); }));
            if (away > kHousesTo) {
                continue;  // see outskirts.cpp
            }
            double high = 0;
            for (const Slice* const s : slices) {
                high = std::max(high, s->high - s->foot);
            }
            Built house{.name = std::format("house {}", structure), .solid = {}};
            const FrontStyle style = style_of(structure, high);
            for (const Slice* const s : slices) {
                build(house.solid, *s, style);
            }
            to_.built.push_back(std::move(house));
        }
    }

private:
    void find_shops(const MapCut& cut) {
        for (const auto& [structure, slices] : houses_) {
            for (const Slice* const s : slices) {
                const Line outline = tidy(s->outline);
                for (std::size_t i = 0; i < outline.size() && s->low <= s->foot + 0.5; ++i) {
                    const Point a = outline[i], b = outline[(i + 1) % outline.size()];
                    if (length(b - a) > 3) {
                        walls_.push_back({structure, a, b, {}});
                    }
                }
            }
        }
        for (const Thing& t : cut.things) {
            const bool sells = !t.word("shop").empty() || t.word("amenity") == "restaurant" || t.word("amenity") == "cafe" || t.word("amenity") == "fast_food" || t.word("amenity") == "bar" || t.word("amenity") == "bank" || t.word("amenity") == "pharmacy" || t.word("amenity") == "pub";
            std::string name = capitals(t.word("name"));
            if (t.line.size() != 1 || !sells || name.empty()) {
                continue;
            }
            StreetWall* best = nullptr;
            double least = 14;
            float place = 0;
            for (StreetWall& w : walls_) {
                const Point way = unit(w.into - w.from), d = t.line[0] - w.from;
                const double along_it = dot(d, way), in = -dot(d, right_of(way));
                if (along_it > 0 && along_it < length(w.into - w.from) && in > -2 && in + 1.5 < least && beside_.covered_to(w.from + way * along_it + right_of(way) * 0.7) < -500) {
                    least = in + 1.5, best = &w, place = static_cast<float>(along_it);
                }
            }
            if (best != nullptr) {
                best->names.emplace_back(place, std::move(name));
            }
        }
        for (std::size_t i = 0; i < walls_.size(); ++i) {
            by_place_.emplace(key_of(walls_[i].from, walls_[i].into), i);
        }
    }

    void build(Solid& to, const Slice& s, const FrontStyle& style) {
        const Line outline = tidy(s.outline);
        if (outline.empty()) {
            return;
        }
        std::vector<Line> holes;
        for (const Line& hole : s.holes) {
            if (Line own = tidy(hole); !own.empty()) {
                std::ranges::reverse(own);  // its walls look into it
                holes.push_back(std::move(own));
            }
        }
        const bool grounded = s.low <= s.foot + 0.5;
        double low = grounded ? s.low : s.low - static_cast<double>(kParapet) - 0.05;  // the roof below lies behind its parapet
        for (std::size_t i = 0; grounded && i < outline.size(); ++i) {
            low = std::min(low, land_.height(outline[i]) - 0.5);
        }
        const double high = s.high;
        const bool edge = high - s.low > 3;  // small things on roofs have none
        std::vector<bool> main(outline.size());
        for (std::size_t i = 0; i < outline.size(); ++i) {
            main[i] = wall(to, {outline[i], outline[(i + 1) % outline.size()]}, {low, high, s.low, grounded}, style, static_cast<std::uint32_t>(s.structure % 100'000) * 31 + static_cast<std::uint32_t>(i) + static_cast<std::uint32_t>(s.low * 7));
        }
        for (const Line& hole : holes) {
            walls(to, style.wall, hole, low, high);
        }
        const double roof = edge ? high - static_cast<double>(kParapet) : high;
        lid(to, Stuff::roof, outline, holes, roof);
        if (edge) {
            moulding(to, style.wall, outline, true, roof, {{0, kParapet}, {-0.25F, kParapet}, {-0.25F, 0}});
            cornice(to, outline, main, high, style);
        }
        plant(to, outline, holes, roof, high, style, static_cast<std::uint32_t>(s.structure % 100'000));
    }

    struct Heights {
        double low, high, floor;
        bool grounded;
    };
    // Returns whether it looks at a street, and shows what it has.
    bool wall(Solid& to, const std::array<Point, 2>& ends, const Heights& h, const FrontStyle& own, std::uint32_t seed) {
        const Point a = ends[0], b = ends[1], way = unit(b - a), out = right_of(way), middle = (a + b) * 0.5;
        const auto wide = static_cast<float>(length(b - a));
        const Front zero = front_along(a, b, 0);
        const auto blank = [&](float x0, float x1, double y0, double y1, Stuff stuff) {
            if (y1 - y0 > 0.01 && x1 - x0 > 0.01F) {
                const auto l = static_cast<float>(y0), t = static_cast<float>(y1);
                face(to, stuff, {zero(x0, l, 0), zero(x1, l, 0), zero(x1, t, 0), zero(x0, t, 0)});
            }
        };
        const double kerb = to_kerb(land_, middle + out * 0.5);
        const bool main = wide > 3 && kerb < 12;
        FrontStyle style = own;
        if (!main && own.pilasters) {  // the back of an old house is plain brick
            style.wall = style.between = own.wall == Stuff::front_brick || seed % 3 != 0 ? Stuff::front_brick : own.wall;
            style.bay = 4.2F, style.wide = 1.2F, style.tall = 1.7F, style.cornice = 0;
            style.pilasters = style.strings = style.hoods = false, style.arched = -1;
        }
        if (wide < 1.7F || h.high - h.floor < 3) {
            blank(0, wide, h.low, h.high, style.wall);
            return main;
        }
        // Where it stands on the ground a shop or a hall comes first.
        const double ground = h.grounded ? land_.height(middle + out * 0.5) : h.floor;
        const auto named = by_place_.find(key_of(a, b));
        const StreetWall* const shops = named == by_place_.end() ? nullptr : &walls_[named->second];
        const bool sells = h.grounded && wide > 3 && h.high - ground > static_cast<double>(style.shops) + 0.8 && (main || (shops != nullptr && !shops->names.empty())) && beside_.covered_to(middle + out * 0.7) < -500;
        const double first = sells ? ground + static_cast<double>(style.shops) : h.grounded ? ground + 0.3 : h.floor;
        const double top = h.high - static_cast<double>(std::max(kParapet, style.cornice * 1.15F));
        const int count = static_cast<int>(std::floor((top - first) / static_cast<double>(style.storey) + 0.15));
        if (count < 1) {
            blank(0, wide, sells ? first : h.low, h.high, style.wall);
        } else {
            style.storey = static_cast<float>((top - first) / count);
            style.tall = std::min(style.tall, style.storey - style.sill - 0.25F);
            const int bays = std::max(1, static_cast<int>(std::lround(wide / style.bay)));
            const float bay = wide / static_cast<float>(bays);
            const auto starts_at = [&](int i) {  // the first row that stands free of what is before it
                const double over = beside_.covered_to(a + way * (static_cast<double>(bay) * (i + 0.5)) + out * 0.7);
                return std::clamp(static_cast<int>(std::ceil((over - first) / static_cast<double>(style.storey))), 0, count);
            };
            for (int i = 0; i < bays;) {
                const int from = starts_at(i);
                int next = i + 1;
                while (next < bays && starts_at(next) == from) {
                    ++next;
                }
                const float x0 = static_cast<float>(i) * bay, x1 = static_cast<float>(next) * bay;
                const double y = first + from * static_cast<double>(style.storey);
                blank(x0, x1, sells ? first : h.low, y, style.wall);
                if (from < count) {
                    const int arched = style.arched < 0 ? -1 : count - 1 - style.arched - from;
                    windows(to, zero.moved(x0, static_cast<float>(y), 0), {.wide = x1 - x0, .bays = next - i, .count = count - from, .arched = arched, .rich = main && length(middle - kCrossing) < kRich, .seed = seed + static_cast<std::uint32_t>(i)}, style);
                }
                i = next;
            }
            blank(0, wide, top, h.high, style.wall);
        }
        if (main && length(middle - kCrossing) < kRich && style.wall != Stuff::tower_glass && style.wall != Stuff::tower_blue) {
            streaks(to, zero, 0, wide, static_cast<float>(h.high) - std::max(0.05F, style.cornice), std::min(3.5F, style.storey), 0.014F);
            if (!sells && h.grounded) {
                streaks(to, zero, 0, wide, static_cast<float>(ground), -0.9F, 0.014F);
            } else if (sells && top - first > 3) {
                for (const float x : {0.3F, wide - 0.3F}) {  // the rain's pipe, held to the wall every few metres
                    bar(to, style.wall, zero(x, static_cast<float>(first), 0.10F), zero(x, static_cast<float>(top), 0.10F), 0.05F, 8);
                    for (double y = first + 1; y < top; y += 2.4) {
                        box(to, Stuff::dark_steel, zero, {x - 0.07F, static_cast<float>(y), 0}, {x + 0.07F, static_cast<float>(y) + 0.05F, 0.16F}, kNoBack);
                    }
                }
            }
        }
        if (sells) {
            blank(0, wide, h.low, ground - 0.02, style.wall);
            lay_shops(to, zero.moved(0, static_cast<float>(ground), 0), wide, shops, style, main ? kerb : 0, seed);
        }
        return main;
    }

    void lay_shops(Solid& to, const Front& f, float wide, const StreetWall* who, const FrontStyle& style, double kerb, std::uint32_t seed) {
        constexpr float kUsual = 6.2F;
        const int units = std::max(1, static_cast<int>(std::lround(wide / kUsual)));
        const float unit_wide = wide / static_cast<float>(units);
        std::vector<std::string> names(static_cast<std::size_t>(units));
        if (who != nullptr) {
            for (const auto& [at, name] : who->names) {
                const int wanted = std::clamp(static_cast<int>(at / unit_wide), 0, units - 1);
                for (const int k : {wanted, wanted + 1, wanted - 1}) {
                    if (k >= 0 && k < units && names[static_cast<std::size_t>(k)].empty()) {
                        names[static_cast<std::size_t>(k)] = name;
                        break;
                    }
                }
            }
        }
        const auto room = static_cast<float>(kerb) - 0.7F;
        const float awning = style.awning && room > 1.4F && chance(seed, 30) < 0.85F ? std::min(room, 2.8F) : 0;
        for (int k = 0; k < units; ++k) {
            const std::string& name = names[static_cast<std::size_t>(k)];
            shop_front(to, f.moved(static_cast<float>(k) * unit_wide, 0, 0), {.wide = unit_wide, .high = style.shops, .awning = awning, .name = name, .seed = seed * 13 + static_cast<std::uint32_t>(k)}, style);
        }
        if (awning > 0 && length(Point{static_cast<double>(f.at.x), static_cast<double>(f.at.z)} - kCrossing) < 120) {
            constexpr Vec3 kCool{1.0F, 0.86F, 0.66F};
            for (float x = 4; x < wide; x += 9) {
                to_.lamps.push_back({.at = engine::Place{} + f(x, 2.9F, awning * 0.5F), .light = kCool * 0.55F, .reach = 7});
            }
        }
    }

    // Along the walls that look at a street, in one piece where several of them meet.
    static void cornice(Solid& to, const Line& outline, const std::vector<bool>& main, double high, const FrontStyle& style) {
        if (!(style.cornice > 0)) {
            return;
        }
        const Profile profile{{0, 0}, {0.10F, 0.06F}, {0.16F, 0.22F}, {0.42F, 0.34F}, {0.72F, 0.46F}, {0.78F, 0.70F}, {0.86F, 0.76F}, {0.86F, 0.86F}, {0, 1.0F}};
        Profile own = profile;
        for (auto& [x, y] : own) {
            x *= style.cornice * 0.8F, y *= style.cornice;
        }
        const double low = high - static_cast<double>(style.cornice) + 0.02;
        const std::size_t count = outline.size();
        if (std::ranges::all_of(main, std::identity{})) {
            moulding(to, style.trim, outline, true, low, own);
            return;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (!main[i] || main[(i + count - 1) % count]) {
                continue;
            }
            Line path{outline[i]};
            for (std::size_t k = i; main[k % count]; ++k) {
                path.push_back(outline[(k + 1) % count]);
            }
            moulding(to, style.trim, path, false, low, own);
        }
    }

    // What stands on a roof: the lift's room, tanks, and boxes that cool the house. Only where nothing else stands on it.
    void plant(Solid& to, const Line& outline, const std::vector<Line>& holes, double roof, double high, const FrontStyle& style, std::uint32_t seed) {
        constexpr double kSmallest = 90;
        const double area = area_of(outline);
        if (area < kSmallest || !holes.empty()) {
            return;
        }
        double u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9;
        for (const Point p : outline) {
            const double u = dot(p, kAlongFlinders), v = dot(p, kAlongSwanston);
            u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
        }
        const auto fits = [&](double u, double v, double half) {
            return std::ranges::all_of(std::array{in_grid(u - half, v - half), in_grid(u + half, v - half), in_grid(u + half, v + half), in_grid(u - half, v + half)}, [&](Point p) { return signed_distance(outline, p) < -0.6 && beside_.covered_to(p) < high + 0.1; });
        };
        const int tries = std::min(14, 2 + static_cast<int>(area / 60));
        std::vector<std::array<double, 2>> taken;
        for (int i = 0; i < tries; ++i) {
            const auto lot = [&](std::uint32_t kind) { return static_cast<double>(chance(seed + static_cast<std::uint32_t>(i) * 97 + static_cast<std::uint32_t>(high * 3), 500 + kind)); };
            const double u = std::lerp(u0, u1, lot(0)), v = std::lerp(v0, v1, lot(1));
            const bool room = i == 0 && area > 200;
            const double half = room ? 2.6 : 1.3;
            if (!fits(u, v, half) || std::ranges::any_of(taken, [&](const auto& t) { return std::hypot(t[0] - u, t[1] - v) < 4.5; })) {
                continue;
            }
            taken.push_back({u, v});
            const Front f = standing(u, v, roof);
            if (room) {
                const auto tall = static_cast<float>(2.6 + 1.2 * lot(2));
                box(to, style.wall, f, {-2.5F, 0, -1.9F}, {2.5F, tall, 1.9F}, kNoBottom | kNoTop), box(to, Stuff::roof, f, {-2.6F, tall, -2}, {2.6F, tall + 0.15F, 2}, kNoBottom);
                box(to, Stuff::dark_steel, f, {-0.5F, 0.1F, 1.9F}, {0.4F, 2.1F, 1.93F}, kNoBack);
            } else {
                coolers_.push_back({.at = f.at, .turn = lot(3) < 0.5 ? 0.3539F : 0.3539F + 1.5708F, .size = static_cast<float>(0.75 + 0.5 * lot(4))});
            }
        }
    }

public:
    void stand_coolers() {
        Stamp one{.name = "cooler", .solid = {}, .stands = std::move(coolers_)};
        const Front f{};
        box(one.solid, Stuff::white_paint, f, {-1.1F, 0.25F, -0.7F}, {1.1F, 1.55F, 0.7F});
        for (const float x : {-0.55F, 0.55F}) {
            turned(one.solid, Stuff::dark_steel, f.moved(x, 1.55F, 0), {{0.46F, 0}, {0.46F, 0.12F}, {0.40F, 0.12F}, {0, 0.05F}}, 14);
        }
        for (int i = 0; i < 5; ++i) {
            const float y = 0.4F + 0.21F * static_cast<float>(i);
            box(one.solid, Stuff::dark_steel, f, {-1.0F, y, 0.7F}, {1.0F, y + 0.1F, 0.72F}, kNoBack);
        }
        box(one.solid, Stuff::pole_concrete, f, {-1.0F, 0, -0.5F}, {-0.8F, 0.25F, 0.5F}, kNoBottom), box(one.solid, Stuff::pole_concrete, f, {0.8F, 0, -0.5F}, {1.0F, 0.25F, 0.5F}, kNoBottom);
        to_.stamps.push_back(std::move(one));
    }

private:
    Town& to_;
    const Land& land_;
    Neighbours beside_;
    std::map<std::int64_t, Slices> houses_;
    ShopWalls walls_;
    std::map<std::string, std::size_t> by_place_;
    std::vector<Stand> coolers_;
};

}  // namespace

void build_plain_houses(Town& to, const MapCut& cut, const Land& land) {
    Builder builder(to, cut, land);
    builder.build();
    builder.stand_coolers();
}

}  // namespace street
