#include "engine/tools/convert/gltf.hpp"

#include <cgltf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/tools/convert/picture.hpp"

namespace convert {

namespace {

using namespace engine;

constexpr std::uint64_t kLargestFile = std::uint64_t{1} << 30;
// A few lines of text can show one mesh a million times. More than this is no model for a game.
constexpr std::size_t kMostCorners = 20'000'000, kMostNodes = 1'000'000;
constexpr std::int64_t kMostPoints = std::int64_t{1} << 28;  // of all pictures together: a gigabyte

[[noreturn]] void refuse(const std::string& why) { throw std::runtime_error(why); }

struct Free {
    void operator()(cgltf_data* data) const { cgltf_free(data); }
};
using Data = std::unique_ptr<cgltf_data, Free>;

std::string named(const char* name) { return name != nullptr ? "'" + std::string(name) + "'" : "without a name"; }

struct Matrix {  // three rows of four; doubles, because a chain of nodes is multiplied
    std::array<double, 12> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    Vec3 put(Vec3 at) const { return row([&](std::size_t r) { return m[r] * at.x + m[r + 1] * at.y + m[r + 2] * at.z + m[r + 3]; }); }
    Vec3 turned(Vec3 way) const { return row([&](std::size_t r) { return m[r] * way.x + m[r + 1] * way.y + m[r + 2] * way.z; }); }
    template <typename Of>
    static Vec3 row(Of of) { return {static_cast<float>(of(0)), static_cast<float>(of(4)), static_cast<float>(of(8))}; }
    double size() const {  // what it does to a volume; below 0 if it mirrors
        return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
    }
    Matrix for_normals() const {  // cofactors: right also for what is stretched
        return {{m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8], 0, m[2] * m[9] - m[1] * m[10], m[0] * m[10] - m[2] * m[8],
                 m[1] * m[8] - m[0] * m[9], 0, m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4], 0}};
    }
};
Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix out;
    for (std::size_t r = 0; r < 12; r += 4) {
        for (std::size_t c = 0; c < 4; ++c) {
            out.m[r + c] = a.m[r] * b.m[c] + a.m[r + 1] * b.m[4 + c] + a.m[r + 2] * b.m[8 + c] + (c == 3 ? a.m[r + 3] : 0);
        }
    }
    return out;
}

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

// Other files that the model names must lie beside it or below: a model from a stranger must not make us read anything else. Returns the
// name in plain letters; data that stands in the text itself has none.
std::string must_be_near(const char* uri) {
    std::string name(uri);
    if (name.starts_with("data:")) {
        return {};
    }
    name.resize(cgltf_decode_uri(name.data()));
    const std::filesystem::path path(name);
    if (name.empty() || name.find_first_of(std::string_view(":\\\0", 3)) != std::string::npos || path.has_root_path() || std::ranges::find(path, std::filesystem::path("..")) != path.end()) {
        refuse("it wants to read the file '" + name + "', which does not lie beside it");
    }
    return name;
}

// cgltf_validate() adds and multiplies numbers of the file without asking whether they fit, and then reads. So this comes first.
void must_lie_within(const cgltf_data& data) {
    for (const cgltf_buffer_view& view : std::span(data.buffer_views, data.buffer_views_count)) {
        if (view.has_meshopt_compression) {
            refuse("it is packed with meshopt, which we do not read: export it without compression");
        }
        if (view.buffer == nullptr || view.offset > view.buffer->size || view.size > view.buffer->size - view.offset) {
            refuse("a part of its data lies outside of its data");
        }
    }
    for (const cgltf_accessor& numbers : std::span(data.accessors, data.accessors_count)) {
        if (numbers.is_sparse) {
            refuse("it has sparse data, which we do not read");
        }
        if (numbers.buffer_view == nullptr) {
            continue;  // whoever wants to read it is refused below
        }
        const std::size_t each = cgltf_calc_size(numbers.type, numbers.component_type), size = numbers.buffer_view->size;
        if (each == 0 || numbers.stride < each || numbers.offset > size || (numbers.count > 0 && (each > size - numbers.offset || (numbers.count - 1) > (size - numbers.offset - each) / numbers.stride))) {
            refuse("a list of numbers reaches beyond its data");
        }
        // glTF demands it, and cgltf reads as if it were so.
        const std::size_t wide = cgltf_component_size(numbers.component_type);
        const auto* const start = static_cast<const std::uint8_t*>(numbers.buffer_view->buffer->data);
        if (start == nullptr || numbers.stride % wide != 0 || reinterpret_cast<std::uintptr_t>(start + numbers.buffer_view->offset + numbers.offset) % wide != 0) {
            refuse("a list of numbers begins between two numbers");
        }
    }
}

