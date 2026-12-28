#include "interior/plan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

#include "core/noise.hpp"

namespace interior {

namespace detail {

struct RoomPlan {
    Purpose purpose;
    Cells cells;
    int unit = -1;
};
struct DoorPlan {
    int i, j;
    Dir way;           // from the corridor towards the private side
    int wide = 1;      // more than one for openings without a door
    Dir along = Dir::east;
    bool open = false;
    int unit = -1;
    bool front = false;
};
struct Layout {
    std::vector<RoomPlan> rooms;
    std::vector<DoorPlan> doors;
    Cells corridor;
};
// The storey as the planner sees it, in cells counted from (x0, z0).
struct Sheet {
    int x0 = 0, z0 = 0;
    Cells inside;    // floor that can be used
    Cells window;    // cells beside outer glass
    Cells balcony;   // cells before a balcony door
    Cells core;
    Cells open_way;  // the foot and head of stairs and the like: never a wall here
    int start_i = 0, start_j = 0;
};

}  // namespace detail

namespace {

using detail::DoorPlan;
using detail::Layout;
using detail::RoomPlan;
using detail::Sheet;
using enum Purpose;

constexpr double kNever = 1e9;

using Want = RoomWish;

Cells moved(const Cells& cells, Dir d) {
    Cells out;
    switch (d) {
        case Dir::east:
            for (std::size_t j = 0; j < Cells::most; ++j) {
                out.row[j] = cells.row[j] << 1;
            }
            break;
        case Dir::west:
            for (std::size_t j = 0; j < Cells::most; ++j) {
                out.row[j] = cells.row[j] >> 1;
            }
            break;
        case Dir::south:
            for (std::size_t j = 1; j < Cells::most; ++j) {
                out.row[j] = cells.row[j - 1];
            }
            break;
        case Dir::north:
            for (std::size_t j = 0; j + 1 < Cells::most; ++j) {
                out.row[j] = cells.row[j + 1];
            }
            break;
    }
    return out;
}

// Wall cells with `from` on one side and `to` right behind.
Cells between(const Cells& from, const Cells& to, const Cells& walls, Dir way) { return moved(from, way) & moved(to, opposite(way)) & walls; }

bool touch(const Cells& a, const Cells& b, const Cells& walls) {
    return std::ranges::any_of(all_dirs, [&](Dir d) { return !between(a, b, walls, d).none(); });
}

// Whether a rectangle of w by d fits somewhere.
bool holds(const Cells& cells, int w, int d) {
    Cells corner = cells;
    for (int n = 1; n < w; ++n) {
        for (std::size_t j = 0; j < Cells::most; ++j) {
            corner.row[j] &= cells.row[j] >> n;
        }
    }
    for (std::size_t j = 0; j + static_cast<std::size_t>(d) <= Cells::most; ++j) {
        std::uint64_t r = corner.row[j];
        for (int n = 1; n < d; ++n) {
            r &= corner.row[j + static_cast<std::size_t>(n)];
        }
        if (r != 0) {
            return true;
        }
    }
    return false;
}
bool holds_either(const Cells& cells, int a, int b) { return holds(cells, a, b) || holds(cells, b, a); }

std::vector<Cells> pieces_of(Cells cells) {
    std::vector<Cells> found;
    while (!cells.none()) {
        found.push_back(flood(first_of(cells), cells));
        cells = cells.without(found.back());
    }
    return found;
}

// Cells before column or row `line`.
Cells half(const Cells& cells, bool by_column, int line) {
    Cells out;
    for (int j = 0; j < Cells::most; ++j) {
        const auto r = static_cast<std::size_t>(j);
        out.row[r] = by_column ? cells.row[r] & ((std::uint64_t{1} << line) - 1) : j < line ? cells.row[r] : 0;
    }
    return out;
}

class Search {
public:
    Search(const Sheet& sheet, std::uint64_t seed) : s_(sheet), rng_(seed) {}

    // ---- Dividing one region among rooms ----

