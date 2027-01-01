#include "engine/tools/convert/gltf.hpp"

#include <cgltf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/tools/convert/bumps.hpp"
#include "engine/tools/convert/gltf_bones.hpp"
#include "engine/tools/convert/gltf_materials.hpp"
#include "engine/tools/convert/gltf_nodes.hpp"
#include "engine/tools/convert/gltf_numbers.hpp"

namespace convert {

namespace {

using namespace engine;

// A few lines of text can show one mesh a million times. More than this is no model for a game.
constexpr std::size_t kMostCorners = 20'000'000, kMostNodes = 1'000'000;

struct Free {
    void operator()(cgltf_data* data) const { cgltf_free(data); }
};
using Data = std::unique_ptr<cgltf_data, Free>;

std::string named(const char* name) { return name != nullptr ? "'" + std::string(name) + "'" : "without a name"; }

std::optional<Vec3> unit_of(Vec3 a) {
    const float length = std::sqrt(dot(a, a));
    if (!(length > 1e-20F) || !std::isfinite(length)) {
        return std::nullopt;
    }
    return a * (1 / length);
}
Vec3 any_across(Vec3 normal) {  // of length 1
    const Vec3 other = std::abs(normal.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    return unit(cross(other, normal));
}

const cgltf_accessor* find(const cgltf_primitive& piece, cgltf_attribute_type what, int set = 0) {
    for (const cgltf_attribute& attribute : std::span(piece.attributes, piece.attributes_count)) {
        if (attribute.type == what && attribute.index == set) {
            return attribute.data;
        }
    }
    return nullptr;
}

// Which bones each corner follows, and how much. The four that count most, also where the file has a second set of four.
std::vector<SkinCorner> skin_of(const cgltf_primitive& piece, std::span<const std::uint8_t> bones, std::size_t count) {
    struct Share {
        float share;
        std::uint8_t bone;
    };
    std::vector<std::array<Share, 8>> all(count);
    int found = 0;
    for (const int set : {0, 1}) {
        const cgltf_accessor *const joints = find(piece, cgltf_attribute_type_joints, set), *const shares = find(piece, cgltf_attribute_type_weights, set);
        if (joints == nullptr || shares == nullptr) {
            continue;
        }
        const auto which = floats<4>(*joints, cgltf_type_vec4, count), much = floats<4>(*shares, cgltf_type_vec4, count);
        for (std::size_t i = 0; i < count; ++i) {
            for (std::size_t k = 0; k < 4; ++k) {
                const float share = much[i][k];
                if (!(share >= 0) || !std::isfinite(share) || !(which[i][k] >= 0 && which[i][k] < static_cast<float>(bones.size()))) {
                    refuse("a corner follows a bone that is not there, or less than not at all");
                }
                all[i][static_cast<std::size_t>(4 * set) + k] = {share, bones[static_cast<std::size_t>(which[i][k])]};
            }
        }
        ++found;
    }
    if (found == 0) {
        refuse("a skin does not say which bones its corners follow");
    }
    std::vector<SkinCorner> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::ranges::stable_sort(all[i], std::greater{}, &Share::share);
        const float sum = all[i][0].share + all[i][1].share + all[i][2].share + all[i][3].share;
        int left = 255;
        for (std::size_t k = 0; k < 4; ++k) {
            const int share = sum > 0 && std::isfinite(sum) ? std::min(static_cast<int>(std::lround(all[i][k].share / sum * 255)), left) : 0;
            out[i].bones[k] = all[i][k].bone, out[i].shares[k] = static_cast<std::uint8_t>(share), left -= share;
        }
        out[i].shares[0] = static_cast<std::uint8_t>(out[i].shares[0] + left);  // what rounding has left over
    }
    return out;
}

// The corners of its triangles, three for each, whichever way the file lists them.
std::vector<std::uint32_t> triangles_of(const cgltf_primitive& piece, std::size_t corners) {
    std::vector<std::uint32_t> list;
    if (piece.indices != nullptr) {
        if (piece.indices->type != cgltf_type_scalar || piece.indices->buffer_view == nullptr || piece.indices->buffer_view->buffer->data == nullptr) {
            refuse("a list of triangles cannot be read");
        }
        list.reserve(piece.indices->count);
        for (std::size_t i = 0; i < piece.indices->count; ++i) {
            const std::size_t corner = cgltf_accessor_read_index(piece.indices, i);
            if (corner >= corners) {
                refuse("a triangle has a corner that is not there");
            }
            list.push_back(static_cast<std::uint32_t>(corner));
        }
    } else {
        for (std::size_t i = 0; i < corners; ++i) {
            list.push_back(static_cast<std::uint32_t>(i));
        }
    }
    if (piece.type == cgltf_primitive_type_triangles) {
        if (list.size() % 3 != 0) {
            refuse("a triangle has fewer than three corners");
        }
        return list;
    }
    std::vector<std::uint32_t> out;
    for (std::size_t i = 2; i < list.size(); ++i) {
        if (piece.type == cgltf_primitive_type_triangle_fan) {
            out.insert(out.end(), {list[i - 1], list[i], list[0]});
        } else {  // a strip: every second one goes the other way round
            out.insert(out.end(), {list[i - 2], list[i - 1 + i % 2], list[i - i % 2]});
        }
    }
    return out;
}

// How far a corner is from a bone that it follows, at most.
float farthest(const ShapeModel& model) {
    float most = 0;
    for (const ShapePart& part : model.parts) {
        for (std::size_t i = 0; i < part.shape.skin.size(); ++i) {
            for (std::size_t k = 0; k < 4; ++k) {
                if (part.shape.skin[i].shares[k] > 0) {
                    most = std::max(most, length(model.skeleton.bones[part.shape.skin[i].bones[k]].unbind.put(part.shape.corners[i].at)));
                }
            }
        }
    }
    return most;
}

class Reader {
public:
    Reader(const cgltf_data& data, std::filesystem::path folder) : data_(data), folder_(std::move(folder)), sets_(data) {}

