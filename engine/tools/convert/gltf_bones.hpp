// The bones and the movements of a glTF model. Whatever moves becomes a bone: the joints of a skin, a lid or a wheel that turns, and all that these hang
// from. Used by gltf.cpp alone.
#pragma once

#include <cgltf.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/tools/convert/gltf_numbers.hpp"

namespace convert {

class Bones {
public:
    // `tops`: what the scene shows, with all that hangs from it. `above`: what is done to all of it.
    Bones(const cgltf_data& data, std::span<cgltf_node* const> tops, const Matrix& above, std::vector<std::string>& left_out);

    bool any() const { return !skeleton_.bones.empty(); }  // false: nothing in it moves, and all below is of no use
    std::uint8_t root() const { return 0; }                 // it hangs from nothing and never moves
    std::uint8_t of(const cgltf_node& node, std::uint8_t otherwise) const;  // the node's own bone if it has one

    std::optional<std::uint8_t> own(const cgltf_node& node) const;

    // For a mesh that follows one bone as stiffly as a lid. Its corners have to lie where they are when nothing moves. Which bone they get.
    std::uint8_t stiff(std::uint8_t bone);
    struct Skin {
        Matrix where;                     // puts its corners where they are when nothing moves
        std::vector<std::uint8_t> bones;  // for each of its joints
    };
    Skin skin(const cgltf_skin& skin);

    engine::Skeleton take();  // when all meshes are done
    // `skin`: how far a corner is from a bone that it follows, at most: what a turn that is a little off does there.
    std::vector<engine::Clip> clips(const engine::Skeleton& skeleton, float skin) const;

private:
    void add(const cgltf_node& node, std::uint32_t parent);
    std::uint8_t bind(std::uint32_t bone, const engine::BonePose& unbind);

    const cgltf_data& data_;
    std::vector<std::string>& left_out_;
    engine::Skeleton skeleton_;
    std::vector<engine::BonePose> stood_;  // where they are when nothing moves
    std::vector<bool> bound_;
    std::unordered_map<const cgltf_node*, std::uint32_t> bone_of_;
};

}  // namespace convert