    // Cuts the region along straight lines until every want has a share of its size. False if that went wrong.
    bool divide(const Cells& region, std::vector<Want> wants, std::vector<RoomPlan>& out) {
        if (wants.empty()) {
            return true;
        }
        std::vector<Cells> parts = pieces_of(region);
        std::erase_if(parts, [](const Cells& c) { return c.count() < 5; });  // slivers become thicker walls
        if (parts.empty()) {
            return false;
        }
        if (parts.size() > 1) {
            if (parts.size() > wants.size()) {
                return false;
            }
            std::ranges::sort(wants, std::greater{}, &Want::area);
            std::vector<double> left;
            std::vector<std::vector<Want>> share(parts.size());
            double all = 0, asked = 0;
            for (const Cells& c : parts) {
                left.push_back(c.count());
                all += c.count();
            }
            for (const Want& w : wants) {
                asked += w.area;
            }
            for (std::size_t n = 0; n < wants.size(); ++n) {
                // Every piece needs somebody.
                const std::size_t rest = wants.size() - n, empty = static_cast<std::size_t>(std::ranges::count_if(share, [](const auto& v) { return v.empty(); }));
                std::size_t best = parts.size();
                for (std::size_t p = 0; p < parts.size(); ++p) {
                    if ((rest > empty || share[p].empty()) && (best == parts.size() || left[p] > left[best])) {
                        best = p;
                    }
                }
                share[best].push_back(wants[n]);
                left[best] -= wants[n].area * all / asked;
            }
            for (std::size_t p = 0; p < parts.size(); ++p) {
                if (!divide(parts[p], share[p], out)) {
                    return false;
                }
            }
            return true;
        }
        if (wants.size() == 1) {
            out.push_back({wants.front().purpose, parts.front()});
            return true;
        }
        for (std::size_t n = wants.size(); n > 1; --n) {
            std::swap(wants[n - 1], wants[static_cast<std::size_t>(rng_.pick(0, static_cast<int>(n) - 1))]);
        }
        const auto cut = static_cast<std::ptrdiff_t>(wants.size() == 2 ? 1 : rng_.pick(1, static_cast<int>(wants.size()) - 1));
        const std::vector<Want> low(wants.begin(), wants.begin() + cut), high(wants.begin() + cut, wants.end());
        double low_area = 0, all_area = 0;
        for (const Want& w : low) {
            low_area += w.area;
        }
        for (const Want& w : wants) {
            all_area += w.area;
        }
        const Cells& whole = parts.front();
        const Box box = bounds(whole);
        const bool by_column = rng_.chance(box.wide() >= box.deep() ? 0.8 : 0.2);
        const int first = by_column ? box.i0 + 1 : box.j0 + 1, last = by_column ? box.i1 : box.j1;
        const double wish = low_area / all_area * whole.count();
        // How much of the room, its windows and its balcony doors lies on every line.
        std::array<int, Cells::most> cells_on{}, glass_on{}, doors_on{};
        for (int j = box.j0; j <= box.j1; ++j) {
            const auto r = static_cast<std::size_t>(j);
            if (!by_column) {
                cells_on[r] = std::popcount(whole.row[r]);
                glass_on[r] = std::popcount(whole.row[r] & s_.window.row[r]);
                doors_on[r] = std::popcount(whole.row[r] & s_.balcony.row[r]) + (whole.row[r] & s_.open_way.row[r] ? 200 : 0);
                continue;
            }
            for (std::uint64_t left = whole.row[r]; left != 0; left &= left - 1) {
                const auto i = static_cast<std::size_t>(std::countr_zero(left));
                ++cells_on[i];
                glass_on[i] += static_cast<int>(s_.window.row[r] >> i & 1);
                doors_on[i] += static_cast<int>(s_.balcony.row[r] >> i & 1) + static_cast<int>(s_.open_way.row[r] >> i & 1) * 200;
            }
        }
        int line = -1, before_line = 0;
        const int all_cells = whole.count();
        double nearest = kNever;
        for (int at = by_column ? box.i0 : box.j0; at < last; ++at) {
            const auto n = static_cast<std::size_t>(at);
            const double off = std::abs(before_line - wish) / all_cells * 30 + 1.2 * glass_on[n] + 6 * doors_on[n] + rng_.unit();
            if (at >= first && off < nearest) {
                nearest = off;
                line = at;
            }
            before_line += cells_on[n];
        }
        if (line < 0) {
            return false;
        }
        const Cells before = half(whole, by_column, line), after = whole.without(half(whole, by_column, line + 1));
        return divide(before, low, out) && divide(after, high, out);
    }

    // ---- What a home needs ----

    struct Need {
        int a, b;         // must hold a rectangle of this size
        double window;    // how sorely it misses one
        double weight;    // how much its size matters
    };
    static Need need_of(Purpose p) {
        switch (p) {
            case living: case living_kitchen: return {4, 5, 40, 1.4};
            case studio: return {4, 5, 40, 1};
            case bedroom: return {3, 4, 18, 1.2};
            case child: case guest: return {3, 3, 14, 1};
            case kitchen: return {2, 4, 4, 1};
            case dining: return {3, 4, 5, 0.8};
            case bath: return {2, 3, 0, 1.2};
            case toilet: case laundry: return {2, 2, 0, 1};
            case hotel_room: return {3, 4, 10, 1};
            case suite: return {4, 5, 10, 1};
            case open_office: return {6, 6, 20, 1};
            case meeting: return {4, 5, 4, 1};
            case boss: return {4, 4, 12, 1};
            case server: case print_room: return {3, 3, -3, 1};
            case office_kitchen: case lounge: case reception: return {4, 4, 6, 0.8};
            case chamber: return {3, 3, 12, 1};
            case storehouse: return {2, 3, 0, 0.6};
            case hearth_kitchen: case parlour: case old_study: case smithy: case carpentry: case weaving: case pottery: case bakery: case cobbler: case apothecary: case old_shop: case tavern: return {3, 4, 8, 1};
            default: return {2, 3, 1, 0.7};
        }
    }

    // What it costs to pass through a room on the way to another one.
    static double through(Purpose p, Purpose to) {
        switch (p) {
            case hall: return 0.5;
            case living: case living_kitchen: return to == bath || to == toilet ? 5 : to == kitchen || to == dining ? 0 : 3;
            case open_office: return 1;
            case dining: return 3;
            case kitchen: return to == laundry || to == storage || to == dining ? 1 : 9;
            case studio: case hotel_room: case suite: return 0;
            case bedroom: return to == dressing ? 0 : to == bath ? 8 : 30;
            case study: case reception: case lounge: return 12;
            case parlour: case tavern: return 1;
            case old_shop: case hearth_kitchen: case apothecary: case bakery: return 2;
            case smithy: case carpentry: case weaving: case pottery: case cobbler: return 3;
            case chamber: case old_study: case storehouse: return 7;  // people did walk through each other's rooms
            default: return 70;
        }
    }

