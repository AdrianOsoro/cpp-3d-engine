// What fills the ground between the buildings: fences between back yards with sheds and washing lines, the fences and paved
// yards of schools, and petrol stations. The map has the outlines and the names; where exactly the rest stands is worked
// out from the free ground.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>

#include "core/noise.hpp"
#include "real/site.hpp"

namespace real::built {

namespace {

constexpr float kFenceLine = 4.2F;  // from the kerb: behind the footpath
constexpr float kBack = 10;         // a back yard starts this far from the kerb

bool one_of(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}

// The box round a line.
struct Box {
    int x0 = 1 << 30, z0 = 1 << 30, x1 = -(1 << 30), z1 = -(1 << 30);
    void take(int x, int z) { x0 = std::min(x0, x), z0 = std::min(z0, z), x1 = std::max(x1, x), z1 = std::max(z1, z); }
};
// Whether both regions of a border know all of a box, so that both come to the same result.
bool both_know(const Box& b) {
    const auto sure = [](int low, int high) {
        const int line = static_cast<int>(std::floor(static_cast<double>(high) / region_size)) * region_size;
        return line <= low || (high - line < kMargin && line - low <= kMargin);
    };
    return sure(b.x0, b.x1) && sure(b.z0, b.z1);
}

// Which colour a company's stations have.
std::pair<std::string_view, std::string_view> livery(std::string_view name) {
    struct Livery {
        std::string_view name, main, second;
    };
    static constexpr std::array<Livery, 11> kLiveries{{{"Shell", "yellow_concrete", "red_concrete"}, {"BP", "green_concrete", "yellow_concrete"}, {"7-Eleven", "orange_concrete", "green_concrete"}, {"Caltex", "red_concrete", "cyan_concrete"},
                                                       {"Ampol", "blue_concrete", "red_concrete"}, {"Mobil", "blue_concrete", "red_concrete"}, {"Liberty", "blue_concrete", "white_concrete"}, {"United", "blue_concrete", "red_concrete"},
                                                       {"Coles", "red_concrete", "white_concrete"}, {"Metro", "green_concrete", "white_concrete"}, {"APCO", "red_concrete", "blue_concrete"}}};
    for (const Livery& l : kLiveries) {
        if (name.contains(l.name)) {
            return {l.main, l.second};
        }
    }
    return {"red_concrete", "white_concrete"};
}

class Grounds {
public:
    Grounds(World& world, const Tile& tile, const Field& field)
        : world_(world), tile_(tile), field_(field), x0_(tile.region_x * region_size - kMargin), z0_(tile.region_z * region_size - kMargin) {
        constexpr std::size_t kCount = static_cast<std::size_t>(kTileSide) * kTileSide;
        taken_.assign(kCount, 0);
        school_.assign(kCount, 0);
        home_.assign(kCount, -1);
        off_.assign(kCount, kFar);
        for (const Way& way : tile.ways) {
            if (!way.tunnel) {
                along(way);
            }
        }
        for (const Area& a : tile.areas) {
            switch (a.kind) {
                case AreaKind::residential:
                case AreaKind::sand:
                    break;
                case AreaKind::school:
                    fill(a.outline, [&](std::size_t at) { school_[at] = 1, taken_[at] |= kUsed; });
                    break;
                default: fill(a.outline, [&](std::size_t at) { taken_[at] |= kUsed; });
            }
        }
    }

    void back_yards() {
        find_homes();
        // Over the whole tile, margin included, so that both regions of a border see the same yards.
        std::vector<std::uint8_t> fence(home_.size(), 0);  // which kind stands there, counted from 1
        for (int z = z0_ + 1; z < z0_ + kTileSide - 1; ++z) {
            for (int x = x0_ + 1; x < x0_ + kTileSide - 1; ++x) {
                const int here = home_[at(x, z)];
                if (here == -1 || off_[at(x, z)] == 0 || !free(x, z) || field_.street(x, z) < kFenceLine + 3) {
                    continue;
                }
                int other = -1;
                for (int a = -1; a <= 1; ++a) {
                    for (int b = -1; b <= 1; ++b) {
                        const int next = home_[at(x + a, z + b)];
                        if (next != -1 && next != here && number(next) < number(here)) {
                            other = next;
                        }
                    }
                }
                if (other != -1) {
                    fence[at(x, z)] = static_cast<std::uint8_t>(1 + hash_at(static_cast<std::uint64_t>(number(here)), static_cast<int>(number(other) & 0xFFFFFF), 5, 1) % kPalings.size());
                }
            }
        }
        const std::vector<std::uint8_t> gate = garden_gates(fence);
        for (int z = world_.z0(); z < world_.z0() + region_size; ++z) {
            for (int x = world_.x0(); x < world_.x0() + region_size; ++x) {
                if (const std::size_t n = at(x, z); gate[n] == 1 || gate[n] == 2) {
                    stand(x, z, 1, id("spruce_fence_gate[facing=" + std::string(gate[n] == 1 ? "north" : "east") + ",in_wall=false,open=false,powered=false]"));
                } else if (fence[n] != 0 && gate[n] == 0) {
                    const BlockId paling = id(kPalings[fence[n] - 1U]);
                    stand(x, z, 1, paling);
                    stand(x, z, 2, paling);
                }
            }
        }
        furnish_yards();
    }

