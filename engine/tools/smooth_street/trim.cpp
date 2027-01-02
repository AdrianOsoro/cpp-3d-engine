#include "engine/tools/smooth_street/trim.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/tools/smooth_street/looks.hpp"
#include "engine/tools/smooth_street/sight.hpp"

namespace street {

namespace {

// How high a hole is at this place across it.
float top_at(const Hole& hole, float x) {
    if (!(hole.rise > 0)) {
        return hole.high;
    }
    const float half = (hole.right - hole.left) / 2, radius = (half * half + hole.rise * hole.rise) / (2 * hole.rise), from = x - (hole.left + hole.right) / 2;
    return hole.high - radius + std::sqrt(std::max(radius * radius - from * from, 0.0F));
}

}  // namespace

void glass(Solid& to, Stuff stuff, const Front& f, const Hole& hole, float back) {
    engine::Shape& shape = to.of(stuff);
    const std::size_t first = shape.corners.size();
    pane(to, stuff, f, hole, back);
    if (!has_rooms(look_of(stuff).cover)) {
        return;
    }
    // Which of the rooms is behind it depends on where it is, so that it is the same each time.
    const Vec3 at = f(hole.left, hole.low, 0);
    const auto x = static_cast<std::uint32_t>(std::lround((at.x - at.z * 3) * 20)), y = static_cast<std::uint32_t>(std::lround(at.y * 20));
    const float column = std::floor(chance(x, y) * kRoomsAcross), row = std::floor(chance(y, x + 1) * kRoomsAcross);
    for (std::size_t i = first; i < shape.corners.size(); ++i) {
        const Vec3 from = shape.corners[i].at - f.at;
        const float u = std::clamp((dot(from, f.right) - hole.left) / (hole.right - hole.left), 0.02F, 0.98F), v = std::clamp((hole.high - dot(from, f.up)) / (hole.high - hole.low), 0.02F, 0.98F);
        shape.corners[i].texture = {(column + u) / kRoomsAcross, (row + v) / kRoomsAcross};
    }
}

void sash(Solid& to, const Front& f, const Hole& hole, const Sash& how) {
    glass(to, how.glass, f, hole, how.back);
    const float front = -how.back + 0.07F, thin = -how.back + 0.045F;
    const float spring = hole.high - hole.rise;
    // The frame: two posts, a sill, and along the top its arch.
    box(to, how.frame, f, {hole.left, hole.low, -how.back}, {hole.left + how.wide, spring, front}, kNoBack | kNoBottom);
    box(to, how.frame, f, {hole.right - how.wide, hole.low, -how.back}, {hole.right, spring, front}, kNoBack | kNoBottom);
    box(to, how.frame, f, {hole.left + how.wide, hole.low, -how.back}, {hole.right - how.wide, hole.low + how.wide, front}, kNoBack | kNoBottom | kNoSides);
    const auto arch = arch_of(hole);
    const float middle = (hole.left + hole.right) / 2;
    for (std::size_t i = 0; i + 1 < arch.size(); ++i) {
        const auto inner = [&](std::array<float, 2> p) { return hole.rise > 0 ? std::array{p[0] + (middle - p[0]) * how.wide / ((hole.right - hole.left) / 2), p[1] - how.wide * (p[1] - spring) / hole.rise} : std::array{p[0], p[1] - how.wide}; };
        const auto a = arch[i], b = arch[i + 1], c = inner(a), d = inner(b);
        face(to, how.frame, {f(c[0], c[1], front), f(d[0], d[1], front), f(b[0], b[1], front), f(a[0], a[1], front)});
        face(to, how.frame, {f(c[0], c[1], -how.back), f(d[0], d[1], -how.back), f(d[0], d[1], front), f(c[0], c[1], front)});
    }
    for (int i = 1; i < how.columns; ++i) {
        const float x = std::lerp(hole.left, hole.right, static_cast<float>(i) / static_cast<float>(how.columns));
        box(to, how.frame, f, {x - how.bar, hole.low + how.wide, -how.back}, {x + how.bar, top_at(hole, x) - how.wide * 0.5F, thin}, kNoBack | kNoBottom | kNoTop);
    }
    for (int i = 1; i < how.rows; ++i) {
        const float y = std::lerp(hole.low, spring, static_cast<float>(i) / static_cast<float>(how.rows - (hole.rise > 0 ? 1 : 0)));
        box(to, how.frame, f, {hole.left + how.wide, y - how.bar, -how.back}, {hole.right - how.wide, y + how.bar, thin - 0.004F}, kNoBack | kNoSides);
    }
}

void sill(Solid& to, Stuff stuff, const Front& f, const Hole& hole, float out, float high) {
    box(to, stuff, f, {hole.left - 0.12F, hole.low - high, 0}, {hole.right + 0.12F, hole.low, out}, kNoBack);
    streaks(to, f, hole.left - 0.14F, hole.right + 0.14F, hole.low - high, 0.9F + 0.35F * (hole.right - hole.left));
}

void streaks(Solid& to, const Front& f, float left, float right, float top, float down, float out) {
    constexpr float kWide = 4;  // metres of wall for the whole picture
    const Vec3 at = f(left, top, 0);
    const float begins = std::fmod(std::abs(at.x * 0.37F + at.z * 0.61F + at.y * 0.23F), 1.0F), ends = begins + (right - left) / kWide;
    const float low = std::min(top, top - down), high = std::max(top, top - down);
    picture(to, Stuff::dirt, {f(left, low, out), f(right, low, out), f(right, high, out), f(left, high, out)}, down > 0 ? std::array{begins, 0.0F, ends, 1.0F} : std::array{begins, 1.0F, ends, 0.0F});
}

void slab(Solid& to, Stuff stuff, const Front& f, float left, float right, float low, float high, float out) {
    box(to, stuff, f, {left, low, 0}, {right, high, out}, kNoBack);
    constexpr float kSmall = 0.9F, kTall = 3;
    if (right - left < kSmall || (stuff != Stuff::render && stuff != Stuff::render_plain)) {
        return;
    }
    if (high - low > kTall) {  // a pier: from its head down, and up from its foot
        streaks(to, f.moved(0, 0, out), left, right, high, std::min(5.0F, (high - low) * 0.6F)), streaks(to, f.moved(0, 0, out), left, right, low, -0.9F);
    } else if (high - low < 1) {  // a band: on the wall below it
        streaks(to, f, left, right, low, 1.5F);
    }
}

void balustrade(Solid& to, Stuff stuff, const Front& f, float left, float right, float low, float high, float middle) {
    constexpr float kRail = 0.16F, kHalf = 0.17F, kApart = 0.34F;
    box(to, stuff, f, {left, low, middle - kHalf}, {right, low + kRail, middle + kHalf});
    box(to, stuff, f, {left, high - kRail, middle - kHalf - 0.03F}, {right, high, middle + kHalf + 0.03F});
    const int count = std::max(1, static_cast<int>((right - left) / kApart));
    const float tall = high - low - 2 * kRail;
    const Profile post{{0.05F, 0}, {0.085F, tall * 0.3F}, {0.045F, tall * 0.65F}, {0.07F, tall}};
    for (int i = 0; i < count; ++i) {
        turned(to, stuff, f.moved(std::lerp(left, right, (static_cast<float>(i) + 0.5F) / static_cast<float>(count)), low + kRail, middle), post, 6);
    }
}

void column(Solid& to, Stuff shaft, Stuff ends, const Front& f, float radius, float high) {
    const float foot = radius * 0.9F, head = radius * 1.1F, wide = radius * 1.35F;
    box(to, ends, f, {-wide, 0, -wide}, {wide, foot * 0.5F, wide}, kNoBottom);
    turned(to, ends, f.moved(0, foot * 0.5F, 0), {{wide * 0.95F, 0}, {radius, foot * 0.5F}}, 16);
    turned(to, shaft, f.moved(0, foot, 0), {{radius, 0}, {radius * 0.98F, (high - foot - head) * 0.4F}, {radius * 0.86F, high - foot - head}}, 16);
    turned(to, ends, f.moved(0, high - head, 0), {{radius * 0.9F, 0}, {wide * 0.95F, head * 0.55F}}, 16);
    box(to, ends, f, {-wide, high - head * 0.45F, -wide}, {wide, high, wide});
}

void dentils(Solid& to, Stuff stuff, const Front& f, float left, float right, float low, float high, float out, float apart) {
    const int count = std::max(1, static_cast<int>(std::lround((right - left) / apart)));
    const float step = (right - left) / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        const float x = left + (static_cast<float>(i) + 0.25F) * step;
        box(to, stuff, f, {x, low, 0}, {x + step / 2, high, out}, kNoBack | kNoTop);
    }
}

