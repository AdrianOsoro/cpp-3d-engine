#include "engine/tools/lab/autumn_tree.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "engine/base/rotation.hpp"
#include "engine/view/noise.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

class Chance {  // one number after another, the same on every computer
public:
    explicit Chance(std::uint32_t seed) : seed_(seed) {}
    float between(float low, float high) { return std::lerp(low, high, chance(++count_, 0, seed_)); }

private:
    std::uint32_t seed_;
    int count_ = 0;
};

Vec3 any_across(Vec3 way) { return unit(cross(way, std::abs(way.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0})); }

// Two triangles with a quarter of the picture, or a sixteenth.
void card(Shape& to, Vec3 middle, Vec3 right, Vec3 down, std::array<float, 2> corner, float part) {
    const Vec3 normal = unit(cross(down, right)), along = unit(right);
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    for (const auto& [u, v] : {std::pair{0.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, 0.0F}}) {
        to.corners.push_back({.at = middle + right * (u - 0.5F) + down * (v - 0.5F), .normal = normal, .texture = {corner[0] + u * part, corner[1] + v * part}, .along = {along.x, along.y, along.z, -1}});
    }
    for (const std::uint32_t corner_of : {0U, 1U, 2U, 0U, 2U, 3U}) {
        to.triangles.push_back(first + corner_of);
    }
}

void append(Shape& to, const Shape& more) {
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    to.corners.insert(to.corners.end(), more.corners.begin(), more.corners.end());
    std::ranges::transform(more.triangles, std::back_inserter(to.triangles), [&](std::uint32_t corner) { return first + corner; });
}

// Each fifth twig, larger by as much as they are fewer: so a crown stays as thick.
Shape thinned(const Shape& leaves) {
    constexpr std::size_t kEach = 5;
    constexpr float kLarger = 1.9F;
    Shape out;
    for (std::size_t first = 0; first + 4 <= leaves.corners.size(); first += 4 * kEach) {
        const Vec3 middle = (leaves.corners[first].at + leaves.corners[first + 2].at) * 0.5F;
        const auto now = static_cast<std::uint32_t>(out.corners.size());
        for (std::size_t i = 0; i < 4; ++i) {
            out.corners.push_back(leaves.corners[first + i]);
            out.corners.back().at = middle + (out.corners.back().at - middle) * kLarger;
        }
        for (const std::uint32_t corner_of : {0U, 1U, 2U, 0U, 2U, 3U}) {
            out.triangles.push_back(now + corner_of);
        }
    }
    return out;
}

class Grower {
public:
    explicit Grower(std::uint32_t seed) : chance_(seed) {}
    AutumnTree grow() {
        branch({0, -0.1F, 0}, unit({chance_.between(-0.06F, 0.06F), 1, chance_.between(-0.06F, 0.06F)}), chance_.between(0.15F, 0.2F), chance_.between(2.3F, 2.8F), 0);
        tree_.wood = tree_.wood_afar;
        append(tree_.wood, fine_);
        tree_.leaves_afar = thinned(tree_.leaves);
        return std::move(tree_);
    }

private:
    static constexpr int kDeepest = 5, kAfar = 3;  // so often it parts, and as often in what is seen from afar