    void schools() {
        const BlockId bars = id("iron_bars"), paving = id("gray_concrete"), line = id("white_concrete");
        for (const Area& a : tile_.areas) {
            // A campus lies open; schools for children are fenced.
            if (a.kind != AreaKind::school || one_of(a.name, {"University", "Institute", "TAFE", "Polytechnic", "Campus"})) {
                continue;
            }
            std::optional<std::pair<int, int>> gate;
            std::uint64_t least = ~0ULL;
            const Line& ring = a.outline.outer;
            for (std::size_t n = 0; n < ring.size(); ++n) {
                const Metres p = ring[n], q = ring[(n + 1) % ring.size()];
                const double length = std::hypot(q.x - p.x, q.z - p.z);
                std::optional<std::pair<int, int>> last;
                for (double s = 0; s <= length; s += 0.4) {
                    const std::pair here{static_cast<int>(std::floor(p.x + (q.x - p.x) * s / length)), static_cast<int>(std::floor(p.z + (q.z - p.z) * s / length))};
                    if (!mine(here.first, here.second) || !clear(here.first, here.second) || field_.street(here.first, here.second) < 1.5F) {
                        last.reset();
                        continue;
                    }
                    if (last && last->first != here.first && last->second != here.second && clear(last->first, here.second)) {
                        stand(last->first, here.second, 1, bars), stand(last->first, here.second, 2, bars);
                    }
                    stand(here.first, here.second, 1, bars), stand(here.first, here.second, 2, bars);
                    last = here;
                    const std::uint64_t roll = hash_at(static_cast<std::uint64_t>(a.id), here.first, 2, here.second);
                    if (field_.street(here.first, here.second) < 9 && roll < least) {
                        least = roll, gate = here;
                    }
                }
            }
            if (gate && !a.name.empty()) {
                board(gate->first, gate->second, a.name);
            }
        }
        // Asphalt round the class rooms, with courts painted on it.
        constexpr int kYard = 7;
        for (int z = world_.z0(); z < world_.z0() + region_size; ++z) {
            for (int x = world_.x0(); x < world_.x0() + region_size; ++x) {
                if (school_[at(x, z)] == 0 || !clear(x, z) || field_.street(x, z) < kFenceLine) {
                    continue;
                }
                bool close = false;
                for (int r = 1; r <= kYard && !close; ++r) {
                    for (const Dir d : all_dirs) {
                        close = close || field_.owner(x + r * dx(d), z + r * dz(d)) != -1;
                    }
                }
                const int y = ground_y(tile_, x, z);
                if (close && world_.get(x, y, z) == grass_) {
                    const int a = ((x % 24) + 24) % 24, b = ((z % 24) + 24) % 24;
                    const bool court = a < 5 && b < 5 && (a == 0 || a == 4 || b == 0 || b == 4);
                    world_.set(x, y, z, court ? line : paving);
                    if (world_.get(x, y + 1, z) != air) {
                        world_.set(x, y + 1, z, air);
                    }
                }
            }
        }
    }

    void petrol_stations() {
        for (const Spot& s : tile_.spots) {
            const int sx = static_cast<int>(std::floor(s.at.x)), sz = static_cast<int>(std::floor(s.at.z));
            constexpr int kAround = 34;
            if (s.kind != SpotKind::fuel || sx < world_.x0() - kAround || sz < world_.z0() - kAround || sx >= world_.x0() + region_size + kAround || sz >= world_.z0() + region_size + kAround) {
                continue;
            }
            const auto [main, second] = livery(s.name);
            forecourt(sx, sz);
            if (const Building* roof = canopy_near(s.at)) {
                const Frame f = frame_of(roof->outline);
                pumps(f, main);
            } else {
                raise_canopy(sx, sz, main, second);
            }
            price_board(sx, sz, main, second, s.name);
        }
    }

private:
    static constexpr std::uint16_t kFar = 60000;
    static constexpr int kStraight = 5, kSlant = 7, kReach = 20 * kStraight;
    static constexpr std::uint8_t kWay = 1, kUsed = 2;

    BlockId id(std::string_view name) const { return world_.id(name); }
    std::size_t at(int x, int z) const { return static_cast<std::size_t>(z - z0_) * kTileSide + static_cast<std::size_t>(x - x0_); }
    bool mine(int x, int z) const { return x >= world_.x0() && z >= world_.z0() && x < world_.x0() + region_size && z < world_.z0() + region_size; }
    std::int64_t number(int building) const { return tile_.buildings[static_cast<std::size_t>(building)].id; }
    // No building, no path; `free` also asks that the map has nothing special there.
    bool clear(int x, int z) const { return field_.known(x, z) && field_.owner(x, z) == -1 && (taken_[at(x, z)] & kWay) == 0; }
    bool free(int x, int z) const { return field_.known(x, z) && field_.owner(x, z) == -1 && taken_[at(x, z)] == 0; }

