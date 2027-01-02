#include "engine/tools/smooth_street/looks.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace street {

namespace {

// Colours were chosen by eye beside free photographs of the place; the picture's own shades multiply them.
constexpr std::array<StuffLook, kStuffs> make_looks() {
    std::array<StuffLook, kStuffs> all{};
    const auto is = [&](Stuff stuff) -> StuffLook& { return all[static_cast<std::size_t>(stuff)]; };
    is(Stuff::asphalt) = {.cover = Cover::asphalt, .colour = {0.50F, 0.50F, 0.50F}, .rough = 0.92F, .lies_open = true};
    is(Stuff::tram_bed) = {.cover = Cover::bed, .colour = {0.64F, 0.63F, 0.61F}, .rough = 0.9F, .lies_open = true};
    is(Stuff::bluestone) = {.cover = Cover::slabs, .colour = {0.57F, 0.58F, 0.59F}, .rough = 0.75F, .lies_open = true};
    is(Stuff::kerb) = {.cover = Cover::grainy, .colour = {0.47F, 0.49F, 0.52F}, .rough = 0.85F, .lies_open = true};
    is(Stuff::paving) = {.cover = Cover::flags, .colour = {0.66F, 0.62F, 0.58F}, .rough = 0.9F, .lies_open = true};
    is(Stuff::cobbles) = {.cover = Cover::setts, .colour = {0.86F, 0.89F, 0.90F}, .rough = 0.9F, .lies_open = true};
    is(Stuff::cobbles_red) = {.cover = Cover::setts, .colour = {0.88F, 0.87F, 0.87F}, .rough = 0.9F, .lies_open = true};
    is(Stuff::cobbles_grey) = {.cover = Cover::setts, .colour = {0.85F, 0.90F, 0.91F}, .rough = 0.9F, .lies_open = true};
    is(Stuff::ballast) = {.cover = Cover::gravel, .colour = {0.62F, 0.56F, 0.50F}, .rough = 1};
    is(Stuff::lawn) = {.cover = Cover::grass, .colour = {0.44F, 0.46F, 0.38F}, .rough = 1};
    is(Stuff::earth) = {.cover = Cover::gravel, .colour = {0.55F, 0.45F, 0.36F}, .rough = 1};
    is(Stuff::white_line) = {.cover = Cover::grainy, .colour = {0.84F, 0.84F, 0.82F}, .rough = 0.7F, .lies_open = true};
    is(Stuff::yellow_line) = {.cover = Cover::grainy, .colour = {0.88F, 0.68F, 0.20F}, .rough = 0.7F, .lies_open = true};
    is(Stuff::rail) = {.colour = {0.62F, 0.61F, 0.60F}, .rough = 0.32F, .metal = 1, .lies_open = true};
    is(Stuff::groove) = {.cover = Cover::grainy, .colour = {0.15F, 0.14F, 0.13F}, .rough = 0.9F};
    is(Stuff::tactile) = {.cover = Cover::tiles, .colour = {0.80F, 0.78F, 0.72F}, .rough = 0.8F, .lies_open = true};

    is(Stuff::render) = {.cover = Cover::courses, .colour = {0.86F, 0.76F, 0.59F}, .rough = 0.85F};
    is(Stuff::render_plain) = {.cover = Cover::grainy, .colour = {0.88F, 0.79F, 0.63F}, .rough = 0.85F};
    is(Stuff::station_brick) = {.cover = Cover::bricks, .colour = {0.58F, 0.37F, 0.31F}, .rough = 0.9F};
    is(Stuff::base_stone) = {.cover = Cover::slabs, .colour = {0.47F, 0.475F, 0.475F}, .rough = 0.85F};
    is(Stuff::copper) = {.cover = Cover::seams, .colour = {0.92F, 0.93F, 0.90F}, .rough = 0.62F};
    is(Stuff::copper_dark) = {.cover = Cover::seams, .colour = {0.66F, 0.69F, 0.65F}, .rough = 0.6F};
    is(Stuff::green_iron) = {.colour = {0.12F, 0.22F, 0.18F}, .rough = 0.45F};
    is(Stuff::station_glass) = {.cover = Cover::rooms, .colour = {0.62F, 0.62F, 0.60F}, .rough = 0.06F, .shines = {1.5F, 1.25F, 0.95F}};
    is(Stuff::stained_glass) = {.cover = Cover::stained, .colour = {0.34F, 0.37F, 0.32F}, .rough = 0.16F, .shines = {1.1F, 0.85F, 0.35F}};
    is(Stuff::clock_face) = {.cover = Cover::dial, .rough = 0.5F, .shines = {0.8F, 0.78F, 0.68F}};
    is(Stuff::clock_hand) = {.colour = {0.06F, 0.06F, 0.07F}, .rough = 0.5F};
    is(Stuff::line_board) = {.cover = Cover::boards, .rough = 0.5F, .shines = {0.55F, 0.42F, 0.13F}};
    is(Stuff::gilt) = {.colour = {0.93F, 0.78F, 0.44F}, .rough = 0.4F, .shines = {1.0F, 0.75F, 0.3F}};
    is(Stuff::roof_tin) = {.cover = Cover::sheets, .colour = {0.60F, 0.60F, 0.60F}, .rough = 0.55F};
    is(Stuff::canopy_edge) = {.colour = {0.78F, 0.68F, 0.46F}, .rough = 0.6F};
    is(Stuff::hall_dark) = {.cover = Cover::grainy, .colour = {0.30F, 0.27F, 0.22F}, .rough = 0.9F, .shines = {0.30F, 0.22F, 0.12F}};

    is(Stuff::sandstone) = {.cover = Cover::blocks, .colour = {0.74F, 0.67F, 0.53F}, .rough = 0.92F};
    is(Stuff::spire_stone) = {.cover = Cover::blocks, .colour = {0.70F, 0.56F, 0.39F}, .rough = 0.92F};
    is(Stuff::pale_stone) = {.cover = Cover::grainy, .colour = {0.78F, 0.71F, 0.57F}, .rough = 0.9F};
    is(Stuff::slate) = {.cover = Cover::slates, .colour = {0.56F, 0.52F, 0.47F}, .rough = 0.8F};
    is(Stuff::church_glass) = {.cover = Cover::stained, .colour = {0.20F, 0.21F, 0.22F}, .rough = 0.2F, .shines = {0.35F, 0.25F, 0.12F}};

    is(Stuff::zinc) = {.cover = Cover::sheets, .colour = {0.66F, 0.69F, 0.72F}, .rough = 0.42F, .metal = 0.8F};
    is(Stuff::zinc_dark) = {.cover = Cover::sheets, .colour = {0.40F, 0.42F, 0.45F}, .rough = 0.45F, .metal = 0.7F};
    is(Stuff::square_stone) = {.cover = Cover::blocks, .colour = {0.64F, 0.59F, 0.53F}, .rough = 0.9F};
    is(Stuff::square_glass) = {.colour = {0.10F, 0.15F, 0.16F}, .rough = 0.05F, .shines = {0.25F, 0.30F, 0.28F}};
    is(Stuff::green_glass) = {.cover = Cover::curtain, .colour = {0.14F, 0.30F, 0.27F}, .rough = 0.3F, .shines = {0.10F, 0.28F, 0.22F}};

    is(Stuff::pub_render) = {.cover = Cover::grainy, .colour = {0.84F, 0.72F, 0.61F}, .rough = 0.85F};
    is(Stuff::pub_tile) = {.cover = Cover::tiles, .colour = {0.36F, 0.10F, 0.10F}, .rough = 0.35F};
    is(Stuff::pub_sign) = {.colour = {0.22F, 0.09F, 0.10F}, .rough = 0.5F};
    is(Stuff::pub_green) = {.colour = {0.50F, 0.68F, 0.53F}, .rough = 0.5F};
    is(Stuff::front_cream) = {.cover = Cover::grainy, .colour = {0.84F, 0.78F, 0.66F}, .rough = 0.88F};
    is(Stuff::front_grey) = {.cover = Cover::grainy, .colour = {0.63F, 0.63F, 0.62F}, .rough = 0.88F};
    is(Stuff::front_white) = {.cover = Cover::grainy, .colour = {0.85F, 0.84F, 0.81F}, .rough = 0.85F};
    is(Stuff::front_brown) = {.cover = Cover::blocks, .colour = {0.62F, 0.56F, 0.48F}, .rough = 0.9F};
    is(Stuff::front_brick) = {.cover = Cover::bricks, .colour = {0.55F, 0.38F, 0.32F}, .rough = 0.9F};
    is(Stuff::front_concrete) = {.cover = Cover::flags, .colour = {0.72F, 0.69F, 0.64F}, .rough = 0.9F};
    is(Stuff::front_dark) = {.cover = Cover::grainy, .colour = {0.30F, 0.31F, 0.33F}, .rough = 0.7F};
    is(Stuff::tower_glass) = {.cover = Cover::offices, .colour = {0.55F, 0.62F, 0.66F}, .rough = 0.07F, .shines = {1.3F, 1.3F, 1.2F}};
    is(Stuff::tower_blue) = {.cover = Cover::offices, .colour = {0.40F, 0.62F, 0.84F}, .rough = 0.07F, .shines = {1.1F, 1.3F, 1.4F}};
    is(Stuff::front_blue) = {.cover = Cover::grainy, .colour = {0.66F, 0.71F, 0.76F}, .rough = 0.85F};
    is(Stuff::front_rose) = {.cover = Cover::grainy, .colour = {0.76F, 0.60F, 0.50F}, .rough = 0.88F};
    is(Stuff::shop_goods) = {.cover = Cover::shops, .colour = {0.80F, 0.80F, 0.80F}, .rough = 0.8F, .shines = {2.6F, 2.5F, 2.3F}, .always = 0.25F};
    is(Stuff::shop_glass) = {.colour = {0.90F, 0.94F, 0.93F}, .rough = 0.04F, .clear = 0.88F};
    is(Stuff::far_stone) = {.cover = Cover::facade, .colour = {0.74F, 0.71F, 0.66F}, .rough = 0.7F, .shines = {1.3F, 1.2F, 1.0F}};
    is(Stuff::far_brown) = {.cover = Cover::facade, .colour = {0.62F, 0.50F, 0.42F}, .rough = 0.8F, .shines = {1.3F, 1.2F, 1.0F}};
    is(Stuff::far_white) = {.cover = Cover::facade, .colour = {0.84F, 0.83F, 0.80F}, .rough = 0.7F, .shines = {1.3F, 1.2F, 1.0F}};
    is(Stuff::far_glass) = {.cover = Cover::curtain, .colour = {0.40F, 0.48F, 0.56F}, .rough = 0.35F, .shines = {0.10F, 0.10F, 0.09F}};
    is(Stuff::window) = {.cover = Cover::rooms, .colour = {0.70F, 0.72F, 0.72F}, .rough = 0.06F, .shines = {1.7F, 1.45F, 1.1F}};
    is(Stuff::roof) = {.cover = Cover::gravel, .colour = {0.74F, 0.75F, 0.76F}, .rough = 0.95F};
    is(Stuff::white_paint) = {.colour = {0.85F, 0.84F, 0.80F}, .rough = 0.5F};
    is(Stuff::shop_dark) = {.cover = Cover::grainy, .colour = {0.22F, 0.20F, 0.18F}, .rough = 0.9F, .shines = {0.5F, 0.38F, 0.22F}};

    is(Stuff::bridge_iron) = {.colour = {0.55F, 0.59F, 0.63F}, .rough = 0.5F};
    is(Stuff::bridge_red) = {.colour = {0.42F, 0.23F, 0.20F}, .rough = 0.6F};
    is(Stuff::bridge_stone) = {.cover = Cover::rubble, .colour = {0.46F, 0.45F, 0.42F}, .rough = 0.95F};

    is(Stuff::steel) = {.colour = {0.72F, 0.73F, 0.74F}, .rough = 0.35F, .metal = 1};
    is(Stuff::dark_steel) = {.colour = {0.22F, 0.24F, 0.25F}, .rough = 0.5F};
    is(Stuff::pole_concrete) = {.cover = Cover::grainy, .colour = {0.62F, 0.61F, 0.57F}, .rough = 0.9F};
    is(Stuff::wire) = {.colour = {0.10F, 0.10F, 0.10F}, .rough = 0.6F};
    is(Stuff::bin_green) = {.colour = {0.13F, 0.26F, 0.20F}, .rough = 0.5F};
    is(Stuff::lamp_glass) = {.colour = {0.90F, 0.89F, 0.85F}, .rough = 0.3F, .shines = {5.0F, 3.9F, 2.5F}};
    is(Stuff::bark) = {.cover = Cover::bark, .colour = {0.72F, 0.70F, 0.64F}, .rough = 0.95F};
    is(Stuff::leaves) = {.cover = Cover::foliage, .colour = {0.60F, 0.64F, 0.50F}, .rough = 0.9F, .clear = 0.25F, .holes = 0.5F};
    is(Stuff::leaves_pale) = {.cover = Cover::foliage, .colour = {0.66F, 0.68F, 0.55F}, .rough = 0.9F, .clear = 0.28F, .holes = 0.5F};
    is(Stuff::dead_leaves) = {.cover = Cover::grainy, .colour = {0.47F, 0.36F, 0.24F}, .rough = 0.9F};
    is(Stuff::cover_iron) = {.cover = Cover::iron, .colour = {0.34F, 0.33F, 0.32F}, .rough = 0.6F, .metal = 0.6F, .lies_open = true};
    is(Stuff::stud_yellow) = {.cover = Cover::bed, .colour = {0.70F, 0.55F, 0.24F}, .rough = 0.7F, .lies_open = true};
    is(Stuff::screen) = {.colour = {0.05F, 0.05F, 0.06F}, .rough = 0.2F, .shines = {0.30F, 0.42F, 0.60F}};
    is(Stuff::sign_blue) = {.colour = {0.10F, 0.20F, 0.48F}, .rough = 0.4F};
    is(Stuff::sign_red) = {.colour = {0.70F, 0.12F, 0.10F}, .rough = 0.4F, .shines = {0.9F, 0.08F, 0.05F}};
    is(Stuff::sign_green) = {.colour = {0.10F, 0.38F, 0.24F}, .rough = 0.4F, .shines = {0.05F, 0.40F, 0.2F}};
    is(Stuff::sign_yellow) = {.colour = {0.93F, 0.75F, 0.18F}, .rough = 0.4F, .shines = {1.0F, 0.7F, 0.1F}};
    is(Stuff::hoarding) = {.colour = {0.16F, 0.38F, 0.60F}, .rough = 0.6F};
    is(Stuff::sign_white) = {.colour = {0.90F, 0.90F, 0.88F}, .rough = 0.4F, .shines = {0.6F, 0.6F, 0.56F}};
    is(Stuff::red_light) = {.colour = {0.45F, 0.05F, 0.04F}, .rough = 0.3F, .shines = {6.0F, 0.35F, 0.15F}};
    is(Stuff::green_light) = {.colour = {0.05F, 0.35F, 0.22F}, .rough = 0.3F, .shines = {0.2F, 4.0F, 1.9F}};
    is(Stuff::black) = {.colour = {0.09F, 0.09F, 0.10F}, .rough = 0.5F};
    is(Stuff::tram_white) = {.colour = {0.84F, 0.85F, 0.85F}, .rough = 0.22F};
    is(Stuff::tram_green) = {.colour = {0.47F, 0.66F, 0.17F}, .rough = 0.22F};
    is(Stuff::tram_yellow) = {.colour = {0.90F, 0.74F, 0.16F}, .rough = 0.22F};
    is(Stuff::tram_glass) = {.colour = {0.10F, 0.115F, 0.12F}, .rough = 0.05F, .shines = {0.5F, 0.48F, 0.42F}};
    is(Stuff::tram_roof) = {.cover = Cover::grainy, .colour = {0.56F, 0.57F, 0.58F}, .rough = 0.75F};
    is(Stuff::head_light) = {.colour = {0.90F, 0.90F, 0.88F}, .rough = 0.15F, .shines = {6.0F, 5.8F, 5.2F}, .always = 0.5F};
    is(Stuff::board_letters) = {.colour = {0.95F, 0.60F, 0.12F}, .rough = 0.5F, .shines = {2.2F, 1.2F, 0.2F}, .always = 0.8F};
    is(Stuff::dirt) = {.cover = Cover::streaks, .rough = 0.95F, .veil = true};
    is(Stuff::pigeon_grey) = {.colour = {0.52F, 0.54F, 0.58F}, .rough = 0.8F};
    return all;
}
constexpr std::array<StuffLook, kStuffs> kLooks = make_looks();

constexpr float kLampsShine = 0.17F;  // the eye has opened wide by then, so little is bright

float light_of(float screen) { return screen <= 0.04045F ? screen / 12.92F : std::pow((screen + 0.055F) / 1.055F, 2.4F); }

}  // namespace

const StuffLook& look_of(Stuff stuff) { return kLooks[static_cast<std::size_t>(stuff)]; }
float metres_of(Stuff stuff) { return metres_of(look_of(stuff).cover); }

engine::Surface surface_of(Stuff stuff, const Weather& weather) {
    const StuffLook& look = look_of(stuff);
    engine::Surface out{.red = light_of(look.colour[0]), .green = light_of(look.colour[1]), .blue = light_of(look.colour[2]), .rough = look.rough, .metal = look.metal, .clear = look.clear, .holes = look.holes};
    if (weather.wet && look.metal == 0 && look.holes == 0) {
        // Water fills the pores: less light comes back out of them, and a thin film lies over what is flat.
        const float darker = look.lies_open ? 0.38F : 0.8F;
        out.red *= darker, out.green *= darker, out.blue *= darker;
        out.rough *= look.lies_open ? 1.0F : 0.7F;  // what lies open has its puddles, see whole()
    }
    for (std::size_t i = 0; i < 3; ++i) {
        out.shines[i] = look.shines[i] * std::max(weather.evening, look.always) * kLampsShine;
    }
    return out;
}

}  // namespace street
