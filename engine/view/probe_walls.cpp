#include "engine/view/probe_walls.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "engine/view/triangle_tree.hpp"

namespace engine {

namespace {

// Lengths are in steps of the grid.
constexpr int kEach = 6;                // so many points each way are asked in a cube which probes they see
constexpr float kBeside = 0.015F;       // and some so near each wall: there a surface asks for its light
constexpr float kWall = 0.06F;          // what has less than this area is no wall
constexpr std::size_t kMostPlanes = 24; // of the largest walls in a cube
constexpr float kSame = 0.005F;         // planes no further apart are one
constexpr float kWorthIt = 0.002F;    // of all the doubt in a cube: a cut that takes less away is none
constexpr int kRoundCorners = 2;        // light that no probe brings to a place comes from places that it sees, so many times over
constexpr std::size_t kNearest = 16;    // places are asked for it, the nearest ones: a hollow that is closed finds none
constexpr float kClose = 1.0F / 64;     // points beside one plane no further apart are one
constexpr std::size_t kMostBeside = 2000;  // of those points; if there are more, they lie further apart
constexpr float kLarger = 1e-4F;        // of a wall's size
constexpr float kLittle = 1e-5F;

using Three = std::array<Vec3, 3>;

struct Space {
    std::array<float, 3> low{0, 0, 0}, high{1, 1, 1};
};
struct Left {
    std::array<Vec3, 12> corner{};
    std::size_t many = 0;
    float area = 0;
};

// What is left of a triangle within that space: it is cut at the six sides (Sutherland and Hodgman, 1974).
Left within(const Space& space, const Three& corner) {
    std::array<std::array<float, 3>, 12> now{}, then{};
    std::size_t many = 3;
    for (std::size_t i = 0; i < 3; ++i) {
        now[i] = {corner[i].x, corner[i].y, corner[i].z};
    }
    for (std::size_t side = 0; side < 6 && many > 0; ++side) {
        const std::size_t axis = side / 2;
        const auto inside = [&](const std::array<float, 3>& p) { return side % 2 == 0 ? p[axis] - space.low[axis] : space.high[axis] - p[axis]; };
        std::size_t left = 0;
        for (std::size_t i = 0; i < many; ++i) {
            const auto &a = now[i], &b = now[(i + 1) % many];
            const float in_a = inside(a), in_b = inside(b);
            if (in_a >= 0) {
                then[left++] = a;
            }
            if ((in_a >= 0) != (in_b >= 0)) {
                const float part = in_a / (in_a - in_b);
                then[left++] = {a[0] + (b[0] - a[0]) * part, a[1] + (b[1] - a[1]) * part, a[2] + (b[2] - a[2]) * part};
            }
        }
        now = then, many = left;
    }
    Left left{.corner = {}, .many = many, .area = 0};
    for (std::size_t i = 0; i < many; ++i) {
        left.corner[i] = {now[i][0], now[i][1], now[i][2]};
    }
    Vec3 twice{};
    for (std::size_t i = 2; i < many; ++i) {
        twice = twice + cross(left.corner[i - 1] - left.corner[0], left.corner[i] - left.corner[0]);
    }
    left.area = length(twice) / 2;
    return left;
}

struct Plane {
    Vec3 normal;
    float far = 0, size = 0;  // `size`: of the triangles in it
};
struct Wall {
    Three corner;
    Vec3 across;  // not of length 1; it shows to where the wall is seen from
    Left left;
    std::size_t plane = 0;
};
struct Asked {
    Vec3 at;
    std::uint8_t sees = 0;  // a bit for each probe
    bool evenly = false;    // it is one of those that lie evenly in the cube
};

// What one cube is cut into.
class Maker {
public:
    // `there`: which of its probes may be used.
    Maker(const Space& space, std::uint8_t there, std::span<const Three> triangles) : there_(there) {
        for (const Three& corner : triangles) {
            add(corner, within(space, corner));
        }
        std::vector<bool> is_wall(planes_.size());
        std::ranges::transform(planes_, is_wall.begin(), [](const Plane& plane) { return plane.size >= kWall; });
        std::erase_if(walls_, [&](const Wall& wall) { return !is_wall[wall.plane]; });
        std::erase_if(planes_, [](const Plane& plane) { return plane.size < kWall; });
        std::ranges::stable_sort(planes_, std::greater{}, &Plane::size);
        planes_.resize(std::min(planes_.size(), kMostPlanes));
        // Of two cuts that are as good the first is taken, so their order hangs on where they lie and not on how the walls are made up.
        std::ranges::stable_sort(planes_, {}, [](const Plane& plane) { return std::tuple{std::round(plane.normal.x * 1e3F), std::round(plane.normal.y * 1e3F), std::round(plane.normal.z * 1e3F), plane.far}; });
        if (!walls_.empty()) {
            make_tree();
            ask_all(space);
        }
    }
    // Nothing: the cube is whole.
    std::optional<std::int32_t> cut() {
        if (std::ranges::all_of(asked_, [&](const Asked& one) { return one.sees == there_; })) {
            return {};
        }
        look_round_corners();
        all_doubt_ = doubt(sees_of(asked_), static_cast<int>(asked_.size()));
        return make(asked_, 0);
    }
    float doubtful() const { return all_doubt_; }  // how much its points disagree about which probes they see
    std::vector<ProbeWalls::Cut> cuts;
    std::vector<ProbeShares> pieces;

private:
    using Counted = std::array<int, 8>;