    void stand(int x, int z, int h, BlockId block) const {
        const int y = ground_y(tile_, x, z);
        if (mine(x, z) && world_.get(x, y, z) != air && world_.get(x, y, z) != water_ && (world_.get(x, y + h, z) == air || h == 1)) {
            world_.set(x, y + h, z, block);
        }
    }
    // Low eaves and steps keep people out of a column that no building covers. Beyond the region nobody has built yet.
    bool has_headroom(int x, int z) const {
        const int y = ground_y(tile_, x, z);
        return !mine(x, z) || (world_.get(x, y + 1, z) == air && world_.get(x, y + 2, z) == air);
    }

    static constexpr std::array<std::string_view, 5> kPalings{"spruce_fence", "spruce_fence", "dark_oak_fence", "oak_fence", "deepslate_tile_wall"};

    // Behind a row of terraces the fences and the houses can shut a yard in on every side. Such a yard gets a gate, and so does the
    // next one on its way out; whoever has a way round the house needs none. 1: the fence runs along x there, 2: along z,
    // kGap: nothing stands there.
    static constexpr std::uint8_t kGap = 3;
    std::vector<std::uint8_t> garden_gates(const std::vector<std::uint8_t>& fence) const {
        constexpr int kShut = -1, kUnseen = -2;
        constexpr std::size_t kSmallest = 16, kLarge = 8000;  // less is a corner behind a shed; so much is no yard
        std::vector<int> piece(fence.size(), kShut);
        for (int z = z0_; z < z0_ + kTileSide; ++z) {
            for (int x = x0_; x < x0_ + kTileSide; ++x) {
                if (!field_.stands(x, z) && fence[at(x, z)] == 0 && has_headroom(x, z)) {
                    piece[at(x, z)] = kUnseen;
                }
            }
        }
        std::vector<std::size_t> size;
        std::vector<int> group;  // pieces between which one can walk; the first is the world outside
        size.push_back(kLarge), group.push_back(0);
        std::vector<std::pair<int, int>> queue;
        for (int z = z0_; z < z0_ + kTileSide; ++z) {
            for (int x = x0_; x < x0_ + kTileSide; ++x) {
                if (piece[at(x, z)] != kUnseen) {
                    continue;
                }
                const int number = static_cast<int>(size.size());
                bool outside = false;
                queue.assign(1, {x, z});
                piece[at(x, z)] = number;
                for (std::size_t n = 0; n < queue.size(); ++n) {
                    const auto [cx, cz] = queue[n];
                    outside = outside || field_.street(cx, cz) <= 0;
                    for (const Dir d : all_dirs) {
                        const int nx = cx + dx(d), nz = cz + dz(d);
                        if (!field_.known(nx, nz)) {
                            outside = true;
                        } else if (piece[at(nx, nz)] == kUnseen) {
                            piece[at(nx, nz)] = number;
                            queue.emplace_back(nx, nz);
                        }
                    }
                }
                size.push_back(queue.size());
                group.push_back(outside || queue.size() >= kLarge ? 0 : number);
            }
        }
        struct Place {
            bool bent;  // the fence does not run straight on both sides
            int thick;  // slanted fences are two columns thick
            int x, z, from, to;
            std::uint8_t runs;
        };
        std::vector<Place> places;
        for (int z = z0_ + 1; z < z0_ + kTileSide - 2; ++z) {
            for (int x = x0_ + 1; x < x0_ + kTileSide - 2; ++x) {
                if (fence[at(x, z)] == 0) {
                    continue;
                }
                for (const auto& [ox, oz, runs] : {std::tuple{0, 1, std::uint8_t{1}}, std::tuple{1, 0, std::uint8_t{2}}}) {
                    const int thick = fence[at(x + ox, z + oz)] == 0 ? 1 : 2;
                    const int a = piece[at(x - ox, z - oz)], b = piece[at(x + thick * ox, z + thick * oz)];
                    bool level = true;
                    for (int n = 0; n <= thick; ++n) {
                        level = level && std::abs(ground_y(tile_, x + n * ox, z + n * oz) - ground_y(tile_, x + (n - 1) * ox, z + (n - 1) * oz)) <= 1;
                    }
                    if (a == kShut || b == kShut || a == b || !level || size[static_cast<std::size_t>(a)] < kSmallest || size[static_cast<std::size_t>(b)] < kSmallest) {
                        continue;
                    }
                    places.push_back({fence[at(x - oz, z - ox)] == 0 || fence[at(x + oz, z + ox)] == 0, thick, x, z, a, b, runs});
                }
            }
        }
        std::ranges::sort(places, [](const Place& a, const Place& b) { return std::tuple(a.thick, a.bent, a.x, a.z, a.runs) < std::tuple(b.thick, b.bent, b.x, b.z, b.runs); });
        const auto root = [&](int n) {
            while (group[static_cast<std::size_t>(n)] != n) {
                n = group[static_cast<std::size_t>(n)];
            }
            return n;
        };
        std::vector<std::uint8_t> gate(fence.size(), 0);
        for (const Place& p : places) {
            const int a = root(p.from), b = root(p.to);
            if (a != b) {
                group[static_cast<std::size_t>(std::max(a, b))] = std::min(a, b);
                gate[at(p.x, p.z)] = p.runs;
                if (p.thick == 2) {
                    gate[at(p.x + (p.runs == 2 ? 1 : 0), p.z + (p.runs == 1 ? 1 : 0))] = kGap;
                }
            }
        }
        return gate;
    }

