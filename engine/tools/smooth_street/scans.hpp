// Surfaces scanned from real ones, as materials/get.py fetched them: colour, which way they lean, and how rough and shaded they are.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/view/relief.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace street {

struct Scan {
    int edge = 0;
    float metres = 1;                    // it covers so many each way
    std::vector<std::uint8_t> colour, normals, arm;  // four numbers a point each; the last is shade, rough and metal
    std::array<float, 3> mean{1, 1, 1};  // of the colour, 0 to 1

    // At a place in pictures, between its points.
    std::array<float, 3> detail(float u, float v) const;  // its colour as a part of what it is on average
    std::array<float, 2> lean(float u, float v) const;    // to the right and up
    std::array<float, 2> shade_rough(float u, float v) const;
};
Scan smaller(const Scan& scan, int edge);  // each point is the mean of all that fall into it

// All that there are; none if nobody has fetched them, and then everything is painted by program alone.
class Scans {
public:
    explicit Scans(const std::filesystem::path& folder);
    bool empty() const { return all_.empty(); }
    const Scan* find(std::string_view name) const;

private:
    std::map<std::string, Scan, std::less<>> all_;
};

engine::Image image_of(const Scan& scan);
engine::NumberImage normals_of(const Scan& scan);
// The bumps of a relief, with those of a scan on top, which fits into it `times` times.
engine::NumberImage normals_of(const engine::Relief& relief, const Scan* fine, int times, float strength);

}  // namespace street