    void add(const Three& corner, const Left& left) {
        const Vec3 across = cross(corner[1] - corner[0], corner[2] - corner[0]);
        const float twice = length(across);
        if (!(twice > 0) || left.area < kLittle) {
            return;
        }
        Vec3 normal = across * (1 / twice);
        if (normal.x + normal.y * 1.001F + normal.z * 1.002F < 0) {  // both faces of a wall look the same way here, so that planes can be compared
            normal = normal * -1;
        }
        const float far = dot(corner[0], normal);
        // A tree has thousands of leaves in one cube, so only planes about as far away are looked at.
        const auto shelf = static_cast<std::int32_t>(std::floor(far / kSame));
        std::size_t same = planes_.size();
        for (std::int32_t beside = shelf - 1; beside <= shelf + 1; ++beside) {
            if (const auto on_it = shelves_.find(beside); on_it != shelves_.end()) {
                for (const std::size_t which : on_it->second) {
                    if (which < same && dot(planes_[which].normal, normal) > 0.9998F && std::abs(planes_[which].far - far) < kSame) {
                        same = which;
                    }
                }
            }
        }
        if (same == planes_.size()) {
            planes_.push_back({normal, far, 0});
            shelves_[shelf].push_back(same);
        }
        planes_[same].size += twice / 2;  // all of it: of a large wall there may be no more than a narrow edge in this cube
        walls_.push_back({corner, across, left, same});
    }

    // All walls as a tree, for a floor may be made of ten thousand triangles in one cube. Each is a little larger than it is, or light would pass between two.
    void make_tree() {
        std::vector<Vec3> corners;
        corners.reserve(3 * walls_.size());
        for (const Wall& wall : walls_) {
            const Vec3 middle = (wall.corner[0] + wall.corner[1] + wall.corner[2]) * (1.0F / 3);
            for (const Vec3 corner : wall.corner) {
                corners.push_back(corner + (corner - middle) * kLarger);
            }
        }
        tree_ = TriangleTree(corners);
    }
    // The first wall on the way from `from` to `from + way`, or none.
    const Wall* first(Vec3 from, Vec3 way) const {
        const std::uint32_t which = tree_.first(from, way, 1).which;
        return which == TriangleTree::kNone ? nullptr : &walls_[which];
    }