    void put(int x, int y, int z, BlockId block) const {
        if (mine(x, z)) {
            world_.set(x, y, z, block);
        }
    }

    void along(const Way& way) {
        const double half = way.width / 2 + 0.7;
        for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
            const Metres a = way.points[i], b = way.points[i + 1];
            const double ax = b.x - a.x, az = b.z - a.z, length = ax * ax + az * az;
            const int lx = std::max(x0_, static_cast<int>(std::min(a.x, b.x) - half) - 1), hx = std::min(x0_ + kTileSide - 1, static_cast<int>(std::max(a.x, b.x) + half) + 1);
            const int lz = std::max(z0_, static_cast<int>(std::min(a.z, b.z) - half) - 1), hz = std::min(z0_ + kTileSide - 1, static_cast<int>(std::max(a.z, b.z) + half) + 1);
            for (int z = lz; z <= hz; ++z) {
                for (int x = lx; x <= hx; ++x) {
                    const double px = x + 0.5 - a.x, pz = z + 0.5 - a.z, t = length > 0 ? std::clamp((px * ax + pz * az) / length, 0.0, 1.0) : 0;
                    if (std::hypot(px - t * ax, pz - t * az) <= half) {
                        taken_[at(x, z)] |= kWay;
                    }
                }
            }
        }
    }

    // Every column of the tile inside an outline, row by row.
    template <typename Do>
    void fill(const Outline& outline, Do act) const {
        std::vector<double> cuts;
        for (int z = z0_; z < z0_ + kTileSide; ++z) {
            cuts.clear();
            const double line = z + 0.5;
            const auto cut = [&](const Line& ring) {
                for (std::size_t n = 0; n < ring.size(); ++n) {
                    const Metres p = ring[n], q = ring[(n + 1) % ring.size()];
                    if ((p.z <= line) != (q.z <= line)) {
                        cuts.push_back(p.x + (line - p.z) / (q.z - p.z) * (q.x - p.x));
                    }
                }
            };
            cut(outline.outer);
            for (const Line& hole : outline.holes) {
                cut(hole);
            }
            std::ranges::sort(cuts);
            for (std::size_t n = 0; n + 1 < cuts.size(); n += 2) {
                const int from = std::max(x0_, static_cast<int>(std::ceil(cuts[n] - 0.5))), to = std::min(x0_ + kTileSide - 1, static_cast<int>(std::floor(cuts[n + 1] - 0.5)));
                for (int x = from; x <= to; ++x) {
                    act(at(x, z));
                }
            }
        }
    }

    bool is_home(const Building& b, int cells) const {
        constexpr int kLeast = 45, kMost = 480;
        constexpr float kHigh = 10;
        return cells >= kLeast && cells <= kMost && b.height < kHigh && b.from < 1 && (b.sort.empty() || b.sort == "yes" || one_of(b.sort, {"house", "detached", "residential", "terrace", "bungalow", "duplex"}));
    }