    Read read() {
        add_materials(out_, std::span(data_.materials, data_.materials_count), folder_, sets_);
        out_.model.parts.resize(data_.materials_count + 1);  // the last is for what has no material
        walk();
        if (!out_.model.parts.back().shape.triangles.empty()) {
            out_.model.materials.push_back({.name = "none"});  // the values that glTF prescribes, but for its metal: that would be black without a mirror image
            out_.model.materials.back().maps.emplace().metal = 0;
        }
        for (std::uint32_t i = 0; i < out_.model.parts.size(); ++i) {
            out_.model.parts[i].material = i;
        }
        std::vector<std::uint32_t> part_of;
        for (std::uint32_t parts = 0; const ShapePart& part : out_.model.parts) {
            part_of.push_back(parts);
            parts += part.shape.triangles.empty() ? 0 : 1;
        }
        std::erase_if(out_.model.parts, [](const ShapePart& part) { return part.shape.triangles.empty(); });
        if (out_.model.parts.empty()) {
            refuse("it shows no triangles");
        }
        if (bones_ && bones_->any()) {
            out_.model.skeleton = bones_->take();
            out_.model.clips = bones_->clips(out_.model.skeleton, farthest(out_.model));
        }
        tell(data_.lights_count > 0, "its lamps: they are kept, and nobody lights them yet");
        nodes_.take(out_.model, part_of);
        tell_otherwise();
        return std::move(out_);
    }

private:
    void tell(bool there, std::string what) { convert::tell(out_.left_out, there, std::move(what)); }

    void tell_otherwise() {
        if (out_.model.nodes.size() > 1) {
            out_.drawn_otherwise.push_back(std::format("that it is made of {} things with names, some of which hang from others: they are kept, and all that is of one material is drawn as one", out_.model.nodes.size()));
        }
        const auto thin = std::ranges::count_if(std::span(data_.materials, data_.materials_count), [&](const cgltf_material& one) { return one.alpha_mode == cgltf_alpha_mode_blend && out_.model.materials[static_cast<std::size_t>(&one - data_.materials)].clear > 0; });
        if (thin > 0) {
            out_.drawn_otherwise.push_back(std::format("that some of its surfaces are only partly there (glTF's BLEND, {} of its materials): that is kept, and as long as one number for all of a surface is drawn they look like glass, which mirrors", thin));
        }
    }

