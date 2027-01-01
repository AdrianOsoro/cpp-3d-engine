#include "engine/still/kept_picture.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace engine::still {

namespace {

const std::array<float, 256>& lights() {
    static const auto all = [] {
        std::array<float, 256> out{};
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = light_of(static_cast<std::uint8_t>(i));
        }
        return out;
    }();
    return all;
}

int held(int i, int many, PictureEdge edge) {
    if (edge == PictureEdge::ends) {
        return std::clamp(i, 0, many - 1);
    }
    const int round = edge == PictureEdge::mirrored ? 2 * many : many, in = (i % round + round) % round;
    return in < many ? in : round - 1 - in;
}

}  // namespace

KeptPicture::KeptPicture(const Image& colours) : kind_(Kind::colours), width_(colours.width), height_(colours.height), bytes_(colours.rgba), mean_(mean_light(colours)) {}
KeptPicture::KeptPicture(const Relief& relief) : kind_(Kind::relief), width_(relief.width), height_(relief.height), bytes_(relief.points) { must_fit(relief); }
KeptPicture::KeptPicture(const NumberImage& numbers) : kind_(Kind::numbers), width_(numbers.width), height_(numbers.height), bytes_(numbers.rgba) { must_fit(numbers.width, numbers.height, numbers.rgba.size()); }

std::array<float, 4> KeptPicture::at(float right, float down, PictureEdge across, PictureEdge along) const {
    // Beyond a million times round a float has no places left to tell the points apart.
    const auto place = [](float part, int many) { return std::isfinite(part) && std::abs(part) < 1e6F ? part * static_cast<float>(many) - 0.5F : 0.0F; };
    const float x = place(right, width_), y = place(down, height_), left = std::floor(x), above = std::floor(y);
    const float dx = x - left, dy = y - above;
    const int i = static_cast<int>(left), j = static_cast<int>(above);
    std::array<float, 4> out{};
    for (int corner = 0; corner < 4; ++corner) {
        const int m = corner & 1, n = corner >> 1;
        const float share = (m != 0 ? dx : 1 - dx) * (n != 0 ? dy : 1 - dy);
        if (share == 0) {
            continue;
        }
        const std::size_t first = 4 * (static_cast<std::size_t>(held(j + n, height_, along)) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(held(i + m, width_, across)));
        for (std::size_t k = 0; k < 4; ++k) {
            const std::uint8_t byte = bytes_[first + k];
            out[k] += share * (kind_ == Kind::colours && k < 3 ? lights()[byte] : static_cast<float>(byte) / 255);
        }
    }
    return out;
}

}  // namespace engine::still
