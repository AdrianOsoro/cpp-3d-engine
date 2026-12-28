#include "country/rivers.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <queue>

#include "core/noise.hpp"
#include "core/world.hpp"

namespace nature {

namespace {

constexpr int kNode = 32;              // between the points a river may pass
constexpr int kSourceCell = 224;       // at most one river starts in each
constexpr int kPondCell = 144;         // and at most one pond
constexpr int kCell = 32;              // for finding what is near quickly
constexpr int kArea = 512;
constexpr double kLongest = 2100;      // from a source to the sea
constexpr double kSeaBed = sea_level - 2.5;  // land lower than this is the sea
constexpr double kLowestSource = 74;
constexpr double kValley = 66;         // how far from the water a valley can reach
constexpr double kWander = 11;         // the most the bends shift a river from its planned line
constexpr double kDearest = 14000;     // no river takes a dearer way to the sea than this
constexpr double kUnit = 1 << 20;      // costs are whole numbers, so sums do not depend on their order
constexpr double kNarrow = 2.6, kWide = 8.5;
constexpr double kFalls = 2;           // the least a reach lies above the next
constexpr double kBank = 0.4;          // of dry land above the water beside it
constexpr double kLevee = 4;           // width of the bank that must hold the water

std::uint64_t key_of(int x, int z) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32 | static_cast<std::uint32_t>(z); }
int first_of(std::uint64_t key) { return static_cast<int>(static_cast<std::uint32_t>(key >> 32)); }
int second_of(std::uint64_t key) { return static_cast<int>(static_cast<std::uint32_t>(key)); }
int cell_of(double v, int size) { return static_cast<int>(std::floor(v / size)); }

// Distance from a point to a reach's middle line, and how far along it that is from 0 to 1.
std::pair<double, double> to_reach(const Reach& reach, double x, double z) {
    double best = std::numeric_limits<double>::max(), along = 0;
    for (std::size_t i = 0; i + 1 < Reach::kPoints; ++i) {
        const double ax = reach.x[i + 1] - reach.x[i], az = reach.z[i + 1] - reach.z[i];
        const double length2 = ax * ax + az * az;
        const double t = length2 > 0 ? clamp01(((x - reach.x[i]) * ax + (z - reach.z[i]) * az) / length2) : 0;
        const double ox = x - reach.x[i] - ax * t, oz = z - reach.z[i] - az * t;
        if (const double d = ox * ox + oz * oz; d < best) {
            best = d;
            along = (static_cast<double>(i) + t) / (Reach::kPoints - 1);
        }
    }
    return {std::sqrt(best), along};
}

}  // namespace

Rivers::Rivers(std::uint64_t seed, Ground ground, Closed closed) : seed_(stream_seed(seed, "rivers")), ground_(std::move(ground)), closed_(std::move(closed)) {}

const Rivers::Node& Rivers::node(int i, int k) const {
    const auto [entry, is_new] = nodes_.try_emplace(key_of(i, k));
    if (is_new) {
        constexpr double kJitter = 11;
        Node& n = entry->second;
        n.x = (i + 0.5) * kNode + kJitter * (2 * unit_at(seed_, i, 1, k) - 1);
        n.z = (k + 0.5) * kNode + kJitter * (2 * unit_at(seed_, i, 2, k) - 1);
        n.closed = closed_(n.x, n.z);
        n.height = n.closed ? 0 : ground_(n.x, n.z);
    }
    return entry->second;
}