    // Gives the free ground to the nearest house; streets and paths part it.
    void find_homes() {
        std::vector<int> cells(tile_.buildings.size(), 0);
        std::vector<std::uint8_t> elsewhere(tile_.buildings.size(), 0);
        const auto each = [&](const auto& act) {
            for (int z = z0_; z < z0_ + kTileSide; ++z) {
                for (int x = x0_; x < x0_ + kTileSide; ++x) {
                    if (const int owner = field_.owner(x, z); owner != -1) {
                        act(x, z, static_cast<std::size_t>(owner));
                    }
                }
            }
        };
        for (std::size_t n = 0; n < cells.size(); ++n) {
            const Line& ring = tile_.buildings[n].outline.outer;
            double twice = 0;
            for (std::size_t i = 0; i < ring.size(); ++i) {
                const Metres p = ring[i], q = ring[(i + 1) % ring.size()];
                twice += (p.x - ring[0].x) * (q.z - ring[0].z) - (q.x - ring[0].x) * (p.z - ring[0].z);
            }
            cells[n] = static_cast<int>(std::abs(twice) / 2);
        }
        each([&](int x, int z, std::size_t owner) { elsewhere[owner] = (taken_[at(x, z)] & kUsed) != 0 ? 1 : elsewhere[owner]; });
        std::vector<std::vector<std::pair<int, int>>> rings(static_cast<std::size_t>(kReach + kSlant + 1));
        each([&](int x, int z, std::size_t owner) {
            if (is_home(tile_.buildings[owner], cells[owner]) && elsewhere[owner] == 0) {
                home_[at(x, z)] = static_cast<int>(owner);
                off_[at(x, z)] = 0;
                rings[0].emplace_back(x, z);
            }
        });
        for (int far = 0; far <= kReach; ++far) {
            for (std::size_t n = 0; n < rings[static_cast<std::size_t>(far)].size(); ++n) {
                const auto [x, z] = rings[static_cast<std::size_t>(far)][n];
                if (off_[at(x, z)] != far) {
                    continue;
                }
                const int home = home_[at(x, z)];
                for (int a = -1; a <= 1; ++a) {
                    for (int b = -1; b <= 1; ++b) {
                        const int nx = x + a, nz = z + b, next = far + (a != 0 && b != 0 ? kSlant : kStraight);
                        if ((a == 0 && b == 0) || next > kReach || !free(nx, nz) || field_.street(nx, nz) < 0) {
                            continue;
                        }
                        const std::size_t there = at(nx, nz);
                        if (next < off_[there] || (next == off_[there] && number(home) < number(home_[there]))) {
                            const bool closer = next < off_[there];
                            off_[there] = static_cast<std::uint16_t>(next);
                            home_[there] = home;
                            if (closer) {
                                rings[static_cast<std::size_t>(next)].emplace_back(nx, nz);
                            }
                        }
                    }
                }
            }
        }
    }

    // Level ground of one yard for something this wide.
    bool room(int x, int z, int reach) const {
        const int home = home_[at(x, z)], y = ground_y(tile_, x, z);
        for (int a = -reach; a <= reach; ++a) {
            for (int b = -reach; b <= reach; ++b) {
                if (!field_.known(x + a, z + b) || home_[at(x + a, z + b)] != home || !free(x + a, z + b) || std::abs(ground_y(tile_, x + a, z + b) - y) > (reach > 1 ? 1 : 0)) {
                    return false;
                }
            }
        }
        return true;
    }

    void furnish_yards() {
        struct Yard {
            Box box;
            std::optional<std::pair<int, int>> shed, line;
            int far = 0, middle = 1 << 30;
        };
        std::map<int, Yard> yards;
        constexpr int kEdge = 4;
        for (int z = z0_; z < z0_ + kTileSide; ++z) {
            for (int x = x0_; x < x0_ + kTileSide; ++x) {
                if (const int home = home_[at(x, z)]; home != -1) {
                    yards[home].box.take(x, z);
                }
            }
        }
        for (int z = z0_ + kEdge; z < z0_ + kTileSide - kEdge; ++z) {
            for (int x = x0_ + kEdge; x < x0_ + kTileSide - kEdge; ++x) {
                const int home = home_[at(x, z)], off = off_[at(x, z)];
                if (home == -1 || off < 3 * kStraight || field_.street(x, z) < kBack + 2) {
                    continue;
                }
                Yard& yard = yards[home];
                if (off > yard.far && off < 13 * kStraight && room(x, z, 2)) {
                    yard.far = off, yard.shed = {x, z};
                }
            }
        }
        for (int z = z0_ + kEdge; z < z0_ + kTileSide - kEdge; ++z) {
            for (int x = x0_ + kEdge; x < x0_ + kTileSide - kEdge; ++x) {
                const int home = home_[at(x, z)], off = off_[at(x, z)];
                if (home == -1 || off < 3 * kStraight || field_.street(x, z) < kBack + 2) {
                    continue;
                }
                Yard& yard = yards[home];
                const int wish = std::abs(off - 5 * kStraight);
                if (wish < yard.middle && (!yard.shed || std::max(std::abs(x - yard.shed->first), std::abs(z - yard.shed->second)) > 4) && room(x, z, 3)) {
                    yard.middle = wish, yard.line = {x, z};
                }
            }
        }
        for (const auto& [home, yard] : yards) {
            if (!both_know(yard.box)) {
                continue;
            }
            const std::uint64_t roll = stream_seed(static_cast<std::uint64_t>(number(home)), "yard");
            if (yard.shed && roll % 4 != 0) {
                shed(yard.shed->first, yard.shed->second, roll / 4);
            }
            if (yard.line && roll / 64 % 3 != 0) {
                washing_line(yard.line->first, yard.line->second);
            } else if (yard.line) {
                vegetables(yard.line->first, yard.line->second);
            }
        }
        // Paving behind the back door.
        for (int z = world_.z0(); z < world_.z0() + region_size; ++z) {
            for (int x = world_.x0(); x < world_.x0() + region_size; ++x) {
                const int home = home_[at(x, z)];
                if (home == -1 || off_[at(x, z)] == 0 || off_[at(x, z)] > 3 * kStraight || field_.street(x, z) < kBack + 3) {
                    continue;
                }
                const std::uint64_t roll = stream_seed(static_cast<std::uint64_t>(number(home)), "paving");
                const int y = ground_y(tile_, x, z);
                if (roll % 5 < 3 && free(x, z) && world_.get(x, y, z) == grass_ && (world_.get(x, y + 1, z) == air || roll % 2 == 0)) {
                    world_.set(x, y, z, id(roll % 5 == 0 ? "bricks" : roll % 5 == 1 ? "smooth_stone" : "spruce_planks"));
                }
            }
        }
    }

