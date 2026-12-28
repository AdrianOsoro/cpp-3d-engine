#include "metro/layout.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/noise.hpp"

namespace metro {

namespace {

constexpr int kFarStreet = 2 * kBlock;  // the streets this far from the middle also leave the city

bool is_through(int line) { return line == kMiddle || line == kMiddle - kFarStreet || line == kMiddle + kFarStreet; }

// The first and last cell of block number n between its streets. Numbers -1 and 6 are the outskirts.
std::pair<int, int> span(int n) {
    const auto kerb = [](int line) { return line == kMiddle ? kBoulevardKerb : kKerb; };
    const int a = kFirst + n * kBlock, b = a + kBlock;
    return {n < 0 ? 0 : a + kerb(a) + 1, n >= kBlocks ? region_size - 1 : b - kerb(b) - 1};
}

Plot plot_at(const CitySite& site, int i, int k, Dir front) {
    const auto [x0, x1] = span(i);
    const auto [z0, z1] = span(k);
    const int ox = site.region_x * region_size, oz = site.region_z * region_size;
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

const std::array<StreetLine, 7>& street_lines() {
    static const std::array<StreetLine, 7> kLines = [] {
        std::array<StreetLine, 7> all{};
        for (int n = 0; n < 7; ++n) {
            const int line = kFirst + n * kBlock;
            const bool through = is_through(line);
            all[static_cast<std::size_t>(n)] = {line, through ? 0 : kFirst - kKerb, through ? region_size - 1 : kLast + kKerb, line == kMiddle};
        }
        return all;
    }();
    return kLines;
}

StreetHere street_at(int across, int along) {
    const int n = (across + kBlock / 2) / kBlock - 1;
    if (n < 0 || n >= 7) {
        return {};
    }
    const StreetLine& street = street_lines()[static_cast<std::size_t>(n)];
    if (along < street.from || along > street.to) {
        return {};
    }
    return {across - street.line, street.boulevard};
}

std::vector<Lane> lanes(const CitySite& site) {
    struct Offset {
        double at, width;
    };
    static constexpr std::array kStreet{Offset{2, 3}};
    static constexpr std::array kWide{Offset{3.5, 4}, Offset{8, 3}};
    const double ox = site.region_x * region_size + 0.5, oz = site.region_z * region_size + 0.5, y = site.ground + 1;
    std::vector<Lane> found;
    for (const StreetLine& s : street_lines()) {
        const auto add = [&](const Offset& o) {
            // Heading south, right is west; heading east, right is south.
            found.push_back({ox + s.line - o.at, oz + s.from, ox + s.line - o.at, oz + s.to, Dir::south, y, o.width, s.boulevard});
            found.push_back({ox + s.line + o.at, oz + s.to, ox + s.line + o.at, oz + s.from, Dir::north, y, o.width, s.boulevard});
            found.push_back({ox + s.from, oz + s.line + o.at, ox + s.to, oz + s.line + o.at, Dir::east, y, o.width, s.boulevard});
            found.push_back({ox + s.to, oz + s.line - o.at, ox + s.from, oz + s.line - o.at, Dir::west, y, o.width, s.boulevard});
        };
        if (s.boulevard) {
            std::ranges::for_each(kWide, add);
        } else {
            std::ranges::for_each(kStreet, add);
        }
    }
    return found;
}

std::vector<Pavement> pavements(const CitySite& site) {
    const double ox = site.region_x * region_size + 0.5, oz = site.region_z * region_size + 0.5, y = site.ground + 1;
    std::vector<Pavement> found;
    for (const StreetLine& s : street_lines()) {
        // Lamps and trees stand outside the pavement, so all three rows are free to walk; this is the middle one.
        const double at = s.kerb() - 1;
        for (const double side : {-at, at}) {
            found.push_back({ox + s.line + side, oz + s.from, ox + s.line + side, oz + s.to, y});
            found.push_back({ox + s.from, oz + s.line + side, ox + s.to, oz + s.line + side, y});
        }
    }
    return found;
}

std::vector<Crossing> crossings(const CitySite& site) {
    std::vector<Crossing> found;
    for (const StreetLine& ns : street_lines()) {
        for (const StreetLine& ew : street_lines()) {
            found.push_back({site.region_x * region_size + ns.line + 0.5, site.region_z * region_size + ew.line + 0.5, site.ground + 1.0, ns.road(), ew.road()});
        }
    }
    return found;
}

std::string_view name_of(BlockUse use) {
    static constexpr std::array<std::string_view, 27> kNames{
        "plaza", "towers", "flats", "houses", "park", "school", "mall", "car park", "hospital", "emergency", "supermarket", "fuel", "hotel", "library",
        "station", "construction", "industry", "worship", "stadium", "allotments", "pitches", "cottages", "wood", "paddock", "orchard", "pond", "solar"};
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

std::vector<CityBlock> city_blocks(const CitySite& site, std::uint64_t seed) {
    Rng rng(hash_at(stream_seed(seed, "city blocks"), site.region_x, 0, site.region_z));
    std::array<std::array<std::optional<BlockUse>, kBlocks>, kBlocks> uses{};
    std::array<std::array<std::optional<Dir>, kBlocks>, kBlocks> fronts{};
    const auto at = [&](int i, int k) -> std::optional<BlockUse>& { return uses[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)]; };
    const auto front_at = [&](int i, int k) -> std::optional<Dir>& { return fronts[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)]; };

    // The shopping centre stands with its back to its car park, and a footbridge joins them over the street.
    {
        const Dir out = static_cast<Dir>(rng.pick(0, 3));
        const int along = rng.pick(1, 4);
        const int i = out == Dir::east ? 4 : out == Dir::west ? 1 : along, k = out == Dir::south ? 4 : out == Dir::north ? 1 : along;
        at(i, k) = BlockUse::mall;
        at(i + dx(out), k + dz(out)) = BlockUse::car_park;
        front_at(i, k) = front_at(i + dx(out), k + dz(out)) = opposite(out);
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
    place(BlockUse::park, 2, quiet);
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
            blocks.push_back({i, k, *at(i, k), plot_at(site, i, k, front), (rng.bits() & ~std::uint64_t{1}) | version});
        }
    }

    // The outskirts face the outermost streets. Neighbours never share a use.
    static constexpr std::array kEdge{BlockUse::cottages, BlockUse::allotments, BlockUse::wood, BlockUse::pitches, BlockUse::cottages, BlockUse::paddock,
                                      BlockUse::orchard, BlockUse::pond, BlockUse::cottages, BlockUse::solar, BlockUse::wood};
    std::size_t next = static_cast<std::size_t>(rng.pick(0, static_cast<int>(kEdge.size()) - 1));
    // A railway station may take most of the first or last block of a side (see country/terminus.hpp), so nobody lives there.
    const auto edge = [&](int i, int k, Dir front) {
        const int n = i < 0 || i >= kBlocks ? k : i;
        const BlockUse use = kEdge[next++ % kEdge.size()];
        blocks.push_back({i, k, n == 0 || n == kBlocks - 1 ? BlockUse::orchard : use, plot_at(site, i, k, front), rng.bits()});
    };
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
        blocks.push_back({i, k, BlockUse::wood, plot_at(site, i, k, front), rng.bits()});  // no street reaches the corners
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

std::vector<ParkingBay> parking_bays(const CitySite& site, std::uint64_t seed) {
    std::vector<ParkingBay> all;
    for (const CityBlock& block : city_blocks(site, seed)) {
        for (const ParkingBay& bay : bays_of(block, site.ground)) {
            all.push_back(bay);
        }
    }
    return all;
}

}  // namespace metro
