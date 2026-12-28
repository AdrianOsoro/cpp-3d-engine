#include "metro/layout.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <utility>

#include "core/noise.hpp"

namespace metro {

namespace {

constexpr int kStreets = kBlocks + 1;
constexpr int line_of(int street) { return kFirst + street * kBlock; }
constexpr bool is_boulevard(int street) { return line_of(street) == kMiddle; }
constexpr int road_of(int street) { return is_boulevard(street) ? kBoulevard : kRoad; }
constexpr int kerb_of(int street) { return is_boulevard(street) ? kBoulevardKerb : kKerb; }

// The first and last cell of block number n between its streets. Numbers -1 and 6 are the outskirts. Out there, blocks
// share the ground of a street that does not go on: they meet at its middle line.
std::pair<int, int> span(int n, const std::array<bool, kStreets>& there) {
    const int first = n < 0 ? 0 : there[static_cast<std::size_t>(n)] ? line_of(n) + kerb_of(n) + 1 : line_of(n) + 1;
    const int last = n >= kBlocks ? region_size - 1 : there[static_cast<std::size_t>(n + 1)] ? line_of(n + 1) - kerb_of(n + 1) - 1 : line_of(n + 1);
    return {first, last};
}

Plot plot_at(const StreetPlan& plan, int i, int k, Dir front) {
    static constexpr std::array<bool, kStreets> kAll{true, true, true, true, true, true, true};
    const auto along = [&](int other, Dir before, Dir after) -> const std::array<bool, kStreets>& {
        return other < 0 ? plan.exits.on[static_cast<std::size_t>(before)] : other >= kBlocks ? plan.exits.on[static_cast<std::size_t>(after)] : kAll;
    };
    const auto [x0, x1] = span(i, along(k, Dir::north, Dir::south));
    const auto [z0, z1] = span(k, along(i, Dir::west, Dir::east));
    const int ox = plan.site.region_x * region_size, oz = plan.site.region_z * region_size;
    return {ox + x0, oz + z0, ox + x1, oz + z1, front};
}

// 0 in the middle four blocks, 1 round them, 2 at the edge.
int ring_of(int i, int k) { return static_cast<int>(std::max(std::abs(i - 2.5), std::abs(k - 2.5))); }

// Faces the boulevard if it is next to one, otherwise the middle of the city.
Dir best_front(int i, int k, Rng& rng) {
    const Dir by_x = i < 3 ? Dir::east : Dir::west, by_z = k < 3 ? Dir::south : Dir::north;
    const bool near_x = i == 2 || i == 3, near_z = k == 2 || k == 3;
    if (near_x != near_z) {
        return near_x ? by_x : by_z;
    }
    return rng.chance(0.5) ? by_x : by_z;
}

}  // namespace

CityExits city_exits(const Atlas& atlas, const CitySite& site) {
    CityExits exits;
    for (const CityExit& exit : atlas.exits(site.region_x, site.region_z)) {
        if (exit.line >= kFirst && exit.line <= kLast && (exit.line - kFirst) % kBlock == 0) {
            exits.at(exit.side, (exit.line - kFirst) / kBlock) = true;
        }
    }
    return exits;
}

namespace {

// Joins blocks, turns some streets into one-way ones, bends one and lays roundabouts. Buses need the outermost streets
// but one and all between the third and the fifth, so those stay as they are.
void vary(StreetPlan& plan) {
    Rng rng(hash_at(stream_seed(plan.seed, "street plan"), plan.site.region_x, 0, plan.site.region_z));
    const auto piece = [&](bool ns, int street, int part) -> Piece& {
        return (ns ? plan.north_south_pieces : plan.east_west_pieces)[static_cast<std::size_t>(street)][static_cast<std::size_t>(part)];
    };
    const bool north = rng.chance(0.5);
    const Avenue avenue{rng.chance(0.5) ? 1 : 4, north ? 0 : kBlocks - 1, rng.chance(0.5)};
    plan.avenue = avenue;
    piece(true, avenue.west, avenue.row + 1) = avenue.falls_east ? Piece::bend_low : Piece::bend_high;
    piece(true, avenue.west + 1, avenue.row + 1) = avenue.falls_east ? Piece::bend_high : Piece::bend_low;

    // On the other side of the city two blocks are joined.
    const Dir far_side = north ? Dir::south : Dir::north;
    static constexpr std::array kInner{1, 2, 4, 5};
    const int start = rng.pick(0, 3);
    for (int n = 0; n < 4; ++n) {
        const int street = kInner[static_cast<std::size_t>((start + n) % 4)];
        if (!plan.exits.at(far_side, street)) {  // a street that goes on outside stays whole
            piece(true, street, north ? kBlocks : 1) = Piece::none;
            break;
        }
    }
    // A pair of one-way streets in the west and two more joined blocks in the east, or the other way round.
    const bool west = rng.chance(0.5), swap = rng.chance(0.5);
    for (int n = 0; n < 2; ++n) {
        piece(false, 2, west ? 1 + n : kBlocks - n) = swap ? Piece::one_way_back : Piece::one_way_onwards;
        piece(false, 4, west ? 1 + n : kBlocks - n) = swap ? Piece::one_way_onwards : Piece::one_way_back;
    }
    piece(false, rng.chance(0.5) ? 2 : 4, west ? kBlocks : 1) = Piece::none;

    const bool falling = rng.chance(0.5);
    for (const auto& [column, row] : {std::pair{0, falling ? 0 : kBlocks}, std::pair{kBlocks, falling ? kBlocks : 0}}) {
        // Only where roads come in from outside; otherwise the street just turns there.
        plan.roundabouts[static_cast<std::size_t>(column)][static_cast<std::size_t>(row)] = std::ranges::count(plan.arms(column, row), true) > 2;
    }
}

// Whether a piece reaches the crossing before it, or the one after it.
bool reaches_low(Piece p) { return p != Piece::none && p != Piece::bend_high; }
bool reaches_high(Piece p) { return p != Piece::none && p != Piece::bend_low; }

}  // namespace

StreetPlan street_plan(const CitySite& site, std::uint64_t seed, const CityExits& exits) {
    StreetPlan plan{site, seed, exits, {}, {}};
    for (int n = 0; n < kStreets; ++n) {
        const auto street = [&](Dir before, Dir after) {
            return StreetLine{line_of(n), exits.at(before, n) ? 0 : kFirst - kRoad, exits.at(after, n) ? region_size - 1 : kLast + kRoad, is_boulevard(n)};
        };
        plan.north_south[static_cast<std::size_t>(n)] = street(Dir::north, Dir::south);
        plan.east_west[static_cast<std::size_t>(n)] = street(Dir::west, Dir::east);
        for (const bool ns : {true, false}) {
            auto& pieces = (ns ? plan.north_south_pieces : plan.east_west_pieces)[static_cast<std::size_t>(n)];
            pieces.fill(Piece::street);
            pieces.front() = exits.at(ns ? Dir::north : Dir::west, n) ? Piece::street : Piece::none;
            pieces.back() = exits.at(ns ? Dir::south : Dir::east, n) ? Piece::street : Piece::none;
        }
    }
    vary(plan);
    return plan;
}

StreetPlan street_plan(const Atlas& atlas, const CitySite& site) { return street_plan(site, atlas.seed(), city_exits(atlas, site)); }

StreetHere StreetPlan::on(const std::array<StreetLine, kStreets>& streets, const Pieces& pieces, int across, int along) {
    const int n = (across + kBlock / 2) / kBlock - 1, crossing = (along + kBlock / 2) / kBlock - 1;
    if (n < 0 || n >= kStreets) {
        return {};
    }
    const StreetLine& street = streets[static_cast<std::size_t>(n)];
    const auto& own = pieces[static_cast<std::size_t>(n)];
    const auto piece = [&](int part) { return own[static_cast<std::size_t>(part)]; };
    bool here = false;
    if (crossing >= 0 && crossing < kStreets && std::abs(along - line_of(crossing)) <= road_of(crossing)) {
        here = reaches_high(piece(crossing)) || reaches_low(piece(crossing + 1));
    } else {
        const int part = along < kFirst ? 0 : (along - kFirst) / kBlock + 1;
        const Piece p = piece(part);
        here = p == Piece::bend_low    ? along - line_of(part - 1) <= road_of(part - 1) + kMouth
               : p == Piece::bend_high ? line_of(part) - along <= road_of(part) + kMouth
                                       : p != Piece::none;
    }
    return here ? StreetHere{across - street.line, street.boulevard} : StreetHere{};
}

std::array<bool, 4> StreetPlan::arms(int column, int row) const {
    const auto &ns = north_south_pieces[static_cast<std::size_t>(column)], &ew = east_west_pieces[static_cast<std::size_t>(row)];
    std::array<bool, 4> found{};
    found[static_cast<std::size_t>(Dir::north)] = reaches_high(ns[static_cast<std::size_t>(row)]);
    found[static_cast<std::size_t>(Dir::south)] = reaches_low(ns[static_cast<std::size_t>(row + 1)]);
    found[static_cast<std::size_t>(Dir::west)] = reaches_high(ew[static_cast<std::size_t>(column)]);
    found[static_cast<std::size_t>(Dir::east)] = reaches_low(ew[static_cast<std::size_t>(column + 1)]);
    return found;
}

std::vector<Run> runs(const StreetPlan& plan) {
    const double ox = plan.site.region_x * region_size, oz = plan.site.region_z * region_size;
    // From a crossing's middle to the edge of its roadway, along a street in the given direction.
    const auto edge = [&](int column, int row, bool ns) {
        return plan.roundabouts[static_cast<std::size_t>(column)][static_cast<std::size_t>(row)] ? kRing : road_of(ns ? row : column) + 0.5;
    };
    std::vector<Run> found;
    for (const bool ns : {true, false}) {
        for (int n = 0; n < kStreets; ++n) {
            for (int part = 0; part <= kStreets; ++part) {
                const Piece piece = (ns ? plan.north_south_pieces : plan.east_west_pieces)[static_cast<std::size_t>(n)][static_cast<std::size_t>(part)];
                if (piece != Piece::street && !is_one_way(piece)) {
                    continue;
                }
                const auto number = [&](int along) { return ns ? n * kStreets + along : along * kStreets + n; };
                const double from = part == 0 ? 0 : line_of(part - 1) + 0.5 + (ns ? edge(n, part - 1, true) : edge(part - 1, n, false));
                const double to = part == kStreets ? region_size : line_of(part) + 0.5 - (ns ? edge(n, part, true) : edge(part, n, false));
                const double across = line_of(n) + 0.5;
                found.push_back({ns ? std::vector<StreetPoint>{{ox + across, oz + from}, {ox + across, oz + to}} : std::vector<StreetPoint>{{ox + from, oz + across}, {ox + to, oz + across}}, piece,
                                 is_boulevard(n), part == 0 ? -1 : number(part - 1), part == kStreets ? -1 : number(part), ns ? Dir::south : Dir::east, ns ? Dir::north : Dir::west});
            }
        }
    }
    if (plan.avenue) {
        const Avenue& a = *plan.avenue;
        const int north = a.falls_east ? a.west : a.west + 1, south = a.falls_east ? a.west + 1 : a.west;
        const double x0 = line_of(north) + 0.5, x1 = line_of(south) + 0.5;
        const double z0 = line_of(a.row) + road_of(a.row) + 1, z1 = line_of(a.row + 1) - road_of(a.row + 1);
        const double begin = z0 + kMouth, end = z1 - kMouth;
        constexpr double kHandle = 26;
        Run run{{{ox + x0, oz + z0}}, Piece::street, false, north * kStreets + a.row, south * kStreets + a.row + 1, Dir::south, Dir::north};
        constexpr int kSteps = 96;
        for (int i = 0; i <= kSteps; ++i) {
            const double t = static_cast<double>(i) / kSteps, u = 1 - t, near = u * u * u + 3 * u * u * t, far = 1 - near;
            run.middle.push_back({ox + near * x0 + far * x1, oz + near * begin + far * end + 3 * u * u * t * kHandle - 3 * u * t * t * kHandle});
        }
        run.middle.push_back({ox + x1, oz + z1});
        found.push_back(std::move(run));
    }
    return found;
}

std::vector<Lane> lanes(const StreetPlan& plan) {
    struct Offset {
        double at, width;
    };
    static constexpr std::array kStreet{Offset{kLaneOfStreet, 3}};
    static constexpr std::array kWide{Offset{kLanesOfBoulevard[0], 4}, Offset{kLanesOfBoulevard[1], 3}};
    static constexpr std::array kOneWay{Offset{kOneWayLane, 4}};
    std::vector<Lane> found;
    const std::vector<Run> all = runs(plan);
    for (std::size_t n = 0; n < all.size(); ++n) {
        const Run& run = all[n];
        for (const bool onwards : {true, false}) {
            if (is_one_way(run.piece) && onwards != (run.piece == Piece::one_way_onwards)) {
                continue;
            }
            const std::vector<StreetPoint> middle = onwards ? run.middle : std::vector<StreetPoint>(run.middle.rbegin(), run.middle.rend());
            for (const Offset& o : is_one_way(run.piece) ? std::span<const Offset>(kOneWay) : run.boulevard ? std::span<const Offset>(kWide) : std::span<const Offset>(kStreet)) {
                Lane lane{{}, plan.site.ground + 1.0, o.width, run.boulevard, static_cast<int>(n), onwards};
                for (std::size_t i = 0; i < middle.size(); ++i) {
                    const StreetPoint &p = middle[i], &a = middle[i == 0 ? 0 : i - 1], &b = middle[std::min(i + 1, middle.size() - 1)];
                    const double length = std::hypot(b.x - a.x, b.z - a.z);
                    // Heading south, right is west: right of (x, z) is (-z, x).
                    const double right = o.at * kKerbSide / length;
                    lane.path.push_back({p.x - (b.z - a.z) * right, p.z + (b.x - a.x) * right});
                }
                found.push_back(std::move(lane));
            }
        }
    }
    return found;
}

std::vector<Exit> exits(const StreetPlan& plan) {
    const double ox = plan.site.region_x * region_size, oz = plan.site.region_z * region_size, y = plan.site.ground + 1;
    std::vector<Exit> found;
    for (const Dir out : all_dirs) {
        const bool ns = out == Dir::north || out == Dir::south;
        for (int n = 0; n < kStreets; ++n) {
            if (plan.exits.at(out, n)) {
                const StreetLine& s = (ns ? plan.north_south : plan.east_west)[static_cast<std::size_t>(n)];
                const double edge = out == Dir::south || out == Dir::east ? region_size : 0, across = s.line + 0.5;
                found.push_back({ox + (ns ? across : edge), oz + (ns ? edge : across), y, out, s.line, s.boulevard, s.road(), s.kerb()});
            }
        }
    }
    return found;
}

std::vector<Pavement> pavements(const StreetPlan& plan) {
    const double y = plan.site.ground + 1;
    std::vector<Pavement> found;
    // Lamps and trees stand outside the pavement, so all three rows are free to walk; this is the middle one. It goes on
    // over the crossings, to the pavement on the far side.
    for (const Run& run : runs(plan)) {
        if (run.middle.size() > 2) {
            continue;  // the avenue's own follow its bend
        }
        const bool ns = run.leaves == Dir::south;
        const StreetPoint &a = run.middle.front(), &b = run.middle.back();
        const double from = (ns ? a.z : a.x) - (run.from < 0 ? 0 : kKerb - kRoad), to = (ns ? b.z : b.x) + (run.to < 0 ? 0 : kKerb - kRoad);
        for (const double side : {-walking_line(run.boulevard), walking_line(run.boulevard)}) {
            found.push_back(ns ? Pavement{a.x + side, from, a.x + side, to, y} : Pavement{from, a.z + side, to, a.z + side, y});
        }
    }
    return found;
}

std::vector<Crossing> crossings(const StreetPlan& plan) {
    std::vector<Crossing> found;
    for (int i = 0; i < kStreets; ++i) {
        for (int k = 0; k < kStreets; ++k) {
            const std::array<bool, 4> arms = plan.arms(i, k);
            const Meeting kind = plan.roundabouts[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)] ? Meeting::roundabout
                                 : std::ranges::count(arms, true) > 2                                     ? Meeting::signals
                                                                                                          : Meeting::passes_through;
            found.push_back({plan.site.region_x * region_size + line_of(i) + 0.5, plan.site.region_z * region_size + line_of(k) + 0.5, plan.site.ground + 1.0, road_of(i), road_of(k), arms, kind});
        }
    }
    return found;
}