    void ask(Vec3 at, bool evenly) {
        Asked one{.at = at, .evenly = evenly};
        for (std::uint32_t k = 0; k < 8; ++k) {
            const Vec3 way = Vec3{static_cast<float>(k & 1), static_cast<float>(k >> 1 & 1), static_cast<float>(k >> 2)} - at;
            const Wall* const wall = first(at, way);
            if (wall == nullptr) {
                one.sees = static_cast<std::uint8_t>(one.sees | 1U << k);
            } else if (dot(wall->across, way) > 0) {
                return;  // it is seen from behind, so this point lies within something, where nobody looks
            }
        }
        one.sees &= there_;
        asked_.push_back(one);
    }
    void ask_all(const Space& space) {
        for (int i = 0; i < kEach * kEach * kEach; ++i) {
            const auto part = [&](int step, std::size_t axis) { return space.low[axis] + (space.high[axis] - space.low[axis]) * (static_cast<float>(step) + 0.5F) / kEach; };
            ask({part(i % kEach, 0), part(i / kEach % kEach, 1), part(i / (kEach * kEach), 2)}, true);
        }
        // And right beside each wall, before all in its corners: there the light is asked for, and a room may have no more than a narrow edge in this cube. Where many walls meet
        // in one plane, as in a finely divided floor, one point stands for all that lie close together.
        struct Beside {
            Vec3 at, off;
            std::size_t side;  // of which plane
        };
        std::vector<Beside> beside;
        for (const Wall& wall : walls_) {
            const Vec3 off = unit(wall.across) * kBeside;
            const std::size_t side = 2 * wall.plane + (off.x + off.y * 1.001F + off.z * 1.002F < 0 ? 1 : 0);
            Vec3 middle{};
            for (std::size_t i = 0; i < wall.left.many; ++i) {
                middle = middle + wall.left.corner[i] * (1 / static_cast<float>(wall.left.many));
            }
            for (std::size_t i = 0; i < wall.left.many; ++i) {
                const Vec3 inwards = middle - wall.left.corner[i];
                if (const float far = length(inwards); far > kLittle) {
                    beside.push_back({wall.left.corner[i] + inwards * std::min(1.5F * kBeside / far, 1.0F), off, side});
                    beside.push_back({wall.left.corner[i] + inwards * 0.5F, off, side});
                }
            }
        }
        std::vector<Beside> few;
        for (float close = kClose; few.empty() || few.size() > kMostBeside; close *= 2) {
            few.clear();
            std::set<std::tuple<std::size_t, int, int, int>> taken;
            const auto step = [&](float x) { return static_cast<int>(std::floor(x / close)); };
            for (const Beside& one : beside) {
                if (taken.emplace(one.side, step(one.at.x), step(one.at.y), step(one.at.z)).second) {
                    few.push_back(one);
                }
            }
            if (few.empty()) {
                break;
            }
        }
        for (const Beside& one : few) {
            ask(one.at + one.off, false);
        }
    }

    // A place behind a pillar that no probe looks into is not dark: its light is that of the nearest place that it sees.
    void look_round_corners() {
        for (int time = 0; time < kRoundCorners; ++time) {
            std::vector<std::uint8_t> sees(asked_.size());
            std::vector<std::pair<float, std::size_t>> others;  // how far, and which
            for (std::size_t i = 0; i < asked_.size(); ++i) {
                sees[i] = asked_[i].sees;
                if (sees[i] != 0) {
                    continue;
                }
                others.clear();
                for (std::size_t k = 0; k < asked_.size(); ++k) {
                    if (const Vec3 way = asked_[k].at - asked_[i].at; asked_[k].sees != 0) {
                        others.emplace_back(dot(way, way), k);
                    }
                }
                const auto end = others.begin() + static_cast<std::ptrdiff_t>(std::min(others.size(), kNearest));
                std::partial_sort(others.begin(), end, others.end());
                const auto found = std::find_if(others.begin(), end, [&](const auto& other) { return first(asked_[i].at, asked_[other.second].at - asked_[i].at) == nullptr; });
                sees[i] = found == end ? 0 : asked_[found->second].sees;
            }
            for (std::size_t i = 0; i < asked_.size(); ++i) {
                asked_[i].sees = sees[i];
            }
        }
    }

    static Counted sees_of(std::span<const Asked> of) {
        Counted sees{};
        for (const Asked& one : of) {
            for (std::size_t k = 0; k < 8; ++k) {
                sees[k] += one.sees >> k & 1;
            }
        }
        return sees;
    }
    static float doubt(const Counted& sees, int many) {  // 0 if all points see the same
        float sum = 0;
        for (const int one : sees) {
            sum += many == 0 ? 0 : static_cast<float>(one) * static_cast<float>(many - one) / static_cast<float>(many);
        }
        return sum;
    }