    // Everything that the scene shows, each with where it stands. No recursion, and no node twice: the file may be a trap.
    void walk() {
        struct Hangs {
            const cgltf_node* node;
            Matrix above;
            std::uint8_t bone;  // the nearest above it
            Nodes::Above hangs{};
        };
        std::vector<Hangs> open;
        // Its front looks to +z and ours to -z: half a turn about the axis that points up.
        const Matrix half_turn{{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0}};
        const cgltf_scene* const scene = data_.scene != nullptr ? data_.scene : data_.scenes_count > 0 ? data_.scenes : nullptr;
        std::vector<cgltf_node*> tops;
        if (scene != nullptr) {
            tops.assign(scene->nodes, scene->nodes + scene->nodes_count);
        } else {
            for (cgltf_node& node : std::span(data_.nodes, data_.nodes_count)) {
                if (node.parent == nullptr) {
                    tops.push_back(&node);
                }
            }
        }
        bones_.emplace(data_, tops, half_turn, out_.left_out);
        open.reserve(tops.size());
        for (const cgltf_node* const node : tops) {
            open.push_back({node, half_turn, 0, {}});
        }
        tell(data_.scenes_count > 1, "all scenes but one");
        std::unordered_set<const cgltf_node*> seen;
        while (!open.empty()) {
            const auto [node, above, bone_above, hangs] = open.back();
            open.pop_back();
            if (!seen.insert(node).second || seen.size() > kMostNodes) {
                refuse("its things hang in a loop, or there are too many");
            }
            const Matrix here = above * local(*node);
            const std::uint8_t bone = bones_->of(*node, bone_above);
            const Nodes::Above now = nodes_.add(*node, hangs, bones_->own(*node));
            tell(node->has_mesh_gpu_instancing != 0, "copies made by an extension");
            if (node->light != nullptr) {
                add_lamp(*node->light, here);
            }
            if (node->mesh != nullptr) {
                Bones::Skin skin{here, {}};
                if (node->skin != nullptr) {
                    skin = bones_->skin(*node->skin);
                } else if (bones_->any()) {
                    skin.bones = {bones_->stiff(bone)};
                }
                std::vector<Nodes::Piece> pieces;
                for (const cgltf_primitive& piece : std::span(node->mesh->primitives, node->mesh->primitives_count)) {
                    if (const std::optional<Nodes::Piece> added = add(piece, skin.where, node->mesh->name, skin.bones, node->skin != nullptr, node->skin == nullptr && is_squeezed(now.place))) {
                        pieces.push_back(*added);
                    }
                }
                nodes_.show(now, *node->mesh, pieces, node->skin);
            }
            for (cgltf_node* const child : std::span(node->children, node->children_count)) {
                open.push_back({child, here, bone, now});
            }
        }
    }

    void add_lamp(const cgltf_light& from, const Matrix& where) {
        using Kind = ShapeLamp::Kind;
        ShapeLamp to{.name = from.name != nullptr ? std::string(from.name).substr(0, 200) : "", .kind = from.type == cgltf_light_type_directional ? Kind::sun : from.type == cgltf_light_type_spot ? Kind::spot : Kind::point, .colour = {from.color[0], from.color[1], from.color[2]}, .strength = from.intensity, .range = from.range, .inner = from.spot_inner_cone_angle, .outer = from.spot_outer_cone_angle};
        to.at = where.put({}), to.way = unit_of(where.turned({0, 0, -1})).value_or(Vec3{0, 0, -1});
        const auto good = [](std::initializer_list<float> all) { return std::ranges::all_of(all, [](float one) { return one >= 0 && one <= 1e6F; }); };
        if (good({to.colour[0], to.colour[1], to.colour[2], to.range, to.inner, to.outer}) && to.strength >= 0 && std::isfinite(to.strength) && std::isfinite(dot(to.at, to.at))) {  // or the model comes without it
            out_.model.lamps.push_back(std::move(to));
        }
    }