void clock(Solid& to, const Front& f, float radius, double hour, Stuff ring) {
    constexpr int kParts = 32;
    constexpr float kTau = 2 * std::numbers::pi_v<float>;
    const float deep = radius * 0.12F;
    // The ring is turned about the line that looks at the viewer.
    turned(to, ring, {f.at, f.right, f.out, f.up * -1}, {{radius, deep * 0.4F}, {radius * 1.02F, deep}, {radius * 1.14F, deep}, {radius * 1.16F, 0}}, kParts);
    std::vector<Vec3> rim;
    engine::Shape& dial = to.of(Stuff::clock_face);
    const auto first = static_cast<std::uint32_t>(dial.corners.size());
    for (int i = 0; i < kParts; ++i) {
        const float a = kTau * static_cast<float>(i) / kParts, x = std::cos(a), y = std::sin(a);
        dial.corners.push_back({.at = f(x * radius, y * radius, deep * 0.4F), .normal = f.out, .texture = {0.5F + x / 2, 0.5F - y / 2}, .along = {f.right.x, f.right.y, f.right.z, -1}});
        if (i >= 2) {
            dial.triangles.insert(dial.triangles.end(), {first, first + static_cast<std::uint32_t>(i) - 1, first + static_cast<std::uint32_t>(i)});
        }
    }
    const auto hand = [&](double rounds, float long_, float half, float z) {
        const auto a = static_cast<float>(rounds) * kTau;
        const Vec3 way = f.right * std::sin(a) + f.up * std::cos(a), side = f.right * std::cos(a) - f.up * std::sin(a);
        const Vec3 at = f.at + f.out * z;
        face(to, Stuff::clock_hand, {at - side * half - way * (long_ * 0.2F), at + side * half - way * (long_ * 0.2F), at + side * (half * 0.5F) + way * long_, at - side * (half * 0.5F) + way * long_});
    };
    hand(hour / 12, radius * 0.52F, radius * 0.06F, deep * 0.6F);
    hand(hour, radius * 0.80F, radius * 0.04F, deep * 0.8F);
}

Profile sized(const Profile& profile, float out, float high) {
    Profile result = profile;
    for (auto& [x, y] : result) {
        x *= out, y *= high;
    }
    return result;
}

}  // namespace street
