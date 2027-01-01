// The pictures of a glTF model: each is read once for each way in which it is used, as colours or as numbers. Used by gltf_materials.cpp and gltf_maps.cpp alone.
#pragma once

#include <cgltf.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

#include "engine/tools/convert/gltf.hpp"

namespace convert {

class Pictures {
public:
    Pictures(Read& out, const std::filesystem::path& folder) : model_(out.model), folder_(folder) {}

    // Its place in ShapeModel::pictures, or in ShapeModel::numbers. Throws if it cannot be read, or if all of these together are too large.
    std::uint32_t colours(const cgltf_image& image);
    std::uint32_t numbers(const cgltf_image& image, engine::NumberImage::Kind kind);
    // The same for a picture that a model can do without: then there is none, and `why` says why. They have as much room again.
    std::optional<std::uint32_t> colours(const cgltf_image& image, std::string& why);
    std::optional<std::uint32_t> numbers(const cgltf_image& image, engine::NumberImage::Kind kind, std::string& why);

    // Of a surface's light of its own, as light: red, green and blue.
    struct Glow {
        std::array<float, 3> mean{};
        bool is_known = true;                  // false: it could not be read
        std::optional<std::uint32_t> picture;  // none if it is the same all over, for then the mean says it all
        std::string why;                       // not empty: why it is not known, or known and not kept
    };
    const Glow& glow(const cgltf_image& image);

private:
    struct Room {
        std::int64_t taken = 0;
        bool take(engine::ByteView file);  // false if there is not enough
    };
    engine::Bytes file_of(const cgltf_image& image) const;
    engine::Image must_read(const cgltf_image& image);
    std::optional<engine::Image> read(const cgltf_image& image, std::string& why);
    std::uint32_t keep(const cgltf_image& image, engine::Image picture);
    std::uint32_t keep(const cgltf_image& image, engine::NumberImage::Kind kind, engine::Image picture);

    engine::ShapeModel& model_;
    const std::filesystem::path& folder_;
    Room needed_, others_;
    std::unordered_map<const cgltf_image*, std::uint32_t> colours_;  // only looked up in, never walked through
    std::map<std::pair<const cgltf_image*, engine::NumberImage::Kind>, std::uint32_t> numbers_;  // the same
    std::unordered_map<const cgltf_image*, Glow> glows_;  // and this
    std::unordered_map<const cgltf_image*, std::string> lost_;  // what could not be read, and why, so that nobody tries again
};

}  // namespace convert
