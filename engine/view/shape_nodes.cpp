// The things of a ShapeModel: where they stand, and what each is made of.
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "engine/view/shape_file.hpp"

namespace engine {

namespace {

using Exact = std::array<double, 12>;  // as Placement; a long chain of floats would be some hundredths of a millimetre off

Exact own_of(const ShapeNode& node) {
    const double x = node.turn.x, y = node.turn.y, z = node.turn.z, w = node.turn.w, by = 2 / (x * x + y * y + z * z + w * w);
    return {(1 - by * (y * y + z * z)) * node.size.x, by * (x * y - z * w) * node.size.y, by * (x * z + y * w) * node.size.z, node.at.x,
            by * (x * y + z * w) * node.size.x, (1 - by * (x * x + z * z)) * node.size.y, by * (y * z - x * w) * node.size.z, node.at.y,
            by * (x * z - y * w) * node.size.x, by * (y * z + x * w) * node.size.y, (1 - by * (x * x + y * y)) * node.size.z, node.at.z};
}
Exact operator*(const Exact& a, const Exact& b) {
    Exact out{};
    for (std::size_t r = 0; r < 12; r += 4) {
        for (std::size_t c = 0; c < 4; ++c) {
            out[r + c] = a[r] * b[c] + a[r + 1] * b[4 + c] + a[r + 2] * b[8 + c] + (c == 3 ? a[r + 3] : 0);
        }
    }
    return out;
}
Vec3 turned(const Exact& m, double x, double y, double z) {
    return {static_cast<float>(m[0] * x + m[1] * y + m[2] * z), static_cast<float>(m[4] * x + m[5] * y + m[6] * z), static_cast<float>(m[8] * x + m[9] * y + m[10] * z)};
}
Exact cofactors(const Exact& m) {  // what normals are turned by, also if it is stretched
    return {m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8], 0, m[2] * m[9] - m[1] * m[10], m[0] * m[10] - m[2] * m[8],
            m[1] * m[8] - m[0] * m[9], 0, m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4], 0};
}
Exact inverse(const Exact& m) {  // without its place
    const Exact c = cofactors(m);
    const double by = 1 / (m[0] * c[0] + m[1] * c[1] + m[2] * c[2]);
    return {c[0] * by, c[4] * by, c[8] * by, 0, c[1] * by, c[5] * by, c[9] * by, 0, c[2] * by, c[6] * by, c[10] * by, 0};
}
Exact place_of(const ShapeModel& model, std::uint32_t node) {
    Exact out = own_of(model.nodes[node]);
    for (std::uint32_t above = model.nodes[node].parent; above != kNoNode; above = model.nodes[above].parent) {
        out = own_of(model.nodes[above]) * out;
    }
    return out;
}

[[noreturn]] void refuse(const char* why) { throw std::invalid_argument(why); }

}  // namespace

void must_fit_nodes(const ShapeModel& model) {
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        const ShapeNode& node = model.nodes[i];
        const auto good = [](float size) { return size >= 0 && std::isfinite(size); };
        if (node.parent != kNoNode && node.parent >= i) {
            refuse("a thing of a model hangs from one that comes after it, or is not there");
        }
        if (!std::isfinite(dot(node.at, node.at)) || !good(node.size.x) || !good(node.size.y) || !good(node.size.z) || !(std::abs(dot(node.turn, node.turn) - 1) < 1e-3F)) {
            refuse("a thing of a model stands nowhere");
        }
        if ((node.mesh != kNoMesh && node.mesh >= model.meshes.size()) || (node.bone != kNoBone && node.bone >= model.skeleton.bones.size())) {
            refuse("a thing of a model wants a mesh or a bone that is not there");
        }
    }
    std::vector<std::size_t> left;  // of the triangles of each part. None belongs to two pieces, or a small file could ask for more than there is memory
    std::ranges::transform(model.parts, std::back_inserter(left), [](const ShapePart& part) { return part.shape.triangles.size(); });
    for (const ShapeMesh& mesh : model.meshes) {
        if (mesh.stands != kNoNode && mesh.stands >= model.nodes.size()) {
            refuse("a mesh of a model stands at a thing that is not there");
        }
        for (const ShapePiece& piece : mesh.pieces) {
            if (piece.part >= model.parts.size()) {
                refuse("a mesh of a model wants a part that is not there");
            }
            const Shape& shape = model.parts[piece.part].shape;
            const auto within = [](std::uint32_t first, std::uint32_t many, std::size_t all) { return first <= all && many <= all - first; };
            if (!within(piece.corner, piece.corners, shape.corners.size()) || !within(piece.triangle, piece.triangles, shape.triangles.size()) || piece.triangle % 3 != 0 || piece.triangles % 3 != 0 || piece.triangles > left[piece.part]) {
                refuse("a mesh of a model wants triangles that are not there");
            }
            left[piece.part] -= piece.triangles;
            for (const std::uint32_t corner : std::span(shape.triangles).subspan(piece.triangle, piece.triangles)) {
                if (corner < piece.corner || corner - piece.corner >= piece.corners) {
                    refuse("a mesh of a model has a triangle with a corner of another");
                }
            }
        }
    }
}

std::vector<Placement> places_of(const ShapeModel& model) {
    std::vector<Exact> all;
    std::vector<Placement> out;
    all.reserve(model.nodes.size()), out.reserve(model.nodes.size());
    for (const ShapeNode& node : model.nodes) {
        all.push_back(node.parent != kNoNode ? all[node.parent] * own_of(node) : own_of(node));
        std::ranges::transform(all.back(), out.emplace_back().m.begin(), [](double one) { return static_cast<float>(one); });
    }
    return out;
}

Shape piece_of(const ShapeModel& model, const ShapeMesh& mesh, const ShapePiece& piece) {
    const Shape& all = model.parts[piece.part].shape;
    const auto some = [&](const auto& from) { return from.empty() ? from : std::remove_cvref_t<decltype(from)>(from.begin() + piece.corner, from.begin() + piece.corner + piece.corners); };
    Shape out{.corners = some(all.corners), .triangles = {}, .skin = mesh.stands == kNoNode ? some(all.skin) : std::vector<SkinCorner>{}, .extra = some(all.extra)};
    for (const std::uint32_t corner : std::span(all.triangles).subspan(piece.triangle, piece.triangles)) {
        out.triangles.push_back(corner - piece.corner);
    }
    if (mesh.stands == kNoNode) {
        return out;
    }
    const Exact place = place_of(model, mesh.stands), back = inverse(place), of_normals = cofactors(back);
    for (ShapeCorner& corner : out.corners) {
        corner.at = turned(back, corner.at.x - place[3], corner.at.y - place[7], corner.at.z - place[11]);
        corner.normal = unit(turned(of_normals, corner.normal.x, corner.normal.y, corner.normal.z));
        const Vec3 along = turned(back, corner.along[0], corner.along[1], corner.along[2]), flat = unit(along - corner.normal * dot(along, corner.normal));
        corner.along = {flat.x, flat.y, flat.z, corner.along[3]};
    }
    return out;
}

}  // namespace engine
