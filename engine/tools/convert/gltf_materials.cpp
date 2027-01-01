#include "engine/tools/convert/gltf_materials.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/tools/convert/bumps.hpp"
#include "engine/tools/convert/holes.hpp"
#include "engine/tools/convert/picture.hpp"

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

std::array<const cgltf_texture_view*, 3> pictures_on(const cgltf_material& from) {  // the first that is there says how all of them lie
    const cgltf_pbr_metallic_roughness& look = from.pbr_metallic_roughness;
    return {&look.base_color_texture, &from.normal_texture, &look.metallic_roughness_texture};
}
const cgltf_texture_view* leading(const cgltf_material& from) {
    const auto all = pictures_on(from);
    const auto found = std::ranges::find_if(all, [](const cgltf_texture_view* view) { return view->texture != nullptr; });
    return found == all.end() ? nullptr : *found;
}
std::array<float, 5> place_of(const cgltf_texture_view& view) {
    const cgltf_texture_transform& t = view.transform;
    return view.has_transform ? std::array{t.offset[0], t.offset[1], t.rotation, t.scale[0], t.scale[1]} : std::array{0.0F, 0.0F, 0.0F, 1.0F, 1.0F};
}
bool same_place(const cgltf_texture_view& a, const cgltf_texture_view& b) { return place_of(a) == place_of(b); }

// What has the alpha mode MASK is there where the colour's alpha times the picture's reaches this. Of anything else all is there.
float cutoff_of(const cgltf_material& from) { return from.alpha_mode == cgltf_alpha_mode_mask ? from.alpha_cutoff : 0; }
float alpha_of(const cgltf_material& from) { return from.has_pbr_metallic_roughness ? from.pbr_metallic_roughness.base_color_factor[3] : 1; }

struct Glow {
    std::array<float, 3> mean{};  // as light: red, green and blue
    std::array<bool, 3> mixed{};  // some of it glows more than the rest
};
Glow glow_of(const Image& picture) {
    constexpr int kAlike = 8;  // of 255. A JPEG of one colour is never quite even
    Glow out{.mean = mean_light(picture)};
    for (std::size_t i = 0; i < 3; ++i) {
        std::uint8_t least = 255, most = 0;
        for (std::size_t at = i; at < picture.rgba.size(); at += 4) {
            least = std::min(least, picture.rgba[at]), most = std::max(most, picture.rgba[at]);
        }
        out.mixed[i] = most - least > kAlike;
    }
    return out;
}

constexpr std::int64_t kMostPoints = std::int64_t{1} << 28;  // of all pictures together: a gigabyte

class Materials {
public:
    Materials(Read& out, const std::filesystem::path& folder) : out_(out), folder_(folder) {}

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
        for (const cgltf_texture_view* const other : pictures_on(from)) {
            tell(other->texture != nullptr && !same_place(*other, *leading(from)), "that the pictures of a surface lie on it in different ways: all lie as its colour does");
        }
        tell(from.occlusion_texture.texture != nullptr, "its pictures of shade");
        add_layers(from, to);
        tell(from.double_sided != 0 && to.holes == 0, "the back of its surfaces, which matters only for thin sheets such as leaves (if it has none, tick 'Backface Culling' in Blender's material, and this line goes)");
        out_.model.materials.push_back(std::move(to));
    }

