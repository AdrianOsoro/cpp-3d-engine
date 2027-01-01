#include "engine/tools/convert/gltf_bones.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace convert {

namespace {

using namespace engine;

constexpr float kLongest = 1800;  // seconds
constexpr std::size_t kMostPoses = 40'000'000;  // of all movements together, before they are packed: a few letters in a file can ask for any number

BonePose pose_of(const Matrix& m, std::vector<std::string>& left_out) {
    const double volume = m.size();
    if (!(volume > 1e-15) || !std::isfinite(volume)) {
        refuse("a bone, or what it hangs from, is mirrored or squeezed flat");
    }
    const auto size = static_cast<float>(std::cbrt(volume));
    const auto column = [&](std::size_t c) { return Vec3{static_cast<float>(m.m[c]), static_cast<float>(m.m[4 + c]), static_cast<float>(m.m[8 + c])}; };
    const Vec3 a = column(0), b = column(1), c = column(2);
    for (const Vec3 way : {a, b, c}) {
        tell(left_out, std::abs(length(way) / size - 1) > 0.01F, "that bones are stretched one way more than another");
    }
    const Vec3 x = unit(a), y = unit(b - x * dot(b, x)), z = cross(x, y);
    const BonePose pose{m.put({}), turn_of(flipped(Mat3{{x, y, z}})), size};
    if (!std::isfinite(dot(pose.at, pose.at)) || !std::isfinite(dot(pose.turn, pose.turn))) {
        refuse("a bone lies nowhere");
    }
    return pose;
}

// One line of a movement: what one node does with its place, its turn or its size.
class Track {
public:
    Track(const cgltf_animation_channel& channel) : path(channel.target_path), way_(channel.sampler->interpolation) {
        const cgltf_accessor &input = *channel.sampler->input, &output = *channel.sampler->output;
        const std::size_t count = input.count, each = way_ == cgltf_interpolation_type_cubic_spline ? 3 : 1;
        if (count == 0 || count > output.count || output.count != count * each) {
            refuse("a movement has more or fewer moments than places");
        }
        for (const auto& time : floats<1>(input, cgltf_type_scalar, count)) {
            if (!std::isfinite(time[0]) || time[0] < 0 || (!times_.empty() && time[0] <= times_.back())) {
                refuse("the moments of a movement do not follow each other");
            }
            times_.push_back(time[0]);
        }
        if (path == cgltf_animation_path_type_rotation) {
            values_ = floats<4>(output, cgltf_type_vec4, output.count);
        } else {
            for (const auto& v : floats<3>(output, cgltf_type_vec3, output.count)) {
                values_.push_back({v[0], v[1], v[2], 0});
            }
        }
    }
    float begins() const { return times_.front(); }
    float ends() const { return times_.back(); }

    std::array<float, 4> at(float time) const {
        const std::size_t each = way_ == cgltf_interpolation_type_cubic_spline ? 3 : 1, middle = each / 2;
        const auto next = static_cast<std::size_t>(std::ranges::upper_bound(times_, time) - times_.begin());
        if (next == 0 || next == times_.size()) {
            return values_[(next == 0 ? 0 : next - 1) * each + middle];
        }
        const std::array<float, 4>&a = values_[(next - 1) * each + middle], &b = values_[next * each + middle];
        const float gap = times_[next] - times_[next - 1], part = (time - times_[next - 1]) / gap;
        if (way_ == cgltf_interpolation_type_step) {
            return a;
        }
        std::array<float, 4> out{};
        if (way_ == cgltf_interpolation_type_cubic_spline) {  // each value stands between how it comes in and how it goes out
            const std::array<float, 4>&leaves = values_[(next - 1) * each + 2], &comes = values_[next * each];
            const float p2 = part * part, p3 = p2 * part;
            for (std::size_t i = 0; i < 4; ++i) {
                out[i] = (2 * p3 - 3 * p2 + 1) * a[i] + gap * (p3 - 2 * p2 + part) * leaves[i] + (3 * p2 - 2 * p3) * b[i] + gap * (p3 - p2) * comes[i];
            }
        } else if (path == cgltf_animation_path_type_rotation) {
            const Quat q = between(turn(a), turn(b), part);
            out = {q.x, q.y, q.z, q.w};
        } else {
            for (std::size_t i = 0; i < 4; ++i) {
                out[i] = std::lerp(a[i], b[i], part);
            }
        }
        return out;
    }
    static Quat turn(const std::array<float, 4>& v) {
        const Quat q{v[0], v[1], v[2], v[3]};
        const float size = dot(q, q);
        return size > 1e-12F && std::isfinite(size) ? evened(q) : throw std::runtime_error("a movement has a turn that is none");
    }