    // Lower is better. Fills in the doors.
    double judge(const Cells& region, std::vector<RoomPlan>& rooms, const std::vector<Want>& wants, const Cells& corridor, bool from_corridor, std::size_t entry, std::vector<DoorPlan>& doors) {
        Cells used;
        double cost = 0, share = 0, asked = 0;
        for (const RoomPlan& r : rooms) {
            used = used | r.cells;
            share += r.cells.count();
        }
        for (const Want& w : wants) {
            asked += w.area;
        }
        for (std::size_t n = 0; n < rooms.size(); ++n) {
            const RoomPlan& r = rooms[n];
            const Need need = need_of(r.purpose);
            const int area = r.cells.count();
            const Box box = bounds(r.cells);
            const auto want = std::ranges::find(wants, r.purpose, &Want::purpose);
            const double target = want == wants.end() ? area : want->area / asked * share;
            cost += need.weight * 9 * std::abs(std::log(area / target));
            cost += holds_either(r.cells, need.a, need.b) ? 0 : 35;
            if (r.purpose != hall) {
                cost += 14 * (1 - static_cast<double>(area) / (box.wide() * box.deep()));
                const double slim = static_cast<double>(std::max(box.wide(), box.deep())) / std::min(box.wide(), box.deep());
                cost += slim > 2 ? 7 * (slim - 2) : 0;
            }
            const int light = (r.cells & s_.window).count();
            cost += light == 0 ? need.window : light < 2 ? need.window * 0.4 : 0;
            const bool out = !(r.cells & s_.balcony).none();
            cost += !out ? 0 : r.purpose == living || r.purpose == living_kitchen || r.purpose == studio ? -9 : r.purpose == bath || r.purpose == toilet || r.purpose == hall ? 12 : 1;
        }
        const Cells walls = region.without(used);
        cost += 2.2 * (walls & s_.window).count() + 25 * (walls & s_.balcony).count() + 0.12 * walls.count() + 500 * (walls & s_.open_way).count();
        if (cost >= best_so_far_) {
            return kNever;
        }

        // The cheapest way from the way in to every room.
        const Cells all_walls = from_corridor ? spread(region, true).without(used).without(corridor) & s_.inside : walls;
        const std::size_t count = rooms.size();
        std::vector<double> far(count, kNever);
        std::vector<int> parent(count, -2);
        std::vector<bool> settled(count, false);
        for (std::size_t n = 0; n < count; ++n) {
            if (from_corridor ? touch(corridor, rooms[n].cells, all_walls) : n == entry) {
                far[n] = from_corridor ? 0.3 : 0;
                parent[n] = -1;
            }
        }
        for (std::size_t round = 0; round < count; ++round) {
            std::size_t at = count;
            for (std::size_t n = 0; n < count; ++n) {
                if (!settled[n] && (at == count || far[n] < far[at])) {
                    at = n;
                }
            }
            if (far[at] >= kNever) {
                return kNever;
            }
            settled[at] = true;
            for (std::size_t n = 0; n < count; ++n) {
                const double way = far[at] + through(rooms[at].purpose, rooms[n].purpose);
                if (!settled[n] && way < far[n] && touch(rooms[at].cells, rooms[n].cells, all_walls)) {
                    far[n] = way;
                    parent[n] = static_cast<int>(at);
                }
            }
        }
        for (const double f : far) {
            cost += f;
        }
        if (cost >= best_so_far_) {
            return kNever;
        }
        doors.clear();
        Cells solid = all_walls;
        for (std::size_t n = 0; n < count; ++n) {
            if (parent[n] == -1 && !from_corridor) {
                continue;
            }
            const Purpose to = rooms[n].purpose;
            const Cells& from_cells = parent[n] == -1 ? corridor : rooms[static_cast<std::size_t>(parent[n])].cells;
            const Purpose from = parent[n] == -1 ? Purpose::corridor : rooms[static_cast<std::size_t>(parent[n])].purpose;
            const bool together = (from == living && (to == kitchen || to == dining)) || (from == dining && to == kitchen) || (from == kitchen && to == dining) || (from == hall && to == living) ||
                                  to == open_office || to == reception || to == lounge;
            const auto door = door_between(from_cells, rooms[n].cells, solid, together ? (to == open_office ? 5 : 3) : 1);
            if (!door) {
                return kNever;
            }
            doors.push_back(*door);
            cost += door->open ? 0 : 0.2;
        }
        return cost;
    }

    // A place for a door, with wall on both sides of it and near the end of the shared wall, where it wastes least.
    std::optional<DoorPlan> door_between(const Cells& from, const Cells& to, Cells& walls, int most_wide) {
        std::optional<DoorPlan> best;
        double best_score = -kNever;
        for (const Dir way : all_dirs) {
            const Cells spots = between(from, to, walls, way);
            if (spots.none()) {
                continue;
            }
            const Dir along = way == Dir::north || way == Dir::south ? Dir::east : Dir::south;
            const Box box = bounds(spots);
            const double mid_i = (box.i0 + box.i1) / 2.0, mid_j = (box.j0 + box.j1) / 2.0;
            spots.each([&](int i, int j) {
                const auto wall = [&](int k) { return walls.has(i + dx(along) * k, j + dz(along) * k) || s_.core.has(i + dx(along) * k, j + dz(along) * k) || !s_.inside.has(i + dx(along) * k, j + dz(along) * k); };
                int wide = 1;
                while (wide < most_wide && spots.has(i + dx(along) * wide, j + dz(along) * wide)) {
                    ++wide;
                }
                double score = (wall(-1) ? 0 : -6) + (wall(wide) ? 0 : -6) + rng_.unit();
                score += wide * 1.5 + (wide == 1 ? 0.25 * std::min(4.0, std::hypot(i - mid_i, j - mid_j)) : 0);
                score -= s_.window.has(i, j) ? 5 : 0;
                if (score > best_score) {
                    best_score = score;
                    best = DoorPlan{i, j, way, wide, along, wide > 1};
                }
            });
        }
        if (best) {
            for (int k = 0; k < best->wide; ++k) {
                walls.remove(best->i + dx(best->along) * k, best->j + dz(best->along) * k);
            }
        }
        return best;
    }