    void branch(Vec3 from, Vec3 way, float thick, float length, int deep) {
        constexpr int kPieces = 4;
        const int sides = std::max(9 - deep * 2, 3);
        Vec3 right = any_across(way), at = from;
        Shape& wood = deep > kAfar ? fine_ : tree_.wood_afar;
        const auto first = static_cast<std::uint32_t>(wood.corners.size());
        for (int piece = 0; piece <= kPieces; ++piece) {
            const float part = static_cast<float>(piece) / kPieces, radius = thick * (1 - 0.42F * part) * (deep == 0 && piece == 0 ? 1.45F : 1.0F);  // the foot is wider
            right = unit(right - way * dot(right, way));
            const Vec3 other = cross(way, right);
            for (int side = 0; side <= sides; ++side) {
                const float angle = 2 * kPi * static_cast<float>(side) / static_cast<float>(sides);
                const Vec3 out = right * std::cos(angle) + other * std::sin(angle);
                wood.corners.push_back({.at = at + out * radius, .normal = out, .texture = {static_cast<float>(side) / static_cast<float>(sides) * std::max(std::round(thick * 6), 1.0F), part * length}, .along = {-right.x * std::sin(angle) + other.x * std::cos(angle), -right.y * std::sin(angle) + other.y * std::cos(angle), -right.z * std::sin(angle) + other.z * std::cos(angle), 1}});
            }
            if (deep >= kDeepest - 2 && piece > 0) {
                twigs(at, way, deep == kDeepest ? 3 : 2);
            }
            // Up to the light, and never quite straight.
            const float bends = deep == 0 ? 0.05F : 0.22F;
            way = unit(way + Vec3{chance_.between(-bends, bends), chance_.between(-bends * 0.6F, bends) + (deep > 0 ? 0.05F : 0.0F), chance_.between(-bends, bends)});
            at = at + way * (length / kPieces);
        }
        const auto row = static_cast<std::uint32_t>(sides + 1);
        for (std::uint32_t piece = 0; piece < kPieces; ++piece) {
            for (std::uint32_t side = 0; side < row - 1; ++side) {
                const std::uint32_t a = first + piece * row + side, b = a + 1, c = a + row, d = c + 1;
                wood.triangles.insert(wood.triangles.end(), {a, b, d, a, d, c});
            }
        }
        if (deep == kDeepest) {
            return;
        }
        const Vec3 top = at - way * (length / kPieces);
        const int many = deep == 0 ? 5 : 3;
        float round = chance_.between(0, 2 * kPi);
        for (int i = 0; i < many; ++i) {
            round += 2 * kPi / static_cast<float>(many) + chance_.between(-0.4F, 0.4F);
            const Vec3 across = any_across(way), aside = across * std::cos(round) + cross(way, across) * std::sin(round);
            const float leans = i == 0 ? chance_.between(0.1F, 0.3F) : chance_.between(0.55F, 0.95F);
            const float share = i == 0 ? 0.62F : chance_.between(0.42F, 0.56F);
            branch(top, unit(way * std::cos(leans) + aside * std::sin(leans)), thick * share, (deep == 0 ? 0.68F : 0.72F) * length * chance_.between(0.8F, 1.1F), deep + 1);
        }
    }

    void twigs(Vec3 at, Vec3 way, int many) {
        for (int i = 0; i < many; ++i) {
            const float round = chance_.between(0, 2 * kPi), size = chance_.between(0.3F, 0.5F);
            const Vec3 across = any_across(way), aside = across * std::cos(round) + cross(way, across) * std::sin(round);
            const Vec3 down = unit(aside + Vec3{0, chance_.between(-0.7F, 0.2F), 0} + way * 0.3F);  // from the branch on, hanging a little
            const Vec3 right = turned(turn_about(down, chance_.between(0, kPi)), any_across(down));
            const int quarter = static_cast<int>(chance_.between(0, 2.999F));
            card(tree_.leaves, at + down * (size * 0.45F), right * size, down * size, {quarter % 2 == 0 ? 0.0F : 0.5F, quarter < 2 ? 0.0F : 0.5F}, 0.5F);
        }
    }

    Chance chance_;
    AutumnTree tree_;
    Shape fine_;  // the wood that only the near tree has
};

constexpr int kEdge = 1024;
struct Canvas {
    std::vector<Vec3> colour = std::vector<Vec3>(std::size_t{kEdge} * kEdge, Vec3{0.62F, 0.36F, 0.08F});  // of a screen. What is nothing has the leaves' colour as well: the smaller pictures mix it in
    std::vector<float> covers = std::vector<float>(std::size_t{kEdge} * kEdge, 0.0F);
};

