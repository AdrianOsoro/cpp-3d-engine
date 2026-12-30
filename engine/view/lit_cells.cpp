#include "engine/view/lit_cells.hpp"

#include <algorithm>
#include <cmath>

#include "engine/voxel/cell_light.hpp"

namespace engine {

LitCellsNews news_of(CellLight& light, Vec3 glow, std::vector<LitTexels>& texels, std::vector<LitSection>& changed) {
    std::vector<Int3> which;
    light.take_changed(which);
    texels.resize(which.size());
    changed.clear();
    for (std::size_t i = 0; i < which.size(); ++i) {
        light.write(which[i], texels[i]);
        changed.push_back({which[i], &texels[i]});
    }
    return {.low = light.low(), .sections = light.sections(), .glow = glow, .changed = changed};
}

std::size_t LitCells::place(Int3 cell) const {
    return static_cast<std::size_t>(((cell.z & (cells_.z - 1)) * cells_.y + (cell.y & (cells_.y - 1))) * cells_.x + (cell.x & (cells_.x - 1)));
}

void LitCells::take(const LitCellsNews& news) {
    low_ = news.low * kSectionEdge;
    glow_ = news.glow;
    if (const Int3 cells = news.sections * kSectionEdge; cells != cells_) {
        cells_ = cells;
        texels_.assign(static_cast<std::size_t>(cells.x) * static_cast<std::size_t>(cells.y) * static_cast<std::size_t>(cells.z), {});
    }
    for (const LitSection& section : news.changed) {
        const Int3 from = section.at * kSectionEdge;
        std::size_t next = 0;
        for (int z = 0; z < kSectionEdge; ++z) {
            for (int y = 0; y < kSectionEdge; ++y) {
                for (int x = 0; x < kSectionEdge; ++x, next += 4) {
                    std::copy_n(section.texels->begin() + static_cast<std::ptrdiff_t>(next), 4, texels_[place(from + Int3{x, y, z})].begin());
                }
            }
        }
    }
}

std::array<float, 3> LitCells::level_at(Vec3 in) const {
    const Vec3 from{in.x - 0.5F, in.y - 0.5F, in.z - 0.5F};
    const Int3 first{static_cast<int>(std::floor(from.x)), static_cast<int>(std::floor(from.y)), static_cast<int>(std::floor(from.z))};
    float sky = 0, glow = 0, open = 0;
    for (int k = 0; k < 8; ++k) {
        const int dx = k & 1, dy = k >> 1 & 1, dz = k >> 2;
        const auto part = [](float at, int cell, int d) { const float over = at - static_cast<float>(cell); return d == 1 ? over : 1 - over; };
        const float weight = part(from.x, first.x, dx) * part(from.y, first.y, dy) * part(from.z, first.z, dz);
        const auto& texel = texels_[place(low_ + first + Int3{dx, dy, dz})];
        sky += weight * static_cast<float>(texel[0]);
        glow += weight * static_cast<float>(texel[1]);
        open += weight * static_cast<float>(texel[2]);
    }
    return open < 1 ? std::array{0.0F, 0.0F, open / 255} : std::array{std::min(sky / open, 1.0F), std::min(glow / open, 1.0F), open / 255};
}

Reaches LitCells::at(Place point, Vec3 outward) const {
    if (cells_.x == 0) {
        return {};
    }
    // The middle of the cell before the face lies half a cell in front of it.
    const auto inside = [](double at, float out, int low) { return static_cast<float>(at - low) + 0.5F * out; };
    const Vec3 size{static_cast<float>(cells_.x), static_cast<float>(cells_.y), static_cast<float>(cells_.z)};
    Vec3 in{inside(point.x, outward.x, low_.x), inside(point.y, outward.y, low_.y), inside(point.z, outward.z, low_.z)};
    const float edge = std::min({in.x, in.z, size.x - in.x, size.z - in.z}), known = std::clamp((edge - kDark) / kFades, 0.0F, 1.0F);
    if (known == 0 || in.y >= size.y) {
        return {};
    }
    in.y = std::clamp(in.y, 0.5F, size.y - 0.5F);
    const auto [sky, level, open] = level_at(in);
    float glow = level * level;
    if (glow > 0) {
        const auto then = level_at({in.x + outward.x, std::clamp(in.y + outward.y, 0.5F, size.y - 0.5F), in.z + outward.z});
        glow *= 1 + 0.5F * then[2] * std::clamp((then[1] - level) * 15, -1.0F, 1.0F);
    }
    return {1 - known + known * sky * sky, glow_ * (known * glow)};
}

}  // namespace engine
