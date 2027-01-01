#include "engine/tools/convert/gltf_materials.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

#include "engine/tools/convert/bumps.hpp"
#include "engine/tools/convert/gltf_pictures.hpp"
#include "engine/tools/convert/holes.hpp"

namespace convert {

using namespace engine;

void refuse(const std::string& why) { throw std::runtime_error(why); }

void tell(std::vector<std::string>& left_out, bool there, std::string what) {
    if (there && std::ranges::find(left_out, what) == left_out.end()) {
        left_out.push_back(std::move(what));
    }
}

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

namespace {

std::array<float, 5> place_of(const cgltf_texture_view& view) {
    const cgltf_texture_transform& t = view.transform;
    return view.has_transform ? std::array{t.offset[0], t.offset[1], t.rotation, t.scale[0], t.scale[1]} : std::array{0.0F, 0.0F, 0.0F, 1.0F, 1.0F};
}
// What has the alpha mode MASK is there where the colour's alpha times the picture's reaches this. Of anything else all is there.
float cutoff_of(const cgltf_material& from) { return from.alpha_mode == cgltf_alpha_mode_mask ? from.alpha_cutoff : 0; }
float alpha_of(const cgltf_material& from) { return from.has_pbr_metallic_roughness ? from.pbr_metallic_roughness.base_color_factor[3] : 1; }

class Materials {
public:
    Materials(Read& out, const std::filesystem::path& folder, const PlaceSets& sets) : out_(out), sets_(sets), pictures_(out, folder) {}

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
        if (from.emissive_texture.texture != nullptr) {
            glow_like(from.emissive_texture, to);
        }
        if (from.has_pbr_metallic_roughness && look.base_color_texture.texture != nullptr) {
            to.picture = picture_of(look.base_color_texture);
        }
        add_relief(from, to);
        add_layers(from, to);
        add_maps(from, to, pictures_, sets_, out_.left_out);
        out_.model.materials.push_back(std::move(to));
    }

private:
    static constexpr float kBarely = 1.0F / 255;
    // What light passes through, and clear varnish.
    void add_layers(const cgltf_material& from, ShapeMaterial& to) {
        const auto part = [](float value) { return std::clamp(value, 0.0F, 1.0F); };  // NaN stays one, and must_fit() refuses it
        if (from.has_transmission) {
            Surface surface = surface_of(to);
            let_through(surface, part(from.transmission.transmission_factor));
            to.colour = {surface.red, surface.green, surface.blue}, to.clear = surface.clear;
        }
        if (from.alpha_mode == cgltf_alpha_mode_blend && from.has_pbr_metallic_roughness) {
            to.clear = std::max(to.clear, part(1 - from.pbr_metallic_roughness.base_color_factor[3]));
        }
        if (from.alpha_mode == cgltf_alpha_mode_blend && to.clear == 0 && to.picture != kNoPicture) {
            // Its picture says how clear each spot is. The painter asks the picture itself, once it knows that this is something clear at all.
            const std::vector<std::uint8_t>& points = out_.model.pictures[to.picture].rgba;
            for (std::size_t i = 3; i < points.size() && to.clear == 0; i += 4) {
                to.clear = points[i] < 255 ? kBarely : 0;
            }
        }
        to.varnish = from.has_clearcoat ? part(from.clearcoat.clearcoat_factor) : 0;
        to.varnish_rough = to.varnish > 0 ? part(from.clearcoat.clearcoat_roughness_factor) : ShapeMaterial{}.varnish_rough;
        if (from.alpha_mode == cgltf_alpha_mode_mask && to.picture != kNoPicture) {
            constexpr float kWhole = 254.5F / 255;  // above every point but the whole ones. At 1 itself the painter would keep only half of each of those
            const float cutoff = cutoff_of(from);
            to.holes = std::min(part(cutoff > 0 ? cutoff / alpha_of(from) : cutoff), kWhole);  // it asks the picture alone
            colour_holes(out_.model.pictures[to.picture]);
        }
    }
    void tell(bool there, std::string what) { convert::tell(out_.left_out, there, std::move(what)); }