    void shed(int x, int z, std::uint64_t roll) const {
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 4> kSheds{{{"light_gray_concrete", "light_gray_concrete_slab"}, {"green_terracotta", "light_gray_concrete_slab"}, {"spruce_planks", "gray_concrete_slab"}, {"smooth_sandstone", "light_gray_concrete_slab"}}};
        const auto& [sheet, cover] = kSheds[roll % kSheds.size()];
        const int y = ground_y(tile_, x, z);
        // The door looks to the house.
        Dir out = Dir::south;
        int least = 1 << 30;
        for (const Dir d : all_dirs) {
            if (const int off = off_[at(x + 2 * dx(d), z + 2 * dz(d))]; off < least) {
                least = off, out = d;
            }
        }
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                const bool inside = a == 0 && b == 0, opening = a == dx(out) && b == dz(out);
                put(x + a, y, z + b, id("smooth_stone"));
                for (int h = 1; h <= 2; ++h) {
                    put(x + a, y + h, z + b, inside ? air : opening ? id(door("spruce", out, h == 2)) : id(sheet));
                }
                put(x + a, y + 3, z + b, id(std::string(cover) + "[type=bottom,waterlogged=false]"));
            }
        }
    }

    // The turning clothes line that stands in every Melbourne back yard.
    void washing_line(int x, int z) const {
        const BlockId bars = id("iron_bars");
        const int y = ground_y(tile_, x, z);
        for (int h = 1; h <= 3; ++h) {
            put(x, y + h, z, bars);
        }
        for (const Dir d : all_dirs) {
            for (int n = 1; n <= 2; ++n) {
                put(x + n * dx(d), y + 3, z + n * dz(d), bars);
            }
        }
    }

    void vegetables(int x, int z) const {
        const int y = ground_y(tile_, x, z);
        for (int a = -1; a <= 1; ++a) {
            for (int b = -2; b <= 2; ++b) {
                const std::uint64_t roll = hash_at(91, x + a, 1, z + b);
                put(x + a, y, z + b, id("rooted_dirt"));
                put(x + a, y + 1, z + b, a == 0 ? air : id(roll % 3 == 0 ? "fern" : roll % 3 == 1 ? "azalea" : "short_grass"));
            }
        }
    }

    // A name on two posts by the fence.
    void board(int x, int z, const std::string& name) const {
        if (!mine(x, z) || !mine(x, z + 1) || !mine(x, z - 1) || !mine(x + 1, z) || !mine(x - 1, z)) {
            return;
        }
        Dir out = Dir::south;
        float street = Field::kFarAway;
        for (const Dir d : all_dirs) {
            if (const float off = field_.street(x + 2 * dx(d), z + 2 * dz(d)); off < street) {
                street = off, out = d;
            }
        }
        const int y = ground_y(tile_, x, z), sx = x + dx(out), sz = z + dz(out);
        if (world_.get(sx, y + 2, sz) != air) {
            return;
        }
        world_.set(x, y + 1, z, id("bricks"));
        world_.set(x, y + 2, z, id("bricks"));
        name_at(sx, y + 2, sz, out, name);
    }

    void name_at(int x, int y, int z, Dir out, const std::string& name) const {
        put(x, y, z, id("oak_wall_sign[facing=" + std::string(name_of(out)) + ",waterlogged=false]"));
        if (mine(x, z)) {
            world_.write_on(x, y, z, sign_of(name));
        }
    }

    const Building* canopy_near(Metres p) const {
        const Building* best = nullptr;
        double nearest = 30;
        for (const Building& b : tile_.buildings) {
            if (b.sort != "roof" || b.outline.outer.empty()) {
                continue;
            }
            const Frame f = frame_of(b.outline);
            if (const double off = std::hypot(f.cx - p.x, f.cz - p.z); off < nearest && f.half_u < 25) {
                nearest = off, best = &b;
            }
        }
        return best;
    }

    // Asphalt all round, as far as the footpath.
    void forecourt(int sx, int sz) const {
        constexpr int kWide = 17;
        const BlockId asphalt = id("gray_concrete");
        for (int x = sx - kWide; x <= sx + kWide; ++x) {
            for (int z = sz - kWide; z <= sz + kWide; ++z) {
                if (!mine(x, z) || field_.owner(x, z) != -1 || field_.street(x, z) < kFenceLine) {
                    continue;
                }
                // Beside a drive the ground may lie a block off the survey.
                for (int y = ground_y(tile_, x, z) + 1, n = 0; n < 3; ++n, --y) {
                    if (world_.get(x, y, z) == grass_) {
                        world_.set(x, y, z, asphalt);
                        world_.set(x, y + 1, z, air);
                        break;
                    }
                }
            }
        }
    }
    // Rows of pumps on their islands, across the way the cars come.
    void pumps(const Frame& f, std::string_view colour) const {
        const int rows = std::max(1, static_cast<int>(f.half_u * 2 / 9));
        for (int n = 0; n < rows; ++n) {
            const double u = (n - (rows - 1) / 2.0) * 9;
            for (const double v : f.half_v > 4 ? std::array{-2.5, 2.5} : std::array{0.0, 0.0}) {
                const int x = static_cast<int>(std::floor(f.x(u, v))), z = static_cast<int>(std::floor(f.z(u, v)));
                pump(x, z, colour);
            }
        }
    }
    void pump(int x, int z, std::string_view colour) const {
        if (!mine(x, z)) {
            return;
        }
        const int y = ground_y(tile_, x, z);
        for (int h = 1; h <= 2; ++h) {
            if (world_.get(x, y + h, z) != air) {
                return;
            }
        }
        world_.set(x, y, z, id("smooth_stone"));
        world_.set(x, y + 1, z, id("white_concrete"));
        world_.set(x, y + 2, z, id(colour));
    }

    bool open_round(int x, int z) const {
        for (int a = -4; a <= 4; ++a) {
            for (int b = -4; b <= 4; ++b) {
                if (!field_.known(x + a, z + b) || field_.owner(x + a, z + b) != -1) {
                    return false;
                }
            }
        }
        return true;
    }
    // Where the map has no canopy, one stands on the nearest free ground.
    void raise_canopy(int sx, int sz, std::string_view main, std::string_view second) const {
        constexpr int kAway = 16, kLong = 6, kWide = 4, kHigh = 5;
        std::optional<std::pair<int, int>> place;
        double nearest = 1e9;
        for (int a = -kAway; a <= kAway; ++a) {
            for (int b = -kAway; b <= kAway; ++b) {
                if (const double off = std::hypot(a, b); off < nearest && canopy_fits(sx + a, sz + b, kLong, kWide)) {
                    nearest = off, place = {sx + a, sz + b};
                }
            }
        }
        if (!place) {
            return;
        }
        const auto [x, z] = *place;
        const int y = ground_y(tile_, x, z);
        for (int a = -kLong; a <= kLong; ++a) {
            for (int b = -kWide; b <= kWide; ++b) {
                const bool edge = std::abs(a) == kLong || std::abs(b) == kWide;
                put(x + a, ground_y(tile_, x + a, z + b), z + b, id("smooth_stone"));
                put(x + a, y + kHigh, z + b, edge ? id(main) : id(a % 4 == 0 && b % 3 == 0 ? "sea_lantern" : "white_concrete"));
                put(x + a, y + kHigh + 1, z + b, edge ? id(second) : air);
                for (int h = 1; h < kHigh; ++h) {
                    put(x + a, y + h, z + b, std::abs(a) == 4 && b == 0 ? id("light_gray_concrete") : air);
                }
            }
        }
        for (const int a : {-4, 4}) {
            for (const int b : {-2, 2}) {
                pump(x + a, z + b, main);
            }
        }
    }
    bool canopy_fits(int x, int z, int along, int across) const {
        const int y = field_.known(x, z) ? ground_y(tile_, x, z) : 0;
        for (int a = -along; a <= along; ++a) {
            for (int b = -across; b <= across; ++b) {
                if (!field_.known(x + a, z + b) || field_.owner(x + a, z + b) != -1 || field_.street(x + a, z + b) < 3 || std::abs(ground_y(tile_, x + a, z + b) - y) > 1) {
                    return false;
                }
            }
        }
        return true;
    }

    // The tall board at the kerb.
    void price_board(int sx, int sz, std::string_view main, std::string_view second, const std::string& name) const {
        std::optional<std::pair<int, int>> place;
        double nearest = 1e9;
        constexpr int kAway = 30;
        for (int a = -kAway; a <= kAway; ++a) {
            for (int b = -kAway; b <= kAway; ++b) {
                const int x = sx + a, z = sz + b;
                const float street = field_.street(x, z);
                if (const double off = std::hypot(a, b); off < nearest && street > kFenceLine - 0.5F && street < kFenceLine + 1.5F && clear(x, z) && clear(x + 1, z) && clear(x - 1, z) && clear(x, z + 1) && clear(x, z - 1) && open_round(x, z)) {
                    nearest = off, place = {x, z};
                }
            }
        }
        if (!place) {
            return;
        }
        const auto [x, z] = *place;
        const int y = ground_y(tile_, x, z);
        constexpr int kTop = 7;
        for (int h = 1; h <= kTop; ++h) {
            put(x, y + h, z, id(h <= 2 ? "light_gray_concrete" : h == kTop ? second : h == 4 || h == 5 ? "black_concrete" : main));
        }
        if (!name.empty()) {
            for (const Dir d : all_dirs) {
                if (clear(x + dx(d), z + dz(d)) && mine(x + dx(d), z + dz(d)) && mine(x, z)) {
                    name_at(x + dx(d), y + 3, z + dz(d), d, name);
                }
            }
        }
    }

    World& world_;
    const Tile& tile_;
    const Field& field_;
    int x0_, z0_;
    std::vector<std::uint8_t> taken_, school_;
    std::vector<int> home_;             // whose yard it is, or -1
    std::vector<std::uint16_t> off_;    // from that house, five for a block
    BlockId grass_ = world_.id("grass_block[snowy=false]"), water_ = world_.id("water[level=0]");
};

}  // namespace

