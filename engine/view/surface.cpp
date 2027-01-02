#include "engine/view/surface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace engine {

namespace {

// The sun is no point, and a picture has pixels: a surface smoother than this would show its light as single sparks.
constexpr float kSmoothest = 0.06F;
// The flatter light meets a surface, the more is mirrored: C. Schlick's curve, 0 straight on and 1 along the surface.
float flatter(float cosine) {
    const float x = 1 - cosine, x2 = x * x;
    return x2 * x2 * x;
}
Vec3 mixed(Vec3 a, Vec3 b, float part) { return a * (1 - part) + b * part; }

// Of light that comes evenly from everywhere, what white metal mirrors to the eye with a single reflection.
struct AtOnce {
    float lost;       // what it does not mirror
    float flat;       // the part that is there only because of the flat angle
    float lost_mean;  // both on average over all directions
    float flat_mean;
};

// The directions of the tiny mirrors are taken as often as the eye sees them: E. Heitz, "Sampling the GGX Distribution of Visible Normals" (2018). Then nearly
// nothing is left to add up, and few of them are exact enough.
std::array<float, 2> lost_and_flat(float rough, float across) {
    constexpr int kOut = 32, kRound = 12;
    const float a = std::max(rough * rough, 1e-4F), side = std::sqrt(std::max(1 - across * across, 0.0F));
    const Vec3 eye = unit({a * side, 0, across}), up{-eye.z, 0, eye.x};  // z is the normal; the third way is y
    const auto shade = [&](float cosine) { return std::sqrt(cosine * cosine * (1 - a * a) + a * a); };
    double whole = 0, flat = 0;
    for (int i = 0; i < kOut; ++i) {
        // More of them near the rim, where looks begin to miss the sky, and each ring of them turned against the last one.
        const float left = 1 - (static_cast<float>(i) + 0.5F) / kOut, out = std::sqrt(1 - left * left), turned = static_cast<float>(i) * 0.618034F, begins = turned - std::floor(turned);
        for (int k = 0; k < kRound; ++k) {
            const float round = (static_cast<float>(k) + begins) / kRound * std::numbers::pi_v<float>;  // the other half is the same
            const float y = out * std::sin(round), edge = std::sqrt(1 - y * y), x = (1 - eye.z) / 2 * edge + (1 + eye.z) / 2 * out * std::cos(round);
            const Vec3 on_ball = up * x + Vec3{0, y, 0} + eye * std::sqrt(std::max(1 - x * x - y * y, 0.0F));
            const Vec3 half_way = unit({a * on_ball.x, a * on_ball.y, std::max(on_ball.z, 1e-6F)});
            const float meets = half_way.x * side + half_way.z * across, along = 2 * meets * half_way.z - across;
            if (along > 0) {
                const float passes = 2 * left * along * (across + shade(across)) / (across * shade(along) + along * shade(across));
                whole += static_cast<double>(passes), flat += static_cast<double>(passes * flatter(meets));
            }
        }
    }
    constexpr double kAll = kOut * kRound;
    return {static_cast<float>(std::max(1 - whole / kAll, 0.0)), static_cast<float>(flat / kAll)};
}

AtOnce mirrored_at_once(float rough, float across) {
    static const std::vector<std::array<float, 4>> kTable = mirror_table();
    constexpr float kLast = kMirrorTable - 1;
    const float x = std::sqrt(std::clamp(across, 0.0F, 1.0F)) * kLast, y = std::clamp(rough, 0.0F, 1.0F) * kLast;
    const std::size_t left = std::min(static_cast<std::size_t>(x), kMirrorTable - 2), low = std::min(static_cast<std::size_t>(y), kMirrorTable - 2);
    const float right_part = x - static_cast<float>(left), high_part = y - static_cast<float>(low);
    const auto part = [&](std::size_t i) {
        const auto row = [&](std::size_t at) { return kTable[at * kMirrorTable + left][i] * (1 - right_part) + kTable[at * kMirrorTable + left + 1][i] * right_part; };
        return row(low) * (1 - high_part) + row(low + 1) * high_part;
    };
    return {part(0), part(1), part(2), part(3)};
}

// A surface of tiny mirrors, each of which mirrors `straight` straight on and `ends` along itself.
struct Mirrored {
    Vec3 straight;
    float ends;