    // Cuts these points until they agree. Returns what stands for them, as ProbeWalls::Cut has it.
    std::int32_t make(std::span<Asked> of, int deep) {
        const Counted sees = sees_of(of);
        const int many = static_cast<int>(of.size());
        const float now = doubt(sees, many);
        const Plane* best = nullptr;
        float least = now - kWorthIt * all_doubt_;
        for (const Plane& plane : deep < ProbeWalls::kMostCuts && cuts.size() < ProbeWalls::kMostInACube && now > 0 ? std::span<const Plane>(planes_) : std::span<const Plane>{}) {
            Counted before{}, behind = sees;
            int are_before = 0;
            for (const Asked& one : of) {
                if (dot(one.at, plane.normal) > plane.far) {
                    ++are_before;
                    for (std::size_t k = 0; k < 8; ++k) {
                        before[k] += one.sees >> k & 1, behind[k] -= one.sees >> k & 1;
                    }
                }
            }
            if (const float left = doubt(before, are_before) + doubt(behind, many - are_before); are_before > 0 && are_before < many && left < least) {
                least = left, best = &plane;
            }
        }
        if (best == nullptr) {
            // Where no cut helps, as round a door, a probe counts as much as it is seen, and the square of it: what is seen through a door says less of this side.
            // By those points that lie evenly, or it would hang on how a wall is made up of triangles.
            std::vector<Asked> evenly;
            std::ranges::copy_if(of, std::back_inserter(evenly), &Asked::evenly);
            const std::span<const Asked> by = evenly.empty() ? std::span<const Asked>(of) : evenly;
            ProbeShares shares{};
            std::ranges::transform(sees_of(by), shares.begin(), [&](int one) { const float part = static_cast<float>(one) / static_cast<float>(std::max<std::size_t>(by.size(), 1)); return part * part; });
            bool whole = true;
            for (std::uint32_t k = 0; k < 8; ++k) {
                whole = whole && shares[k] == static_cast<float>(there_ >> k & 1);
            }
            if (whole) {
                return ProbeWalls::kWhole;
            }
            const auto same = std::ranges::find(pieces, shares);
            const auto number = static_cast<std::int32_t>(same - pieces.begin());
            if (same == pieces.end()) {
                pieces.push_back(shares);
            }
            return ~number;
        }
        const auto middle = std::stable_partition(of.begin(), of.end(), [&](const Asked& one) { return dot(one.at, best->normal) > best->far; });
        const auto first_part = static_cast<std::size_t>(middle - of.begin()), number = cuts.size();
        cuts.push_back({.normal = best->normal, .far = best->far});
        const std::int32_t before = make(of.first(first_part), deep + 1), behind = make(of.subspan(first_part), deep + 1);
        if (before == behind && before < 0) {  // the same on both sides: no cut
            cuts.pop_back();
            return before;
        }
        cuts[number].before = before, cuts[number].behind = behind;
        return static_cast<std::int32_t>(number);
    }