    // ---- One flat ----

    struct Unit {
        std::vector<RoomPlan> rooms;
        std::vector<DoorPlan> doors;
        double cost = kNever;
    };

    // `ways_in` are the cells of the region where its front door may lead.
    Unit flat(const Cells& region, const Cells& ways_in, std::vector<Want> wants, double hall_chance, int tries) {
        Unit best;
        best_so_far_ = kNever;
        std::vector<std::pair<int, int>> entries;
        ways_in.each([&](int i, int j) { entries.emplace_back(i, j); });
        if (entries.empty()) {
            return best;
        }
        for (int n = 0; n < tries; ++n) {
            std::vector<RoomPlan> rooms;
            const auto [ei, ej] = rng_.of(entries);
            Cells rest = region;
            std::vector<Want> asked = wants;
            const bool with_hall = rng_.chance(hall_chance);
            if (with_hall) {
                // Either a passage leading in or a foyer along the wall; two wide, sometimes with a longer reach.
                const Dir way = rng_.of(all_dirs), side = turn(way, rng_.chance(0.5) ? 1 : -1);
                const int length = rng_.pick(3, 10), wide = rng_.chance(0.8) ? 2 : 3, back = rng_.pick(0, 2);
                Cells strip;
                for (int a = -back; a < length; ++a) {
                    for (int b = 0; b < wide; ++b) {
                        strip.add(ei + dx(way) * a + dx(side) * b, ej + dz(way) * a + dz(side) * b);
                    }
                }
                strip = strip & region;
                strip = flood(filled(ei, ej, ei, ej), strip);
                rooms.push_back({hall, strip});
                rest = region.without(spread(strip, true));
                asked.push_back({hall, static_cast<double>(std::clamp(region.count() / 11, 5, 14))});
            }
            if (!divide(rest, wants, rooms)) {
                continue;
            }
            std::size_t entry = 0;
            if (!with_hall) {
                entry = rooms.size();
                for (std::size_t r = 0; r < rooms.size(); ++r) {
                    const Purpose p = rooms[r].purpose;
                    if ((p == living || p == living_kitchen || p == studio || p == hotel_room || p == suite || p >= cottage) && !(rooms[r].cells & ways_in).none()) {
                        entry = r;
                    }
                }
                if (entry == rooms.size()) {
                    continue;
                }
            }
            std::vector<DoorPlan> doors;
            const double cost = judge(region, rooms, asked, {}, false, entry, doors);
            if (cost < best.cost) {
                std::swap(rooms[0], rooms[entry]);  // the way in comes first
                best = {std::move(rooms), std::move(doors), cost};
                best_so_far_ = cost;
            }
        }
        return best;
    }

    std::vector<Want> home_for(int area, Wealth wealth) {
        const double a = area;
        const bool wealthy = wealth == Wealth::rich;
        if (area < 48) {
            return {{studio, a - 8}, {bath, 7}};
        }
        if (area < 74) {
            return {{living_kitchen, a * 0.5}, {bedroom, a * 0.27}, {bath, 8}};
        }
        if (area < 105) {
            return {{living, a * 0.33}, {kitchen, a * 0.15}, {bedroom, a * 0.2}, {child, a * 0.15}, {bath, 9}};
        }
        if (area < 150) {
            std::vector<Want> wants{{living, a * 0.29}, {kitchen, a * 0.13}, {bedroom, a * 0.17}, {child, a * 0.13}, {rng_.chance(0.5) ? child : study, a * 0.1}, {bath, 10}};
            if (rng_.chance(0.6)) {
                wants.push_back({rng_.chance(0.5) ? toilet : laundry, 6});
            }
            return wants;
        }
        std::vector<Want> wants{{living, a * 0.26}, {kitchen, a * 0.12}, {dining, a * 0.1}, {bedroom, a * 0.14}, {child, a * 0.1}, {guest, a * 0.09}, {study, a * 0.08}, {bath, 12}, {laundry, 6}};
        if (area > 210 || wealthy) {
            wants.push_back({wealthy && area > 190 ? music : child, a * 0.1});
            wants.push_back({dressing, 10});
        }
        if (area > 280) {
            wants.push_back({home_gym, a * 0.07});
        }
        return wants;
    }

    // ---- The whole storey ----