    // `bones`: of its joints, or the only one if it is `soft` no more; none: nothing of the model moves. Returns what it has become, if anything.
    std::optional<Nodes::Piece> add(const cgltf_primitive& piece, const Matrix& where, const char* name, std::span<const std::uint8_t> bones, bool soft, bool squeezed) {
        if (piece.has_draco_mesh_compression) {
            refuse("it is packed with Draco, which we do not read: export it without compression");
        }
        if (piece.type != cgltf_primitive_type_triangles && piece.type != cgltf_primitive_type_triangle_strip && piece.type != cgltf_primitive_type_triangle_fan) {
            tell(true, "points and lines");
            return {};
        }
        tell(piece.targets_count > 0, "its shape keys");
        const cgltf_accessor* const places = find(piece, cgltf_attribute_type_position);
        if (places == nullptr || places->count == 0) {
            return {};  // glTF says: skip it
        }
        if (piece.material != nullptr && is_nothing(*piece.material)) {
            return {};  // nobody sees it, and it throws no shadow
        }
        const double size = where.size();
        if (squeezed || !std::isfinite(size) || size == 0) {
            tell(true, "the mesh " + named(name) + ", which is squeezed flat");
            return {};
        }
        const std::size_t count = places->count;
        if ((corners_ += count) > kMostCorners) {
            refuse("it has too many corners");
        }
        std::vector<std::uint32_t> triangles = triangles_of(piece, count);
        const auto at = floats<3>(*places, cgltf_type_vec3, count);
        std::vector<std::array<float, 3>> normals;
        std::vector<std::array<float, 4>> tangents;
        std::vector<std::array<float, 2>> textures;
        if (const cgltf_accessor* const from = find(piece, cgltf_attribute_type_normal)) {
            normals = floats<3>(*from, cgltf_type_vec3, count);
        }
        if (const cgltf_accessor* const from = find(piece, cgltf_attribute_type_tangent); from != nullptr && !normals.empty()) {
            tangents = floats<4>(*from, cgltf_type_vec4, count);
        }
        if (const cgltf_accessor* const from = find(piece, cgltf_attribute_type_texcoord)) {
            textures = floats<2>(*from, cgltf_type_vec2, count);
            if (lay_as_told(piece.material, textures)) {
                tangents.clear();
            }
        }
        tell(find(piece, cgltf_attribute_type_color, 1) != nullptr, "a second set of colours painted on corners");
        std::vector<ShapeExtra> extra = extra_of(piece, count);
        std::vector<SkinCorner> skin;
        if (soft) {
            skin = skin_of(piece, bones, count);
        } else if (!bones.empty()) {
            skin.assign(count, {.bones = {bones[0], bones[0], bones[0], bones[0]}});
        }

        const std::uint64_t sum = sum_of(at, normals, tangents, textures, extra, triangles, soft ? skin : std::vector<SkinCorner>{});
        const Matrix of_normals = where.for_normals();
        const float mirrored = size < 0 ? -1.0F : 1.0F;
        std::vector<ShapeCorner> corners(count);
        bool all_normals = !normals.empty();
        for (std::size_t i = 0; i < count; ++i) {
            ShapeCorner& to = corners[i];
            to.at = where.put({at[i][0], at[i][1], at[i][2]});
            if (!textures.empty()) {
                to.texture = textures[i];
            }
            if (normals.empty()) {
                continue;
            }
            const auto normal = unit_of(of_normals.turned({normals[i][0], normals[i][1], normals[i][2]}) * mirrored);
            if (!normal) {
                all_normals = false;
                break;
            }
            to.normal = *normal;
            std::optional<Vec3> along;
            if (!tangents.empty()) {
                const Vec3 way = where.turned({tangents[i][0], tangents[i][1], tangents[i][2]});
                along = unit_of(way - *normal * dot(way, *normal));
            }
            const Vec3 right = along ? *along : any_across(*normal);
            // In glTF cross(normal, along) times the last number points up on the picture; ours points down, as the picture's numbers grow.
            const float side = !tangents.empty() && tangents[i][3] < 0 ? 1.0F : -1.0F;
            to.along = {right.x, right.y, right.z, side * mirrored};
        }
        if (mirrored < 0) {
            for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
                std::swap(triangles[i + 1], triangles[i + 2]);
            }
        }
        if (!all_normals) {
            flatten(corners, triangles, skin, extra);
        }
        if (triangles.empty()) {
            return {};
        }
        std::vector<std::array<float, 4>> before;
        if (tangents.empty() || !all_normals) {
            before = find_directions(piece.material, !textures.empty(), corners, triangles, skin, extra);
        }
        const std::size_t material = piece.material != nullptr ? static_cast<std::size_t>(piece.material - data_.materials) : data_.materials_count;
        ShapePart& part = out_.model.parts[material];
        Shape& shape = part.shape;
        const auto first = static_cast<std::uint32_t>(shape.corners.size());
        for (std::uint32_t i = 0; i < before.size(); ++i) {
            if (before[i] != corners[i].along) {
                part.before.push_back({first + i, before[i]});
            }
        }
        if (!extra.empty() || !shape.extra.empty()) {  // it has them for all corners or for none
            shape.extra.resize(first);
            extra.resize(corners.size());
            shape.extra.insert(shape.extra.end(), extra.begin(), extra.end());
        }
        shape.corners.insert(shape.corners.end(), corners.begin(), corners.end());
        shape.skin.insert(shape.skin.end(), skin.begin(), skin.end());
        const auto first_triangle = static_cast<std::uint32_t>(shape.triangles.size());
        for (const std::uint32_t corner : triangles) {
            shape.triangles.push_back(first + corner);
        }
        return Nodes::Piece{{static_cast<std::uint32_t>(material), first, static_cast<std::uint32_t>(corners.size()), first_triangle, static_cast<std::uint32_t>(triangles.size())}, sum};
    }