    std::uint8_t there_;
    std::vector<Plane> planes_;
    std::unordered_map<std::int32_t, std::vector<std::size_t>> shelves_;  // planes by how far they are, in steps of kSame
    std::vector<Wall> walls_;
    TriangleTree tree_;  // of them
    std::vector<Asked> asked_;
    float all_doubt_ = 0;
};

// If there are too many pieces for the card, those cubes stay whole in which it matters least.
void leave_out_least(std::vector<std::optional<Maker>>& made) {
    std::vector<std::size_t> order;
    std::size_t pieces = 0;
    for (std::size_t i = 0; i < made.size(); ++i) {
        if (made[i]) {
            order.push_back(i), pieces += made[i]->pieces.size();
        }
    }
    if (pieces <= ProbeWalls::kMostPieces) {
        return;
    }
    std::ranges::stable_sort(order, std::greater{}, [&](std::size_t i) { return made[i]->doubtful(); });
    pieces = 0;
    for (const std::size_t i : order) {
        if (pieces += made[i]->pieces.size(); pieces > ProbeWalls::kMostPieces) {
            made[i].reset();
        }
    }
}

}  // namespace

ProbeWalls::ProbeWalls(Vec3 low, Int3 counts, float apart, std::span<const Vec3> corners, const std::function<bool(std::size_t)>& alive, Jobs& jobs) : counts_{counts.x - 1, counts.y - 1, counts.z - 1} {
    const auto x = static_cast<std::size_t>(counts_.x), y = static_cast<std::size_t>(counts_.y), z = static_cast<std::size_t>(counts_.z);
    cubes_.assign(x * y * z, kWhole);
    std::vector<std::vector<std::uint32_t>> in(cubes_.size());  // which triangles may reach into which cube
    const auto in_steps = [&](std::size_t triangle) { return Three{(corners[3 * triangle] - low) * (1 / apart), (corners[3 * triangle + 1] - low) * (1 / apart), (corners[3 * triangle + 2] - low) * (1 / apart)}; };
    for (std::size_t i = 0; 3 * i + 2 < corners.size(); ++i) {
        const auto [a, b, c] = in_steps(i);
        struct Reach {
            int from = 0, to = -1;
        };
        const auto reach = [](float p, float q, float r, int many) -> Reach {
            const float least = std::min({p, q, r}) - kLittle, most = std::max({p, q, r}) + kLittle, end = static_cast<float>(many);
            if (most < -ProbeWalls::kFurthest || least > end + ProbeWalls::kFurthest) {
                return {};
            }
            return {static_cast<int>(std::clamp(least, 0.0F, end - 0.5F)), static_cast<int>(std::clamp(most, 0.0F, end - 0.5F))};  // what lies outside belongs to the outermost
        };
        const Reach along = reach(a.x, b.x, c.x, counts_.x), up = reach(a.y, b.y, c.y, counts_.y), aside = reach(a.z, b.z, c.z, counts_.z);
        for (int cy = up.from; cy <= up.to; ++cy) {
            for (int cz = aside.from; cz <= aside.to; ++cz) {
                for (int cx = along.from; cx <= along.to; ++cx) {
                    in[(static_cast<std::size_t>(cy) * z + static_cast<std::size_t>(cz)) * x + static_cast<std::size_t>(cx)].push_back(static_cast<std::uint32_t>(i));
                }
            }
        }
    }
    std::vector<std::optional<Maker>> made(cubes_.size());
    jobs.for_each(cubes_.size(), [&](std::size_t number) {
        if (in[number].empty()) {
            return;
        }
        const std::array<std::size_t, 3> place{number % x, number / (x * z), number / x % z}, ends{x, y, z};
        const Vec3 corner{static_cast<float>(place[0]), static_cast<float>(place[1]), static_cast<float>(place[2])};
        std::uint8_t there = 0;
        for (std::uint32_t k = 0; k < 8; ++k) {
            const std::size_t probe = ((place[1] + (k >> 1 & 1)) * (z + 1) + place[2] + (k >> 2)) * (x + 1) + place[0] + (k & 1);
            there = static_cast<std::uint8_t>(there | (alive(probe) ? 1U << k : 0U));
        }
        if (there == 0) {
            return;  // nobody here knows anything, which is for the grid round this one
        }
        Space space;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            space.low[axis] = place[axis] > 0 ? 0 : axis == 1 ? -ProbeWalls::kOutside : -ProbeWalls::kFurthest;  // not so far down, or one would look at the ground from below
            space.high[axis] = place[axis] + 1 == ends[axis] ? 1 + ProbeWalls::kFurthest : 1;
        }
        std::vector<Three> triangles(in[number].size());
        std::ranges::transform(in[number], triangles.begin(), [&](std::uint32_t which) { const auto [a, b, c] = in_steps(which); return Three{a - corner, b - corner, c - corner}; });
        Maker maker(space, there, triangles);
        if (const std::optional<std::int32_t> root = maker.cut(); root && *root != kWhole) {
            cubes_[number] = *root;
            made[number] = std::move(maker);
        }
    });
    leave_out_least(made);
    for (std::size_t i = 0; i < cubes_.size(); ++i) {  // in their order, so that it is the same with any number of threads
        if (!made[i]) {
            cubes_[i] = kWhole;
            continue;
        }
        const auto cuts = static_cast<std::int32_t>(cuts_.size()), pieces = static_cast<std::int32_t>(pieces_.size());
        const auto moved = [&](std::int32_t number) { return number >= 0 ? number + cuts : number == kWhole ? kWhole : ~(~number + pieces); };
        cubes_[i] = moved(cubes_[i]);
        for (Cut cut : made[i]->cuts) {
            cut.before = moved(cut.before), cut.behind = moved(cut.behind);
            cuts_.push_back(cut);
        }
        pieces_.insert(pieces_.end(), made[i]->pieces.begin(), made[i]->pieces.end());
    }
}

const ProbeShares* ProbeWalls::shares(Int3 cube, Vec3 at) const {
    std::int32_t next = cubes_[(static_cast<std::size_t>(cube.y) * static_cast<std::size_t>(counts_.z) + static_cast<std::size_t>(cube.z)) * static_cast<std::size_t>(counts_.x) + static_cast<std::size_t>(cube.x)];
    while (next >= 0) {
        const Cut& cut = cuts_[static_cast<std::size_t>(next)];
        next = dot(at, cut.normal) > cut.far ? cut.before : cut.behind;
    }
    return next == kWhole ? nullptr : &pieces_[static_cast<std::size_t>(~next)];
}

}  // namespace engine