// The cheapest way from this point to the sea. Going up is dear and going over high land is too, so ways follow valleys
// and passes. What a step costs does not depend on where the river came from; so the ways of all rivers form trees.
bool Rivers::find_way(int start_i, int start_k) const {
    const Key start = key_of(start_i, start_k);
    if (ways_.contains(start)) {
        return true;
    }
    using Entry = std::pair<std::int64_t, Key>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    struct Seen {
        std::int64_t cost;
        Key from;
        bool done;
    };
    std::unordered_map<Key, Seen> seen;
    seen[start] = {0, start, false};
    open.push({0, start});
    std::int64_t best = static_cast<std::int64_t>(kDearest * kUnit);
    std::optional<Key> best_end;
    while (!open.empty() && open.top().first < best) {
        const auto [cost, at] = open.top();
        open.pop();
        Seen& here = seen[at];
        if (here.done) {
            continue;
        }
        here.done = true;
        const int i = first_of(at), k = second_of(at);
        const Node from = node(i, k);
        const auto known = ways_.find(at);
        if (known != ways_.end() || from.height < kSeaBed) {
            const std::int64_t total = cost + (known != ways_.end() ? known->second.cost : 0);
            if (total < best) {
                best = total;
                best_end = at;
            }
            continue;
        }
        for (int dk = -1; dk <= 1; ++dk) {
            for (int di = -1; di <= 1; ++di) {
                if (di == 0 && dk == 0) {
                    continue;
                }
                const Node& to = node(i + di, k + dk);
                if (to.closed) {
                    continue;
                }
                const double up = std::max(0.0, to.height - from.height), above = std::max(0.0, to.height - sea_level);
                // Winding lines of easy ground, which also draw rivers together.
                const double soft = std::abs(2 * fbm2(seed_ ^ 0x30, to.x / 330, to.z / 330, 3) - 1);
                const double step = std::hypot(to.x - from.x, to.z - from.z) * (0.3 + 4.5 * soft + above / 40) + 26 * up;
                const auto next = cost + static_cast<std::int64_t>(step * kUnit) + static_cast<std::int64_t>(hash_at(seed_ ^ at, i + di, 3, k + dk) & 0xffff);
                const Key there = key_of(i + di, k + dk);
                const auto [entry, is_new] = seen.try_emplace(there, Seen{next, at, false});
                if (!is_new && (entry->second.done || entry->second.cost <= next)) {
                    continue;
                }
                entry->second = {next, at, false};
                open.push({next, there});
            }
        }
    }
    if (!best_end) {
        return false;
    }
    if (!ways_.contains(*best_end)) {
        ways_[*best_end] = {*best_end, 0};  // the sea: a way that leads nowhere further
    }
    for (Key at = *best_end; at != start;) {
        const Key from = seen[at].from;
        ways_[from] = {at, best - seen[from].cost};
        at = from;
    }
    return true;
}

void Rivers::add_piece(Key from, Key at, const Piece& piece) const {
    const Key name = mix_bits(from * 3) ^ at;
    if (const auto known = piece_at_.find(name); known != piece_at_.end()) {
        // Rivers that share this reach differ at most in how wide they are so soon after their sources.
        Piece& old = pieces_[known->second];
        old.half_from = std::max(old.half_from, piece.half_from);
        old.half_to = std::max(old.half_to, piece.half_to);
        return;
    }
    const std::size_t index = pieces_.size();
    piece_at_[name] = index;
    pieces_.push_back(piece);
    constexpr double kReach = kValley + kWander + kWide;
    for (int z = cell_of(piece.low_z - kReach, kCell); z <= cell_of(piece.high_z + kReach, kCell); ++z) {
        for (int x = cell_of(piece.low_x - kReach, kCell); x <= cell_of(piece.high_x + kReach, kCell); ++x) {
            cells_[key_of(x, z)].pieces.push_back(index);
        }
    }
}

void Rivers::add_lake(const Lake& lake) const {
    const std::size_t index = lakes_.size();
    lakes_.push_back(lake);
    const double reach = lake.reach + kValley + kWander;
    for (int z = cell_of(lake.z - reach, kCell); z <= cell_of(lake.z + reach, kCell); ++z) {
        for (int x = cell_of(lake.x - reach, kCell); x <= cell_of(lake.x + reach, kCell); ++x) {
            cells_[key_of(x, z)].lakes.push_back(index);
        }
    }
}

// Follows the land's own outline at this level, as far as `most` allows.
Rivers::Lake Rivers::outline(double x, double z, int level, double least, double most, bool& closed) const {
    Lake lake{x, z, 0, level, {}};
    closed = true;
    for (int side = 0; side < kSides; ++side) {
        const double angle = side * 2 * std::numbers::pi / kSides;
        double r = least;
        constexpr double kStep = 3;
        while (r < most && ground_(x + std::cos(angle) * r, z + std::sin(angle) * r) < level + kBank) {
            r += kStep;
        }
        closed &= r < most;
        lake.radius[static_cast<std::size_t>(side)] = std::min(r, most);
        lake.reach = std::max(lake.reach, r);
    }
    return lake;
}

