// A debug line on the graphics card: at the right place, in its own colour, behind what is nearer. Nothing appears on the
// desktop; the picture that it looked at is written to the file named after the program.
#include <algorithm>
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/view/levels.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 960, kHeight = 540;
constexpr Int3 kFar{204800, 0, -102400};  // so far from the middle of the world that floats would shake
constexpr Colour kRed{255, 0, 0}, kGreen{0, 255, 0};

// A floor, and on it a wall of 8 metres right ahead.
Region floor_and_wall() {
    Region region;
    region.low = kFar;
    region.high = kFar + Int3{64, 32, 64};
    region.names = {"nothing", "stone"};
    const Box3 box = region.box();
    static Cells cells;
    for (std::size_t i = 0; i < box.size(); ++i) {
        for (int y = 0; y < kSectionEdge; ++y) {
            for (int z = 0; z < kSectionEdge; ++z) {
                for (int x = 0; x < kSectionEdge; ++x) {
                    const Int3 p = box.place(i) * kSectionEdge + Int3{x, y, z} - kFar;
                    const bool wall = p.x >= 28 && p.x < 36 && p.y < 9 && p.z == 30;
                    cells[cell_index(x, y, z)] = static_cast<CellId>(p.y < 2 || wall);
                }
            }
        }
        region.sections.push_back(PackedSection::pack(cells));
    }
    return region;
}

Place at(double x, double y, double z) { return {kFar.x + x, kFar.y + y, kFar.z + z}; }

void need(bool good, const char* otherwise) {
    if (!good) {
        std::println("NOT YET: {}", otherwise);
        std::exit(1);
    }
}

using Picture = std::vector<std::uint8_t>;
struct Pixel {
    int x = 0, y = 0;
};
Pixel pixel_of(const Camera& camera, Place place) {
    const Vec3 from_eye = place - camera.eye;
    const float deep = dot(from_eye, camera.forward);
    return {static_cast<int>((dot(from_eye, camera.right) / deep / camera.half_width + 1) / 2 * kWidth),
            static_cast<int>((1 - dot(from_eye, camera.up) / deep / camera.half_height) / 2 * kHeight)};
}
// Whether a pixel near this one is much more of this colour than of the two others.
bool near_is(const Picture& picture, Pixel middle, std::size_t colour) {
    for (int y = std::max(middle.y - 2, 0); y <= std::min(middle.y + 2, kHeight - 1); ++y) {
        for (int x = std::max(middle.x - 2, 0); x <= std::min(middle.x + 2, kWidth - 1); ++x) {
            const std::uint8_t* const p = picture.data() + (static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)) * 3;
            if (p[colour] > p[(colour + 1) % 3] + 60 && p[colour] > p[(colour + 2) % 3] + 60) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].body = 1;
    looks[1].material.fill(1);
    Jobs jobs;
    const Levels levels(floor_and_wall(), LookTable(looks), LookTable(far_looks(looks)), jobs);
    const Camera camera = Camera::looking(at(32, 6, 50), at(32, 5, 30), 75, kWidth, kHeight);
    CardPainter painter(*card, kWidth, kHeight, 4);
    painter.use_materials(std::vector<Material>{{}, {0.3F, 0.3F, 0.3F}});
    std::vector<Chosen> chosen;
    choose_sections(levels, camera, {1e9, true}, chosen);
    std::vector<DrawItem> items;
    for (const Chosen& c : chosen) {
        const Levels::Level& level = levels.level(c.level);
        const double size = kSectionEdge << c.level;
        items.push_back({painter.keep(level.meshes[level.cells.box.index(c.section)]), {c.section.x * size, c.section.y * size, c.section.z * size}, static_cast<float>(1 << c.level), c.skirts});
    }
    const auto picture_with = [&](const DebugLines& lines) {
        painter.show_lines(lines);
        painter.draw(camera, items);
        return painter.rgb();
    };

    const Picture without = picture_with({});

    // Behind the wall and wider than it: only its two ends may be seen.
    DebugLines behind;
    const Place left = at(20, 4.5, 26), right = at(44, 4.5, 26);
    const auto along = [&](double part) { return Place{left.x + (right.x - left.x) * part, left.y, left.z}; };
    behind.line(left, right, kRed);
    const Picture red = picture_with(behind);
    if (argc > 1) {
        write_png(argv[1], kWidth, kHeight, red);
    }
    need(red != without, "the picture is the same with and without a line. Is something in line_ends, and does draw_debug() draw?");
    std::println("1 of 5: a line changes the picture");

    need(near_is(red, pixel_of(camera, along(0.05)), 0) && near_is(red, pixel_of(camera, along(0.95)), 0),
         "there is something, but no red where the line should be. Look at the picture: is it the place, or the colour?");
    std::println("2 of 5: it is red, and where it should be");

    need(!near_is(red, pixel_of(camera, along(0.5)), 0), "the line shows through the wall. Does its pipeline test the depth?");
    std::println("3 of 5: the wall hides it");

    DebugLines two;
    two.line(at(30, 5, 40), at(30, 8, 40), kGreen);
    two.line(at(34, 5, 40), at(34, 8, 40), kRed);
    const Picture both = picture_with(two);
    need(near_is(both, pixel_of(camera, at(30, 6.5, 40)), 1) && near_is(both, pixel_of(camera, at(34, 6.5, 40)), 0) && !near_is(both, pixel_of(camera, at(32, 6.5, 40)), 0) &&
             !near_is(both, pixel_of(camera, at(32, 8, 40)), 1),
         "two lines should be two lines, one green and one red. Do they have two ends each, and is it a LINELIST?");
    std::println("4 of 5: two lines, two colours, nothing between them");

    DebugLines past, gone;
    past.line(at(30, 4, 60), at(30, 4, 34), kRed);  // begins behind the eye
    gone.line(at(20, 5, 60), at(44, 5, 60), kRed);
    need(near_is(picture_with(past), pixel_of(camera, at(30, 4, 36)), 0), "a line that begins behind the eye should still be seen where it is ahead");
    need(picture_with(gone) == without, "a line behind the eye should not be seen at all");
    need(picture_with({}) == without, "when the list is empty again, the lines should be gone");
    std::println("5 of 5: what lies behind the eye stays away");
    std::println("Step 2 is done!");
}
