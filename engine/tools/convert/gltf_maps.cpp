#include "engine/tools/convert/gltf_maps.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "engine/tools/convert/gltf_materials.hpp"
#include "engine/tools/convert/gltf_numbers.hpp"

namespace convert {

using namespace engine;

namespace {

using Use = PictureUse<ShapePicture>;
using Kind = NumberImage::Kind;

int set_of(const cgltf_texture_view& view) { return view.has_transform && view.transform.has_texcoord ? view.transform.texcoord : view.texcoord; }

// All that we read, those first that are drawn.
std::vector<const cgltf_texture_view*> views_of(const cgltf_material& from) {
    std::vector<const cgltf_texture_view*> out;
    const auto add = [&](bool is_there, std::initializer_list<const cgltf_texture_view*> views) {
        for (const cgltf_texture_view* const view : views) {
            if (is_there && view->texture != nullptr) {
                out.push_back(view);
            }
        }
    };
    add(from.has_pbr_metallic_roughness != 0, {&from.pbr_metallic_roughness.base_color_texture});
    add(true, {&from.normal_texture});
    add(from.has_pbr_metallic_roughness != 0, {&from.pbr_metallic_roughness.metallic_roughness_texture});
    add(true, {&from.occlusion_texture, &from.emissive_texture});
    add(from.has_clearcoat != 0, {&from.clearcoat.clearcoat_texture, &from.clearcoat.clearcoat_roughness_texture, &from.clearcoat.clearcoat_normal_texture});
    add(from.has_transmission != 0, {&from.transmission.transmission_texture});
    add(from.has_specular != 0, {&from.specular.specular_texture, &from.specular.specular_color_texture});
    return out;
}

const cgltf_accessor* places_of(const cgltf_primitive& piece, int set) {
    for (const cgltf_attribute& attribute : std::span(piece.attributes, piece.attributes_count)) {
        if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == set) {
            return attribute.data;
        }
    }
    return nullptr;
}

// A few lines of text can name one long list a million times. What is not compared counts as different.
constexpr std::size_t kMostCompared = 50'000'000;
bool say_the_same(const cgltf_accessor* a, const cgltf_accessor* b, std::size_t& compared) {
    if (a == b) {
        return true;
    }
    if (a == nullptr || b == nullptr || a->count != b->count || a->type != cgltf_type_vec2 || b->type != cgltf_type_vec2 || a->buffer_view == nullptr || b->buffer_view == nullptr || (compared += a->count) > kMostCompared) {
        return false;
    }
    for (std::size_t i = 0; i < a->count; ++i) {
        std::array<float, 2> one{}, other{};
        if (!cgltf_accessor_read_float(a, i, one.data(), 2) || !cgltf_accessor_read_float(b, i, other.data(), 2) || one != other) {
            return false;
        }
    }
    return true;
}

// Three rows of a matrix whose last is 0 0 1.
using Exact = std::array<double, 6>;
Exact exact_of(const cgltf_texture_view& view) {
    if (!view.has_transform) {
        return {1, 0, 0, 0, 1, 0};
    }
    // The extension KHR_texture_transform. The matrix that its text prints turns the other way round than its own example; three.js and Blender follow the example.
    const cgltf_texture_transform& t = view.transform;
    const float c = std::cos(t.rotation), s = std::sin(t.rotation);
    return {c * double{t.scale[0]}, s * double{t.scale[1]}, t.offset[0], -s * double{t.scale[0]}, c * double{t.scale[1]}, t.offset[1]};
}
// `to` of a place on which `from` has been done already.
HowMoved after(const Exact& from, const Exact& to) {
    const double by = 1 / (from[0] * from[4] - from[1] * from[3]);
    const Exact back{from[4] * by, -from[1] * by, (from[1] * from[5] - from[4] * from[2]) * by, -from[3] * by, from[0] * by, (from[3] * from[2] - from[0] * from[5]) * by};
    HowMoved out{};
    for (std::size_t row = 0; row < 6; row += 3) {
        for (std::size_t i = 0; i < 3; ++i) {
            out[row + i] = static_cast<float>(to[row] * back[i] + to[row + 1] * back[3 + i] + (i == 2 ? to[row + 2] : 0));
        }
    }
    return out;
}
PictureEdge edge_of(cgltf_wrap_mode mode) { return mode == cgltf_wrap_mode_clamp_to_edge ? PictureEdge::ends : mode == cgltf_wrap_mode_mirrored_repeat ? PictureEdge::mirrored : PictureEdge::repeats; }
float part(float value) { return std::clamp(value, 0.0F, 1.0F); }  // NaN stays one, and must_fit() refuses it

constexpr float kAllMirrors = 1e6F;  // what 0 means in KHR_materials_ior: it mirrors like metal whichever way one looks

class Maps {
public:
    Maps(const cgltf_material& from, Pictures& pictures, const PlaceSets& sets, std::vector<std::string>& left_out) : from_(from), pictures_(pictures), sets_(sets), left_out_(left_out), leading_(leading(from)) {}

