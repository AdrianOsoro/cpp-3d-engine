// The things of a glTF model: their names, what hangs from what, and which mesh each shows. Used by gltf.cpp alone.
#pragma once

#include <cgltf.h>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/bytes.hpp"
#include "engine/tools/convert/gltf_numbers.hpp"
#include "engine/view/shape_file.hpp"

namespace convert {

class Nodes {
public:
    struct Above {
        std::uint32_t node = engine::kNoNode;
        Matrix left{};  // what the nodes above could not hold: see ShapeNode::baked
        engine::ExactPlacement place = engine::kAtTheMiddle;  // where it stands. If that is_squeezed(), it can show no mesh, unless the mesh follows bones
    };
    // Each after the one it hangs from. What is to be given for those that hang from this one. `bone`: its own.
    Above add(const cgltf_node& node, const Above& above, std::optional<std::uint8_t> bone);

    struct Piece {
        engine::ShapePiece where;  // `part` is the number of its material
        std::uint64_t sum;         // of its numbers in the file, so that equal ones are found
    };
    // What the node shows. `follows`: the skin whose bones it follows instead of the node.
    void show(const Above& at, const cgltf_mesh& mesh, std::span<const Piece> pieces, const cgltf_skin* follows);

    // `part_of`: which part each material became.
    void take(engine::ShapeModel& into, std::span<const std::uint32_t> part_of);

private:
    std::vector<engine::ShapeNode> nodes_;
    std::vector<engine::ShapeMesh> meshes_;
    std::map<std::vector<std::uint64_t>, std::uint32_t> known_;  // which mesh it is, by all that makes it another one
};

// Of lists of plain numbers: two that are not the same have another one.
std::uint64_t sum_of(const auto&... lists) {
    engine::ByteWriter all;
    const auto add = [&](const auto& list) { all.number(static_cast<std::uint64_t>(list.size())), all.number(engine::checksum({reinterpret_cast<const std::uint8_t*>(list.data()), list.size() * sizeof(list[0])})); };
    (add(lists), ...);
    return engine::checksum(all.view());
}

}  // namespace convert