    // Light that one tiny mirror throws to the next leaves the surface in all directions alike, and a part of it is swallowed each time: C. Kulla and A. Conty,
    // "Revisiting Physically Based Shading at Imageworks" (2017), with the sum over all times by S. McAuley. Of what is lost at once, this comes back.
    Vec3 again(const AtOnce& at_once) const {
        const auto of = [&](float one) {
            const float mean = (20 * one + ends) / 21;  // Schlick's curve over all directions
            return mean * mean * (1 - at_once.lost_mean) / (1 - mean * at_once.lost_mean);
        };
        return {of(straight.x), of(straight.y), of(straight.z)};
    }
    // Of light from everywhere, all that goes to the eye without having been inside.
    Vec3 all(const AtOnce& at_once) const { return of_parts(at_once.lost, at_once.flat, again(at_once)); }
    Vec3 mean(const AtOnce& at_once) const { return of_parts(at_once.lost_mean, at_once.flat_mean, again(at_once)); }

private:
    Vec3 of_parts(float lost, float flat, Vec3 back) const { return straight * (1 - lost - flat) + Vec3{ends, ends, ends} * flat + back * lost; }
};
Mirrored mirrors_of(const Material& m, const StraightOn& on) { return {mixed(on.share, {m.red, m.green, m.blue}, m.metal), on.flat * (1 - m.metal) + m.metal}; }
// What does not go inside, of any colour: else what is mirrored in one colour would come out in another.
Mirrored keeps_out(const StraightOn& on) {
    const float most = std::max({on.share.x, on.share.y, on.share.z});
    return {{most, most, most}, on.flat};
}

}  // namespace

std::vector<std::array<float, 4>> mirror_table() {
    std::vector<std::array<float, 4>> table;
    table.reserve(kMirrorTable * kMirrorTable);
    constexpr float kLast = kMirrorTable - 1;
    for (std::size_t row = 0; row < kMirrorTable; ++row) {
        for (std::size_t i = 0; i < kMirrorTable; ++i) {
            const float root = static_cast<float>(i) / kLast;
            const auto [lost, flat] = lost_and_flat(static_cast<float>(row) / kLast, std::max(root * root, 1e-5F));
            table.push_back({lost, flat, 0, 0});
        }
        // The mean over all directions, each counted by its cosine, of what is read between the numbers.
        const std::span<std::array<float, 4>> here = std::span(table).last(kMirrorTable);
        std::array<double, 2> sum{};
        constexpr int kSteps = 16;
        for (int step = 0; step < kSteps * static_cast<int>(kMirrorTable - 1); ++step) {
            const std::size_t left = static_cast<std::size_t>(step / kSteps);
            const float part = (static_cast<float>(step % kSteps) + 0.5F) / kSteps, root = (static_cast<float>(left) + part) / kLast;
            for (std::size_t k = 0; k < 2; ++k) {
                sum[k] += static_cast<double>((here[left][k] * (1 - part) + here[left + 1][k] * part) * 4 * root * root * root / (kSteps * kLast));
            }
        }
        for (std::array<float, 4>& one : here) {
            one[2] = static_cast<float>(sum[0]), one[3] = static_cast<float>(sum[1]);
        }
    }
    return table;
}

Vec3 back_from_sun(const Material& m, Vec3 normal, Vec3 to_eye, Vec3 to_sun, const StraightOn& on) {
    const float along = dot(normal, to_sun), across = std::max(dot(normal, to_eye), 1e-4F);
    if (along <= 0) {
        return {};
    }
    const float even = std::max(m.rough, kSmoothest), a = even * even;
    // How many of the tiny mirrors stand just so that they send the sun to the eye. Usually it is written with 1 - cosine squared, which
    // for smooth surfaces is the difference of two equal numbers; the cross product has the same value with all its digits.
    const Vec3 half_way = unit(to_eye + to_sun), side = cross(normal, half_way);
    const float h = a * dot(normal, half_way), spread = a / (dot(side, side) + h * h);
    const float hidden = 0.5F / (along * std::sqrt(across * across * (1 - a * a) + a * a) + across * std::sqrt(along * along * (1 - a * a) + a * a));
    const AtOnce to_the_eye = mirrored_at_once(even, across), from_the_sun = mirrored_at_once(even, along);
    const Mirrored mirrors = mirrors_of(m, on), keeps = keeps_out(on);
    const Vec3 once = mirrors.straight + (Vec3{mirrors.ends, mirrors.ends, mirrors.ends} - mirrors.straight) * flatter(std::max(dot(half_way, to_sun), 0.0F));
    const Vec3 mirrored = once * (spread * spread * hidden) + mirrors.again(to_the_eye) * (to_the_eye.lost * from_the_sun.lost / std::max(to_the_eye.lost_mean, 1e-6F));
    // What goes in has passed the surface, and passes it again on its way out; each time what is mirrored is missing. glTF counts one passage
    // alone: then a smooth white thing seen at a flat angle sends out half as much again as it gets. The last number is what passes on average.
    const float passes = (1 - keeps.all(to_the_eye).x) * (1 - keeps.all(from_the_sun).x) / std::max(1 - keeps.mean(to_the_eye).x, 1e-4F);
    return (Vec3{m.red, m.green, m.blue} * ((1 - m.metal) * passes) + mirrored) * along;
}

FromAround back_from_around(const Material& m, float across, const StraightOn& on) {
    const AtOnce at_once = mirrored_at_once(std::max(m.rough, kSmoothest), across);
    return {mirrors_of(m, on).all(at_once), Vec3{m.red, m.green, m.blue} * ((1 - m.metal) * (1 - keeps_out(on).all(at_once).x))};
}

}  // namespace engine