    SurfaceMaps<ShapePicture> maps() {
        SurfaceMaps<ShapePicture> out;
        if (from_.has_pbr_metallic_roughness) {
            const cgltf_pbr_metallic_roughness& look = from_.pbr_metallic_roughness;
            out.colour = colours(look.base_color_texture, "a picture of the colour of a surface");
            out.rough_metal = numbers(look.metallic_roughness_texture, Kind::shares, "a picture of how rough and how metal a surface is");
            out.rough = look.roughness_factor, out.metal = look.metallic_factor;
            out.opacity = part(look.base_color_factor[3]);
        }
        out.normals = numbers(from_.normal_texture, Kind::normals, "a picture of the bumps of a surface");
        out.normal_scale = out.normals.picture.number != kNoPicture ? from_.normal_texture.scale : 1;
        out.shade = numbers(from_.occlusion_texture, Kind::shares, "a picture of the shade on a surface");
        out.shade_strength = out.shade.picture.number != kNoPicture ? part(from_.occlusion_texture.scale) : 1;  // cgltf has glTF's `strength` there
        glow(out);
        out.alpha = from_.alpha_mode == cgltf_alpha_mode_mask ? SurfaceAlpha::cut : from_.alpha_mode == cgltf_alpha_mode_blend ? SurfaceAlpha::mixed : SurfaceAlpha::solid;
        out.cut_at = from_.alpha_mode == cgltf_alpha_mode_mask ? part(from_.alpha_cutoff) : 0.5F;  // above 1 nothing is left, and then no triangle has it
        out.both_sides = from_.double_sided != 0;
        out.ior = !from_.has_ior ? 1.5F : from_.ior.ior == 0 ? kAllMirrors : std::max(from_.ior.ior, 1.0F);
        if (from_.has_specular) {
            out.specular = part(from_.specular.specular_factor);
            std::ranges::copy(from_.specular.specular_color_factor, out.specular_colour.begin());
        }
        return out;
    }

    ShapeOriginal original() {
        ShapeOriginal out;
        if (from_.has_pbr_metallic_roughness) {
            std::copy_n(from_.pbr_metallic_roughness.base_color_factor, 3, out.colour.begin());
        }
        constexpr const char *kLayers = "pictures that say where a surface is clear or varnished: it is so all over", *kMirrors = "pictures that say where, and in which colour, a surface mirrors: it does so all over alike";
        if (from_.has_transmission) {
            out.through = part(from_.transmission.transmission_factor);
            out.through_where = numbers(from_.transmission.transmission_texture, Kind::shares, kLayers, true);
        }
        if (from_.has_clearcoat) {
            out.varnish = numbers(from_.clearcoat.clearcoat_texture, Kind::shares, kLayers, true);
            out.varnish_rough = numbers(from_.clearcoat.clearcoat_roughness_texture, Kind::shares, kLayers, true);
            out.varnish_normals = numbers(from_.clearcoat.clearcoat_normal_texture, Kind::normals, kLayers, true);
            out.varnish_normal_scale = out.varnish_normals.picture.number != kNoPicture ? from_.clearcoat.clearcoat_normal_texture.scale : 1;
        }
        if (from_.has_specular) {
            out.specular = numbers(from_.specular.specular_texture, Kind::shares, kMirrors, true);
            out.specular_colour = colours(from_.specular.specular_color_texture, kMirrors, true);
        }
        return out;
    }

private:
    // `what`: in words for the user, if it is left out. `undrawn`: it is kept, and told all the same.
    Use colours(const cgltf_texture_view& view, const char* what, bool undrawn = false) {
        return use(view, what, undrawn, [&](const cgltf_image& image, std::string& why) { return pictures_.colours(image, why); });
    }
    Use numbers(const cgltf_texture_view& view, Kind kind, const char* what, bool undrawn = false) {
        return use(view, what, undrawn, [&](const cgltf_image& image, std::string& why) { return pictures_.numbers(image, kind, why); });
    }
    Use use(const cgltf_texture_view& view, const char* what, bool undrawn, const auto& read) {
        if (view.texture == nullptr) {
            return {};
        }
        tell(left_out_, undrawn, what);
        if (view.texture->image == nullptr) {
            tell(left_out_, true, "pictures that are neither PNG nor JPEG");
            return {};
        }
        const int set = sets_.of(from_, set_of(view));
        if (set != 0 && set != sets_.second(&from_)) {
            tell(left_out_, true, "pictures that lie on a third set of places (UV map)");
            return {};
        }
        Use out{.set = static_cast<std::uint8_t>(set == 0 ? 0 : 1)};
        const Exact how = exact_of(view);
        const Exact done = set == 0 && leading_ != nullptr ? exact_of(*leading_) : Exact{1, 0, 0, 0, 1, 0};  // that is in the corners already
        if (how != done) {
            out.moved = after(done, how);
        }
        if (!std::ranges::all_of(out.moved, [](float one) { return std::isfinite(one); })) {
            tell(left_out_, true, "pictures that are squeezed to nothing, or lie nowhere");
            return {};
        }
        if (const cgltf_sampler* const edges = view.texture->sampler; edges != nullptr) {
            out.across = edge_of(edges->wrap_s), out.down = edge_of(edges->wrap_t);
        }
        std::string why;
        const std::optional<std::uint32_t> picture = read(*view.texture->image, why);
        if (!picture) {
            tell(left_out_, !undrawn && !why.empty(), std::string(what) + ": " + why);
            return {};
        }
        out.picture.number = *picture;
        return out;
    }