void Rivers::add_river(int cell_x, int cell_z) const {
    if (!sources_done_.insert(key_of(cell_x, cell_z)).second) {
        return;
    }
    Rng rng(hash_at(seed_ ^ 0x50, cell_x, 0, cell_z));
    const int i = cell_of((cell_x + rng.unit()) * kSourceCell, kNode), k = cell_of((cell_z + rng.unit()) * kSourceCell, kNode);
    const double tarn = rng.unit(), tarn_size = rng.range(8, 17);
    const Node& source = node(i, k);
    if (source.closed || source.height < kLowestSource || !find_way(i, k)) {
        return;
    }
    std::vector<Key> course{key_of(i, k)};
    double length = 0;
    for (Key at = course.front(); ways_.at(at).next != at;) {
        const Key next = ways_.at(at).next;
        const Node &a = node(first_of(at), second_of(at)), &b = node(first_of(next), second_of(next));
        length += std::hypot(a.x - b.x, a.z - b.z);
        course.push_back(next);
        at = next;
    }
    if (length > kLongest || course.size() < 4) {
        return;
    }
    // Levels, from the sea upwards. Each depends only on what lies downstream, so rivers that share a reach agree on it.
    std::vector<int> level(course.size(), sea_level);
    for (std::size_t n = course.size() - 1; n-- > 0;) {
        const Node &a = node(first_of(course[n]), second_of(course[n])), &b = node(first_of(course[n + 1]), second_of(course[n + 1]));
        const double along = std::hypot(b.x - a.x, b.z - a.z), nx = -(b.z - a.z) / along * 6, nz = (b.x - a.x) / along * 6;
        double low = a.height;
        for (const double t : {0.0, 0.25, 0.5}) {
            for (const int side : {-1, 1}) {
                low = std::min(low, ground_(lerp(a.x, b.x, t) + nx * side, lerp(a.z, b.z, t) + nz * side));
            }
        }
        const double pick = unit_at(seed_ ^ 0x51, first_of(course[n]), 0, second_of(course[n]));
        const double fall = pick < 0.35 ? kFalls : pick < 0.65 ? 3 : pick < 0.85 ? 5 : 8;
        const int here = static_cast<int>(std::floor(low)) - 1;
        level[n] = here - level[n + 1] >= fall ? here : level[n + 1];
    }
    double from_source = 0, to_sea = length;
    const auto half = [&] { return std::min(lerp(kWide, kNarrow, smoothstep(0, 1300, to_sea)), 1.4 + 0.012 * from_source); };
    for (std::size_t n = 0; n < course.size(); ++n) {
        const Node& at = node(first_of(course[n]), second_of(course[n]));
        const Node& before = n == 0 ? at : node(first_of(course[n - 1]), second_of(course[n - 1]));
        const Node& after = n + 1 == course.size() ? at : node(first_of(course[n + 1]), second_of(course[n + 1]));
        const double x0 = (before.x + at.x) / 2, z0 = (before.z + at.z) / 2, x1 = (at.x + after.x) / 2, z1 = (at.z + after.z) / 2;
        Piece piece{};
        for (std::size_t p = 0; p < Reach::kPoints; ++p) {
            const double t = static_cast<double>(p) / (Reach::kPoints - 1), s = 1 - t;
            piece.x[p] = s * s * x0 + 2 * s * t * at.x + t * t * x1;
            piece.z[p] = s * s * z0 + 2 * s * t * at.z + t * t * z1;
        }
        const double long_way = std::hypot(x0 - at.x, z0 - at.z) + std::hypot(x1 - at.x, z1 - at.z);
        piece.half_from = half();
        from_source += long_way;
        to_sea -= long_way;
        piece.half_to = half();
        piece.level = level[n];
        piece.next_level = n + 1 < level.size() ? level[n + 1] : sea_level;
        piece.low_x = std::ranges::min(piece.x);
        piece.high_x = std::ranges::max(piece.x);
        piece.low_z = std::ranges::min(piece.z);
        piece.high_z = std::ranges::max(piece.z);
        add_piece(n == 0 ? 0 : course[n - 1], course[n], piece);
        // Where the land dips below the water, it fills up.
        if (at.height < level[n] - 2 && at.height >= kSeaBed && flooded_.insert(course[n]).second) {
            bool closed = false;
            add_lake(outline(at.x, at.z, level[n], 7, 40, closed));
        }
    }
    if (tarn < 0.45) {
        bool closed = false;
        add_lake(outline(source.x, source.z, level.front(), tarn_size * 0.6, tarn_size, closed));
    }
}