// A leaf from its stalk at `from` along `way`: pointed at both ends, a little toothed, with a pale rib and veins.
void leaf(Canvas& on, std::array<float, 2> from, float angle, float length, Vec3 colour, std::array<int, 4> within) {
    const float wide = length * 0.33F, right = std::cos(angle), down = std::sin(angle);
    const auto low = [](float at, float by, int edge) { return std::max(static_cast<int>(at - by), edge); };
    const auto high = [](float at, float by, int edge) { return std::min(static_cast<int>(at + by) + 1, edge); };
    for (int y = low(from[1], length * 1.1F, within[1]); y < high(from[1], length * 1.1F, within[3]); ++y) {
        for (int x = low(from[0], length * 1.1F, within[0]); x < high(from[0], length * 1.1F, within[2]); ++x) {
            const float dx = static_cast<float>(x) - from[0], dy = static_cast<float>(y) - from[1];
            const float t = (dx * right + dy * down) / length, aside = dy * right - dx * down;
            const std::size_t i = static_cast<std::size_t>(y) * kEdge + static_cast<std::size_t>(x);
            if (t < 0 || t > 1) {
                continue;
            }
            const float body = (t - 0.12F) / 0.88F;
            const float edge = body <= 0 ? 1.6F : wide * std::pow(std::sin(kPi * std::pow(body, 0.75F)), 0.9F) * (1 + 0.05F * std::sin(body * 70)) + (body < 0.1F ? 1.5F : 0.0F);
            const float inside = std::clamp(edge - std::abs(aside) + 0.5F, 0.0F, 1.0F);
            if (inside <= 0) {
                continue;
            }
            const float rib = std::clamp(1.8F - std::abs(aside), 0.0F, 1.0F), vein = std::pow(std::max(0.0F, std::sin((body * 9 - std::abs(aside) / wide * 1.6F) * 2 * kPi)), 12.0F);
            const float rim = std::abs(aside) / std::max(edge, 1.0F);
            const Vec3 is = colour * (1.05F - 0.35F * rim * rim + 0.25F * rib + 0.1F * vein);
            on.colour[i] = on.colour[i] * (1 - inside) + is * inside;
            on.covers[i] = std::max(on.covers[i], inside);
        }
    }
}

}  // namespace

AutumnTree grow_tree(std::uint32_t seed) { return Grower(seed).grow(); }