std::string brand_colour(const Tile& tile, double x, double z) {
    double nearest = 30;
    std::string colour = "white_concrete";
    for (const Spot& s : tile.spots) {
        if (const double off = std::hypot(s.at.x - x, s.at.z - z); s.kind == SpotKind::fuel && off < nearest) {
            nearest = off, colour = livery(s.name).first;
        }
    }
    return colour;
}

// The importer calls every place of worship a church; its name or its faith in the map tells which are.
bool is_christian(const Tile& tile, const Building& b) {
    if (one_of(b.name, {"Mosque", "Masjid", "Islamic", "Temple", "Synagogue", "Shul", "Hebrew", "Hindu", "Mandir", "Buddh", "Gurdwara", "Sikh", "Kingdom Hall", "Hare Krishna"})) {
        return false;
    }
    for (const Spot& s : tile.spots) {
        if (s.kind == SpotKind::place_of_worship && holds(b.outline, s.at.x, s.at.z)) {
            return s.detail == "christian";
        }
    }
    return one_of(b.name, {"Church", "Cathedral", "Chapel", "St ", "Saint", "Catholic", "Anglican", "Uniting", "Baptist", "Christ", "Our Lady", "Holy", "Presbyterian", "Methodist", "Lutheran", "Orthodox"}) || one_of(b.sort, {"cathedral", "chapel"});
}