private:
    static constexpr float kBarely = 1.0F / 255;
    // What light passes through, and clear varnish.
    void add_layers(const cgltf_material& from, ShapeMaterial& to) {
        const auto part = [](float value) { return std::clamp(value, 0.0F, 1.0F); };  // NaN stays one, and must_fit() refuses it
        tell((from.has_transmission && from.transmission.transmission_texture.texture != nullptr) ||
                 (from.has_clearcoat && (from.clearcoat.clearcoat_texture.texture != nullptr || from.clearcoat.clearcoat_roughness_texture.texture != nullptr || from.clearcoat.clearcoat_normal_texture.texture != nullptr)),
             "pictures that say where a surface is clear or varnished: it is so all over");
        const float mean = (to.colour[0] + to.colour[1] + to.colour[2]) / 3;
        if (from.has_transmission) {
            const float through = part(from.transmission.transmission_factor);
            to.clear = part(through * mean);  // it takes away as much as its colour says, but for each colour the same
            for (float& one : to.colour) {  // the painter throws colour * (1 - clear) back, and only what did not go through may come back: see glTF's rule
                one = to.clear < 1 ? one * (1 - through) / (1 - to.clear) : 0;
            }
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

    // A material of ours glows alike all over. So much as its picture does on average, or one small screen would make the whole thing a lamp.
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
        const auto [at, is_new] = glows_.try_emplace(image);
        if (is_new) {
            try {
                at->second = glow_of(read_picture(file_of(*image)));  // not by picture_in(): it is dropped again at once, so it takes no room from those that stay
            } catch (const std::runtime_error& error) {  // and nothing but the glow is lost without it
                tell(true, "the picture of a surface's light of its own, so that it does not glow: " + std::string(error.what()));
            }
        }
        for (std::size_t i = 0; i < 3; ++i) {
            tell(at->second.mixed[i] && to.glows[i] > 0, "which spots of a surface have light of its own: all of it glows as much as it does on average");
            to.glows[i] *= at->second.mean[i];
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
            const std::optional<Image> of_bumps = bumps != nullptr ? std::optional(picture_in(*bumps)) : std::nullopt, of_rough = rough != nullptr ? std::optional(picture_in(*rough)) : std::nullopt;
            at->second = {static_cast<std::uint32_t>(out_.model.reliefs.size()), of_rough ? metal_of(*of_rough) : Metal{}};
            out_.model.reliefs.push_back(relief_of(of_bumps ? &*of_bumps : nullptr, strength, of_rough ? &*of_rough : nullptr));
        }
        to.relief = at->second.first;
        tell(at->second.second.mixed && to.metal > 0, "which spots of a surface are metal: all of it is as much metal as it is on average");
        to.metal *= at->second.second.mean;
    }

    // Nothing if there is none that we can take.
    const cgltf_image* image_of(const cgltf_texture_view& from) {
        if (from.texture == nullptr) {
            return nullptr;
        }
        const cgltf_image* const image = from.texture->image;
        if (image == nullptr) {
            tell(true, "pictures that are neither PNG nor JPEG");
            return nullptr;
        }
        if (from.texcoord != 0 || (from.has_transform && from.transform.has_texcoord && from.transform.texcoord != 0)) {
            tell(true, "pictures that lie on a second set of places (UV map)");
            return nullptr;
        }
        const cgltf_sampler* const how = from.texture->sampler;
        tell(how != nullptr && (how->wrap_s != cgltf_wrap_mode_repeat || how->wrap_t != cgltf_wrap_mode_repeat), "that a picture ends, or is mirrored, at its edge: it repeats");
        return image;
    }
    Image picture_in(const cgltf_image& image) {
        const Bytes file = file_of(image);
        const Size size = size_of_picture(file);
        if ((points_ += std::int64_t{size.width} * size.height) > kMostPoints) {
            refuse("its pictures are too large");
        }
        return read_picture(file);
    }
    std::uint32_t picture_of(const cgltf_texture_view& from) {
        const cgltf_image* const image = image_of(from);
        if (image == nullptr) {
            return kNoPicture;
        }
        const auto [at, is_new] = pictures_.try_emplace(image, static_cast<std::uint32_t>(out_.model.pictures.size()));
        if (is_new) {
            out_.model.pictures.push_back(picture_in(*image));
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
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): it reads as many letters as make `bytes`, and those are there
        if (bytes == 0 || cgltf_load_buffer_base64(&options, bytes, letters.data(), &raw) != cgltf_result_success) {
            refuse("a picture in its text is damaged");
        }
        const std::unique_ptr<void, decltype(&std::free)> hold(raw, &std::free);
        const auto* const start = static_cast<const std::uint8_t*>(raw);
        return {start, start + bytes};
    }

    Read& out_;
    const std::filesystem::path& folder_;
    std::unordered_map<const cgltf_image*, std::uint32_t> pictures_;  // only looked up in, never walked through
    std::map<std::tuple<const cgltf_image*, const cgltf_image*, float>, std::pair<std::uint32_t, Metal>> reliefs_;  // by bumps, roughness and strength
    std::unordered_map<const cgltf_image*, Glow> glows_;  // only looked up in, too
    std::int64_t points_ = 0;
};

}  // namespace

void add_materials(Read& out, std::span<const cgltf_material> materials, const std::filesystem::path& folder) {
    Materials reader(out, folder);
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