    // The second places on pictures and the colours of the corners; nothing if none of these would change anything.
    std::vector<ShapeExtra> extra_of(const cgltf_primitive& piece, std::size_t count) const {
        std::vector<ShapeExtra> out;
        if (const cgltf_accessor* const from = find(piece, cgltf_attribute_type_texcoord, sets_.second(piece.material))) {
            const auto second = floats<2>(*from, cgltf_type_vec2, count);
            const cgltf_accessor* const first = find(piece, cgltf_attribute_type_texcoord);
            if (sets_.needs_second(piece.material) || first == nullptr || (from != first && floats<2>(*first, cgltf_type_vec2, count) != second)) {
                out.resize(count);
                std::ranges::transform(second, out, out.begin(), [](const std::array<float, 2>& at, ShapeExtra to) { return to.texture = at, to; });
            }
        }
        if (const cgltf_accessor* const from = find(piece, cgltf_attribute_type_color)) {
            const auto put = [&](const auto& colours) {
                out.resize(count);
                for (std::size_t i = 0; i < count; ++i) {
                    for (std::size_t k = 0; k < colours[i].size(); ++k) {
                        out[i].colour[k] = static_cast<std::uint8_t>(std::lround(255 * (colours[i][k] > 0 ? std::min(colours[i][k], 1.0F) : 0.0F)));  // 0 for what is no number
                    }
                }
            };
            if (from->type == cgltf_type_vec3) {
                put(floats<3>(*from, cgltf_type_vec3, count));
            } else {
                put(floats<4>(*from, cgltf_type_vec4, count));
            }
        }
        if (std::ranges::all_of(out, [](const ShapeExtra& one) { return one == ShapeExtra{}; })) {
            out.clear();
        }
        return out;
    }

