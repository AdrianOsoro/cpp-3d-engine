// Many parts of a model as one shape with one picture, so that a card draws it with one call: each part's picture has a square of its own on it. For what stands a little farther away, where nobody
// sees that the squares are small.
#pragma once

#include <array>
#include <span>
#include <vector>

#include "engine/view/shape.hpp"
#include "engine/view/shape_file.hpp"
#include "engine/view/shape_levels.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace street {

struct Patch {  // one part, and what of its picture goes along
    const engine::Shape* shape = nullptr;
    const engine::ShapeLevels* levels = nullptr;  // none: it stays as it is
    engine::PictureUse<engine::ShapePicture> places{};  // where its corners lie on its picture
    int edge = 0;                                 // of its square, in points: a power of two. 0: it has one colour all over
};
struct Square {
    int x = 0, y = 0, edge = 0;
    bool flat = false;  // one colour all over: it has no picture, or one that goes on beyond its edge, which a square cannot
};
struct OnePiece {
    engine::Shape shape;
    engine::ShapeLevels levels;   // those of its parts side by side, if all have as many
    std::vector<Square> squares;  // one for each patch
    int edge = 1;                 // of the whole picture
};
// Throws std::invalid_argument if an edge is no power of two.
OnePiece in_one_piece(std::span<const Patch> patches);

// A model's picture, small enough for a square of this edge; an empty one if there is none. Packed or not.
engine::Image small_picture(const engine::ShapeModel& model, engine::ShapePicture which, int edge);
engine::Image small_numbers(const engine::ShapeModel& model, engine::ShapePicture which, int edge);  // the same of its numbers, as they are

// Puts it into its square, each colour multiplied by `by`, as light. An empty picture is white. `holes`: where it is not solid it stays so.
void paint(engine::Image& onto, const Square& square, const engine::Image& picture, std::array<float, 3> by, bool holes = false);
void paint_numbers(engine::NumberImage& onto, const Square& square, const engine::Image& numbers, std::array<float, 3> by);

}  // namespace street
