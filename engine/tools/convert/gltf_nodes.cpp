#include "engine/tools/convert/gltf_nodes.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>
#include <utility>

namespace convert {

using namespace engine;

namespace {

std::string name_of(const char* name) { return name != nullptr ? std::string(name).substr(0, 200) : std::string(); }

struct Column {
    double x, y, z;
    double by(const Column& o) const { return x * o.x + y * o.y + z * o.z; }
    Column minus(const Column& o, double times) const { return {x - o.x * times, y - o.y * times, z - o.z * times}; }
    Column times(double by) const { return {x * by, y * by, z * by}; }
    Vec3 rough() const { return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)}; }
};

// Gives `to` its place, turn and size, and returns what is left: all of `m` is that, and then these. A mirror is left as one from left to right.
Matrix split(const Matrix& m, ShapeNode& to) {
    const auto column = [&](std::size_t c) { return Column{m.m[c], m.m[4 + c], m.m[8 + c]}; };
    const double mirrored = m.size() < 0 ? -1 : 1;
    to.at = m.put({});
    if (is_squeezed(m.m)) {
        to.size = {0, 0, 0};  // it and all that hangs from it is squeezed to nothing and shows no mesh
        return {};
    }
    const Column a = column(0).times(mirrored), b = column(1), c = column(2);
    const double wide = std::sqrt(a.by(a));
    const Column x = a.times(1 / wide), up = b.minus(x, x.by(b));
    const double high = std::sqrt(up.by(up));
    const Column y = up.times(1 / high), z{x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x};
    const double deep = z.by(c);
    to.turn = evened(turn_of(flipped(Mat3{{x.rough(), y.rough(), z.rough()}})));
    to.size = Column{wide, high, deep}.rough();
    const double lean = x.by(b), lean_x = x.by(c), lean_y = y.by(c);
    constexpr double kUpright = 3e-6;  // what rounding does
    const bool leans = std::abs(lean) > kUpright * high || std::abs(lean_x) > kUpright * deep || std::abs(lean_y) > kUpright * deep;
    to.baked = leans || mirrored < 0;
    Matrix left{{mirrored, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
    if (leans) {
        left.m[1] = lean / wide, left.m[2] = lean_x / wide, left.m[6] = lean_y / high;
    }
    return left;
}

}  // namespace

Nodes::Above Nodes::add(const cgltf_node& node, const Above& above, std::optional<std::uint8_t> bone) {
    // Each thing looks to -z by itself, as all of the model does: its own numbers and those of its mesh make the half turn that the corners make.
    const Matrix half_turn{{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0}};
    ShapeNode to{.name = name_of(node.name), .parent = above.node, .bone = bone ? *bone : kNoBone};
    Above out{static_cast<std::uint32_t>(nodes_.size()), split(above.left * (half_turn * local(node) * half_turn), to)};
    out.place = place_below(above.place, to);
    nodes_.push_back(std::move(to));
    return out;
}

void Nodes::show(const Above& at, const cgltf_mesh& mesh, std::span<const Piece> pieces, const cgltf_skin* follows) {
    if (pieces.empty()) {
        return;
    }
    std::vector<std::uint64_t> key{follows != nullptr ? std::bit_cast<std::uintptr_t>(follows) : 0};
    if (follows == nullptr) {
        std::ranges::transform(at.left.m, std::back_inserter(key), [](double one) { return std::bit_cast<std::uint64_t>(one + 0.0); });  // -0 is 0
    }
    for (const Piece& piece : pieces) {
        key.insert(key.end(), {piece.where.part, piece.where.corners, piece.where.triangles, piece.sum});
    }
    const auto [known, is_new] = known_.try_emplace(std::move(key), static_cast<std::uint32_t>(meshes_.size()));
    if (is_new) {
        ShapeMesh& to = meshes_.emplace_back(ShapeMesh{.name = name_of(mesh.name), .stands = follows == nullptr ? at.node : kNoNode});
        std::ranges::transform(pieces, std::back_inserter(to.pieces), &Piece::where);
    }
    nodes_[at.node].mesh = known->second;
}

void Nodes::take(ShapeModel& into, std::span<const std::uint32_t> part_of) {
    for (ShapeMesh& mesh : meshes_) {
        for (ShapePiece& piece : mesh.pieces) {
            piece.part = part_of[piece.part];
        }
    }
    into.nodes = std::move(nodes_), into.meshes = std::move(meshes_);
}

}  // namespace convert