    // Where the file does not say which way pictures lie. Only bumps have to know it, so it is their picture that is asked, wherever it lies.
    // Returns what ShapePart::before needs for each corner, or nothing.
    std::vector<std::array<float, 4>> find_directions(const cgltf_material* material, bool has_places, std::vector<ShapeCorner>& corners, std::vector<std::uint32_t>& triangles, std::vector<SkinCorner>& skin, std::vector<ShapeExtra>& extra) {
        const PictureUse<ShapePicture> bumps = material != nullptr ? out_.model.materials[static_cast<std::size_t>(material - data_.materials)].maps->normals : PictureUse<ShapePicture>{};
        const bool on_second = bumps.picture.number != kNoPicture && bumps.set == 1;
        if (has_places) {
            lay_pictures(corners, triangles);
        }
        if (bumps.picture.number == kNoPicture || (on_second ? extra.empty() : !has_places)) {
            return {};
        }
        // Moved and made larger or smaller it still lies the same way, and then the numbers stay those of ShapeCorner::texture to the last bit.
        const bool as_told = !on_second && bumps.moved[1] == 0 && bumps.moved[3] == 0 && bumps.moved[0] > 0 && bumps.moved[4] > 0;
        std::vector<std::array<float, 2>> places(corners.size());
        for (std::size_t i = 0; i < corners.size(); ++i) {
            places[i] = as_told ? corners[i].texture : moved(bumps.moved, on_second ? extra[i].texture : corners[i].texture);
        }
        const std::vector<std::uint32_t> copies = split_mirrored(places, triangles);
        if ((corners_ += copies.size()) > kMostCorners) {
            refuse("it has too many corners");
        }
        const auto copy = [&](auto& all) {
            for (std::size_t i = 0; i < copies.size() && !all.empty(); ++i) {
                all.push_back(typename std::remove_cvref_t<decltype(all)>::value_type(all[copies[i]]));
            }
        };
        copy(corners), copy(places), copy(skin), copy(extra);
        std::vector<std::array<float, 4>> before(corners.size());
        std::ranges::transform(corners, before.begin(), &ShapeCorner::along);
        lay_pictures(corners, places, triangles);
        return before;
    }

    // Without normals every triangle is flat, says glTF. So none may share a corner with another.
    void flatten(std::vector<ShapeCorner>& corners, std::vector<std::uint32_t>& triangles, std::vector<SkinCorner>& skin, std::vector<ShapeExtra>& extra) {
        if ((corners_ += triangles.size()) > kMostCorners) {
            refuse("it has too many corners");
        }
        std::vector<ShapeCorner> own;
        std::vector<SkinCorner> own_skin;
        std::vector<ShapeExtra> own_extra;
        for (std::size_t i = 0; i < triangles.size(); i += 3) {
            const std::array three{corners[triangles[i]], corners[triangles[i + 1]], corners[triangles[i + 2]]};
            const auto normal = unit_of(cross(three[1].at - three[0].at, three[2].at - three[0].at));
            if (!normal) {
                continue;  // it has no surface
            }
            const Vec3 right = any_across(*normal);
            for (ShapeCorner corner : three) {
                corner.normal = *normal;
                corner.along = {right.x, right.y, right.z, -1};
                own.push_back(corner);
            }
            for (std::size_t k = i; !skin.empty() && k < i + 3; ++k) {
                own_skin.push_back(skin[triangles[k]]);
            }
            for (std::size_t k = i; !extra.empty() && k < i + 3; ++k) {
                own_extra.push_back(extra[triangles[k]]);
            }
        }
        corners = std::move(own), skin = std::move(own_skin), extra = std::move(own_extra);
        triangles.resize(corners.size());
        for (std::size_t i = 0; i < triangles.size(); ++i) {
            triangles[i] = static_cast<std::uint32_t>(i);
        }
    }