    cgltf_animation_path_type path;

private:
    cgltf_interpolation_type way_;
    std::vector<float> times_;
    std::vector<std::array<float, 4>> values_;
};

}  // namespace

Bones::Bones(const cgltf_data& data, std::span<cgltf_node* const> tops, const Matrix& above, std::vector<std::string>& left_out) : data_(data), left_out_(left_out) {
    // What moves by itself, and all that it hangs from. Whoever is in it already has those above him in it too, so this ends even where nodes hang in a loop.
    std::unordered_set<const cgltf_node*> moves;
    const auto take = [&](const cgltf_node* node) {
        for (; node != nullptr && moves.insert(node).second; node = node->parent) {}
    };
    for (const cgltf_node& node : std::span(data.nodes, data.nodes_count)) {
        if (node.mesh != nullptr && node.skin != nullptr) {
            std::ranges::for_each(std::span(node.skin->joints, node.skin->joints_count), take);
        }
    }
    for (const cgltf_animation& animation : std::span(data.animations, data.animations_count)) {
        for (const cgltf_animation_channel& channel : std::span(animation.channels, animation.channels_count)) {
            if (channel.target_path == cgltf_animation_path_type_translation || channel.target_path == cgltf_animation_path_type_rotation || channel.target_path == cgltf_animation_path_type_scale) {
                take(channel.target_node);
            } else {
                tell(left_out_, true, channel.target_path == cgltf_animation_path_type_weights ? "its shape keys" : "movements of something else than things");
            }
        }
    }
    if (moves.empty()) {
        return;
    }
    skeleton_.bones.push_back({.name = "", .parent = kNoBone, .rest = pose_of(above, left_out_), .unbind = {}});
    stood_.push_back(skeleton_.bones[0].rest), bound_.push_back(false);
    std::vector<std::pair<const cgltf_node*, std::uint32_t>> open;
    for (const cgltf_node* const top : tops) {
        open.emplace_back(top, 0);
    }
    while (!open.empty()) {
        const auto [node, parent] = open.back();
        open.pop_back();
        if (!moves.contains(node) || bone_of_.contains(node)) {
            continue;
        }
        add(*node, parent);
        for (const cgltf_node* const child : std::span(node->children, node->children_count)) {
            open.emplace_back(child, bone_of_.at(node));
        }
    }
}

void Bones::add(const cgltf_node& node, std::uint32_t parent) {
    if (skeleton_.bones.size() >= kMostBones) {
        refuse(std::format("more than {} of its things move, with what they hang from", kMostBones - 1));
    }
    const auto bone = static_cast<std::uint32_t>(skeleton_.bones.size());
    skeleton_.bones.push_back({.name = node.name != nullptr ? node.name : std::format("bone {}", bone), .parent = parent, .rest = pose_of(local(node), left_out_), .unbind = {}});
    stood_.push_back(stood_[parent] * skeleton_.bones.back().rest), bound_.push_back(false);
    bone_of_.emplace(&node, bone);
}

std::uint8_t Bones::of(const cgltf_node& node, std::uint8_t otherwise) const {
    return own(node).value_or(otherwise);
}
std::optional<std::uint8_t> Bones::own(const cgltf_node& node) const {
    const auto found = bone_of_.find(&node);
    return found == bone_of_.end() ? std::nullopt : std::optional(static_cast<std::uint8_t>(found->second));
}

// A bone has one way back from the model. Should a second mesh want another one, it gets a bone of its own, which hangs from the first and never moves.
std::uint8_t Bones::bind(std::uint32_t bone, const BonePose& unbind) {
    const BonePose& now = skeleton_.bones[bone].unbind;
    if (bound_[bone]) {
        const float near = 1e-4F * std::max(1.0F, length(now.at));
        if (length(now.at - unbind.at) < near && std::abs(dot(now.turn, unbind.turn)) > 1 - 1e-6F && std::abs(now.size / unbind.size - 1) < 1e-4F) {
            return static_cast<std::uint8_t>(bone);
        }
        if (skeleton_.bones.size() >= kMostBones) {
            refuse("it has too many bones, or skins that lie differently round the same");
        }
        skeleton_.bones.push_back({.name = skeleton_.bones[bone].name + " again", .parent = bone, .rest = {}, .unbind = {}});
        stood_.push_back(stood_[bone]), bound_.push_back(false);
        bone = static_cast<std::uint32_t>(skeleton_.bones.size() - 1);
    }
    skeleton_.bones[bone].unbind = unbind, bound_[bone] = true;
    return static_cast<std::uint8_t>(bone);
}

std::uint8_t Bones::stiff(std::uint8_t bone) { return bind(bone, inverse(stood_[bone])); }