// A cross over the front gable, and on larger churches a tower with a spire beside it.
void crown_church(Job& j) {
    if (j.look.style != Style::church || j.b.part || j.b.height > 32 || !is_christian(j.tile, j.b) || j.door < 0) {
        return;
    }
    const WallSpot& front = j.shape.walls[static_cast<std::size_t>(j.door)];
    World& w = j.world;
    const int count = j.shape.faces[static_cast<std::size_t>(j.front)].count;
    constexpr int kHalf = 2, kLarge = 230;
    const double u = j.seed % 2 == 0 ? kHalf + 0.5 : count - kHalf - 0.5;
    int x = front.x, z = front.z, top = j.base + j.high + 1;
    if (j.shape.area > kLarge && count > 9) {
        const int cx = static_cast<int>(std::floor(j.axis.ox + u * j.axis.tx + (kHalf + 0.5) * j.axis.ix)), cz = static_cast<int>(std::floor(j.axis.oz + u * j.axis.tz + (kHalf + 0.5) * j.axis.iz));
        const Mix wall = mix_of(w, j.look.wall);
        const BlockId trim = j.id(j.look.trim), tile = j.id(j.look.roof);
        const int body = j.base + j.high + 3;
        const int point = 11;
        for (int a = -kHalf - 1; a <= kHalf + 1; ++a) {
            for (int b = -kHalf - 1; b <= kHalf + 1; ++b) {
                const int px = cx + a, pz = cz + b, ring = std::max(std::abs(a), std::abs(b));
                if (!j.mine(px, pz) || ring > kHalf) {
                    continue;
                }
                for (int y = j.base + eaves_of(j); y <= body; ++y) {
                    const bool opening = ring == kHalf && (a == 0 || b == 0) && y > body - 4 && y < body;
                    w.set(px, y, pz, opening ? air : ring == kHalf ? (std::abs(a) == std::abs(b) || y == body ? trim : wall.at(px, y, pz)) : y == body ? trim : air);
                }
                for (int h = 1; h <= point; ++h) {
                    if (std::hypot(a, b) * point <= (kHalf + 0.4) * (point - h)) {
                        w.set(px, body + h, pz, tile);
                    }
                }
            }
        }
        x = cx, z = cz, top = body + point + 1;
    } else if (j.mine(x, z)) {
        while (top > j.base + 3 && w.get(x, top - 1, z) == air) {
            --top;
        }
    }
    const BlockId cross = j.id("birch_fence");
    const bool along_x = std::abs(j.axis.tx) > std::abs(j.axis.tz);
    for (int h = 0; h < 4; ++h) {
        for (int side = h == 2 ? -1 : 0; side <= (h == 2 ? 1 : 0); ++side) {
            const int px = x + (along_x ? side : 0), pz = z + (along_x ? 0 : side);
            if (j.mine(px, pz)) {
                w.set(px, top + h, pz, cross);
            }
        }
    }
}

void build_grounds(World& world, const Tile& tile, const Field& field) {
    Grounds grounds(world, tile, field);
    grounds.schools();
    grounds.petrol_stations();
    grounds.back_yards();
}

}  // namespace real::built