std::string_view name_of(BlockUse use) {
    static constexpr std::array<std::string_view, 29> kNames{
        "plaza", "towers", "flats", "houses", "park", "school", "mall", "car park", "hospital", "emergency", "supermarket", "fuel", "hotel", "library",
        "station", "construction", "industry", "worship", "stadium", "allotments", "pitches", "cottages", "wood", "paddock", "orchard", "pond", "solar", "green", "court"};
    return kNames[static_cast<std::size_t>(use)];
}

int Plot::x(int u, int v) const {
    switch (front) {
        case Dir::north: return x1 - u;
        case Dir::south: return x0 + u;
        case Dir::east: return x1 - v;
        case Dir::west: return x0 + v;
    }
    return x0;
}

int Plot::z(int u, int v) const {
    switch (front) {
        case Dir::north: return z0 + v;
        case Dir::south: return z1 - v;
        case Dir::east: return z1 - u;
        case Dir::west: return z0 + u;
    }
    return z0;
}

Plot Plot::part(int u0, int v0, int u1, int v1, int turned) const {
    const int ax = x(u0, v0), az = z(u0, v0), bx = x(u1, v1), bz = z(u1, v1);
    return {std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), turn(front, turned)};
}

std::vector<CityBlock> city_blocks(const StreetPlan& plan) {
    const CitySite& site = plan.site;
    const std::uint64_t seed = plan.seed;
    Rng rng(hash_at(stream_seed(seed, "city blocks"), site.region_x, 0, site.region_z));
    std::array<std::array<std::optional<BlockUse>, kBlocks>, kBlocks> uses{};
    std::array<std::array<std::optional<Dir>, kBlocks>, kBlocks> fronts{};
    const auto at = [&](int i, int k) -> std::optional<BlockUse>& { return uses[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)]; };
    const auto front_at = [&](int i, int k) -> std::optional<Dir>& { return fronts[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)]; };

    // The shopping centre stands with its back to its car park, and a footbridge joins them over the street.
    {
        const Dir out = static_cast<Dir>(rng.pick(0, 3));
        int along = rng.pick(1, 4);
        const auto takes_avenue = [&] { return plan.avenue && plan.avenue->west == along && plan.avenue->row == (out == Dir::north ? 0 : out == Dir::south ? kBlocks - 1 : -1); };
        while (takes_avenue()) {
            along = rng.pick(1, 4);
        }
        const int i = out == Dir::east ? 4 : out == Dir::west ? 1 : along, k = out == Dir::south ? 4 : out == Dir::north ? 1 : along;
        at(i, k) = BlockUse::mall;
        at(i + dx(out), k + dz(out)) = BlockUse::car_park;
        front_at(i, k) = front_at(i + dx(out), k + dz(out)) = opposite(out);
    }

    if (plan.avenue) {
        at(plan.avenue->west, plan.avenue->row) = BlockUse::green;
    }
    // Beside a court no block may face it: cars could not reach it from there.
    const auto turn_away = [&](int i, int k, bool from_side) {
        if (i >= 0 && k >= 0 && i < kBlocks && k < kBlocks && !front_at(i, k)) {
            front_at(i, k) = from_side ? (k < 3 ? Dir::south : Dir::north) : (i < 3 ? Dir::east : Dir::west);
        }
    };
    const auto is_whole = [](Piece p) { return p == Piece::street || is_one_way(p); };
    for (int street = 1; street < kBlocks; ++street) {
        for (int n = 0; n < kBlocks; ++n) {
            if (!is_whole(plan.north_south_pieces[static_cast<std::size_t>(street)][static_cast<std::size_t>(n + 1)])) {
                turn_away(street - 1, n, true);
                turn_away(street, n, true);
            }
            if (!is_whole(plan.east_west_pieces[static_cast<std::size_t>(street)][static_cast<std::size_t>(n + 1)])) {
                turn_away(n, street - 1, false);
                turn_away(n, street, false);
            }
        }
    }

    const auto beside = [&](int i, int k, BlockUse use) {
        return std::ranges::count_if(all_dirs, [&](Dir d) {
            const int a = i + dx(d), b = k + dz(d);
            return a >= 0 && b >= 0 && a < kBlocks && b < kBlocks && at(a, b) == use;
        });
    };
    // Gives each use the free block that suits it best, with some luck so that cities differ.
    const auto place = [&](BlockUse use, int ring, auto suits) {
        int best_i = -1, best_k = -1;
        double best = -1e9;
        for (int i = 0; i < kBlocks; ++i) {
            for (int k = 0; k < kBlocks; ++k) {
                const double luck = rng.unit();
                if (at(i, k) || ring_of(i, k) != ring) {
                    continue;
                }
                const double score = suits(i, k) + luck - 1.5 * static_cast<double>(beside(i, k, use));
                if (score > best) {
                    best = score, best_i = i, best_k = k;
                }
            }
        }
        at(best_i, best_k) = use;
    };
    const auto anywhere = [](int, int) { return 0.0; };
    const auto corner = [](int i, int k) { return (i == 0 || i == 5) && (k == 0 || k == 5) ? 1.0 : 0.0; };
    const auto by_boulevard = [](int i, int k) { return i == 2 || i == 3 || k == 2 || k == 3 ? 1.0 : 0.0; };

    place(BlockUse::plaza, 0, anywhere);
    for (int n = 0; n < 3; ++n) {
        place(BlockUse::towers, 0, anywhere);
    }
    place(BlockUse::library, 1, by_boulevard);
    place(BlockUse::hotel, 1, by_boulevard);
    place(BlockUse::hospital, 1, anywhere);
    place(BlockUse::park, 1, anywhere);
    place(BlockUse::worship, 1, anywhere);
    for (int n = 0; n < 3; ++n) {
        place(BlockUse::towers, 1, by_boulevard);
        place(BlockUse::flats, 1, anywhere);
    }
    place(BlockUse::industry, 2, corner);
    // The second works stands beside the first, so noise and lorries stay in one part of town.
    place(BlockUse::industry, 2, [&](int i, int k) { return 4.0 * static_cast<double>(beside(i, k, BlockUse::industry)); });
    place(BlockUse::station, 2, by_boulevard);
    place(BlockUse::fuel, 2, by_boulevard);
    place(BlockUse::fuel, 2, by_boulevard);
    place(BlockUse::emergency, 2, by_boulevard);
    place(BlockUse::stadium, 2, corner);
    place(BlockUse::construction, 2, anywhere);
    place(BlockUse::supermarket, 2, anywhere);
    const auto quiet = [&](int i, int k) { return -static_cast<double>(beside(i, k, BlockUse::industry) + beside(i, k, BlockUse::construction)); };
    place(BlockUse::school, 2, quiet);
    if (!plan.avenue) {
        place(BlockUse::park, 2, quiet);
    }
    place(BlockUse::flats, 2, anywhere);
    place(BlockUse::flats, 2, anywhere);
    for (int i = 0; i < kBlocks; ++i) {
        for (int k = 0; k < kBlocks; ++k) {
            if (!at(i, k)) {
                at(i, k) = BlockUse::houses;
            }
        }
    }

    std::vector<CityBlock> blocks;
    std::array<std::uint64_t, 32> met{};
    for (int i = 0; i < kBlocks; ++i) {
        for (int k = 0; k < kBlocks; ++k) {
            const Dir front = front_at(i, k) ? *front_at(i, k) : best_front(i, k, rng);
            // The lowest bit chooses between two versions of a place, so a second park or works differs from the first.
            const std::uint64_t version = met[static_cast<std::size_t>(*at(i, k))]++ % 2;
            blocks.push_back({i, k, *at(i, k), plot_at(plan, i, k, front), (rng.bits() & ~std::uint64_t{1}) | version});
        }
    }

    // Courts lie where a street was left out, open towards the outermost street.
    for (const bool ns : {true, false}) {
        for (int street = 1; street < kBlocks; ++street) {
            for (int n = 0; n < kBlocks; ++n) {
                if ((ns ? plan.north_south_pieces : plan.east_west_pieces)[static_cast<std::size_t>(street)][static_cast<std::size_t>(n + 1)] != Piece::none) {
                    continue;
                }
                const int across = line_of(street), from = line_of(n) + kerb_of(n) + 1, to = line_of(n + 1) - kerb_of(n + 1) - 1;
                const int ox = site.region_x * region_size, oz = site.region_z * region_size, half = kerb_of(street);
                const Plot plot = ns ? Plot{ox + across - half, oz + from, ox + across + half, oz + to, n < 3 ? Dir::north : Dir::south}
                                     : Plot{ox + from, oz + across - half, ox + to, oz + across + half, n < 3 ? Dir::west : Dir::east};
                blocks.push_back({ns ? street - 1 : n, ns ? n : street - 1, BlockUse::court, plot, rng.bits()});
            }
        }
    }

    // The outskirts face the outermost streets. Neighbours never share a use.
    static constexpr std::array kEdge{BlockUse::cottages, BlockUse::allotments, BlockUse::wood, BlockUse::pitches, BlockUse::cottages, BlockUse::paddock,
                                      BlockUse::orchard, BlockUse::pond, BlockUse::cottages, BlockUse::solar, BlockUse::wood};
    std::size_t next = static_cast<std::size_t>(rng.pick(0, static_cast<int>(kEdge.size()) - 1));
    const auto edge = [&](int i, int k, Dir front) { blocks.push_back({i, k, kEdge[next++ % kEdge.size()], plot_at(plan, i, k, front), rng.bits()}); };
    for (int n = 0; n < kBlocks; ++n) {
        edge(n, -1, Dir::south);
    }
    for (int n = 0; n < kBlocks; ++n) {
        edge(kBlocks, n, Dir::west);
    }
    for (int n = kBlocks - 1; n >= 0; --n) {
        edge(n, kBlocks, Dir::north);
    }
    for (int n = kBlocks - 1; n >= 0; --n) {
        edge(-1, n, Dir::east);
    }
    for (const auto& [i, k, front] : {std::tuple{-1, -1, Dir::south}, std::tuple{kBlocks, -1, Dir::south}, std::tuple{-1, kBlocks, Dir::north}, std::tuple{kBlocks, kBlocks, Dir::north}}) {
        blocks.push_back({i, k, BlockUse::wood, plot_at(plan, i, k, front), rng.bits()});
    }
    return blocks;
}

