#include "engine/tools/smooth_street/sight.hpp"

#include <algorithm>
#include <cmath>

#include "engine/tools/smooth_street/outline.hpp"

namespace street {

namespace {

constexpr double kField = 16;  // metres

std::int64_t field_of(double x) { return static_cast<std::int64_t>(std::floor(x / kField)); }
std::int64_t joined(std::int64_t i, std::int64_t j) { return i * 100'003 + j; }

}  // namespace

std::int64_t Neighbours::key(double x, double z) { return joined(field_of(x), field_of(z)); }

Neighbours::Neighbours(const MapCut& cut) {
    for (const Slice& s : cut.slices) {
        if (s.kind != "Structure" || s.outline.empty()) {
            continue;
        }
        Stands one{.slice = &s, .least = s.outline[0], .most = s.outline[0]};
        for (const Point p : s.outline) {
            one.least = {std::min(one.least.x, p.x), std::min(one.least.z, p.z)}, one.most = {std::max(one.most.x, p.x), std::max(one.most.z, p.z)};
        }
        const auto number = static_cast<std::uint32_t>(all_.size());
        for (std::int64_t i = field_of(one.least.x); i <= field_of(one.most.x); ++i) {
            for (std::int64_t j = field_of(one.least.z); j <= field_of(one.most.z); ++j) {
                fields_[joined(i, j)].push_back(number);
            }
        }
        all_.push_back(one);
    }
}

double Neighbours::covered_to(Point at) const {
    double out = -1000;
    const auto field = fields_.find(key(at.x, at.z));
    if (field == fields_.end()) {
        return out;
    }
    for (const std::uint32_t number : field->second) {
        const Stands& one = all_[number];
        if (one.slice->high > out && at.x > one.least.x && at.x < one.most.x && at.z > one.least.z && at.z < one.most.z && is_in(one.slice->outline, at) &&
            std::ranges::none_of(one.slice->holes, [&](const Line& hole) { return is_in(hole, at); })) {
            out = one.slice->high;
        }
    }
    return out;
}

float chance(std::uint32_t a, std::uint32_t b) {
    std::uint32_t h = a * 0x9E3779B1U ^ (b + 0x85EBCA77U) * 0xC2B2AE3DU;
    h = (h ^ (h >> 15)) * 0x2C1B3C6DU, h = (h ^ (h >> 12)) * 0x297A2D39U, h ^= h >> 15;
    return static_cast<float>(h & 0xFFFFFFU) / static_cast<float>(0x1000000U);
}

}  // namespace street