    void glow(SurfaceMaps<ShapePicture>& out) {
        const float strength = from_.has_emissive_strength ? from_.emissive_strength.emissive_strength : 1;
        for (std::size_t i = 0; i < 3; ++i) {
            out.glows[i] = from_.emissive_factor[i] * strength;
        }
        const cgltf_texture* const texture = from_.emissive_texture.texture;
        if (texture == nullptr || out.glows == std::array<float, 3>{}) {
            return;
        }
        const Pictures::Glow* const glow = texture->image != nullptr ? &pictures_.glow(*texture->image) : nullptr;
        if (glow != nullptr && glow->picture) {
            out.glow = use(from_.emissive_texture, "", false, [&](const cgltf_image&, std::string&) { return glow->picture; });
        }
        if (out.glow.picture.number == kNoPicture) {  // then all of it glows as its picture does on average, or not at all if nobody knows
            for (std::size_t i = 0; i < 3; ++i) {
                out.glows[i] *= glow != nullptr ? glow->mean[i] : 0;
            }
        }
    }

    const cgltf_material& from_;
    Pictures& pictures_;
    const PlaceSets& sets_;
    std::vector<std::string>& left_out_;
    const cgltf_texture_view* leading_;
};

}  // namespace

PlaceSets::PlaceSets(const cgltf_data& data) {
    for (const cgltf_material& material : std::span(data.materials, data.materials_count)) {
        for (const cgltf_texture_view* const view : views_of(material)) {
            if (const int set = set_of(*view); set != 0) {
                auto& same = sets_[&material].same;
                if (std::ranges::find(same, set, &std::pair<int, int>::first) == same.end()) {
                    same.emplace_back(set, set);
                }
            }
        }
    }
    if (sets_.empty()) {
        return;
    }
    std::unordered_map<const cgltf_material*, std::vector<const cgltf_primitive*>> pieces;
    for (const cgltf_mesh& mesh : std::span(data.meshes, data.meshes_count)) {
        for (const cgltf_primitive& piece : std::span(mesh.primitives, mesh.primitives_count)) {
            if (piece.material != nullptr && sets_.contains(piece.material)) {
                pieces[piece.material].push_back(&piece);
            }
        }
    }
    std::size_t compared = 0;
    for (const cgltf_material& material : std::span(data.materials, data.materials_count)) {  // in this order, so that the same file gives the same model
        const auto found = sets_.find(&material);
        if (found == sets_.end()) {
            continue;
        }
        Sets& sets = found->second;
        const auto alike = [&](int a, int b) { return std::ranges::all_of(pieces[&material], [&](const cgltf_primitive* piece) { return say_the_same(places_of(*piece, a), places_of(*piece, b), compared); }); };
        for (std::size_t i = 0; i < sets.same.size(); ++i) {
            auto& [set, first] = sets.same[i];
            if (alike(0, set)) {
                first = 0;
                continue;
            }
            for (std::size_t k = 0; k < i && first == set; ++k) {
                first = sets.same[k].second == sets.same[k].first && alike(sets.same[k].first, set) ? sets.same[k].first : set;
            }
            sets.second = sets.second == 0 ? first : sets.second;
        }
    }
}
int PlaceSets::of(const cgltf_material& material, int set) const {
    const auto found = sets_.find(&material);
    if (set == 0 || found == sets_.end()) {
        return set;
    }
    const auto at = std::ranges::find(found->second.same, set, &std::pair<int, int>::first);
    return at != found->second.same.end() ? at->second : set;
}
bool PlaceSets::needs_second(const cgltf_material* material) const {
    const auto found = sets_.find(material);
    return found != sets_.end() && found->second.second != 0;
}
int PlaceSets::second(const cgltf_material* material) const { return needs_second(material) ? sets_.find(material)->second.second : 1; }

const cgltf_texture_view* leading(const cgltf_material& from) {
    const cgltf_pbr_metallic_roughness& look = from.pbr_metallic_roughness;
    const std::array<const cgltf_texture_view*, 3> all{&look.base_color_texture, &from.normal_texture, &look.metallic_roughness_texture};
    const auto found = std::ranges::find_if(all, [](const cgltf_texture_view* view) { return view->texture != nullptr; });
    return found == all.end() ? nullptr : *found;
}

std::array<float, 2> moved(const HowMoved& how, const std::array<float, 2>& at) { return {how[0] * at[0] + how[1] * at[1] + how[2], how[3] * at[0] + how[4] * at[1] + how[5]}; }

void add_maps(const cgltf_material& from, ShapeMaterial& to, Pictures& pictures, const PlaceSets& sets, std::vector<std::string>& left_out) {
    Maps maps(from, pictures, sets, left_out);
    to.maps = maps.maps();
    to.original = maps.original();
}

}  // namespace convert
