#include "engine/view/grain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

#include "engine/view/noise.hpp"

namespace engine {

namespace {

int around(int i, int many) { return (i % many + many) % many; }

// Numbers for fields that lie `many` by `many` across the picture, and once more those of the other side beyond each edge: so nobody has to ask where it ends.
class Fields {
public:
    template <typename At>
    Fields(int many, At at) : wide_(static_cast<std::size_t>(many) + 2) {
        all_.reserve(wide_ * wide_);
        for (int j = -1; j <= many; ++j) {
            for (int i = -1; i <= many; ++i) {
                all_.push_back(at(i, j));
            }
        }
    }
    const float* at(int i, int j) const { return &all_[static_cast<std::size_t>(j + 1) * wide_ + static_cast<std::size_t>(i + 1)]; }  // those after it lie to its right

private:
    std::size_t wide_;
    std::vector<float> all_;
};
Fields chances(int many, std::uint32_t kind) {
    return {many, [=](int i, int j) { return chance(around(i, many), around(j, many), kind); }};
}

// Soft spots, `many` across the picture.
class Soft {
public:
    Soft(int many, std::uint32_t kind) : many_(static_cast<float>(many)), at_(chances(many, kind)) {}
    float operator()(float u, float v) const {  // both from 0 to 1
        const float x = u * many_, y = v * many_;
        const int i = static_cast<int>(x), j = static_cast<int>(y);
        const auto ease = [](float t) { return t * t * (3 - 2 * t); };
        const float a = ease(x - static_cast<float>(i)), b = ease(y - static_cast<float>(j));
        const float *const above = at_.at(i, j), *const below = at_.at(i, j + 1);
        return std::lerp(std::lerp(above[0], above[1], a), std::lerp(below[0], below[1], a), b);
    }

private:
    float many_;
    Fields at_;
};

}  // namespace

Image make_grain(const Grain& grain) {
    if (grain.stones < 1 || grain.edge < grain.stones || grain.edge > kMostTextureEdge) {
        throw std::invalid_argument("a grain needs a stone, and a point for each");
    }
    const auto edge = static_cast<std::size_t>(grain.edge);
    std::vector<float> light(edge * edge);
    // One stone lies somewhere in each field: where, and how bright it is.
    const Fields stone_x(grain.stones, [&](int i, int j) { return static_cast<float>(i) + chance(around(i, grain.stones), around(j, grain.stones), grain.seed); });
    const Fields stone_y(grain.stones, [&](int i, int j) { return static_cast<float>(j) + chance(around(i, grain.stones), around(j, grain.stones), grain.seed + 1); });
    const Fields stone_own = chances(grain.stones, grain.seed + 2);
    const Soft broad(4, grain.seed + 3), fine(16, grain.seed + 4);
    double sum = 0;
    for (int y = 0; y < grain.edge; ++y) {
        for (int x = 0; x < grain.edge; ++x) {
            const float u = (static_cast<float>(x) + 0.5F) / static_cast<float>(grain.edge), v = (static_cast<float>(y) + 0.5F) / static_cast<float>(grain.edge);
            const float in_x = u * static_cast<float>(grain.stones), in_y = v * static_cast<float>(grain.stones);
            const int i = static_cast<int>(in_x), j = static_cast<int>(in_y);
            // A point belongs to the nearest stone; where two are equally near is a gap.
            float nearest = 9, second = 9, own = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                const float *const at_x = stone_x.at(i - 1, j + dy), *const at_y = stone_y.at(i - 1, j + dy), *const owns = stone_own.at(i - 1, j + dy);
                for (int k = 0; k < 3; ++k) {
                    const float to_x = at_x[k] - in_x, to_y = at_y[k] - in_y, away = std::sqrt(to_x * to_x + to_y * to_y);
                    const bool nearer = away < nearest;
                    second = nearer ? nearest : std::min(second, away);
                    own = nearer ? owns[k] : own;
                    nearest = nearer ? away : nearest;
                }
            }
            const float gap = 1 - std::min((second - nearest) * 3, 1.0F);
            const float spots = 0.6F * broad(u, v) + 0.4F * fine(u, v) - 0.5F;
            const float here = std::max((1 + 2 * grain.uneven * (own - 0.5F)) * (1 - grain.gaps * gap) * (1 + 2 * grain.spots * spots), 0.0F);
            light[static_cast<std::size_t>(y) * edge + static_cast<std::size_t>(x)] = here;
            sum += static_cast<double>(here);
        }
    }
    const auto to_half = static_cast<float>(0.5 * static_cast<double>(light.size()) / sum);
    Image out{grain.edge, grain.edge, {}};
    out.rgba.reserve(4 * light.size());
    for (const float one : light) {
        const std::uint8_t grey = screen_of(one * to_half);
        out.rgba.insert(out.rgba.end(), {grey, grey, grey, 255});
    }
    return out;
}

}  // namespace engine
