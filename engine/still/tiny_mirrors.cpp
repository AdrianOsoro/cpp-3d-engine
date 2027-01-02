#include "engine/still/tiny_mirrors.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "engine/still/chances.hpp"

namespace engine::still {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr std::size_t kRough = 48, kAcross = 64;
constexpr std::uint32_t kLooks = 1024;  // for each place in the table
constexpr float kFlattest = 1e-4F;

class Table {
public:
    Table() : all_(kRough * kAcross), means_(kRough) {
        for (std::size_t i = 0; i < kRough; ++i) {
            const TinyMirrors mirrors(static_cast<float>(i) / (kRough - 1));
            for (std::size_t j = 0; j < kAcross; ++j) {
                all_[i * kAcross + j] = summed(mirrors, std::max(across_of(j), kFlattest));
            }
            // Between two places it is straight, as at() has it. With c = x * x the mean 2 * sum of E c dc is 4 * sum of E x^3 dx.
            double whole = 0, flat = 0;
            constexpr int kSteps = 512;
            for (int k = 0; k < kSteps; ++k) {
                const float x = (static_cast<float>(k) + 0.5F) / kSteps;
                const AllMirrored one = between(i, x * (kAcross - 1));
                whole += static_cast<double>(4 * x * x * x * one.whole) / kSteps, flat += static_cast<double>(4 * x * x * x * one.flat) / kSteps;
            }
            means_[i] = {static_cast<float>(whole), static_cast<float>(flat)};
        }
    }
    AllMirrored at(float rough, float across) const {
        const auto [low, part] = row(rough);
        const float x = std::sqrt(std::clamp(across, 0.0F, 1.0F)) * (kAcross - 1);
        return mixed(between(low, x), between(low + 1, x), part);
    }
    AllMirrored mean(float rough) const {
        const auto [low, part] = row(rough);
        return mixed(means_[low], means_[low + 1], part);
    }

private:
    struct Row {
        std::size_t low;
        float part;
    };
    static Row row(float rough) {
        const float y = std::clamp(rough, 0.0F, 1.0F) * (kRough - 1);
        const auto low = std::min(static_cast<std::size_t>(y), kRough - 2);
        return {low, y - static_cast<float>(low)};
    }
    static float across_of(std::size_t j) {  // more room at flat angles, where it changes fastest
        const float x = static_cast<float>(j) / (kAcross - 1);
        return x * x;
    }
    static AllMirrored mixed(AllMirrored a, AllMirrored b, float part) { return {a.whole + (b.whole - a.whole) * part, a.flat + (b.flat - a.flat) * part}; }
    AllMirrored between(std::size_t i, float x) const {
        const auto low = std::min(static_cast<std::size_t>(x), kAcross - 2);
        return mixed(all_[i * kAcross + low], all_[i * kAcross + low + 1], x - static_cast<float>(low));
    }
    static AllMirrored summed(const TinyMirrors& mirrors, float across) {
        const Vec3 eye{std::sqrt(1 - across * across), 0, across};
        double whole = 0, flat = 0;
        for (std::uint32_t k = 0; k < kLooks; ++k) {
            const std::array<float, 2> chance{(static_cast<float>(k) + 0.5F) / kLooks, static_cast<float>(upside_down(k) >> 8) * 0x1p-24F};
            const Vec3 half_way = mirrors.one_of(eye, chance);
            const float hits = dot(eye, half_way), along = 2 * hits * half_way.z - across;
            if (along > 0) {
                const float left = 4 * mirrors.hidden(across, along) * across * along / mirrors.seen(across);
                whole += static_cast<double>(left), flat += static_cast<double>(left * flatter(hits));
            }
        }
        return {static_cast<float>(whole / kLooks), static_cast<float>(flat / kLooks)};
    }

    std::vector<AllMirrored> all_, means_;
};
const Table& table() {
    static const Table once;
    return once;
}

}  // namespace

TinyMirrors::TinyMirrors(float rough) : even(std::max(rough, kSmoothest) * std::max(rough, kSmoothest)) {}

float TinyMirrors::spread(Vec3 h) const {
    // The usual 1 - cosine squared is for smooth surfaces the difference of two equal numbers; here it is a sum.
    const float up = even * h.z, part = even / (h.x * h.x + h.y * h.y + up * up);
    return part * part / kPi;
}
float TinyMirrors::seen(float across) const { return 2 * across / (across + std::sqrt(even * even + (1 - even * even) * across * across)); }
float TinyMirrors::hidden(float across, float along) const {
    const float square = even * even;
    return 0.5F / (along * std::sqrt(across * across * (1 - square) + square) + across * std::sqrt(along * along * (1 - square) + square));
}
Vec3 TinyMirrors::one_of(Vec3 to_eye, std::array<float, 2> chance) const {
    const Vec3 stretched = unit({to_eye.x * even, to_eye.y * even, to_eye.z});
    const float round = 2 * kPi * chance[1], z = (1 - chance[0]) * (1 + stretched.z) - stretched.z, flat = std::sqrt(std::clamp(1 - z * z, 0.0F, 1.0F));
    const Vec3 h = Vec3{flat * std::cos(round), flat * std::sin(round), z} + stretched;
    return unit({h.x * even, h.y * even, std::max(h.z, 1e-7F)});
}

AllMirrored all_mirrored(float rough, float across) { return table().at(rough, across); }
AllMirrored all_mirrored(float rough) { return table().mean(rough); }

}  // namespace engine::still
