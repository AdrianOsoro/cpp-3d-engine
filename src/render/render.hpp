// Draws the grid to PNG files by casting rays through it, with sunlight, shadows and soft corners.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

#include "core/world.hpp"
#include "render/looks.hpp"

using Vec3d = std::array<double, 3>;

// Positions count from the region's north-west corner.
struct View {
    int width = 1400;
    int height = 900;
    Vec3d from{};
    Vec3d to{};
    double field_of_view = 60;  // degrees; ignored for flat views
    double flat_width = 0;      // above 0, parallel rays covering this many blocks from left to right
    int cut_above = top_y;      // hides everything from this height up, to look inside
};

class Renderer {
public:
    Renderer(const World& world, const std::filesystem::path& colours);
    void draw(const View& view, const std::filesystem::path& png) const;

private:
    struct Hit;
    bool cast(const Vec3d& origin, const Vec3d& direction, double limit, int cut_above, Hit& hit) const;
    Colour trace(Vec3d origin, const Vec3d& direction, int cut_above, double haze_from) const;

    const World& world_;
    std::vector<Look> looks_;
};

// Three bytes a pixel, row by row from the top.
void write_png(const std::filesystem::path& path, int width, int height, std::span<const std::uint8_t> rgb);

// The city from straight above, north at the top.
View map_view(int cut_above = top_y);
// From one of the four corners: 0 south-west, 1 south-east, 2 north-east, 3 north-west.
View corner_view(int corner, Vec3d centre = {256, 100, 256}, double width_in_blocks = 740);
