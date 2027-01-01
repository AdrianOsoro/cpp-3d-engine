#include "engine/view/shape_file.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string_view>

#include "engine/animation/clip_file.hpp"
#include "engine/base/files.hpp"

namespace engine {

namespace {

constexpr std::string_view kWhat = "SHPE";
constexpr std::uint32_t kVersion = 6;
constexpr std::size_t kNumbersOfCorner = 12;
static_assert(sizeof(ShapeCorner) == kNumbersOfCorner * sizeof(float));

using CornerNumbers = std::array<float, kNumbersOfCorner>;  // in the order in which they stand in ShapeCorner

void put(ByteWriter& to, float value) { to.number(std::bit_cast<std::uint32_t>(value)); }
float take(ByteReader& from) { return std::bit_cast<float>(from.number<std::uint32_t>()); }

// Four bytes for each point, of a picture as of a relief.
void put(ByteWriter& to, int width, int height, ByteView points) {
    to.number(static_cast<std::uint32_t>(width));
    to.number(static_cast<std::uint32_t>(height));
    to.bytes(points);
}
void take(ByteReader& from, int& width, int& height, std::vector<std::uint8_t>& points) {
    const auto wide = from.number<std::uint32_t>(), high = from.number<std::uint32_t>();
    const std::uint64_t bytes = std::uint64_t{4} * wide * high;
    if (wide > kMostTextureEdge || high > kMostTextureEdge || bytes > from.left()) {
        throw std::runtime_error("the data is cut short");
    }
    const ByteView all = from.bytes(static_cast<std::size_t>(bytes));
    width = static_cast<int>(wide), height = static_cast<int>(high);
    points.assign(all.begin(), all.end());
}

}  // namespace

void must_fit(const ShapeModel& model) {
    for (const Image& picture : model.pictures) {
        must_fit(picture);
    }
    for (const Relief& relief : model.reliefs) {
        must_fit(relief);
    }
    for (const ShapeMaterial& m : model.materials) {
        const auto good = [](float value, float most) { return value >= 0 && value <= most; };  // false for what is no number
        const auto light = [&](float value) { return good(value, 1e6F); };
        if (!std::ranges::all_of(m.colour, light) || !std::ranges::all_of(m.glows, light) || !good(m.metal, 1) || !good(m.rough, 1) || !good(m.clear, 1) || !good(m.varnish, 1) || !good(m.varnish_rough, 1) || !good(m.holes, 1)) {
            throw std::invalid_argument("the material '" + m.name + "' has a number out of its bounds");
        }
        if (m.picture != kNoPicture && m.picture >= model.pictures.size()) {
            throw std::invalid_argument("the material '" + m.name + "' wants a picture that is not there");
        }
        if (m.relief != kNoPicture && m.relief >= model.reliefs.size()) {
            throw std::invalid_argument("the material '" + m.name + "' wants a relief that is not there");
        }
    }
    for (const ShapePart& part : model.parts) {
        if (part.material >= model.materials.size()) {
            throw std::invalid_argument("a part of a model has no material");
        }
        must_fit(part.shape);
        if (part.shape.skin.empty() == !model.skeleton.bones.empty() && !part.shape.corners.empty()) {
            throw std::invalid_argument("a part of a model has a skin and no bones, or bones and no skin");
        }
        for (const SkinCorner& corner : part.shape.skin) {
            if (std::ranges::any_of(corner.bones, [&](std::uint8_t bone) { return bone >= model.skeleton.bones.size(); })) {
                throw std::invalid_argument("a skin follows a bone that is not there");
            }
        }
    }
    must_fit(model.skeleton);
    for (const Clip& clip : model.clips) {
        if (clip.bones() != model.skeleton.bones.size()) {
            throw std::invalid_argument("the movement '" + clip.name() + "' does not fit the skeleton");
        }
    }
}

Bytes packed(const ShapeModel& model) {
    must_fit(model);
    ByteWriter rest;
    rest.number(static_cast<std::uint32_t>(model.pictures.size()));
    for (const Image& picture : model.pictures) {
        put(rest, picture.width, picture.height, picture.rgba);
    }
    rest.number(static_cast<std::uint32_t>(model.reliefs.size()));
    for (const Relief& relief : model.reliefs) {
        put(rest, relief.width, relief.height, relief.points);
    }
    rest.number(static_cast<std::uint32_t>(model.materials.size()));
    for (const ShapeMaterial& m : model.materials) {
        rest.text(m.name);
        for (const float value : {m.colour[0], m.colour[1], m.colour[2], m.metal, m.rough, m.glows[0], m.glows[1], m.glows[2], m.clear, m.varnish, m.varnish_rough, m.holes}) {
            put(rest, value);
        }
        rest.number(m.picture);
        rest.number(m.relief);
    }
    rest.number(static_cast<std::uint8_t>(model.skeleton.bones.empty() ? 0 : 1));
    rest.number(static_cast<std::uint32_t>(model.parts.size()));
    for (const ShapePart& part : model.parts) {
        rest.number(part.material);
        rest.number(static_cast<std::uint32_t>(part.shape.corners.size()));
        rest.number(static_cast<std::uint32_t>(part.shape.triangles.size()));
        for (const ShapeCorner& corner : part.shape.corners) {
            for (const float value : std::bit_cast<CornerNumbers>(corner)) {
                put(rest, value);
            }
        }
        for (const std::uint32_t corner : part.shape.triangles) {
            rest.number(corner);
        }
        for (const SkinCorner& corner : part.shape.skin) {  // one for each corner if the model has bones
            rest.bytes(corner.bones), rest.bytes(corner.shares);
        }
    }
    put(rest, model.skeleton);
    rest.number(static_cast<std::uint32_t>(model.clips.size()));
    for (const Clip& clip : model.clips) {
        ClipFile::put(rest, clip);
    }
    ByteWriter out;
    out.bytes({reinterpret_cast<const std::uint8_t*>(kWhat.data()), kWhat.size()});
    out.number(kVersion);
    out.number(checksum(rest.view()));
    out.bytes(rest.view());
    return out.take();
}

ShapeModel unpacked(ByteView bytes) {
    ByteReader from(bytes);
    if (!std::ranges::equal(from.bytes(kWhat.size()), kWhat, {}, {}, [](char c) { return static_cast<std::uint8_t>(c); })) {
        throw std::runtime_error("this is no model of ours");
    }
    if (const auto version = from.number<std::uint32_t>(); version != kVersion) {
        throw std::runtime_error("the model has version " + std::to_string(version) + ", this program knows " + std::to_string(kVersion) + ": convert it anew");
    }
    const auto sum = from.number<std::uint64_t>();
    if (sum != checksum(bytes.last(from.left()))) {
        throw std::runtime_error("the model is damaged");
    }
    ShapeModel model;
    // Every count is compared with the bytes that are left before any memory is asked for.
    const auto count = [&](std::size_t bytes_each) {
        const auto many = from.number<std::uint32_t>();
        if (many > from.left() / bytes_each) {
            throw std::runtime_error("the data is cut short");
        }
        return many;
    };
    model.pictures.resize(count(2 * sizeof(std::uint32_t) + 4));
    for (Image& picture : model.pictures) {
        take(from, picture.width, picture.height, picture.rgba);
    }
    model.reliefs.resize(count(2 * sizeof(std::uint32_t) + 4));
    for (Relief& relief : model.reliefs) {
        take(from, relief.width, relief.height, relief.points);
    }
    model.materials.resize(count(2 + 11 * sizeof(float) + 2 * sizeof(std::uint32_t)));
    for (ShapeMaterial& m : model.materials) {
        m.name = from.text();
        for (float* const value : {&m.colour[0], &m.colour[1], &m.colour[2], &m.metal, &m.rough, &m.glows[0], &m.glows[1], &m.glows[2], &m.clear, &m.varnish, &m.varnish_rough, &m.holes}) {
            *value = take(from);
        }
        m.picture = from.number<std::uint32_t>();
        m.relief = from.number<std::uint32_t>();
    }
    const bool bends = from.number<std::uint8_t>() != 0;
    model.parts.resize(count(3 * sizeof(std::uint32_t)));
    for (ShapePart& part : model.parts) {
        part.material = from.number<std::uint32_t>();
        const std::uint32_t corners = count(sizeof(ShapeCorner)), triangles = count(sizeof(std::uint32_t));
        if (std::uint64_t{corners} * sizeof(ShapeCorner) + std::uint64_t{triangles} * sizeof(std::uint32_t) + (bends ? std::uint64_t{corners} * sizeof(SkinCorner) : 0) > from.left()) {
            throw std::runtime_error("the data is cut short");
        }
        part.shape.corners.resize(corners);
        for (ShapeCorner& corner : part.shape.corners) {
            CornerNumbers numbers;
            for (float& value : numbers) {
                value = take(from);
            }
            corner = std::bit_cast<ShapeCorner>(numbers);
        }
        part.shape.triangles.resize(triangles);
        for (std::uint32_t& corner : part.shape.triangles) {
            corner = from.number<std::uint32_t>();
        }
        part.shape.skin.resize(bends ? corners : 0);
        for (SkinCorner& corner : part.shape.skin) {
            std::ranges::copy(from.bytes(4), corner.bones.begin()), std::ranges::copy(from.bytes(4), corner.shares.begin());
        }
    }
    model.skeleton = take_skeleton(from);
    const std::uint32_t clips = count(8 * sizeof(std::uint32_t));
    for (std::uint32_t i = 0; i < clips; ++i) {
        model.clips.push_back(ClipFile::take(from));
    }
    if (from.left() != 0) {
        throw std::runtime_error("the model has more behind its end");
    }
    try {
        must_fit(model);
    } catch (const std::invalid_argument& error) {
        throw std::runtime_error(error.what());
    }
    return model;
}

void save_shape_model(const std::filesystem::path& path, const ShapeModel& model) { write_file(path, packed(model)); }

Surface surface_of(const ShapeMaterial& m) {
    return {.red = m.colour[0], .green = m.colour[1], .blue = m.colour[2], .rough = m.rough, .shines = m.glows, .metal = m.metal, .clear = m.clear, .varnish = m.varnish, .varnish_rough = m.varnish_rough, .holes = m.holes};
}

ShapeModel load_shape_model(const std::filesystem::path& path) {
    const InputFile file(path);
    try {
        return unpacked(file.read(0, file.size()));
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace engine