// A pond in a hollow of the land, away from every river.
void Rivers::add_pond(int cell_x, int cell_z) const {
    if (!ponds_done_.insert(key_of(cell_x, cell_z)).second) {
        return;
    }
    Rng rng(hash_at(seed_ ^ 0x60, cell_x, 0, cell_z));
    double x = (cell_x + rng.unit()) * kPondCell, z = (cell_z + rng.unit()) * kPondCell;
    double height = ground_(x, z);
    constexpr double kStep = 7;
    for (int tries = 0; tries < 14; ++tries) {
        double low = height, low_x = x, low_z = z;
        for (int side = 0; side < 8; ++side) {
            const double angle = side * std::numbers::pi / 4, nx = x + std::cos(angle) * kStep, nz = z + std::sin(angle) * kStep;
            if (const double h = ground_(nx, nz); h < low) {
                low = h;
                low_x = nx;
                low_z = nz;
            }
        }
        if (low == height) {
            break;
        }
        height = low;
        x = low_x;
        z = low_z;
    }
    constexpr double kLargest = 46;
    if (height < sea_level + 1 || closed_(x, z)) {
        return;
    }
    for (int deep = 6; deep >= 2; --deep) {
        bool closed = false;
        const Lake lake = outline(x, z, static_cast<int>(height) + deep, 4, kLargest, closed);
        // Within its own cell, so that two ponds never meet.
        const double room = std::min({x - cell_x * kPondCell, (cell_x + 1) * kPondCell - x, z - cell_z * kPondCell, (cell_z + 1) * kPondCell - z});
        if (!closed || lake.reach + 10 > room) {
            continue;
        }
        // Clear of rivers, whose valleys would let it run out.
        bool clear = true;
        visit_near(x, z, [&](double out, int, bool, double, double) { clear &= out > lake.reach + 12; });
        if (clear) {
            add_lake(lake);
        }
        return;
    }
}

void Rivers::prepare_rivers(int area_x, int area_z) const {
    if (!rivers_ready_.insert(key_of(area_x, area_z)).second) {
        return;
    }
    // Every river that could come here starts within its greatest length.
    constexpr double kFar = kLongest + kValley + kWander + kWide;
    const double x0 = area_x * kArea, z0 = area_z * kArea;
    for (int z = cell_of(z0 - kFar, kSourceCell); z <= cell_of(z0 + kArea + kFar, kSourceCell); ++z) {
        for (int x = cell_of(x0 - kFar, kSourceCell); x <= cell_of(x0 + kArea + kFar, kSourceCell); ++x) {
            add_river(x, z);
        }
    }
}

void Rivers::prepare(double x, double z) const {
    const int area_x = cell_of(x, kArea), area_z = cell_of(z, kArea);
    if (!ready_.insert(key_of(area_x, area_z)).second) {
        return;
    }
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            prepare_rivers(area_x + dx, area_z + dz);
        }
    }
    constexpr double kFar = kValley + kWander;
    for (int cz = cell_of(area_z * kArea - kFar, kPondCell); cz <= cell_of((area_z + 1) * kArea + kFar, kPondCell); ++cz) {
        for (int cx = cell_of(area_x * kArea - kFar, kPondCell); cx <= cell_of((area_x + 1) * kArea + kFar, kPondCell); ++cx) {
            add_pond(cx, cz);
        }
    }
}

const Rivers::Cell* Rivers::cell_at(double x, double z) const {
    const auto found = cells_.find(key_of(cell_of(x, kCell), cell_of(z, kCell)));
    return found == cells_.end() ? nullptr : &found->second;
}

template <typename Visit>
void Rivers::visit_near(double x, double z, Visit visit) const {
    const Cell* cell = cell_at(x, z);
    if (cell == nullptr) {
        return;
    }
    // Bends smaller than the net of points can give.
    const double bx = x + 13 * (noise2(seed_ ^ 0x31, x / 26, z / 26) - 0.5) + 5 * (noise2(seed_ ^ 0x32, x / 8, z / 8) - 0.5);
    const double bz = z + 13 * (noise2(seed_ ^ 0x33, x / 26, z / 26) - 0.5) + 5 * (noise2(seed_ ^ 0x34, x / 8, z / 8) - 0.5);
    for (const std::size_t index : cell->pieces) {
        const Piece& piece = pieces_[index];
        const double off_x = std::max({piece.low_x - bx, bx - piece.high_x, 0.0}), off_z = std::max({piece.low_z - bz, bz - piece.high_z, 0.0});
        constexpr double kFarthest = kValley + kWide;
        if (off_x * off_x + off_z * off_z > kFarthest * kFarthest) {
            continue;
        }
        const auto [distance, along] = to_reach(piece, bx, bz);
        const double half = lerp(piece.half_from, piece.half_to, along);
        visit(distance - half, piece.level, false, half, distance);
    }
    for (const std::size_t index : cell->lakes) {
        const Lake& lake = lakes_[index];
        const double ox = bx - lake.x, oz = bz - lake.z, distance = std::hypot(ox, oz);
        if (distance > lake.reach + kValley) {
            continue;
        }
        const double turn = (std::atan2(oz, ox) / (2 * std::numbers::pi) + 1) * kSides;
        const auto side = static_cast<std::size_t>(turn);
        const double radius = lerp(lake.radius[side % kSides], lake.radius[(side + 1) % kSides], turn - std::floor(turn));
        visit(distance - radius, lake.level, true, radius, distance);
    }
}