    // A corridor from the stairs: a strip before them, perhaps wings to either side, perhaps round the back.
    Cells random_corridor(Use use) {
        const Box core = bounds(s_.core);
        Dir out = Dir::south;
        for (const Dir d : all_dirs) {
            if (s_.core.has(s_.start_i - dx(d), s_.start_j - dz(d))) {
                out = d;
            }
        }
        const bool along_i = dx(out) == 0;
        int depth = 0;
        while (s_.inside.has(s_.start_i + dx(out) * depth, s_.start_j + dz(out) * depth)) {
            ++depth;
        }
        const int strip = depth <= 5 ? depth : depth == 6 ? 1 : 2;
        const int lo = along_i ? core.i0 : core.j0, hi = along_i ? core.i1 : core.j1;       // along the front of the stairs
        const int face = along_i ? (out == Dir::south ? core.j1 : core.j0) : (out == Dir::east ? core.i1 : core.i0);
        const int behind = along_i ? (out == Dir::south ? core.j0 : core.j1) : (out == Dir::east ? core.i0 : core.i1);
        const int sign = dx(out) + dz(out);
        Cells corridor;
        // Fills cells `a0..a1` along the front, from `b0` to `b1` measured outwards from the face.
        const auto fill = [&](int a0, int a1, int b0, int b1) {
            for (int a = a0; a <= a1; ++a) {
                for (int b = b0; b <= b1; ++b) {
                    along_i ? corridor.add(a, face + sign * b) : corridor.add(face + sign * b, a);
                }
            }
        };
        const int back = std::abs(face - behind);  // how far the stairs reach inwards
        std::array<int, 2> kind{};
        for (int side = 0; side < 2; ++side) {
            kind[static_cast<std::size_t>(side)] = rng_.pick(0, 3);
        }
        const bool ring = use == Use::offices ? rng_.chance(0.5) : rng_.chance(0.3);
        int from = lo, to = hi;
        for (int side = 0; side < 2; ++side) {
            // A landing that fills the whole depth before the stairs does not also run on sideways.
            const int k = ring ? 1 : depth <= 5 ? kind[static_cast<std::size_t>(side)] % 2 : kind[static_cast<std::size_t>(side)];
            const int reach = k == 2 ? 40 : k == 3 ? rng_.pick(2, 12) : k == 1 ? 2 : rng_.pick(-(hi - lo) / 2, 0);
            (side == 0 ? from : to) += side == 0 ? -reach : reach;
            if (k == 1) {
                const int beyond = ring ? 2 : rng_.pick(-2, 3);
                side == 0 ? fill(lo - 2, lo - 1, -back - beyond, strip) : fill(hi + 1, hi + 2, -back - beyond, strip);
            }
        }
        fill(from, to, 1, strip);
        if (ring) {
            fill(lo - 2, hi + 2, -back - 2, -back - 1);
        }
        corridor.add(s_.start_i, s_.start_j);
        corridor = (corridor & s_.inside).without(s_.core);
        return flood(filled(s_.start_i, s_.start_j, s_.start_i, s_.start_j), corridor);
    }

    Layout storey(Use use, Wealth wealth, bool first_floor) {
        return use == Use::offices ? offices(first_floor) : flats(use, wealth);
    }

    Layout flats(Use use, Wealth wealth) {
        const double target = use == Use::penthouse ? 330 : wealth == Wealth::rich ? 150 : wealth == Wealth::plain ? 100 : 66;
        const Cells usable = s_.inside.without(s_.core);
        struct Division {
            Cells corridor;
            std::vector<Cells> units;
            double cost = kNever;
        };
        std::vector<Division> found;
        constexpr int kTries = 70;
        constexpr std::size_t kFinalists = 3;
        for (int n = 0; n < kTries; ++n) {
            Division d;
            d.corridor = random_corridor(use);
            const Cells ring = spread(d.corridor, true);
            const Cells rest = usable.without(ring);
            if (rest.none()) {
                continue;
            }
            const int count = std::clamp(static_cast<int>(std::lround(rest.count() / target + rng_.range(-0.5, 0.7))), 1, 12);
            std::vector<RoomPlan> shares;
            if (!divide(rest, std::vector<Want>(static_cast<std::size_t>(count), Want{living, 1}), shares)) {
                continue;
            }
            Cells used = d.corridor;
            for (const RoomPlan& share : shares) {
                used = used | share.cells;
            }
            const Cells walls = usable.without(used);
            d.cost = 0.22 * d.corridor.count() + 1.5 * (walls & s_.window).count() + 25 * (walls & s_.balcony).count() + 0.1 * walls.count();
            for (const RoomPlan& share : shares) {
                const int area = share.cells.count();
                const Box box = bounds(share.cells);
                if (!touch(d.corridor, share.cells, walls)) {
                    d.cost = kNever;
                    break;
                }
                d.cost += area * 0.16 * std::abs(std::log(area / target)) + (area < 26 ? 14 : 0);
                d.cost += (share.cells & s_.window).count() < 3 ? 20 : 0;
                d.cost += 14 * (1 - static_cast<double>(area) / (box.wide() * box.deep()));
                d.cost += holds_either(share.cells, 5, 6) ? 0 : 18;
                d.units.push_back(share.cells);
            }
            if (d.cost < kNever) {
                found.push_back(std::move(d));
            }
        }
        std::ranges::sort(found, {}, &Division::cost);
        found.resize(std::min(found.size(), kFinalists));
        Layout best;
        double best_cost = kNever;
        for (const Division& d : found) {
            Layout layout;
            layout.corridor = d.corridor;
            double cost = d.cost;
            Cells used = d.corridor;
            for (const Cells& unit : d.units) {
                used = used | unit;
            }
            Cells walls = usable.without(used);
            int number = 0;
            for (const Cells& unit : d.units) {
                Cells ways_in;
                for (const Dir way : all_dirs) {
                    ways_in = ways_in | moved(between(d.corridor, unit, walls, way), way);
                }
                Unit home;
                const int area = unit.count();
                if (area >= 26) {
                    const double hall_chance = area < 48 ? 0.05 : area < 74 ? 0.4 : 0.85;
                    std::vector<Want> wants = home_for(area, wealth);
                    home = flat(unit, ways_in, wants, hall_chance, area < 80 ? 90 : 160);
                    // Too odd a shape for so many rooms: ask for fewer.
                    while (home.cost >= 120 && wants.size() > 2) {
                        wants.erase(wants.begin() + static_cast<std::ptrdiff_t>(wants.size()) - 2);
                        Unit simpler = flat(unit, ways_in, wants, hall_chance, 60);
                        if (simpler.cost < home.cost) {
                            home = std::move(simpler);
                        }
                    }
                }
                if (home.rooms.empty()) {
                    home.rooms.push_back({area < 26 ? storage : studio, unit});
                    home.cost = area < 26 ? 10 : 80;
                }
                const auto front = door_between(d.corridor, home.rooms.front().cells, walls, 1);
                if (!front) {
                    cost += 400;
                    continue;
                }
                DoorPlan door = *front;
                door.front = true;
                door.unit = number;
                layout.doors.push_back(door);
                cost += home.cost;
                for (RoomPlan& r : home.rooms) {
                    r.unit = number;
                    layout.rooms.push_back(r);
                }
                for (DoorPlan& inner : home.doors) {
                    inner.unit = number;
                    layout.doors.push_back(inner);
                }
                ++number;
            }
            cost /= std::max(1, number);
            if (cost < best_cost) {
                best_cost = cost;
                best = std::move(layout);
            }
        }
        if (best.corridor.none()) {
            best.corridor = usable;
        }
        return best;
    }

