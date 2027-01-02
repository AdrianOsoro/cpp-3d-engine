// The trees of the street, where the city has counted them: plane trees with their patchy trunks, slender gums, and palms. How they branch is by rule, and how tall they are
// follows from how thick the trunk was measured.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <numbers>
#include <string>
#include <utility>

#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

constexpr float kTau = 2 * std::numbers::pi_v<float>;

// A piece of twigs as a flat card full of leaves. The light falls on it as on the whole crown, so its normal looks out of that.
void leaf_card(Solid& to, Stuff stuff, Vec3 at, Vec3 right, Vec3 up, Vec3 middle, float reach, float half, std::array<float, 2> from) {
    Vec3 outward = at - middle;
    outward = unit(outward + Vec3{0, 0.35F * length(outward), 0});
    if (dot(cross(right, up), outward) < 0) {
        right = right * -1;
    }
    engine::Shape& shape = to.of(stuff);
    const auto first = static_cast<std::uint32_t>(shape.corners.size());
    const float part = 2 * half / metres_of(stuff);
    // Six corners at uneven distances, or one would see that it is a card. Deep in the crown little light arrives.
    constexpr int kCorners = 6;
    const auto deep = static_cast<std::uint8_t>(95 + 160 * std::clamp(length(at - middle) / reach, 0.0F, 1.0F));
    for (int i = 0; i < kCorners; ++i) {
        const float a = kTau * static_cast<float>(i) / kCorners, r = 0.72F + 0.45F * std::fmod(std::abs(from[0] * 7.3F + from[1] * 3.1F + static_cast<float>(i * i) * 0.37F), 1.0F), x = std::cos(a) * r, y = std::sin(a) * r;
        const Vec3 corner = at + right * (x * half) + up * (y * half);
        shape.corners.push_back({.at = corner, .normal = unit(outward + (corner - at) * (0.5F / half)), .texture = {from[0] + (x + 1) / 2 * part, from[1] + (1 - y) / 2 * part}, .along = {right.x, right.y, right.z, -1}});
        shape.extra.push_back({.texture = {}, .colour = {deep, deep, deep, 255}});
    }
    for (std::uint32_t i = 1; i + 1 < kCorners; ++i) {
        shape.triangles.insert(shape.triangles.end(), {first, first + i, first + i + 1});
    }
}

struct Kind {
    Stuff leaves;
    float tall, trunk, fork;       // metres: in all, the trunk's radius, and where the first boughs leave it
    float wide, low;               // of the crown: its radius, and where it begins
    int boughs, clumps, cards;     // and how many cards in each clump
    float card;                    // half its edge
};

// A tree for far away: of its leaves fewer cards, each larger by as much, and of its wood the trunk. How much that is off is by eye: where leaves are as small as the picture's points,
// one crown looks like another.
struct Fewer {
    std::uint32_t each;  // so manieth card is left
    float larger, off;
};
constexpr std::array kFewer{Fewer{2, 1.35F, 0.035F}, Fewer{5, 2.0F, 0.08F}, Fewer{12, 2.9F, 0.16F}, Fewer{26, 4.0F, 0.32F}};

std::map<Stuff, engine::ShapeLevels> simpler(Solid& tree, Stuff leaves, std::size_t trunk_indices) {
    constexpr std::uint32_t kCorners = 6;  // of a card
    engine::Shape &crown = tree.of(leaves), &wood = tree.of(Stuff::bark);
    engine::ShapeLevels of_crown, of_wood;
    Vec3 low = crown.corners.front().at, high = low;
    for (const engine::Shape* const shape : {&crown, &wood}) {
        for (const engine::ShapeCorner& corner : shape->corners) {
            low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)}, high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
        }
    }
    const auto cards = static_cast<std::uint32_t>(crown.corners.size()) / kCorners;
    for (const Fewer& how : kFewer) {
        const auto first = static_cast<std::uint32_t>(of_crown.triangles.size());
        for (std::uint32_t card = 0; card < cards; card += how.each) {
            Vec3 middle;
            for (std::uint32_t i = 0; i < kCorners; ++i) {
                middle = middle + crown.corners[card * kCorners + i].at * (1.0F / kCorners);
            }
            const auto corner = static_cast<std::uint32_t>(crown.corners.size());
            for (const std::uint32_t i : {0U, 1U, 3U, 4U}) {
                engine::ShapeCorner one = crown.corners[card * kCorners + i];
                one.at = middle + (one.at - middle) * how.larger;
                crown.corners.push_back(one), crown.extra.push_back(crown.extra[card * kCorners + i]);
            }
            of_crown.triangles.insert(of_crown.triangles.end(), {corner, corner + 1, corner + 2, corner, corner + 2, corner + 3});
        }
        of_crown.levels.push_back({.first = first, .count = static_cast<std::uint32_t>(of_crown.triangles.size()) - first, .error = how.off, .seen = how.off});
        const auto from = static_cast<std::uint32_t>(of_wood.triangles.size());
        const std::size_t left = &how == kFewer.data() ? wood.triangles.size() : trunk_indices;
        of_wood.triangles.insert(of_wood.triangles.end(), wood.triangles.begin(), wood.triangles.begin() + static_cast<std::ptrdiff_t>(left));
        of_wood.levels.push_back({.first = from, .count = static_cast<std::uint32_t>(left), .error = how.off, .seen = how.off});
    }
    of_crown.middle = of_wood.middle = (low + high) * 0.5F, of_crown.half = of_wood.half = (high - low) * 0.5F;
    return {{leaves, std::move(of_crown)}, {Stuff::bark, std::move(of_wood)}};
}

