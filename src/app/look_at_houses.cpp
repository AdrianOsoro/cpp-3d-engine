// Draws the buildings of one culture side by side, to judge them without the game:
//   look_at_houses FOLDER CULTURE [SEED] [SLOPE]
// or lists where its nearest villages are, for `city render`:
//   look_at_houses villages CULTURE [SEED]
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <string_view>

#include "building/culture.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "country/atlas.hpp"
#include "render/render.hpp"

int main(int argc, char** argv) {
    if (argc < 3) {
        std::println(stderr, "usage: look_at_houses FOLDER CULTURE [SEED] [SLOPE]");
        return 2;
    }
    if (std::string_view(argv[1]) == "villages") {
        const Atlas atlas(argc > 3 ? std::stoull(argv[3]) : 1);
        int shown = 0;
        for (int far = 0; far < 24 && shown < 3; ++far) {
            for (int z = -far; z <= far; ++z) {
                for (int x = -far; x <= far; ++x) {
                    const auto village = std::max(std::abs(x), std::abs(z)) == far ? atlas.village(x, z) : std::nullopt;
                    if (village && shown < 3 && culture::name_of(culture::culture_at(atlas, village->x, village->z)) == argv[2]) {
                        std::println("{} {},{} {} {} {}", argv[2], x, z, static_cast<int>(village->x), static_cast<int>(village->ground), static_cast<int>(village->z));
                        ++shown;
                    }
                }
            }
        }
        return 0;
    }
    const std::filesystem::path folder(argv[1]);
    std::filesystem::create_directories(folder);
    const std::string_view wanted(argv[2]);
    const std::uint64_t seed = argc > 3 ? std::stoull(argv[3]) : 1;
    const int slope = argc > 4 ? std::stoi(argv[4]) : 0;
    constexpr int kGround = 70, kStreet = 100;
    for (const culture::Culture kind : culture::kCultures) {
        if (culture::name_of(kind) != wanted) {
            continue;
        }
        World world;
        const BlockId grass = world.id("grass_block[snowy=false]"), stone = world.id("stone"), road = world.id("gray_concrete");
        const auto height = [&](int x, int) { return kGround + (slope == 0 ? 0 : (x / 5) % (slope + 1)); };
        for (int z = 0; z < 260; ++z) {
            for (int x = 0; x < 260; ++x) {
                const int y = z >= kStreet - 5 && z < kStreet ? kGround : height(x, z);
                for (int h = kGround - 6; h < y; ++h) {
                    world.set(x, h, z, stone);
                }
                world.set(x, y, z, y == kGround && z % 70 >= 25 && z % 70 < 30 ? road : grass);
            }
        }
        Rng rng(seed);
        // Two rows that face the viewer in the south-west: homes, then the others and the centre piece.
        int x = 6, z1 = kStreet - 6;
        std::string places;
        for (const culture::Role role : culture::kRoles) {
            if (role == culture::Role::inn) {
                x = 6, z1 = kStreet + 64;
            }
            const culture::Size size = culture::lot_size(kind, role, rng);
            const Lot lot{x, z1 - size.depth + 1, x + size.width - 1, z1, kGround, Dir::south, District::crafts};
            const culture::Built built = culture::build(world, lot, kind, role, rng.bits());
            std::println("{}: x {} to {}, z {} to {}, door {} {} {}, {} rooms", culture::name_of(role), lot.x0, lot.x1, lot.z0, lot.z1, built.door_x, built.door_y, built.door_z, built.rooms.size());
            x += size.width + 4;
        }
        culture::build_centre(world, x + 7, kGround, z1 - 6, Dir::south, kind, seed);
        settle_plants(world);
        connect_blocks(world);
        const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
        const std::string name(culture::name_of(kind));
        const auto draw = [&](std::string_view what, Vec3d from, Vec3d to, int cut) {
            View view;
            view.width = 1500, view.height = 800;
            view.from = from, view.to = to, view.field_of_view = 62, view.cut_above = cut;
            renderer.draw(view, folder / std::format("{}-{}.png", name, what));
        };
        const double y = kGround;
        const auto front = [&](std::string_view what, double cx, double street) { draw(what, {cx - 6, y + 14, street + 30.0}, {cx + 1, y + 5, street - 12.0}, top_y); };
        front("homes1", 30, kStreet);
        front("homes2", 72, kStreet);
        front("others1", 30, kStreet + 70);
        front("others2", 74, kStreet + 70);
        draw("inside", {44, y + 50, kStreet + 14.0}, {44, y, kStreet - 14.0}, kGround + (kind == culture::Culture::stilt ? 7 : 4));
        return 0;
    }
    std::println(stderr, "no such culture: {}", wanted);
    return 1;
}