    Layout offices(bool first_floor) {
        const Cells usable = s_.inside.without(s_.core);
        Layout best;
        double best_cost = kNever;
        for (int n = 0; n < 40; ++n) {
            const Cells corridor = random_corridor(Use::offices);
            const Cells rest = usable.without(spread(corridor, true));
            const double a = rest.count();
            std::vector<Want> wants{{open_office, a * (n % 3 == 0 ? 0.3 : 0.45)}, {meeting, 28}};
            if (first_floor) {
                wants.push_back({reception, 45});
            }
            const std::array<Want, 9> kMore{{{office_kitchen, 26}, {boss, 26}, {print_room, 12}, {open_office, a * 0.2}, {server, 15}, {lounge, 34}, {meeting, 24}, {boss, 22}, {open_office, a * 0.15}}};
            double asked = 0;
            for (const Want& w : wants) {
                asked += w.area;
            }
            for (const Want& w : kMore) {
                if (asked + w.area * 0.6 < a * 0.9) {
                    wants.push_back(w);
                    asked += w.area;
                }
            }
            if (rest.none()) {
                continue;
            }
            for (int k = 0; k < 5; ++k) {
                std::vector<RoomPlan> rooms;
                std::vector<DoorPlan> doors;
                if (!divide(rest, wants, rooms)) {
                    continue;
                }
                best_so_far_ = best_cost;
                const double cost = judge(rest, rooms, wants, corridor, true, 0, doors) + 0.15 * corridor.count();
                if (cost < best_cost) {
                    best_cost = cost;
                    best.rooms = std::move(rooms);
                    best.doors = std::move(doors);
                    best.corridor = corridor;
                }
            }
        }
        if (best.corridor.none()) {
            best.corridor = usable;
        }
        return best;
    }

private:
    const Sheet& s_;
    Rng rng_;
    double best_so_far_ = kNever;
};

// Finds the walls round `start`. Nothing may stand on the storey yet.
Sheet look(const Blocks& blocks, int floor, int start_x, int start_z, const std::optional<Storey>& storey) {
    constexpr int kReach = 63, kSpan = 2 * kReach + 1;
    std::vector<bool> seen(static_cast<std::size_t>(kSpan * kSpan), false);
    std::vector<std::pair<int, int>> cells{{start_x, start_z}};
    const auto mark = [&](int x, int z) { return seen[static_cast<std::size_t>((z - start_z + kReach) * kSpan + x - start_x + kReach)]; };
    const auto in_core = [&](int x, int z) { return storey && x >= storey->core_x0 && x <= storey->core_x1 && z >= storey->core_z0 && z <= storey->core_z1; };
    mark(start_x, start_z) = true;
    int x0 = start_x, x1 = start_x, z0 = start_z, z1 = start_z;
    for (std::size_t n = 0; n < cells.size(); ++n) {
        const auto [x, z] = cells[n];
        x0 = std::min(x0, x), x1 = std::max(x1, x), z0 = std::min(z0, z), z1 = std::max(z1, z);
        for (const Dir d : all_dirs) {
            const int nx = x + dx(d), nz = z + dz(d);
            if (std::abs(nx - start_x) >= kReach || std::abs(nz - start_z) >= kReach || mark(nx, nz) || in_core(nx, nz)) {
                continue;
            }
            if (blocks.at(nx, floor + 1, nz) == Matter::air && blocks.at(nx, floor + 2, nz) == Matter::air && blocks.at(nx, floor, nz) != Matter::air) {
                mark(nx, nz) = true;
                cells.emplace_back(nx, nz);
            }
        }
    }
    Sheet sheet;
    sheet.x0 = std::max(x0 - 1, start_x - 60);
    sheet.z0 = std::max(z0 - 1, start_z - 60);
    sheet.start_i = start_x - sheet.x0;
    sheet.start_j = start_z - sheet.z0;
    for (const auto& [x, z] : cells) {
        const int i = x - sheet.x0, j = z - sheet.z0;
        sheet.inside.add(i, j);
        for (const Dir d : all_dirs) {
            const Matter low = blocks.at(x + dx(d), floor + 1, z + dz(d)), high = blocks.at(x + dx(d), floor + 2, z + dz(d));
            if (low == Matter::door && !in_core(x + dx(d), z + dz(d)) && (x != start_x || z != start_z)) {
                sheet.balcony.add(i, j);
            } else if (low == Matter::glass || high == Matter::glass) {
                sheet.window.add(i, j);
            }
        }
    }
    if (storey) {
        for (int z = storey->core_z0; z <= storey->core_z1; ++z) {
            for (int x = storey->core_x0; x <= storey->core_x1; ++x) {
                sheet.core.add(x - sheet.x0, z - sheet.z0);
            }
        }
    }
    return sheet;
}

std::uint64_t shape_of(const Sheet& sheet) {
    std::uint64_t h = mix_bits(static_cast<std::uint64_t>(sheet.start_i * 64 + sheet.start_j));
    for (const Cells* cells : {&sheet.inside, &sheet.window, &sheet.balcony, &sheet.core}) {
        for (const std::uint64_t r : cells->row) {
            h = mix_bits(h ^ r);
        }
    }
    return h;
}

}  // namespace

Planner::Planner(World& world, Manner manner, Wealth wealth, std::uint64_t seed) : world_(world), blocks_(world), wording_(world), manner_(manner), wealth_(wealth), seed_(seed) {}
Planner::~Planner() = default;

StoreyPlan Planner::plan_storey(const Storey& storey, Use use) {
    const Sheet sheet = look(blocks_, storey.floor, storey.start_x, storey.start_z, storey);
    // Neighbours above each other differ, but a building repeats itself, as buildings do.
    constexpr int kPlans = 3;
    const int variant = storey.number % kPlans;
    const std::uint64_t key = mix_bits(shape_of(sheet) ^ static_cast<std::uint64_t>(variant * 16 + static_cast<int>(use) * 2 + (storey.first ? 1 : 0)));
    std::unique_ptr<Layout>& layout = known_[key];
    if (!layout) {
        layout = std::make_unique<Layout>(Search(sheet, mix_bits(key ^ seed_)).storey(use, wealth_, storey.first));
    }
    return build(sheet, *layout, storey.floor, storey.height, use, static_cast<std::uint64_t>(storey.number), {});
}

StoreyPlan Planner::plan_home(int floor, int height, int inside_x, int inside_z, Use use, std::uint64_t salt) {
    const Sheet sheet = look(blocks_, floor, inside_x, inside_z, std::nullopt);
    const std::uint64_t key = mix_bits(shape_of(sheet) ^ (0x40e + salt % 2 * 2 + static_cast<std::uint64_t>(use)));
    std::unique_ptr<Layout>& layout = known_[key];
    if (!layout) {
        layout = std::make_unique<Layout>();
        Search search(sheet, mix_bits(key ^ seed_));
        const Cells way_in = filled(sheet.start_i, sheet.start_j, sheet.start_i, sheet.start_j);
        const int area = sheet.inside.count();
        Search::Unit unit;
        if (use == Use::hotel) {
            const double bath_area = area > 60 ? 12 : 7;
            unit = search.flat(sheet.inside, way_in, {{area > 60 ? suite : hotel_room, area - bath_area}, {bath, bath_area}}, 0, 120);
        } else {
            unit = search.flat(sheet.inside, way_in, search.home_for(area, wealth_), area < 48 ? 0.05 : 0.7, 200);
        }
        if (unit.rooms.empty()) {
            unit.rooms.push_back({use == Use::hotel ? hotel_room : studio, sheet.inside});
        }
        for (RoomPlan& r : unit.rooms) {
            r.unit = 0;
        }
        layout->rooms = std::move(unit.rooms);
        layout->doors = std::move(unit.doors);
    }
    return build(sheet, *layout, floor, height, use, salt, {});
}

StoreyPlan Planner::plan_floor(const HouseFloor& house, const Taste& taste, std::uint64_t salt) {
    Sheet sheet = look(blocks_, house.floor, house.start_x, house.start_z, std::nullopt);
    for (const Vec3& at : house.open_way) {
        sheet.open_way.add(at.x - sheet.x0, at.z - sheet.z0);
    }
    sheet.open_way.add(sheet.start_i, sheet.start_j);
    sheet.balcony = {};  // a back door is no balcony
    Layout layout;
    Search search(sheet, mix_bits(hash_at(seed_, house.floor, static_cast<int>(salt), 9)));
    const Cells way_in = filled(sheet.start_i, sheet.start_j, sheet.start_i, sheet.start_j);
    constexpr double kBad = 90;
    Search::Unit unit;
    std::vector<RoomWish> rooms = house.rooms;
    for (; rooms.size() > 1; rooms.pop_back()) {
        Search::Unit next = search.flat(sheet.inside, way_in, rooms, house.hall, 120);
        if (next.cost < kBad) {
            unit = std::move(next);
            break;
        }
    }
    if (unit.rooms.empty()) {
        unit.rooms.push_back({rooms.front().purpose, sheet.inside});
    }
    for (RoomPlan& r : unit.rooms) {
        r.unit = 0;
    }
    layout.rooms = std::move(unit.rooms);
    layout.doors = std::move(unit.doors);
    return build(sheet, layout, house.floor, house.height, Use::flats, salt, {&taste, &house.open_way, house.under_roof});
}

StoreyPlan Planner::build(const Sheet& sheet, const Layout& layout, int floor, int height, Use use, std::uint64_t salt, const Finish& finish) {
    StoreyPlan plan;
    const std::uint64_t seed = mix_bits(seed_ ^ mix_bits(salt));
    int units = 0;
    Cells rooms = layout.corridor, doorways;
    for (const RoomPlan& r : layout.rooms) {
        rooms = rooms | r.cells;
        units = std::max(units, r.unit + 1);
    }
    // Every household has a taste of its own; a firm has one for the whole floor, a hotel one for all of it.
    std::vector<Taste> tastes;
    for (int n = 0; n < std::max(1, units); ++n) {
        const std::uint64_t own = use == Use::hotel ? seed_ : hash_at(seed, n, 1, 0);
        const auto manner = use != Use::hotel && use != Use::offices && own % 3 == 0 ? static_cast<Manner>(own / 3 % 6) : manner_;
        tastes.push_back(finish.taste != nullptr ? *finish.taste : taste_for(manner, wealth_, own));
    }
    const Taste common = finish.taste != nullptr ? *finish.taste : taste_for(manner_, wealth_, seed_);
    const auto taste_of = [&](int unit) -> const Taste& { return unit < 0 ? (use == Use::offices ? tastes.front() : common) : tastes[static_cast<std::size_t>(unit)]; };

    for (const DoorPlan& d : layout.doors) {
        for (int k = 0; k < d.wide; ++k) {
            doorways.add(d.i + dx(d.along) * k, d.j + dz(d.along) * k);
        }
    }
    // Walls. Between desks and meeting rooms they are glass.
    const Cells walls = sheet.inside.without(sheet.core).without(rooms);
    const BlockId glass = world_.id("glass");
    Cells closed;
    for (const RoomPlan& r : layout.rooms) {
        if (r.purpose == server || r.purpose == print_room || r.purpose == office_kitchen || r.purpose == toilet) {
            closed = closed | r.cells;
        }
    }
    const Cells beside_closed = spread(closed, true);
    const BlockId partition = wording_.block("$p", common, Dir::north, false);
    walls.each([&](int i, int j) {
        const bool see_through = use == Use::offices && !beside_closed.has(i, j);
        BlockId wall = see_through ? glass : partition;
        if (!see_through && use != Use::offices) {
            // The household on this side chose the colour; where two meet, and along the corridor, the house did.
            int unit = -1;
            bool shared = false;
            for (const RoomPlan& r : layout.rooms) {
                if (spread(r.cells, true).has(i, j)) {
                    shared = shared || (unit >= 0 && unit != r.unit);
                    unit = r.unit;
                }
            }
            if (unit >= 0 && !shared && !spread(layout.corridor, true).has(i, j)) {
                wall = wording_.block("$p", taste_of(unit), Dir::north, false);
            }
        }
        constexpr int kRafters = 14;
        for (int h = doorways.has(i, j) ? 3 : 1; h < height + (finish.under_roof ? kRafters : 0); ++h) {
            if (world_.get(sheet.x0 + i, floor + h, sheet.z0 + j) == air) {
                world_.set(sheet.x0 + i, floor + h, sheet.z0 + j, wall);
            } else if (h >= height) {
                break;
            }
        }
    });
    for (const DoorPlan& d : layout.doors) {
        if (d.open) {
            continue;
        }
        const int x = sheet.x0 + d.i, z = sheet.z0 + d.j;
        const Taste& taste = taste_of(d.front ? -1 : d.unit);
        // It hinges where the wall runs on.
        const bool lower = !walls.has(d.i + dx(turn(d.way, -1)), d.j + dz(turn(d.way, -1)));
        world_.set(x, floor + 1, z, wording_.block(lower ? "$w_door[facing=$i,half=lower,hinge=right,open=false,powered=false]" : "$w_door[facing=$i,half=lower,hinge=left,open=false,powered=false]", taste, d.way, false));
        world_.set(x, floor + 2, z, wording_.block(lower ? "$w_door[facing=$i,half=upper,hinge=right,open=false,powered=false]" : "$w_door[facing=$i,half=upper,hinge=left,open=false,powered=false]", taste, d.way, false));
        if (d.front) {
            plan.front_doors.push_back({x, floor + 1, z, opposite(d.way), d.unit});
        }
    }

    const auto fit = [&](Purpose purpose, const Cells& cells, int unit, std::uint64_t own, std::vector<Vec3> clear) {
        const Box box = bounds(cells);
        if (box.i1 < 0) {
            return;
        }
        Cells shape;
        cells.each([&](int i, int j) { shape.add(i - box.i0, j - box.j0); });
        const Room room{sheet.x0 + box.i0, sheet.z0 + box.j0, sheet.x0 + box.i1, sheet.z0 + box.j1, floor, height, purpose, &shape, std::move(clear), use != Use::offices};
        const Furnished done = furnish_room(blocks_, wording_, room, taste_of(unit), own);
        plan.rooms.push_back({purpose, done.stand, unit, done.open});
    };
    if (!layout.corridor.none()) {
        std::vector<Vec3> clear{{sheet.x0 + sheet.start_i, floor + 1, sheet.z0 + sheet.start_j}};
        for (const FrontDoor& d : plan.front_doors) {
            world_.set_if_air(d.x + dx(d.out), d.y, d.z + dz(d.out), wording_.block("$d_carpet", tastes[static_cast<std::size_t>(d.unit)], Dir::north, false));  // door mats
        }
        fit(corridor, layout.corridor, -1, hash_at(seed, 0, 2, 0), std::move(clear));
    }
    int n = 0;
    for (const RoomPlan& r : layout.rooms) {
        std::vector<Vec3> clear = finish.keep_clear != nullptr ? *finish.keep_clear : std::vector<Vec3>{};
        if (layout.corridor.none()) {
            clear.push_back({sheet.x0 + sheet.start_i, floor + 1, sheet.z0 + sheet.start_j});
        }
        fit(r.purpose, r.cells, r.unit, hash_at(seed, ++n, 3, 0), std::move(clear));
    }
    return plan;
}

}  // namespace interior