    // For whoever has one number for all of a surface: so much as its picture does on average, or one small screen would make the whole thing a lamp.
    void glow_like(const cgltf_texture_view& from, ShapeMaterial& to) {
        if (to.glows == std::array<float, 3>{}) {
            return;
        }
        const cgltf_image* const image = from.texture->image;  // not by image_of(): where and how it lies does not matter to the mean
        if (image == nullptr) {
            tell(true, "pictures that are neither PNG nor JPEG");
            to.glows = {};  // nobody knows where it glows, and dark is the smaller mistake
            return;
        }
        const Pictures::Glow& glow = pictures_.glow(*image);
        tell(!glow.is_known, "the picture of a surface's light of its own, so that it does not glow: " + glow.why);  // and nothing but the glow is lost without it
        tell(glow.is_known && !glow.why.empty(), "which spots of a surface have light of its own, so that all of it glows as much as it does on average: " + glow.why);
        for (std::size_t i = 0; i < 3; ++i) {
            to.glows[i] *= glow.mean[i];
        }
    }

    void add_relief(const cgltf_material& from, ShapeMaterial& to) {
        const cgltf_image* const bumps = image_of(from.normal_texture);
        const cgltf_image* const rough = from.has_pbr_metallic_roughness ? image_of(from.pbr_metallic_roughness.metallic_roughness_texture) : nullptr;
        if (bumps == nullptr && rough == nullptr) {
            return;
        }
        const float strength = bumps != nullptr ? from.normal_texture.scale : 1;
        if (!std::isfinite(strength)) {
            refuse("the strength of its bumps is no number");
        }
        const auto [at, is_new] = reliefs_.try_emplace({bumps, rough, strength});
        if (is_new) {
            const std::optional<Image> of_bumps = numbers_of(bumps, NumberImage::Kind::normals), of_rough = numbers_of(rough, NumberImage::Kind::shares);
            at->second = {static_cast<std::uint32_t>(out_.model.reliefs.size()), of_rough ? metal_of(*of_rough).mean : 1};
            out_.model.reliefs.push_back(relief_of(of_bumps ? &*of_bumps : nullptr, strength, of_rough ? &*of_rough : nullptr));
        }
        to.relief = at->second.first;
        to.metal *= at->second.second;
    }

    // For whoever has one way for all pictures to lie. Nothing if there is none that lies so.
    static const cgltf_image* image_of(const cgltf_texture_view& from) {
        const bool is_first = from.texcoord == 0 && !(from.has_transform && from.transform.has_texcoord && from.transform.texcoord != 0);
        return from.texture != nullptr && is_first ? from.texture->image : nullptr;
    }
    std::uint32_t picture_of(const cgltf_texture_view& from) {
        const cgltf_image* const image = image_of(from);
        return image != nullptr ? pictures_.colours(*image) : kNoPicture;
    }
    std::optional<Image> numbers_of(const cgltf_image* image, NumberImage::Kind kind) {
        if (image == nullptr) {
            return std::nullopt;
        }
        const NumberImage& from = out_.model.numbers[pictures_.numbers(*image, kind)];
        return Image{from.width, from.height, from.rgba};
    }

    Read& out_;
    const PlaceSets& sets_;
    Pictures pictures_;
    std::map<std::tuple<const cgltf_image*, const cgltf_image*, float>, std::pair<std::uint32_t, float>> reliefs_;  // by bumps, roughness and strength; the last is how much of it is metal
};

}  // namespace

void add_materials(Read& out, std::span<const cgltf_material> materials, const std::filesystem::path& folder, const PlaceSets& sets) {
    Materials reader(out, folder, sets);
    for (const cgltf_material& material : materials) {
        reader.add(material);
    }
}

bool is_nothing(const cgltf_material& material) { return alpha_of(material) < cutoff_of(material); }

// The extension KHR_texture_transform. The matrix that its text prints turns the other way round than its own example; three.js and Blender follow the example.
bool lay_as_told(const cgltf_material* material, std::vector<std::array<float, 2>>& textures) {
    const cgltf_texture_view* const view = material != nullptr ? leading(*material) : nullptr;
    if (view == nullptr || !view->has_transform) {
        return false;
    }
    const auto [right, down, turned, wide, high] = place_of(*view);
    const float c = std::cos(turned), s = std::sin(turned);
    for (std::array<float, 2>& at : textures) {
        const float u = at[0] * wide, v = at[1] * high;
        at = {right + c * u + s * v, down - s * u + c * v};
    }
    return true;
}

}  // namespace convert