Stamp grown(std::string name, const Kind& kind, std::uint32_t seed) {
    Stamp stamp{.name = std::move(name), .solid = {}, .stands = {}};
    Solid& out = stamp.solid;
    const auto lot = [&](std::uint32_t a, std::uint32_t b) { return chance(seed * 1009 + a, b); };
    const Vec3 middle{0, (kind.low + kind.tall) / 2, 0};
    const float half = (kind.tall - kind.low) / 2;
    const Vec3 fork{0.12F * kind.trunk, kind.fork, 0};
    const Front root{};
    turned(out, Stuff::bark, root, {{kind.trunk * 1.5F, -0.2F}, {kind.trunk * 1.15F, 0.25F}, {kind.trunk, 1.1F}, {kind.trunk * 0.86F, kind.fork}}, 10);
    const std::size_t trunk = out.of(Stuff::bark).triangles.size();
    for (int i = 0; i < kind.boughs; ++i) {
        const auto n = static_cast<std::uint32_t>(i);
        const float turn = kTau * (static_cast<float>(i) + 0.6F * lot(n, 1)) / static_cast<float>(kind.boughs), up = 0.45F + 0.75F * lot(n, 2);
        const Vec3 tip = middle + Vec3{std::cos(turn) * kind.wide * 0.72F * (1.3F - up * 0.7F), half * (up - 0.35F), std::sin(turn) * kind.wide * 0.72F * (1.3F - up * 0.7F)};
        const Vec3 knee = fork + (tip - fork) * 0.45F + Vec3{0, 0.9F, 0};
        bar(out, Stuff::bark, fork - Vec3{0, 0.25F, 0}, knee, kind.trunk * 0.48F, 7), bar(out, Stuff::bark, knee, tip, kind.trunk * 0.27F, 6);
        for (std::uint32_t k = 0; k < 3; ++k) {
            const Vec3 end = tip + Vec3{lot(n, 10 + k) - 0.5F, 0.55F * lot(n, 20 + k), lot(n, 30 + k) - 0.5F} * (kind.wide * 0.75F);
            bar(out, Stuff::bark, knee + (tip - knee) * (0.3F + 0.3F * static_cast<float>(k)), end, kind.trunk * 0.12F, 4);
        }
    }
    for (int i = 0; i < kind.clumps; ++i) {
        // Evenly round the crown, in a spiral, most of them near its skin.
        const auto n = static_cast<std::uint32_t>(i) + 100;
        const float y = 1 - 2 * (static_cast<float>(i) + 0.5F) / static_cast<float>(kind.clumps), round = std::sqrt(1 - y * y), turn = static_cast<float>(i) * 2.39996F;
        const float away = 0.62F + 0.38F * std::sqrt(lot(n, 1)), lump = 0.85F + 0.3F * lot(n, 2);
        const Vec3 at = middle + Vec3{std::cos(turn) * round * kind.wide * away * lump, y * half * away, std::sin(turn) * round * kind.wide * away * lump};
        for (int k = 0; k < kind.cards; ++k) {
            const auto c = n * 31 + static_cast<std::uint32_t>(k);
            const Vec3 off = Vec3{lot(c, 3) - 0.5F, (lot(c, 4) - 0.5F) * 0.8F, lot(c, 5) - 0.5F} * (kind.card * 2.2F);
            const float a = kTau * lot(c, 6), tilt = 1.1F * (lot(c, 7) - 0.5F);
            const Vec3 right{std::cos(a), 0, std::sin(a)}, level = cross(right, Vec3{0, 1, 0}), up = unit(Vec3{0, 1, 0} * std::cos(tilt) + level * std::sin(tilt));
            leaf_card(out, kind.leaves, at + off, right, up, middle - Vec3{0, half * 0.5F, 0}, half * 1.35F, kind.card * (0.8F + 0.4F * lot(c, 8)), {lot(c, 9), lot(c, 10)});
        }
    }
    stamp.levels = simpler(out, kind.leaves, trunk);
    return stamp;
}