    const cgltf_data& data_;
    std::filesystem::path folder_;
    PlaceSets sets_;
    Read out_;
    std::size_t corners_ = 0;
    std::optional<Bones> bones_;
    Nodes nodes_;
};

// Of what the file says it uses, what nobody here reads, each once and in order of the alphabet.
std::vector<std::string_view> unknown_of(std::span<char* const> extensions) {
    constexpr std::array<std::string_view, 7> kKnown{"KHR_lights_punctual",   "KHR_materials_clearcoat", "KHR_materials_emissive_strength", "KHR_materials_ior", "KHR_materials_specular",
                                                     "KHR_materials_transmission", "KHR_texture_transform"};
    std::vector<std::string_view> out;
    for (const char* const one : extensions) {
        if (one != nullptr && !std::ranges::contains(kKnown, std::string_view(one))) {
            out.emplace_back(one);
        }
    }
    std::ranges::sort(out);
    out.erase(std::ranges::unique(out).begin(), out.end());
    return out;
}
std::string listed(std::span<const std::string_view> names) {
    constexpr std::size_t kMost = 20;  // a file from a stranger may name a million
    std::string out = names.size() == 1 ? "the extension " : "the extensions ";
    for (std::size_t i = 0; i < std::min(names.size(), kMost); ++i) {
        out.append(i == 0 ? "" : i + 1 == names.size() ? " and " : ", ").append(names[i].substr(0, 100));
    }
    return names.size() > kMost ? out + " and " + std::to_string(names.size() - kMost) + " more" : out;
}

const char* words_for(cgltf_result result) {
    switch (result) {
        case cgltf_result_data_too_short: return "its data is cut short";
        case cgltf_result_unknown_format: return "this is no glTF";
        case cgltf_result_invalid_json: return "its text is damaged";
        case cgltf_result_file_not_found: return "a file that belongs to it is missing";
        case cgltf_result_io_error: return "a file that belongs to it cannot be read";
        case cgltf_result_out_of_memory: return "there is no memory for it";
        case cgltf_result_legacy_gltf: return "it is glTF 1.0; we read 2.0";
        default: return "it is no valid glTF";
    }
}
void must_succeed(cgltf_result result) {
    if (result != cgltf_result_success) {
        refuse(words_for(result));
    }
}

Read read(const std::filesystem::path& path) {
    const InputFile file(path);
    if (file.size() > kLargestFile) {
        refuse("it is larger than a gigabyte");
    }
    const Bytes bytes = file.read(0, file.size());  // must outlive `data`, which points into it
    const cgltf_options options{};
    cgltf_data* raw = nullptr;
    must_succeed(cgltf_parse(&options, bytes.data(), bytes.size(), &raw));
    const Data data(raw);
    if (const std::vector<std::string_view> needed = unknown_of({data->extensions_required, data->extensions_required_count}); !needed.empty()) {
        refuse("it needs " + listed(needed) + ", which we do not know");
    }
    std::uint64_t asked = 0;
    for (const cgltf_buffer& buffer : std::span(data->buffers, data->buffers_count)) {
        if (buffer.size > kLargestFile || (asked += buffer.size) > kLargestFile) {
            refuse("it is larger than a gigabyte");
        }
        if (buffer.uri != nullptr) {
            must_be_near(buffer.uri);
        }
    }
    must_succeed(cgltf_load_buffers(&options, data.get(), path.c_str()));
    must_lie_within(*data);
    must_succeed(cgltf_validate(data.get()));
    Read out = Reader(*data, path.parent_path()).read();
    if (const std::vector<std::string_view> unknown = unknown_of({data->extensions_used, data->extensions_used_count}); !unknown.empty()) {
        tell(out.left_out, true, listed(unknown) + ", which we do not know");
    }
    try {
        must_fit(out.model);
    } catch (const std::invalid_argument& error) {
        refuse(error.what());
    }
    return out;
}

}  // namespace

Read read_gltf(const std::filesystem::path& path) {
    try {
        return read(path);
    } catch (const std::runtime_error& error) {
        const std::string why = error.what();
        throw std::runtime_error(why.starts_with(path.string()) ? why : path.string() + ": " + why);
    }
}

}  // namespace convert
