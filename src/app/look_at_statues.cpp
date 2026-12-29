// Draws the statues that have figures of small pieces, much enlarged, on their plinths, as somebody sees them who stands
// some blocks away: look_at_statues FOLDER [BLOCKS AWAY]
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>

#include "core/world.hpp"
#include "life/statue_figures.hpp"
#include "real/landmarks/statues.hpp"
#include "render/render.hpp"

namespace {

constexpr double kScale = 20;  // cells for each block
constexpr double kMiddle = 256, kGround = 61;

void stamp(World& world, const ModelPart& p, double x0, double y0, double z0) {
    const BlockId block = world.id(p.block);
    const auto turn = [&](double x, double y, double z, double way) {
        const double qx = way * p.qx, qy = way * p.qy, qz = way * p.qz, qw = p.qw;
        const double tx = 2 * (qy * z - qz * y), ty = 2 * (qz * x - qx * z), tz = 2 * (qx * y - qy * x);
        return Vec3d{x + qw * tx + qy * tz - qz * ty, y + qw * ty + qz * tx - qx * tz, z + qw * tz + qx * ty - qy * tx};
    };
    const Vec3d half = turn(p.width / 2, p.height / 2, p.length / 2, 1);
    const double mx = (p.x + half[0]) * kScale + x0, my = (p.y + half[1]) * kScale + y0, mz = (p.z + half[2]) * kScale + z0;
    const double reach = std::hypot(p.width, p.height, p.length) / 2 * kScale + 1;
    const auto from = [&](double v) { return static_cast<int>(std::floor(v - reach)); };
    const auto to = [&](double v) { return static_cast<int>(std::ceil(v + reach)); };
    for (int y = from(my); y <= to(my); ++y) {
        for (int z = from(mz); z <= to(mz); ++z) {
            for (int x = from(mx); x <= to(mx); ++x) {
                const Vec3d l = turn((x + 0.5 - mx) / kScale, (y + 0.5 - my) / kScale, (z + 0.5 - mz) / kScale, -1);
                const auto within = [](double v, double size) { return std::abs(v) <= std::max(size, 1 / kScale) / 2; };
                if (within(l[0], p.width) && within(l[1], p.height) && within(l[2], p.length)) {
                    world.set(x, y, z, block);
                }
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "usage: look_at_statues FOLDER [BLOCKS AWAY]");
        return 2;
    }
    const std::filesystem::path folder(argv[1]);
    const double away = argc > 2 ? std::atof(argv[2]) : 6;
    std::filesystem::create_directories(folder);
    const std::vector<Model> models = statue_models();
    std::size_t next = 0;
    int page = 0;
    for (const StatueFigure& f : statue_figures()) {
        World world;
        const BlockId floor = world.id("smooth_stone"), person = world.id("blue_concrete");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                world.set(x, static_cast<int>(kGround) - 1, z, floor);
            }
        }
        real::statues::Statue plinth;
        plinth.name = f.name;
        plinth.out = Dir::south;
        plinth.reach = 2;
        for (const auto& [at, block] : real::statues::blocks_of(plinth)) {
            const ModelPart cube{std::string(block), static_cast<float>(at.x) - 0.5F, static_cast<float>(at.y), static_cast<float>(at.z) - 0.5F, 1, 1, block.contains("sign") ? 0.1F : 1.F};
            stamp(world, cube, kMiddle, kGround, kMiddle);
        }
        for (int n = 0; n < f.models; ++n, ++next) {
            for (const ModelPart& p : models[next].parts) {
                stamp(world, p, kMiddle, kGround + f.lift * kScale, kMiddle);
            }
        }
        stamp(world, {std::string(world.state(person)), 3.2F, 0, 2, 0.5F, 1.8F, 0.3F}, kMiddle, kGround, kMiddle);  // as tall as a player
        const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
        int side = 0;
        for (const double degrees : {0.0, 35.0, -50.0}) {
            const double a = degrees * 3.14159265358979 / 180, d = away * kScale;
            View view;
            view.width = 700;
            view.height = 700;
            view.from = {kMiddle + std::sin(a) * d, kGround + 1.62 * kScale, kMiddle + std::cos(a) * d};
            view.to = {kMiddle, kGround + (f.lift + 0.9) * kScale, kMiddle};
            view.field_of_view = 65;
            renderer.draw(view, folder / std::format("{}-{}.png", page, side++));
        }
        ++page;
    }
    return 0;
}