Solid palm() {
    Solid out;
    constexpr float kHigh = 7;
    turned(out, Stuff::bark, Front{}, {{0.55F, -0.2F}, {0.42F, 0.5F}, {0.38F, kHigh - 0.8F}, {0.6F, kHigh - 0.2F}, {0.2F, kHigh + 0.3F}}, 12);
    constexpr int kFronds = 34, kParts = 5;
    for (int i = 0; i < kFronds; ++i) {
        const auto n = static_cast<std::uint32_t>(i);
        const float turn = static_cast<float>(i) * 2.39996F, rise = 1.25F - 1.5F * static_cast<float>(i) / kFronds, long_ = 3.4F + 0.5F * chance(n, 71);
        const Vec3 way{std::cos(turn), 0, std::sin(turn)}, side{-way.z, 0, way.x};
        const auto at = [&](float t) { return Vec3{0, kHigh, 0} + way * (long_ * t * (1 - 0.18F * t)) + Vec3{0, long_ * (rise * t - 1.05F * t * t), 0}; };
        for (int k = 0; k < kParts; ++k) {
            const float t = static_cast<float>(k) / kParts, next = static_cast<float>(k + 1) / kParts, w = 0.42F * std::sin(3.0F * (0.06F + 0.9F * t)), v = 0.42F * std::sin(3.0F * (0.06F + 0.9F * next));
            const Vec3 a = at(t), b = at(next), drop{0, -0.18F, 0};
            face(out, Stuff::bin_green, {a + side * w + drop, a, b, b + side * v + drop}), face(out, Stuff::bin_green, {a, a - side * w + drop, b - side * v + drop, b});
            face(out, Stuff::bin_green, {b + side * v + drop, b, a, a + side * w + drop}), face(out, Stuff::bin_green, {b, b - side * v + drop, a - side * w + drop, a});
        }
    }
    return out;
}

}  // namespace

void build_trees(Town& to, const MapCut& cut, const Land& land) {
    constexpr Point kCrossing{3, -12.5};
    constexpr double kFarTrees = 360;  // from there on a tree is its trunk and few large cards
    constexpr Kind kPlane{.leaves = Stuff::leaves, .tall = 15, .trunk = 0.27F, .fork = 3.6F, .wide = 5.6F, .low = 4, .boughs = 6, .clumps = 120, .cards = 8, .card = 0.52F};
    constexpr Kind kGum{.leaves = Stuff::leaves_pale, .tall = 17, .trunk = 0.24F, .fork = 6.2F, .wide = 4.2F, .low = 7, .boughs = 5, .clumps = 64, .cards = 8, .card = 0.48F};
    std::vector<Stamp> stamps;
    stamps.reserve(8);
    for (std::uint32_t i = 0; i < 3; ++i) {
        stamps.push_back(grown(std::format("plane tree {}", i), kPlane, 11 + i));
    }
    for (std::uint32_t i = 0; i < 2; ++i) {
        stamps.push_back(grown(std::format("gum {}", i), kGum, 21 + i));
    }
    const auto few = [](Kind kind) {
        kind.boughs = 3, kind.clumps = 26, kind.cards = 2, kind.card = 1.7F;
        return kind;
    };
    stamps.push_back(grown("far plane tree", few(kPlane), 31));
    stamps.push_back(grown("far gum", few(kGum), 32));
    stamps.push_back({.name = "palm", .solid = palm(), .stands = {}});
    enum : std::size_t { kPlanes = 0, kGums = 3, kFarPlane = 5, kFarGum = 6, kPalm = 7 };
    for (const Tree& tree : cut.trees) {
        const double u = dot(tree.at, kAlongFlinders), v = dot(tree.at, kAlongSwanston), away = length(tree.at - kCrossing);
        const bool near = u > kNearWest && u < kNearEast && v > kNearNorth && v < kNearSouth;
        if (near && land.to_road(tree.at) < 0.2) {
            continue;  // the street has changed since it was counted
        }
        const auto lot = static_cast<std::uint32_t>(std::lround(std::abs(tree.at.x * 10) + std::abs(tree.at.z * 1000)));
        const auto is = [&](std::string_view word) { return tree.kind.contains(word); };
        const bool gum = is("Gum") || is("apple") || is("Sheoak") || is("gum") || is("box");
        const std::size_t which = is("Palm") ? static_cast<std::size_t>(kPalm) : away > kFarTrees ? (gum ? kFarGum : kFarPlane) : gum ? kGums + lot % 2 : kPlanes + lot % 3;
        // So thick a trunk carries so tall a tree: by eye, 30 cm for 11 m and 70 cm for 18 m.
        const double trunk = tree.trunk > 0.02 ? tree.trunk : 0.25, tall = std::clamp(5.5 + 18 * trunk, 5.0, 19.0);
        const double foot = near ? land.level(tree.at) : land.outer_level(tree.at);
        stamps[which].stands.push_back({.at = {static_cast<float>(tree.at.x), static_cast<float>(foot), static_cast<float>(tree.at.z)}, .turn = kTau * chance(lot, 7), .size = which == kPalm ? 1.0F : static_cast<float>(tall / (gum ? 17 : 15))});
    }
    for (Stamp& stamp : stamps) {
        to.stamps.push_back(std::move(stamp));
    }
}

}  // namespace street