std::vector<HousePlot> house_plots(const CityBlock& block) {
    constexpr int kUsualWidth = 15;
    std::vector<HousePlot> plots;
    Rng rng(hash_at(block.seed, 1, 0, 0));
    const Plot& all = block.plot;
    const int width = all.width(), depth = all.depth();
    const int count = std::max(1, static_cast<int>(std::lround(static_cast<double>(width) / kUsualWidth)));
    const bool one_row = block.use == BlockUse::cottages;
    for (int row = 0; row < (one_row ? 1 : 2); ++row) {
        for (int n = 0; n < count; ++n) {
            const int u0 = n * width / count, u1 = (n + 1) * width / count - 1;
            const Plot plot = one_row ? all.part(u0, 0, u1, 33) : row == 0 ? all.part(u0, 0, u1, depth / 2 - 1) : all.part(u0, depth / 2, u1, depth - 1, 2);
            plots.push_back({plot, rng.chance(0.5), rng.bits()});
        }
    }
    return plots;
}

std::vector<ParkingBay> bays_of(const CityBlock& block, int ground) {
    std::vector<ParkingBay> bays;
    const Plot& p = block.plot;
    const int width = p.width(), depth = p.depth();
    // `u`, `v` is the bay's front left corner in the plot; `nose` counts quarter turns from facing the street.
    const auto add = [&](int u, int v, int across, int deep, int nose, BayKind kind, int h = 0) {
        const double x = (p.x(u, v) + p.x(u + across - 1, v + deep - 1)) / 2.0 + 0.5, z = (p.z(u, v) + p.z(u + across - 1, v + deep - 1)) / 2.0 + 0.5;
        const bool lengthwise = nose % 2 == 0;
        bays.push_back({x, ground + h + 1.0, z, turn(p.front, nose), kind, lengthwise ? deep : across, lengthwise ? across : deep});
    };
    const auto row = [&](int u0, int u1, int v, int nose, int h = 0, BayKind kind = BayKind::car) {
        for (int u = u0; u + 3 <= u1; u += 4) {
            add(u + 1, v, 3, 5, nose, kind, h);
        }
    };
    switch (block.use) {
        case BlockUse::car_park:
            for (int deck = 0; deck < kDecks; ++deck) {
                row(2, width - 11, 3, 0, deck * kDeck);
                row(2, width - 11, 15, 2, deck * kDeck);
                row(2, width - 11, 20, 0, deck * kDeck);
                row(2, width - 11, depth - 8, 2, deck * kDeck);
            }
            break;
        case BlockUse::supermarket:
            row(2, width - 3, 1, 0);
            row(2, width - 3, 13, 2);
            break;
        case BlockUse::hospital:
            add(4, 4, 4, 7, 0, BayKind::ambulance);
            add(9, 4, 4, 7, 0, BayKind::ambulance);
            row(width - 18, width - 2, 5, 2);
            break;
        case BlockUse::hotel:
            row(2, width - 3, depth - 6, 2);
            break;
        case BlockUse::school:
            add(7, 0, 11, 4, 1, BayKind::bus);
            add(width - 18, 0, 11, 4, 1, BayKind::bus);
            break;
        case BlockUse::station:
            for (int v = 4; v <= 20; v += 8) {
                add(8, v, 11, 4, 1, BayKind::bus);
                add(width - 19, v, 11, 4, 1, BayKind::bus);
            }
            break;
        case BlockUse::emergency:
            // The fire station faces the front street and the police station the one behind.
            for (int n = 0; n < 3; ++n) {
                add(4 + n * 7, 9, 5, 10, 0, BayKind::fire_engine);
            }
            for (int n = 0; n < 3; ++n) {
                add(2 + n * 4, depth - 8, 3, 5, 0, BayKind::police);
            }
            break;
        case BlockUse::fuel:
            for (const int island : {-9, 0, 9}) {
                for (const int side : {-4, 2}) {
                    add(width / 2 + island + side, 11, 3, 5, 0, BayKind::pump);
                }
            }
            row(2, 15, depth - 6, 2);
            break;
        case BlockUse::industry:
            for (int n = 0; n < 3; ++n) {
                add(5 + n * 9, 5, 4, 10, 2, BayKind::lorry);
            }
            break;
        case BlockUse::court:
            for (int v = 5; v <= 25; v += 4) {
                add(5, v, 5, 3, 1, BayKind::car);
            }
            break;
        case BlockUse::houses:
        case BlockUse::cottages:
            for (const HousePlot& house : house_plots(block)) {
                const Plot& own = house.plot;
                const int u = house.mirrored ? own.width() - 4 : 1;
                bays.push_back({(own.x(u, 1) + own.x(u + 2, 5)) / 2.0 + 0.5, ground + 1.0, (own.z(u, 1) + own.z(u + 2, 5)) / 2.0 + 0.5, opposite(own.front), BayKind::car, 5, 3});
            }
            break;
        default: break;
    }
    return bays;
}

