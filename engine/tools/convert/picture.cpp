#include "engine/tools/convert/picture.hpp"

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

// A few kilobytes can claim to unpack to gigabytes. The largest picture takes a quarter of this, and reading it at most twice that.
constexpr std::size_t kMostMemory = std::size_t{1} << 30;
void* some(std::size_t bytes) { return bytes > kMostMemory ? nullptr : std::malloc(bytes); }
void* more(void* old, std::size_t bytes) { return bytes > kMostMemory ? nullptr : std::realloc(old, bytes); }

}  // namespace

// The one place where stb_image itself is compiled.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 8192
#define STBI_MALLOC(bytes) some(bytes)
#define STBI_REALLOC(old, bytes) more(old, bytes)
#define STBI_FREE(old) std::free(old)
#include <stb_image.h>

namespace convert {

static_assert(STBI_MAX_DIMENSIONS == engine::kMostTextureEdge);

namespace {

struct Free {
    void operator()(stbi_uc* points) const { stbi_image_free(points); }
};

int length_of(engine::ByteView file) {
    if (file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("a picture is larger than two gigabytes");
    }
    return static_cast<int>(file.size());
}
[[noreturn]] void refuse() {
    const char* const why = stbi_failure_reason();
    throw std::runtime_error(std::string("a picture cannot be read; it has to be a whole PNG or JPEG, up to 8192 points each way (") + (why != nullptr ? why : "no reason given") + ")");
}

}  // namespace

Size size_of_picture(engine::ByteView file) {
    Size size;
    int numbers = 0;
    if (stbi_info_from_memory(file.data(), length_of(file), &size.width, &size.height, &numbers) == 0) {
        refuse();
    }
    return size;
}

engine::Image read_picture(engine::ByteView file) {
    engine::Image out;
    int numbers = 0;
    const std::unique_ptr<stbi_uc, Free> points(stbi_load_from_memory(file.data(), length_of(file), &out.width, &out.height, &numbers, 4));
    if (!points) {
        refuse();
    }
    out.rgba.assign(points.get(), points.get() + std::size_t{4} * static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
    return out;
}

}  // namespace convert
