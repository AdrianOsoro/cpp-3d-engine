#include "engine/tools/convert/holes.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "engine/view/halved.hpp"

namespace convert {

using namespace engine;

void colour_holes(Image& image) {
    must_fit(image);
    // Each colour as often as it is there; and then the same, smaller and smaller, so that every hole soon finds something.
    std::vector<Numbers> levels{{image.width, image.height, {}}};
    levels[0].all.reserve(image.rgba.size());
    bool holes = false, something = false;
    for (std::size_t i = 0; i < image.rgba.size(); ++i) {
        const float there = static_cast<float>(image.rgba[i | 3U]) / 255;
        levels[0].all.push_back(i % kNumbersEach == 3 ? there : light_of(image.rgba[i]) * there);
        holes = holes || there == 0, something = something || there > 0;
    }
    if (!holes || !something) {
        return;
    }
    while (levels.back().width > 1 || levels.back().height > 1) {
        levels.push_back(halved(levels.back()));
    }
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const std::size_t point = static_cast<std::size_t>(y * image.width + x) * kNumbersEach;
            if (image.rgba[point + 3] != 0) {
                continue;
            }
            for (std::size_t level = 1; level < levels.size(); ++level) {
                const Numbers& from = levels[level];
                const std::size_t near = static_cast<std::size_t>(std::min(y >> level, from.height - 1) * from.width + std::min(x >> level, from.width - 1)) * kNumbersEach;
                if (const float there = from.all[near + 3]; there > 0) {
                    for (std::size_t i = 0; i < 3; ++i) {
                        image.rgba[point + i] = screen_of(from.all[near + i] / there);
                    }
                    break;
                }
            }
        }
    }
}

}  // namespace convert
