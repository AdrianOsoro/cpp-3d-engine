// Draws which landscape every part of Victoria has: draw_landscapes HEIGHTS OUT.png [blocks per pixel]; or, to ask for places
// by latitude and longitude: draw_landscapes HEIGHTS at LAT LON
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <print>
#include <string_view>
#include <thread>
#include <vector>

#include "real/bush/landscapes.hpp"
#include "real/land.hpp"
#include "real/victoria.hpp"
#include "render/png.hpp"

using namespace real;
using bush::Landscape;

namespace {

std::array<double, 3> ink(Landscape landscape) {
    constexpr std::array<double, 3> kInks[bush::kLandscapes]{{214, 128, 82}, {232, 206, 120}, {150, 108, 78}, {90, 150, 160}, {196, 198, 130}, {168, 188, 110},
                                                             {96, 142, 78}, {30, 92, 56}, {70, 118, 110}, {170, 176, 190}, {244, 244, 250}, {150, 120, 160}};
    return kInks[static_cast<std::size_t>(landscape)];
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::println(stderr, "draw_landscapes HEIGHTS OUT.png [blocks per pixel] | draw_landscapes HEIGHTS at LAT LON");
        return 2;
    }
    const Land land(argv[1], {}, [](LandHints&) {});
    const auto height = [&](Metres p) {
        const Cell cell = to_cell(Projection::to_degrees(p));
        return land.raw(static_cast<int>(cell.column), static_cast<int>(cell.row));
    };
    if (std::string_view(argv[2]) == "at" && argc == 5) {
        const Metres p = Projection::to_blocks({std::atof(argv[3]), std::atof(argv[4])});
        const bush::Climate c = bush::Landscapes(static_cast<int>(p.x), static_cast<int>(p.z), static_cast<int>(p.x), static_cast<int>(p.z)).climate(p.x, p.z);
        std::println("{:.0f} {:.0f}: {}, height {:.0f}, rain {:.0f}, sea {:.0f}, river {:.2f}, lava {:.2f}, gold {:.2f}", p.x, p.z, bush::name_of(bush::landscape_at(p.x, p.z, height(p))), height(p), c.rain, c.to_sea, c.river, c.lava, c.gold);
        return 0;
    }
    const int step = argc > 3 ? std::max(64, std::atoi(argv[3])) : 1024;
    constexpr int kX0 = -375000, kX1 = 445000, kZ0 = -330000, kZ1 = 165000;
    const int wide = (kX1 - kX0) / step, high = (kZ1 - kZ0) / step;
    const Line border = around_victoria();
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(wide) * static_cast<std::size_t>(high) * 3, 255);
    std::vector<std::jthread> threads;
    constexpr int kThreads = 4;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t] {
            for (int j = t; j < high; j += kThreads) {
                const bush::Landscapes all(kX0, kZ0 + j * step, kX1, kZ0 + j * step);
                for (int i = 0; i < wide; ++i) {
                    const Metres p{kX0 + i * static_cast<double>(step), kZ0 + j * static_cast<double>(step)};
                    const Degrees at = Projection::to_degrees(p);
                    if (!inside(border, {at.lon, -at.lat})) {
                        continue;
                    }
                    const double h = height(p), slope = h - height({p.x - step / 2.0, p.z - step / 2.0});
                    std::array<double, 3> colour{130, 175, 215};
                    if (h > 0) {
                        colour = ink(all.at(p.x, p.z, h));
                        const double light = std::clamp(slope * 0.004 * 512 / step * 2, -0.3, 0.3);
                        for (double& c : colour) {
                            c = std::lerp(c, light > 0 ? 255.0 : 0.0, std::abs(light));
                        }
                    }
                    for (std::size_t c = 0; c < 3; ++c) {
                        pixels[(static_cast<std::size_t>(j) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(i)) * 3 + c] = static_cast<std::uint8_t>(colour[c]);
                    }
                }
            }
        });
    }
    threads.clear();
    write_png(argv[2], wide, high, pixels);
}
