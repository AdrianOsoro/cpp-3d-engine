#include "engine/view/box_shapes.hpp"

#include <algorithm>
#include <array>
#include <iterator>

#include "engine/base/side.hpp"

namespace engine {

namespace {

Vec3 along(std::uint8_t axis, float by) {
    std::array<float, 3> out{};
    out[axis] = by;
    return {out[0], out[1], out[2]};
}

}  // namespace

BoxShapes shapes_of(const BoxModel& model) {
    must_fit(model);
    BoxShapes out{.pieces = {}, .surfaces = {}, .colours = model.colours, .variants = model.variants};
    for (const ModelBox& box : model.boxes) {
        for (const Side side : kSides) {
            const std::uint16_t colour = box.colour[index_of(side)];
            auto piece = std::ranges::find_if(out.pieces, [&](const BoxPiece& p) { return p.part == box.part && p.colour == colour; });
            if (piece == out.pieces.end()) {
                piece = out.pieces.insert(piece, {.part = box.part, .colour = colour, .shape = {}});
            }
            add_side(piece->shape, box.low, box.high, side);
        }
    }
    std::ranges::sort(out.pieces, {}, [](const BoxPiece& p) { return std::uint32_t{p.part} << 16 | p.colour; });
    std::ranges::transform(model.palette, std::back_inserter(out.surfaces), [](const Material& m) { return surface_of(m); });
    return out;
}

Surface surface_of(const Material& m) {
    Surface out{.red = m.red, .green = m.green, .blue = m.blue, .rough = m.rough, .metal = m.metal, .clear = 1 - m.opacity};
    if (m.glows) {  // it throws nothing back. Of a clear one the eye gets only as much as there is of it
        out.shines = {m.red * m.opacity, m.green * m.opacity, m.blue * m.opacity};
        out.red = out.green = out.blue = 0;
    }
    return out;
}

void parts_at(const BoxModel& model, const Pose& pose, const Drives& drives, std::span<Transform> parts) {
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        const ModelPart& part = model.parts[i];
        const Transform on = part.on < 0 ? pose : parts[static_cast<std::size_t>(part.on)];
        Local moved{part.pivot, {}};
        for (const ModelMotion& motion : part.motions) {
            const float by = moved_by(motion, drives);
            moved = moved * (motion.how == ModelMotion::How::slide ? Local{along(motion.axis, by), {}} : Local{{}, turn_about(along(motion.axis, 1), by)});
        }
        parts[i] = part.motions.empty() ? on : on * (moved * Local{part.pivot * -1, {}});
        parts[i].turn = evened(parts[i].turn);
    }
}

}  // namespace engine