Bones::Skin Bones::skin(const cgltf_skin& skin) {
    const std::span<cgltf_node* const> joints(skin.joints, skin.joints_count);
    if (joints.empty()) {
        refuse("a skin has no bones");
    }
    std::vector<Matrix> unbinds(joints.size());  // from the mesh to each joint; not told: they are the same
    if (skin.inverse_bind_matrices != nullptr) {
        const auto all = floats<16>(*skin.inverse_bind_matrices, cgltf_type_mat4, joints.size());
        std::ranges::transform(all, unbinds.begin(), matrix_of);
    }
    const auto stood = [&](std::uint32_t bone) {
        const Placement at = placement(Local{stood_[bone].at, stood_[bone].turn});
        Matrix m;
        for (std::size_t i = 0; i < 12; ++i) {
            m.m[i] = static_cast<double>(at.m[i]) * (i % 4 == 3 ? 1.0 : static_cast<double>(stood_[bone].size));
        }
        return m;
    };
    Skin out;
    for (std::size_t i = 0; i < joints.size(); ++i) {
        const auto found = bone_of_.find(joints[i]);
        if (found == bone_of_.end()) {
            refuse("a skin follows a bone that the scene does not have");
        }
        if (i == 0) {
            out.where = stood(found->second) * unbinds[0];  // the others put them there as well if nobody has moved since the skin was laid
            if (!(std::abs(out.where.size()) > 1e-15) || !std::isfinite(out.where.size())) {
                refuse("a skin is squeezed flat");
            }
        }
        out.bones.push_back(bind(found->second, pose_of(unbinds[i] * inverse(out.where), left_out_)));
    }
    return out;
}

Skeleton Bones::take() {
    for (std::size_t i = 0; i < bound_.size(); ++i) {
        if (!bound_[i]) {
            skeleton_.bones[i].unbind = inverse(stood_[i]);
        }
    }
    return skeleton_;
}

std::vector<Clip> Bones::clips(const Skeleton& skeleton, float skin) const {
    std::vector<Clip> out;
    std::size_t poses = 0;
    for (std::size_t a = 0; a < data_.animations_count; ++a) {
        const cgltf_animation& animation = data_.animations[a];
        struct Moved {
            std::uint32_t bone;
            Track track;
        };
        std::vector<Moved> all;
        float begins = kLongest, ends = 0;
        for (const cgltf_animation_channel& channel : std::span(animation.channels, animation.channels_count)) {
            const auto bone = bone_of_.find(channel.target_node);
            if (bone == bone_of_.end() || channel.target_path == cgltf_animation_path_type_weights || channel.target_path == cgltf_animation_path_type_invalid) {
                continue;
            }
            all.push_back({bone->second, Track(channel)});
            begins = std::min(begins, all.back().track.begins()), ends = std::max(ends, all.back().track.ends());
        }
        if (all.empty()) {
            continue;
        }
        const float seconds = std::max(ends - begins, 0.0F);
        if (seconds > kLongest) {
            refuse(std::format("a movement of it takes longer than {} s", kLongest));
        }
        // 120 is a whole number of times 24, 30 and 60, so that no moment of the usual ones falls between two of ours.
        RawClip raw{.name = animation.name != nullptr ? animation.name : std::format("movement {}", a + 1), .a_second = seconds <= 30 ? 120.0F : seconds <= 300 ? 60.0F : 30.0F, .moments = {}};
        const auto moments = static_cast<std::size_t>(std::max(std::lround(seconds * raw.a_second), 1L)) + 1;
        if ((poses += moments * skeleton.bones.size()) > kMostPoses) {
            refuse("its movements are too long for so many bones");
        }
        const std::vector<BonePose> rest = skeleton.rest();
        raw.moments.reserve(moments * rest.size());
        for (std::size_t m = 0; m < moments; ++m) {
            raw.moments.insert(raw.moments.end(), rest.begin(), rest.end());
            for (const Moved& moved : all) {
                BonePose& pose = raw.moments[m * rest.size() + moved.bone];
                const std::array<float, 4> value = moved.track.at(begins + std::min(static_cast<float>(m) / raw.a_second, seconds));
                switch (moved.track.path) {
                    case cgltf_animation_path_type_translation: pose.at = {value[0], value[1], value[2]}; break;
                    case cgltf_animation_path_type_rotation: pose.turn = Track::turn(value); break;
                    default: pose.size = std::cbrt(value[0] * value[1] * value[2]); break;
                }
            }
        }
        float wide = 0;
        for (const BonePose& pose : raw.moments) {
            wide = std::max(wide, length(pose.at));
        }
        try {
            out.emplace_back(skeleton, raw, 0.001F * std::max(1.0F, wide / 4), skin);  // a millimetre; more only for what goes far
        } catch (const std::invalid_argument& error) {
            refuse(error.what());
        }
    }
    return out;
}

}  // namespace convert
