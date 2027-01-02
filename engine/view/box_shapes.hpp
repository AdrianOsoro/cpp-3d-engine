// Models made of boxes as shapes of triangles, so that whoever draws shapes can draw them too: one shape for each part and colour, and a surface for each
// colour and variant. Everything here counts as in the model, and nothing here keeps anything: that is for whoever has a renderer.
//
//   const BoxShapes tram = shapes_of(load_model("tram.model"));
//   ... keep each of tram.pieces as a mesh, and each of tram.surfaces as a material; then, for each tram in the picture:
//   parts_at(model, pose, drives, parts);
//   for (std::uint32_t i = 0; const BoxPiece& piece : tram.pieces) {
//       snapshot.add({.at = parts[piece.part].at, .turn = parts[piece.part].turn, .mesh = meshes[i], .material = materials[tram.surface_of(piece, variant)], .id = id, .part = i});
//       ++i;
//   }
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/model.hpp"
#include "engine/view/shape.hpp"

namespace engine {

struct BoxPiece {
    std::uint16_t part = 0, colour = 0;
    Shape shape;  // all sides of the part that have this colour, where they are in the model before anything moves
};
struct BoxShapes {
    std::vector<BoxPiece> pieces;  // by part, and those of one part by colour. None is empty
    std::vector<Surface> surfaces;  // row after row, one for each variant, as BoxModel::palette
    std::size_t colours = 0, variants = 1;
    std::size_t surface_of(const BoxPiece& piece, std::size_t variant) const { return variant % variants * colours + piece.colour; }  // which of `surfaces`; any variant, as Shown has it
};
BoxShapes shapes_of(const BoxModel& model);  // throws std::invalid_argument if the model does not fit, see must_fit()

// What a shape has to be made of to look like a box of this material. It differs in what a clear box mirrors: that does not get fainter with it, and
// one that glows as well mirrors sky and sun too, which as a model it does not.
Surface surface_of(const Material& material);

// Where all parts are in the world, one for each of model.parts: what place_parts() says from an eye, for whoever knows none. Each turn has length 1.
void parts_at(const BoxModel& model, const Pose& pose, const Drives& drives, std::span<Transform> parts);

}  // namespace engine