std::optional<Water> Rivers::near(double x, double z) const {
    prepare(x, z);
    std::optional<Water> best;
    visit_near(x, z, [&](double out, int level, bool still, double half, double) {
        if (!best || out < best->out || (out == best->out && level < best->level)) {
            best = Water{out, level, still, half};
        }
    });
    return best;
}

double Rivers::carve(double x, double z, double land) const {
    prepare(x, z);
    double nearest = std::numeric_limits<double>::max(), half_width = 0;
    int level = 0;
    bool still = false;
    double ceiling = std::numeric_limits<double>::max(), holding = std::numeric_limits<double>::lowest();
    const double steep = lerp(0.12, 1.3, smoothstep(0.35, 0.7, fbm2(seed_ ^ 0x35, x / 130, z / 130, 2)));
    visit_near(x, z, [&](double out, int its_level, bool its_still, double half, double) {
        if (out < nearest || (out == nearest && its_level < level)) {
            nearest = out;
            level = its_level;
            still = its_still;
            half_width = half;
        }
        const double beyond = std::max(0.0, out);
        if (out < kValley) {
            // A flat strip beside the water, then slopes that steepen; in places a gorge.
            const double slope = its_level + kBank + 0.5 + steep * std::max(0.0, beyond - 2) + 0.012 * beyond * beyond;
            ceiling = std::min(ceiling, slope + 60 * smoothstep(kValley * 0.7, kValley, out));
        }
        if (its_level > sea_level) {  // the sea needs no banks
            holding = std::max(holding, its_level + kBank - 0.9 * std::max(0.0, beyond - kLevee));
        }
    });
    if (nearest > kValley) {
        return land;
    }
    if (nearest < 0) {
        const double in = -nearest;
        // Low islands where the water is wide.
        if (half_width > 6 && in > 3 && land > level - 5 && noise2(seed_ ^ 0x36, x / 11, z / 11) > (still ? 0.9 : 0.86)) {
            return level + kBank + 0.6 * smoothstep(3, 6, in);
        }
        const double deepest = still ? 8 : 3.6;
        const double bed = level - 0.35 - std::min(deepest, 0.8 + in * (still ? 0.32 : 0.75)) + 0.9 * (noise2(seed_ ^ 0x37, x / 6, z / 6) - 0.5);
        return std::min(level - 0.35, std::min(bed, level == sea_level ? land : std::max(land, level - 12.0)));
    }
    return std::max(std::min(land, ceiling), holding);
}

std::vector<Reach> Rivers::reaches(double x0, double z0, double x1, double z1) const {
    prepare((x0 + x1) / 2, (z0 + z1) / 2);
    std::vector<Reach> found;
    for (const Piece& piece : pieces_) {
        const double x = piece.x[Reach::kPoints / 2], z = piece.z[Reach::kPoints / 2];
        if (x >= x0 && x < x1 && z >= z0 && z < z1) {
            found.push_back(piece);
        }
    }
    std::ranges::sort(found, [](const Reach& a, const Reach& b) { return a.x != b.x ? a.x < b.x : a.z < b.z; });
    return found;
}

void Rivers::add_fixed(const Reach& reach, double pool_radius) {
    Piece piece{};
    static_cast<Reach&>(piece) = reach;
    piece.low_x = std::ranges::min(piece.x);
    piece.high_x = std::ranges::max(piece.x);
    piece.low_z = std::ranges::min(piece.z);
    piece.high_z = std::ranges::max(piece.z);
    add_piece(1, 1 + pieces_.size(), piece);
    if (pool_radius > 0) {
        Lake lake{reach.x[0], reach.z[0], pool_radius, reach.level, {}};
        lake.radius.fill(pool_radius);
        add_lake(lake);
    }
}

}  // namespace nature