Image make_leaves() {
    constexpr std::array<Vec3, 6> kColours{{{0.80F, 0.52F, 0.08F}, {0.74F, 0.38F, 0.06F}, {0.62F, 0.24F, 0.06F}, {0.84F, 0.63F, 0.16F}, {0.50F, 0.48F, 0.12F}, {0.55F, 0.17F, 0.07F}}};
    Canvas canvas;
    Chance chance(77);
    const auto colour = [&] { return kColours[static_cast<std::size_t>(chance.between(0, 5.999F))] * chance.between(0.8F, 1.1F); };
    for (int quarter = 0; quarter < 3; ++quarter) {  // a twig hangs down in the middle, with leaves to both sides
        const int left = quarter % 2 * kEdge / 2, top = quarter / 2 * kEdge / 2;
        const std::array<int, 4> within{left + 2, top + 2, left + kEdge / 2 - 2, top + kEdge / 2 - 2};
        const float middle = static_cast<float>(left) + kEdge / 4.0F;
        for (int i = 0; i < 13; ++i) {
            const float side = i % 2 == 0 ? 1.0F : -1.0F, y = static_cast<float>(top) + 12 + static_cast<float>(i) * 25;
            const float angle = kPi / 2 - side * chance.between(0.45F, 1.25F);
            leaf(canvas, {middle + chance.between(-5, 5), y}, angle, chance.between(130, 185), colour(), within);
        }
        for (int y = top + 2; y < top + 340; ++y) {
            for (int x = -2; x <= 2; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * kEdge + static_cast<std::size_t>(middle) + static_cast<std::size_t>(x + 2);
                canvas.colour[i] = {0.2F, 0.13F, 0.08F}, canvas.covers[i] = 1;
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        const int left = kEdge / 2 + i % 2 * kEdge / 4, top = kEdge / 2 + i / 2 * kEdge / 4;
        leaf(canvas, {static_cast<float>(left) + 128, static_cast<float>(top) + 10}, kPi / 2, 232, colour(), {left + 2, top + 2, left + kEdge / 4 - 2, top + kEdge / 4 - 2});
    }
    Image out{kEdge, kEdge, {}};
    out.rgba.reserve(std::size_t{4} * kEdge * kEdge);
    const auto byte = [](float share) { return static_cast<std::uint8_t>(std::lround(std::clamp(share, 0.0F, 1.0F) * 255)); };
    for (std::size_t i = 0; i < canvas.covers.size(); ++i) {
        const Vec3 is = canvas.colour[i];
        out.rgba.insert(out.rgba.end(), {byte(is.x), byte(is.y), byte(is.z), byte(canvas.covers[i])});
    }
    return out;
}

Covering make_bark() {
    constexpr int kBark = 512;
    Image out{kBark, kBark, {}};
    std::vector<float> heights, rough;
    // Soft spots, more across than down, without a seam.
    const auto spots = [](float u, float v, int across, int down, std::uint32_t kind) {
        const float x = u * static_cast<float>(across), y = v * static_cast<float>(down);
        const int i = static_cast<int>(x), j = static_cast<int>(y);
        const auto soft = [](float t) { return t * t * (3 - 2 * t); };
        const auto at = [&](int dx, int dy) { return chance((i + dx) % across, (j + dy) % down, kind); };
        const float a = soft(x - static_cast<float>(i)), b = soft(y - static_cast<float>(j));
        return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
    };
    for (int y = 0; y < kBark; ++y) {
        for (int x = 0; x < kBark; ++x) {
            const float v = static_cast<float>(y) / kBark, bent_u = static_cast<float>(x) / kBark + 0.03F * (spots(0.5F, v, 1, 6, 1) - 0.5F) + 1, u = bent_u - std::floor(bent_u);
            const float ridge = std::abs(2 * spots(u, v, 26, 5, 2) - 1), fine = spots(u, v, 90, 40, 3), moss = spots(u, v, 5, 4, 4);
            const float high = std::pow(ridge, 0.6F) * 0.8F + fine * 0.2F, shade = 0.22F + 0.42F * high;
            for (const float c : {shade, shade * (0.88F + 0.08F * moss), shade * (0.76F - 0.05F * moss)}) {
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0F, 1.0F) * 255)));
            }
            out.rgba.push_back(255);
            heights.push_back(high * 0.012F), rough.push_back(1);
        }
    }
    return {std::move(out), make_relief(kBark, kBark, heights, rough, 1)};
}

Shape scatter_leaves(Vec3 low, Vec3 high, int many, std::uint32_t seed) {
    Shape shape;
    Chance chance(seed);
    for (int i = 0; i < many; ++i) {
        const float round = chance.between(0, 2 * kPi), size = chance.between(0.07F, 0.13F);
        const Vec3 at{chance.between(low.x, high.x), chance.between(low.y, high.y), chance.between(low.z, high.z)};
        const Vec3 right = unit({std::cos(round), chance.between(-0.2F, 0.2F), std::sin(round)}), down = unit(cross(right, unit({chance.between(-0.2F, 0.2F), 1, chance.between(-0.2F, 0.2F)})));
        const int which = static_cast<int>(chance.between(0, 3.999F));
        card(shape, at + Vec3{0, 0.012F, 0}, right * size, down * -size, {0.5F + static_cast<float>(which % 2) * 0.25F, 0.5F + static_cast<float>(which / 2) * 0.25F}, 0.25F);
    }
    return shape;
}

}  // namespace lab
