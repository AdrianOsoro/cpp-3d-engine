// A model of boxes, drawn as the card draws models and as the shapes that view/box_shapes.hpp makes of it. Both have to look the same, sides, shadow and lamps.
// Only what is clear may differ, and that is measured by itself: glass as a shape keeps what it mirrors, glass of a model lets that grow faint too.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/box_shapes.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 640, kHeight = 400;  // 77 tells ctest that nothing was tested
constexpr int kSame = 2;  // of 255: rounding, as in card_parity_test

constexpr std::string_view kTram = R"(model tram
drives metres doors
colour paint #c03020 #2040c0 #30a040 rough 0.4
colour steel #a0a0a8 rough 0.3 metal
colour lamp #ffffd0 glows
part body
  box paint -1.2 0.6 -2.5  1.2 2.6 2.5  front lamp back steel top steel
part wheel on body
  pivot 0 0.5 -1.6
  turn x -360 by metres every 3
  box steel -1.3 0.1 -2  1.3 0.9 -1.2  left paint
part door on body
  lean z 4
  slide z 0.9 by doors
  box paint 1.25 0.7 -0.4  1.35 2.4 0.4  top lamp
)";
constexpr std::string_view kTank = "model tank\ncolour frame #808890 rough 0.3 metal\ncolour pane #4080c0 clear 0.4\ncolour sign #ff8000 glows clear 0.5\n"
                                   "part all\nbox frame -1.5 0 -1.5 1.5 0.4 1.5\nbox pane -1.4 0.4 -1.4 1.4 2.4 1.4\nbox sign -0.4 2.5 -0.1 0.4 3 0.1\n";

using Rgb = std::vector<std::uint8_t>;

struct Difference {
    std::size_t covered = 0, apart = 0;  // pixels: that the model changes at all, and those of them where the two ways are more than kSame apart
    int most = 0;
    double mean = 0;  // over those that it covers
};
Difference compared(const Rgb& a, const Rgb& b, const Rgb& without) {
    Difference out;
    for (std::size_t i = 0; i < a.size(); i += 3) {
        int apart = 0, seen = 0;
        for (std::size_t c = i; c < i + 3; ++c) {
            apart = std::max(apart, std::abs(a[c] - b[c]));
            seen = std::max(seen, std::abs(a[c] - without[c]));
        }
        out.covered += seen > kSame ? 1 : 0;
        out.apart += apart > kSame ? 1 : 0;
        out.most = std::max(out.most, apart);
        out.mean += apart;
    }
    out.mean /= static_cast<double>(std::max<std::size_t>(out.covered, 1));
    return out;
}

class Stage {
public:
    explicit Stage(Card& card) : painter_(card, kWidth, kHeight, 1), ground_(painter_.keep_shape(sharp_box({20, 0.5F, 20}))) {
        painter_.draw_film(false);  // what is compared is light, and not how film shows it
        painter_.draw_shadows(ShadowQuality::normal);
    }

    enum class Way : std::uint8_t { models, shapes, nothing };
    Rgb look(const BoxModel& model, Way way) {
        const Camera camera = Camera::looking({7, 5, -8}, {0, 1, 0}, 60, kWidth, kHeight);
        const std::array<ShapeThing, 1> ground{{{placement(Transform{{0, -0.5, 0}, {}}, camera.eye), {.red = 0.3F, .green = 0.3F, .blue = 0.3F}}}};
        std::vector<Placement> placements;
        std::vector<std::uint16_t> variants;
        const BoxShapes shapes = shapes_of(model);
        std::vector<std::vector<ShapeThing>> things(shapes.pieces.size());
        for (std::uint16_t i = 0; i < 3; ++i) {
            const Pose pose{{-4.0 + 4 * i, 0.2 * i, 1.5 * i}, evened(turn_about({0, 1, 0}, 0.7F * static_cast<float>(i) + 0.3F) * turn_about({1, 0, 0}, 0.1F * static_cast<float>(i)))};
            const Drives drives{{0.4F * static_cast<float>(i), 0.5F * static_cast<float>(i)}};
            std::vector<Placement> put(model.parts.size());
            place_parts(model, pose, drives, camera.eye, put);
            placements.insert(placements.end(), put.begin(), put.end());
            variants.push_back(i);
            std::vector<Transform> parts(model.parts.size());
            parts_at(model, pose, drives, parts);
            for (std::size_t p = 0; p < shapes.pieces.size(); ++p) {
                things[p].push_back({placement(parts[shapes.pieces[p].part], camera.eye), shapes.surfaces[shapes.surface_of(shapes.pieces[p], i)]});
            }
        }
        std::vector<ShapeGroup> groups{{.shape = ground_, .things = ground}};
        std::vector<ShapeHandle> kept;
        for (std::size_t p = 0; way == Way::shapes && p < shapes.pieces.size(); ++p) {
            groups.push_back({.shape = kept.emplace_back(painter_.keep_shape(shapes.pieces[p].shape)), .things = things[p]});
        }
        const ModelHandle handle = painter_.keep_model(model);
        const std::array<ModelGroup, 1> models{{{.model = handle, .placements = placements, .variants = variants}}};
        painter_.place_shapes(groups);
        painter_.place_models(way == Way::models ? std::span<const ModelGroup>(models) : std::span<const ModelGroup>());
        painter_.draw(camera, {});
        Rgb out = painter_.rgb();
        painter_.place_shapes({});
        painter_.place_models({});
        painter_.forget_model(handle);
        for (const ShapeHandle shape : kept) {
            painter_.forget_shape(shape);
        }
        return out;
    }

private:
    CardPainter painter_;
    ShapeHandle ground_;
};

Difference test_model(Stage& stage, std::string_view text) {
    const BoxModel model = read_model(text, "text");
    const Rgb as_model = stage.look(model, Stage::Way::models), as_shapes = stage.look(model, Stage::Way::shapes);
    write_png("card_box_shapes_" + model.name + "_models.png", kWidth, kHeight, as_model);
    write_png("card_box_shapes_" + model.name + "_shapes.png", kWidth, kHeight, as_shapes);
    const Difference d = compared(as_model, as_shapes, stage.look(model, Stage::Way::nothing));
    std::println("{}: {} pixels, {} of them more than {} of 255 apart, at most {}, on average {:.3f}", model.name, d.covered, d.apart, kSame, d.most, d.mean);
    return d;
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    Stage stage(*card);
    const Difference tram = test_model(stage, kTram), tank = test_model(stage, kTank);
    CHECK(tram.covered > 20'000 && tram.apart * 1000 <= tram.covered);  // nothing but a few points along the edges
    CHECK(tank.covered > 20'000 && tank.most <= 24 && tank.mean < 4);   // as far as an approved picture of the lab may be off
}