const cgltf_accessor* find(const cgltf_primitive& piece, cgltf_attribute_type what) {
    for (const cgltf_attribute& attribute : std::span(piece.attributes, piece.attributes_count)) {
        if (attribute.type == what && attribute.index == 0) {
            return attribute.data;
        }
    }
    return nullptr;
}

// All of them as floats. `count`: how many there have to be.
template <std::size_t kNumbers>
std::vector<std::array<float, kNumbers>> floats(const cgltf_accessor& from, cgltf_type type, std::size_t count) {
    if (from.type != type || from.count != count || from.buffer_view == nullptr || from.buffer_view->buffer->data == nullptr) {
        refuse("a list of numbers does not fit its mesh");
    }
    std::vector<std::array<float, kNumbers>> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (!cgltf_accessor_read_float(&from, i, out[i].data(), kNumbers)) {
            refuse("a list of numbers cannot be read");
        }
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

class Reader {
public:
    Reader(const cgltf_data& data, std::filesystem::path folder) : data_(data), folder_(std::move(folder)) {}

    Read read() {
        for (const cgltf_material& material : std::span(data_.materials, data_.materials_count)) {
            add(material);
        }
        out_.model.parts.resize(data_.materials_count + 1);  // the last is for what has no material
        walk();
        if (!out_.model.parts.back().shape.triangles.empty()) {
            out_.model.materials.push_back({.name = "none"});  // the values that glTF prescribes, but for its metal: that would be black without a mirror image
        }
        for (std::uint32_t i = 0; i < out_.model.parts.size(); ++i) {
            out_.model.parts[i].material = i;
        }
        std::erase_if(out_.model.parts, [](const ShapePart& part) { return part.shape.triangles.empty(); });
        if (out_.model.parts.empty()) {
            refuse("it shows no triangles");
        }
        tell(data_.animations_count > 0, "its movements");
        tell(data_.lights_count > 0, "its lamps");
        return std::move(out_);
    }

private:
    void tell(bool there, std::string what) {
        if (there && std::ranges::find(out_.left_out, what) == out_.left_out.end()) {
            out_.left_out.push_back(std::move(what));
        }
    }

    void add(const cgltf_material& from) {
        ShapeMaterial to{.name = from.name != nullptr ? from.name : ""};
        to.name.resize(std::min<std::size_t>(to.name.size(), 200));
        const cgltf_pbr_metallic_roughness& look = from.pbr_metallic_roughness;
        if (from.has_pbr_metallic_roughness) {
            to.colour = {look.base_color_factor[0], look.base_color_factor[1], look.base_color_factor[2]};  // linear already, unlike the pictures
            to.metal = look.metallic_factor;
            to.rough = look.roughness_factor;
        } else {
            tell(from.has_pbr_specular_glossiness != 0, "the older kind of material (specular and glossiness)");
            to.metal = 1;  // as glTF prescribes
        }
        const float strength = from.has_emissive_strength ? from.emissive_strength.emissive_strength : 1;
        to.glows = {from.emissive_factor[0] * strength, from.emissive_factor[1] * strength, from.emissive_factor[2] * strength};
        if (from.has_pbr_metallic_roughness && look.base_color_texture.texture != nullptr) {
            to.picture = picture_of(look.base_color_texture);
        }
        tell(look.metallic_roughness_texture.texture != nullptr || from.normal_texture.texture != nullptr || from.occlusion_texture.texture != nullptr || from.emissive_texture.texture != nullptr,
             "its pictures of anything but colour (metal, roughness, bumps, shade, light)");
        tell(from.alpha_mode != cgltf_alpha_mode_opaque, "what lets light through: it will be solid");
        tell(from.double_sided != 0, "the back of its surfaces, which matters only for thin sheets such as leaves (if it has none, tick 'Backface Culling' in Blender's material, and this line goes)");
        out_.model.materials.push_back(std::move(to));
    }

    std::uint32_t picture_of(const cgltf_texture_view& from) {
        const cgltf_image* const image = from.texture->image;
        if (image == nullptr) {
            tell(true, "pictures that are neither PNG nor JPEG");
            return kNoPicture;
        }
        if (from.texcoord != 0 || (from.has_transform && from.transform.has_texcoord && from.transform.texcoord != 0)) {
            tell(true, "pictures that lie on a second set of places (UV map)");
            return kNoPicture;
        }
        tell(from.has_transform != 0, "that a picture is moved, turned or scaled on its surface");
        const cgltf_sampler* const how = from.texture->sampler;
        tell(how != nullptr && (how->wrap_s != cgltf_wrap_mode_repeat || how->wrap_t != cgltf_wrap_mode_repeat), "that a picture ends, or is mirrored, at its edge: it repeats");
        const auto [at, is_new] = pictures_.try_emplace(image, static_cast<std::uint32_t>(out_.model.pictures.size()));
        if (is_new) {
            const Bytes file = file_of(*image);
            const Size size = size_of_picture(file);
            if ((points_ += std::int64_t{size.width} * size.height) > kMostPoints) {
                refuse("its pictures are too large");
            }
            out_.model.pictures.push_back(read_picture(file));
        }
        return at->second;
    }

    // A picture lies in the data of the model, in its text, or in a file beside it.
    Bytes file_of(const cgltf_image& image) const {
        if (image.buffer_view != nullptr) {
            const auto* const data = static_cast<const std::uint8_t*>(image.buffer_view->buffer->data);
            if (data == nullptr) {
                refuse("a picture has no data");
            }
            const auto* const start = data + image.buffer_view->offset;
            return {start, start + image.buffer_view->size};
        }
        if (image.uri == nullptr) {
            refuse("a picture has no data");
        }
        if (const std::string name = must_be_near(image.uri); !name.empty()) {
            const InputFile file(folder_ / name);
            if (file.size() > kLargestFile) {
                refuse("a picture is larger than a gigabyte");
            }
            return file.read(0, file.size());
        }
        const std::string_view text(image.uri);
        constexpr std::string_view kMark = ";base64,";
        const std::size_t mark = text.find(kMark);
        if (mark == std::string_view::npos) {
            refuse("a picture in its text is not in base64");
        }
        std::string_view letters = text.substr(mark + kMark.size());
        while (letters.ends_with('=')) {
            letters.remove_suffix(1);
        }
        const std::size_t bytes = letters.size() * 3 / 4;
        const cgltf_options options{};
        void* raw = nullptr;
        if (bytes == 0 || cgltf_load_buffer_base64(&options, bytes, letters.data(), &raw) != cgltf_result_success) {
            refuse("a picture in its text is damaged");
        }
        const std::unique_ptr<void, decltype(&std::free)> hold(raw, &std::free);
        const auto* const start = static_cast<const std::uint8_t*>(raw);
        return {start, start + bytes};
    }

    // Everything that the scene shows, each with where it stands. No recursion, and no node twice: the file may be a trap.
    void walk() {
        std::vector<std::pair<const cgltf_node*, Matrix>> open;
        // Its front looks to +z and ours to -z: half a turn about the axis that points up.
        const Matrix half_turn{{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0}};
        const cgltf_scene* const scene = data_.scene != nullptr ? data_.scene : data_.scenes_count > 0 ? data_.scenes : nullptr;
        if (scene != nullptr) {
            for (cgltf_node* const node : std::span(scene->nodes, scene->nodes_count)) {
                open.emplace_back(node, half_turn);
            }
        } else {
            for (const cgltf_node& node : std::span(data_.nodes, data_.nodes_count)) {
                if (node.parent == nullptr) {
                    open.emplace_back(&node, half_turn);
                }
            }
        }
        tell(data_.scenes_count > 1, "all scenes but one");
        std::unordered_set<const cgltf_node*> seen;
        while (!open.empty()) {
            const auto [node, above] = open.back();
            open.pop_back();
            if (!seen.insert(node).second || seen.size() > kMostNodes) {
                refuse("its things hang in a loop, or there are too many");
            }
            std::array<float, 16> own{};  // columns first
            cgltf_node_transform_local(node, own.data());
            Matrix here;
            for (std::size_t r = 0; r < 3; ++r) {
                for (std::size_t c = 0; c < 4; ++c) {
                    here.m[4 * r + c] = own[4 * c + r];
                }
            }
            here = above * here;
            tell(node->skin != nullptr, "its bones: it stays as it was modelled");
            tell(node->has_mesh_gpu_instancing != 0, "copies made by an extension");
            if (node->mesh != nullptr) {
                for (const cgltf_primitive& piece : std::span(node->mesh->primitives, node->mesh->primitives_count)) {
                    add(piece, here, node->mesh->name);
                }
            }
            for (cgltf_node* const child : std::span(node->children, node->children_count)) {
                open.emplace_back(child, here);
            }
        }
    }

    void add(const cgltf_primitive& piece, const Matrix& where, const char* name) {
        if (piece.has_draco_mesh_compression) {
            refuse("it is packed with Draco, which we do not read: export it without compression");
        }
        if (piece.type != cgltf_primitive_type_triangles && piece.type != cgltf_primitive_type_triangle_strip && piece.type != cgltf_primitive_type_triangle_fan) {
            tell(true, "points and lines");
            return;
        }
        tell(piece.targets_count > 0, "its shape keys");
        const cgltf_accessor* const places = find(piece, cgltf_attribute_type_position);
        if (places == nullptr || places->count == 0) {
            return;  // glTF says: skip it
        }
        const double size = where.size();
        if (!std::isfinite(size) || size == 0) {
            tell(true, "the mesh " + named(name) + ", which is squeezed flat");
            return;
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
        }
        tell(find(piece, cgltf_attribute_type_color) != nullptr, "colours painted on corners");
        tell(tangents.empty() && piece.material != nullptr && piece.material->normal_texture.texture != nullptr, "the direction of its bumps: tick 'Tangents' when exporting");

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
            flatten(corners, triangles);
        }
        const std::size_t material = piece.material != nullptr ? static_cast<std::size_t>(piece.material - data_.materials) : data_.materials_count;
        Shape& shape = out_.model.parts[material].shape;
        const auto first = static_cast<std::uint32_t>(shape.corners.size());
        shape.corners.insert(shape.corners.end(), corners.begin(), corners.end());
        for (const std::uint32_t corner : triangles) {
            shape.triangles.push_back(first + corner);
        }
    }

    // Without normals every triangle is flat, says glTF. So none may share a corner with another.
    void flatten(std::vector<ShapeCorner>& corners, std::vector<std::uint32_t>& triangles) {
        if ((corners_ += triangles.size()) > kMostCorners) {
            refuse("it has too many corners");
        }
        std::vector<ShapeCorner> own;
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
        }
        corners = std::move(own);
        triangles.resize(corners.size());
        for (std::size_t i = 0; i < triangles.size(); ++i) {
            triangles[i] = static_cast<std::uint32_t>(i);
        }
    }

    const cgltf_data& data_;
    std::filesystem::path folder_;
    Read out_;
    std::unordered_map<const cgltf_image*, std::uint32_t> pictures_;  // only looked up in, never walked through
    std::int64_t points_ = 0;
    std::size_t corners_ = 0;
};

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
    for (const char* const needed : std::span(data->extensions_required, data->extensions_required_count)) {
        if (std::string_view(needed) != "KHR_materials_emissive_strength") {
            refuse("it needs the extension " + std::string(needed) + ", which we do not know");
        }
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
