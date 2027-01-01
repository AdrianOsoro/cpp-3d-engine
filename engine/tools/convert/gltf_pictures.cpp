#include "engine/tools/convert/gltf_pictures.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string_view>

#include "engine/base/files.hpp"
#include "engine/tools/convert/gltf_materials.hpp"
#include "engine/tools/convert/picture.hpp"

namespace convert {

using namespace engine;

namespace {

constexpr std::int64_t kMostPoints = std::int64_t{1} << 28;  // of all pictures together: a gigabyte
constexpr const char* kTooLarge = "its pictures are too large";

bool is_even(const Image& picture) {  // one colour all over
    for (std::size_t i = 4; i < picture.rgba.size(); ++i) {
        if (i % 4 != 3 && picture.rgba[i] != picture.rgba[i % 4]) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool Pictures::Room::take(ByteView file) {
    const Size size = size_of_picture(file);
    taken += std::int64_t{size.width} * size.height;
    return taken <= kMostPoints;
}

Image Pictures::must_read(const cgltf_image& image) {
    const Bytes file = file_of(image);
    if (!needed_.take(file)) {
        refuse(kTooLarge);
    }
    return read_picture(file);
}
std::optional<Image> Pictures::read(const cgltf_image& image, std::string& why) {
    if (const auto lost = lost_.find(&image); lost != lost_.end()) {
        why = lost->second;
        return std::nullopt;
    }
    try {
        const Bytes file = file_of(image);
        Room with = others_;
        if (!with.take(file)) {
            refuse(kTooLarge);
        }
        Image out = read_picture(file);
        others_ = with;
        return out;
    } catch (const std::runtime_error& error) {
        why = lost_[&image] = error.what();
        return std::nullopt;
    }
}

std::uint32_t Pictures::keep(const cgltf_image& image, Image picture) {
    const auto at = static_cast<std::uint32_t>(model_.pictures.size());
    model_.pictures.push_back(std::move(picture));
    colours_.emplace(&image, at);
    return at;
}
std::uint32_t Pictures::keep(const cgltf_image& image, NumberImage::Kind kind, Image picture) {
    const auto at = static_cast<std::uint32_t>(model_.numbers.size());
    model_.numbers.push_back({.width = picture.width, .height = picture.height, .rgba = std::move(picture.rgba), .kind = kind});
    numbers_.emplace(std::pair(&image, kind), at);
    return at;
}

std::uint32_t Pictures::colours(const cgltf_image& image) {
    const auto found = colours_.find(&image);
    return found != colours_.end() ? found->second : keep(image, must_read(image));
}
std::uint32_t Pictures::numbers(const cgltf_image& image, NumberImage::Kind kind) {
    const auto found = numbers_.find({&image, kind});
    return found != numbers_.end() ? found->second : keep(image, kind, must_read(image));
}
std::optional<std::uint32_t> Pictures::colours(const cgltf_image& image, std::string& why) {
    if (const auto found = colours_.find(&image); found != colours_.end()) {
        return found->second;
    }
    std::optional<Image> picture = read(image, why);
    return picture ? std::optional(keep(image, std::move(*picture))) : std::nullopt;
}
std::optional<std::uint32_t> Pictures::numbers(const cgltf_image& image, NumberImage::Kind kind, std::string& why) {
    if (const auto found = numbers_.find({&image, kind}); found != numbers_.end()) {
        return found->second;
    }
    std::optional<Image> picture = read(image, why);
    return picture ? std::optional(keep(image, kind, std::move(*picture))) : std::nullopt;
}

const Pictures::Glow& Pictures::glow(const cgltf_image& image) {
    const auto [at, is_new] = glows_.try_emplace(&image);
    Glow& out = at->second;
    if (!is_new) {
        return out;
    }
    try {
        const Bytes file = file_of(image);
        Image picture = read_picture(file);
        out.mean = mean_light(picture);
        if (is_even(picture)) {
            return out;  // and it takes no room from those that stay
        }
        if (const auto known = colours_.find(&image); known != colours_.end()) {
            out.picture = known->second;
        } else if (Room with = others_; with.take(file)) {
            others_ = with;
            out.picture = keep(image, std::move(picture));
        } else {
            out.why = kTooLarge;
        }
    } catch (const std::runtime_error& error) {
        out.why = error.what(), out.is_known = false;
    }
    return out;
}

// A picture lies in the data of the model, in its text, or in a file beside it.
Bytes Pictures::file_of(const cgltf_image& image) const {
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

}  // namespace convert