std::vector<ParkingBay> kerb_bays(const StreetPlan& plan) {
    constexpr double kFromCrossing = 9;
    std::vector<ParkingBay> bays;
    for (const Run& run : runs(plan)) {
        if (!is_one_way(run.piece)) {
            continue;
        }
        const bool onwards = run.piece == Piece::one_way_onwards, ns = run.leaves == Dir::south;
        const Dir heading = onwards ? run.leaves : opposite(run.leaves);
        const StreetPoint &a = run.middle.front(), &b = run.middle.back();
        const double length = std::hypot(b.x - a.x, b.z - a.z);
        for (double along = kFromCrossing + 2.5; along + kFromCrossing < length; along += 6) {
            // Two blocks wide, on the side away from the lane's kerb.
            const double right = -2.5 * kKerbSide * (onwards ? 1 : -1);
            bays.push_back({(ns ? a.x - right : a.x + along), plan.site.ground + 1.0, (ns ? a.z + along : a.z + right), heading, BayKind::car, 5, 2});
        }
    }
    return bays;
}

std::vector<ParkingBay> parking_bays(const StreetPlan& plan) {
    std::vector<ParkingBay> all = kerb_bays(plan);
    for (const CityBlock& block : city_blocks(plan)) {
        for (const ParkingBay& bay : bays_of(block, plan.site.ground)) {
            all.push_back(bay);
        }
    }
    return all;
}

}  // namespace metro
