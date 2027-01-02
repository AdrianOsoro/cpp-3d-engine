#include "engine/view/shape_file.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

#include "engine/animation/clip_file.hpp"
#include "engine/base/files.hpp"
#include "engine/base/log.hpp"
#include "engine/view/shape_file_card.hpp"

namespace engine {

namespace {

constexpr std::string_view kWhat = "SHPE";
constexpr std::uint32_t kVersion = 8;  // since 8 a picture may say that it stands in the section of packed ones, which no program before could read

// The sections. Each list begins with its u32 count; what a model has not got has no section, but for the first two, which are always there.
constexpr std::string_view kMaterials = "MATE", kParts = "PART";  // the numbers of ShapeMaterial that stand for all of it; material, corners and triangles
constexpr std::string_view kPictures = "PICT", kReliefs = "RELI", kNumbers = "NUMB";
constexpr std::string_view kPackedPictures = "PACK", kLevels = "LEVL";  // see shape_file_card.cpp
constexpr std::string_view kMaps = "MAPS", kOriginals = "ORIG";  // of those materials that have them, each with the number of its material
constexpr std::string_view kExtras = "EXTR";                     // second places on pictures and colours, of those parts that have them, each with the number of its part
constexpr std::string_view kBefore = "BEFO";                     // ShapePart::before, in the same way
constexpr std::string_view kSkins = "SKIN", kBones = "BONE", kClips = "CLIP";  // the first has no count: a skin for each corner of each part
constexpr std::string_view kLamps = "LAMP";
constexpr std::string_view kNodes = "NODE", kMeshes = "MESH";  // of a mesh: its name, which node it stands at, and its pieces with a count of their own

constexpr std::size_t kNumbersOfCorner = 12;
static_assert(sizeof(ShapeCorner) == kNumbersOfCorner * sizeof(float));
using CornerNumbers = std::array<float, kNumbersOfCorner>;  // in the order in which they stand in ShapeCorner

ByteView bytes_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

[[noreturn]] void cut_short() { throw std::runtime_error("the data is cut short"); }

// A number goes to the file and comes back by the same list of fields: see each() below.
void put(ByteWriter& to, float value) { to.number(std::bit_cast<std::uint32_t>(value)); }
void put(ByteWriter& to, std::uint32_t value) { to.number(value); }
void put(ByteWriter& to, std::uint8_t value) { to.number(value); }
void put(ByteWriter& to, bool value) { to.number(static_cast<std::uint8_t>(value)); }
void put(ByteWriter& to, const std::string& value) { to.text(value); }
void take(ByteReader& from, float& value) { value = std::bit_cast<float>(from.number<std::uint32_t>()); }
void take(ByteReader& from, std::uint32_t& value) { value = from.number<std::uint32_t>(); }
void take(ByteReader& from, std::uint8_t& value) { value = from.number<std::uint8_t>(); }
void take(ByteReader& from, bool& value) { value = from.number<std::uint8_t>() != 0; }
void take(ByteReader& from, std::string& value) { value = from.text(); }
template <typename Enum>
    requires std::is_enum_v<Enum>
void put(ByteWriter& to, Enum value) { to.number(static_cast<std::uint8_t>(value)); }
template <typename Enum>
    requires std::is_enum_v<Enum>
void take(ByteReader& from, Enum& value) { value = static_cast<Enum>(from.number<std::uint8_t>()); }  // must_fit() sees whether it is one
void put(ByteWriter& to, Quat value) { put(to, value.x), put(to, value.y), put(to, value.z), put(to, value.w); }
void take(ByteReader& from, Quat& value) { take(from, value.x), take(from, value.y), take(from, value.z), take(from, value.w); }
void put(ByteWriter& to, Vec3 value) { put(to, value.x), put(to, value.y), put(to, value.z); }
void take(ByteReader& from, Vec3& value) { take(from, value.x), take(from, value.y), take(from, value.z); }
template <typename T, std::size_t kMany>
void put(ByteWriter& to, const std::array<T, kMany>& all) {
    for (const T& one : all) {
        put(to, one);
    }
}
template <typename T, std::size_t kMany>
void take(ByteReader& from, std::array<T, kMany>& all) {
    for (T& one : all) {
        take(from, one);
    }
}
void put(ByteWriter& to, const PictureUse<ShapePicture>& use);
void take(ByteReader& from, PictureUse<ShapePicture>& use);

// The fields of each kind of thing, in the order of the file.
void each(auto& use, const auto& with)
    requires requires { use.picture.number; }
{
    with(use.picture.number, use.set, use.moved, use.across, use.down);
}
void each(auto& m, const auto& with)
    requires requires { m.varnish_rough, m.holes; }
{
    with(m.name, m.colour, m.metal, m.rough, m.glows, m.clear, m.varnish, m.varnish_rough, m.holes, m.picture, m.relief);
}
void each(auto& m, const auto& with)
    requires requires { m.rough_metal; }
{
    with(m.colour, m.normals, m.rough_metal, m.shade, m.glow, m.rough, m.metal, m.glows, m.normal_scale, m.shade_strength, m.alpha, m.opacity, m.cut_at, m.both_sides, m.ior, m.specular, m.specular_colour);
}
void each(auto& o, const auto& with)
    requires requires { o.through_where; }
{
    with(o.colour, o.through, o.through_where, o.varnish, o.varnish_rough, o.varnish_normals, o.varnish_normal_scale, o.specular, o.specular_colour);
}
void each(auto& lamp, const auto& with)
    requires requires { lamp.inner; }
{
    with(lamp.name, lamp.kind, lamp.colour, lamp.strength, lamp.range, lamp.inner, lamp.outer, lamp.at, lamp.way);
}
void each(auto& node, const auto& with)
    requires requires { node.baked; }
{
    with(node.name, node.parent, node.at, node.turn, node.size, node.mesh, node.bone, node.baked);
}
void each(auto& piece, const auto& with)
    requires requires { piece.triangles, piece.part; }
{
    with(piece.part, piece.corner, piece.corners, piece.triangle, piece.triangles);
}
void put_fields(ByteWriter& to, const auto& of) {
    each(of, [&](const auto&... fields) { (put(to, fields), ...); });
}
void take_fields(ByteReader& from, auto& of) {
    each(of, [&](auto&... fields) { (take(from, fields), ...); });
}
void put(ByteWriter& to, const PictureUse<ShapePicture>& use) { put_fields(to, use); }
void take(ByteReader& from, PictureUse<ShapePicture>& use) { take_fields(from, use); }

// A picture: how its points are written, how many sizes of it are there, and each size from the largest down: width, height, a u64 of bytes, and these. Today one size
// is written: whoever keeps it makes the smaller ones. Others that are there are skipped.
constexpr std::uint32_t kFourBytes = 1;  // red, green, blue and the fourth, or what these stand for, row by row from the upper left
constexpr std::uint32_t kPackedElsewhere = 2;  // it has no sizes here, for it stands in the section of packed pictures
constexpr std::size_t kLeastPicture = 2 * sizeof(std::uint32_t);
void put_picture(ByteWriter& to, int width, int height, ByteView points) {
    if (points.empty()) {
        to.number(kPackedElsewhere), to.number(0U);
        return;
    }
    to.number(kFourBytes), to.number(1U);
    to.number(static_cast<std::uint32_t>(width)), to.number(static_cast<std::uint32_t>(height)), to.number(static_cast<std::uint64_t>(points.size()));
    to.bytes(points);
}
void take_picture(ByteReader& from, int& width, int& height, std::vector<std::uint8_t>& points) {
    const auto form = from.number<std::uint32_t>();
    if (form == kPackedElsewhere && from.number<std::uint32_t>() == 0) {
        return;  // must_fit() sees whether it is there
    }
    if (form != kFourBytes) {
        throw std::runtime_error("a picture is written in the form " + std::to_string(form) + ", which this program does not know");
    }
    const auto sizes = from.number<std::uint32_t>();
    std::uint32_t wide = 0, high = 0;
    for (std::uint32_t i = 0; i < std::max(sizes, 1U); ++i) {
        const std::uint32_t wider = std::exchange(wide, sizes > 0 ? from.number<std::uint32_t>() : 0), higher = std::exchange(high, sizes > 0 ? from.number<std::uint32_t>() : 0);
        const bool is_next = i == 0 ? wide > 0 && high > 0 : wider * higher > 1 && wide == std::max(wider / 2, 1U) && high == std::max(higher / 2, 1U);
        if (!is_next || wide > kMostTextureEdge || high > kMostTextureEdge || from.number<std::uint64_t>() != std::uint64_t{4} * wide * high) {
            throw std::runtime_error("a picture has sizes that are none");
        }
        const ByteView all = from.bytes(std::size_t{4} * wide * high);
        if (i == 0) {
            width = static_cast<int>(wide), height = static_cast<int>(high);
            points.assign(all.begin(), all.end());
        }
    }
}

// Every count is compared with the bytes that are left before any memory is asked for.
std::uint32_t count(ByteReader& from, std::size_t bytes_each) {
    const auto many = from.number<std::uint32_t>();
    if (many > from.left() / bytes_each) {
        cut_short();
    }
    return many;
}
// The number of a material or a part: each later than the one before.
std::uint32_t next_of(ByteReader& from, std::size_t all, std::uint32_t& least) {
    const auto at = from.number<std::uint32_t>();
    if (at < least || at >= all) {
        throw std::runtime_error("the model says more of a material or a part that is not there");
    }
    least = at + 1;
    return at;
}

}  // namespace

Bytes packed(const ShapeModel& model) {
    must_fit(model);
    ByteWriter rest;
    const auto section = [&](std::string_view tag, bool is_there, const auto& write) {
        if (is_there) {
            ByteWriter all;
            write(all);
            rest.bytes(bytes_of(tag)), rest.number(static_cast<std::uint64_t>(all.size())), rest.bytes(all.view());
        }
    };
    const auto many = [](ByteWriter& to, std::size_t number) { to.number(static_cast<std::uint32_t>(number)); };
    const auto pictures = [&](std::string_view tag, const auto& all, const auto& write) {
        section(tag, !all.empty(), [&](ByteWriter& to) {
            many(to, all.size());
            std::ranges::for_each(all, [&](const auto& one) { write(to, one); });
        });
    };
    pictures(kPictures, model.pictures, [](ByteWriter& to, const Image& one) { put_picture(to, one.width, one.height, one.rgba); });
    pictures(kReliefs, model.reliefs, [](ByteWriter& to, const Relief& one) { put_picture(to, one.width, one.height, one.points); });
    pictures(kNumbers, model.numbers, [](ByteWriter& to, const NumberImage& one) { put(to, one.kind), put_picture(to, one.width, one.height, one.rgba); });
    section(kPackedPictures, has_packed_pictures(model), [&](ByteWriter& to) { put_packed_pictures(to, model); });
    section(kMaterials, true, [&](ByteWriter& to) {
        many(to, model.materials.size());
        std::ranges::for_each(model.materials, [&](const ShapeMaterial& one) { put_fields(to, one); });
    });
    const auto some = [&](std::string_view tag, const auto& all, const auto& has, const auto& write) {  // of those that have it, each with its number
        const auto those = std::ranges::count_if(all, has);
        section(tag, those > 0, [&](ByteWriter& to) {
            many(to, static_cast<std::size_t>(those));
            for (std::size_t i = 0; i < all.size(); ++i) {
                if (has(all[i])) {
                    many(to, i), write(to, all[i]);
                }
            }
        });
    };
    some(kMaps, model.materials, [](const ShapeMaterial& one) { return one.maps.has_value(); }, [](ByteWriter& to, const ShapeMaterial& one) { put_fields(to, *one.maps); });
    some(kOriginals, model.materials, [](const ShapeMaterial& one) { return one.original.has_value(); }, [](ByteWriter& to, const ShapeMaterial& one) { put_fields(to, *one.original); });
    section(kParts, true, [&](ByteWriter& to) {
        many(to, model.parts.size());
        for (const ShapePart& part : model.parts) {
            to.number(part.material);
            many(to, part.shape.corners.size()), many(to, part.shape.triangles.size());
            for (const ShapeCorner& corner : part.shape.corners) {
                put(to, std::bit_cast<CornerNumbers>(corner));
            }
            for (const std::uint32_t corner : part.shape.triangles) {
                to.number(corner);
            }
        }
    });
    some(kExtras, model.parts, [](const ShapePart& one) { return !one.shape.extra.empty(); }, [](ByteWriter& to, const ShapePart& one) {
        for (const ShapeExtra& corner : one.shape.extra) {
            put(to, corner.texture), to.bytes(corner.colour);
        }
    });
    some(kLevels, model.parts, [](const ShapePart& one) { return !one.levels.empty(); }, [](ByteWriter& to, const ShapePart& one) { put_levels(to, one.levels); });
    some(kBefore, model.parts, [](const ShapePart& one) { return !one.before.empty(); }, [&](ByteWriter& to, const ShapePart& one) {
        many(to, one.before.size());
        for (const ShapePart::Before& corner : one.before) {
            to.number(corner.corner), put(to, corner.along);
        }
    });
    const bool bends = !model.skeleton.bones.empty();
    section(kSkins, bends, [&](ByteWriter& to) {
        for (const ShapePart& part : model.parts) {
            for (const SkinCorner& corner : part.shape.skin) {
                to.bytes(corner.bones), to.bytes(corner.shares);
            }
        }
    });
    section(kBones, bends, [&](ByteWriter& to) { engine::put(to, model.skeleton); });
    section(kClips, !model.clips.empty(), [&](ByteWriter& to) {
        many(to, model.clips.size());
        std::ranges::for_each(model.clips, [&](const Clip& one) { ClipFile::put(to, one); });
    });
    section(kLamps, !model.lamps.empty(), [&](ByteWriter& to) {
        many(to, model.lamps.size());
        std::ranges::for_each(model.lamps, [&](const ShapeLamp& one) { put_fields(to, one); });
    });
    section(kNodes, !model.nodes.empty(), [&](ByteWriter& to) {
        many(to, model.nodes.size());
        std::ranges::for_each(model.nodes, [&](const ShapeNode& one) { put_fields(to, one); });
    });
    section(kMeshes, !model.meshes.empty(), [&](ByteWriter& to) {
        many(to, model.meshes.size());
        for (const ShapeMesh& mesh : model.meshes) {
            to.text(mesh.name), to.number(mesh.stands), many(to, mesh.pieces.size());
            std::ranges::for_each(mesh.pieces, [&](const ShapePiece& one) { put_fields(to, one); });
        }
    });
    ByteWriter out;
    out.bytes(bytes_of(kWhat));
    out.number(kVersion);
    out.number(checksum(rest.view()));
    out.bytes(rest.view());
    return out.take();
}

namespace {

// The sections of a file, by their names. What nobody takes is left over at the end.
class Sections {
public:
    explicit Sections(ByteReader from) {
        while (from.left() > 0) {
            const ByteView tag = from.bytes(kWhat.size());
            const auto size = from.number<std::uint64_t>();
            if (size > from.left()) {
                cut_short();
            }
            if (!all_.emplace(std::string(tag.begin(), tag.end()), from.bytes(static_cast<std::size_t>(size))).second) {
                throw std::runtime_error("the model says the same twice");
            }
        }
    }
    // Reads it with `read`, which has to come to its end. False if it is not there.
    bool take(std::string_view tag, const auto& read) {
        const auto found = all_.find(tag);
        if (found == all_.end()) {
            return false;
        }
        ByteReader from(found->second);
        read(from);
        if (from.left() != 0) {
            throw std::runtime_error("the section '" + std::string(tag) + "' of the model has more behind its end");
        }
        all_.erase(found);
        return true;
    }
    void must_take(std::string_view tag, const auto& read) {
        if (!take(tag, read)) {
            throw std::runtime_error("the model has no section '" + std::string(tag) + "'");
        }
    }
    std::vector<std::string> left() const {
        std::vector<std::string> out;
        for (const auto& [tag, all] : all_) {
            std::string name = tag;
            std::ranges::replace_if(name, [](char c) { return c < ' ' || c > '~'; }, '?');
            out.push_back("the section '" + name + "' of the model, which this program does not know");
        }
        return out;
    }

private:
    std::map<std::string, ByteView, std::less<>> all_;
};

void take_part(ByteReader& from, ShapePart& part) {
    part.material = from.number<std::uint32_t>();
    const std::uint32_t corners = count(from, sizeof(ShapeCorner)), triangles = count(from, sizeof(std::uint32_t));
    if (std::uint64_t{corners} * sizeof(ShapeCorner) + std::uint64_t{triangles} * sizeof(std::uint32_t) > from.left()) {
        cut_short();
    }
    part.shape.corners.resize(corners);
    for (ShapeCorner& corner : part.shape.corners) {
        CornerNumbers numbers;
        take(from, numbers);
        corner = std::bit_cast<ShapeCorner>(numbers);
    }
    part.shape.triangles.resize(triangles);
    for (std::uint32_t& corner : part.shape.triangles) {
        corner = from.number<std::uint32_t>();
    }
}

// `each`: as many as the corners, so many bytes for one.
template <typename Corner>
void take_corners(ByteReader& from, std::size_t corners, std::vector<Corner>& into, const auto& read) {
    if (corners > from.left() / sizeof(Corner)) {
        cut_short();
    }
    into.resize(corners);
    std::ranges::for_each(into, read);
}

ShapeModel model_of(Sections& sections) {
    ShapeModel model;
    const auto pictures = [&](std::string_view tag, auto& all, std::size_t least, const auto& read) {
        sections.take(tag, [&](ByteReader& from) {
            all.resize(count(from, least));
            std::ranges::for_each(all, [&](auto& one) { read(from, one); });
        });
    };
    pictures(kPictures, model.pictures, kLeastPicture, [](ByteReader& from, Image& one) { take_picture(from, one.width, one.height, one.rgba); });
    pictures(kReliefs, model.reliefs, kLeastPicture, [](ByteReader& from, Relief& one) { take_picture(from, one.width, one.height, one.points); });
    pictures(kNumbers, model.numbers, kLeastPicture + 1, [](ByteReader& from, NumberImage& one) { take(from, one.kind), take_picture(from, one.width, one.height, one.rgba); });
    sections.take(kPackedPictures, [&](ByteReader& from) { take_packed_pictures(from, model); });
    sections.must_take(kMaterials, [&](ByteReader& from) {
        constexpr std::size_t kLeast = 2 + 12 * sizeof(float) + 2 * sizeof(std::uint32_t);
        model.materials.resize(count(from, kLeast));
        std::ranges::for_each(model.materials, [&](ShapeMaterial& one) { take_fields(from, one); });
    });
    const auto some = [&](std::string_view tag, auto& all, const auto& read) {
        sections.take(tag, [&](ByteReader& from) {
            std::uint32_t least = 0;
            for (auto many = from.number<std::uint32_t>(); many > 0; --many) {
                read(from, all[next_of(from, all.size(), least)]);
            }
        });
    };
    some(kMaps, model.materials, [](ByteReader& from, ShapeMaterial& one) { take_fields(from, one.maps.emplace()); });
    some(kOriginals, model.materials, [](ByteReader& from, ShapeMaterial& one) { take_fields(from, one.original.emplace()); });
    sections.must_take(kParts, [&](ByteReader& from) {
        model.parts.resize(count(from, 3 * sizeof(std::uint32_t)));
        std::ranges::for_each(model.parts, [&](ShapePart& part) { take_part(from, part); });
    });
    some(kExtras, model.parts, [](ByteReader& from, ShapePart& one) {
        take_corners(from, one.shape.corners.size(), one.shape.extra, [&](ShapeExtra& corner) { take(from, corner.texture), take(from, corner.colour); });
    });
    some(kLevels, model.parts, [](ByteReader& from, ShapePart& one) { take_levels(from, one.levels); });
    some(kBefore, model.parts, [](ByteReader& from, ShapePart& one) {
        one.before.resize(count(from, sizeof(ShapePart::Before)));
        for (ShapePart::Before& corner : one.before) {
            take(from, corner.corner), take(from, corner.along);
        }
    });
    sections.take(kSkins, [&](ByteReader& from) {
        for (ShapePart& part : model.parts) {
            take_corners(from, part.shape.corners.size(), part.shape.skin, [&](SkinCorner& corner) { take(from, corner.bones), take(from, corner.shares); });
        }
    });
    sections.take(kBones, [&](ByteReader& from) { model.skeleton = take_skeleton(from); });
    sections.take(kClips, [&](ByteReader& from) {
        for (std::uint32_t many = count(from, 8 * sizeof(std::uint32_t)); many > 0; --many) {
            model.clips.push_back(ClipFile::take(from));
        }
    });
    sections.take(kLamps, [&](ByteReader& from) {
        constexpr std::size_t kLeast = 2 + 1 + 13 * sizeof(float);
        model.lamps.resize(count(from, kLeast));
        std::ranges::for_each(model.lamps, [&](ShapeLamp& one) { take_fields(from, one); });
    });
    sections.take(kNodes, [&](ByteReader& from) {
        constexpr std::size_t kLeast = 2 + 3 * sizeof(std::uint32_t) + 10 * sizeof(float) + 1;
        model.nodes.resize(count(from, kLeast));
        std::ranges::for_each(model.nodes, [&](ShapeNode& one) { take_fields(from, one); });
    });
    sections.take(kMeshes, [&](ByteReader& from) {
        model.meshes.resize(count(from, 2 + 2 * sizeof(std::uint32_t)));
        for (ShapeMesh& mesh : model.meshes) {
            take(from, mesh.name), take(from, mesh.stands);
            mesh.pieces.resize(count(from, sizeof(ShapePiece)));
            std::ranges::for_each(mesh.pieces, [&](ShapePiece& one) { take_fields(from, one); });
        }
    });
    return model;
}

}  // namespace

ShapeModel unpacked(ByteView bytes, std::vector<std::string>* unknown) {
    ByteReader from(bytes);
    if (!std::ranges::equal(from.bytes(kWhat.size()), bytes_of(kWhat))) {
        throw std::runtime_error("this is no model of ours");
    }
    if (const auto version = from.number<std::uint32_t>(); version != kVersion) {
        const std::string both = "the model has version " + std::to_string(version) + ", this program knows " + std::to_string(kVersion);
        throw std::runtime_error(version < kVersion ? both + ": convert it anew, with engine_convert MODEL.glb MODEL.shape" : both + ": it was made by a newer one");
    }
    const auto sum = from.number<std::uint64_t>();
    if (sum != checksum(bytes.last(from.left()))) {
        throw std::runtime_error("the model is damaged");
    }
    Sections sections(from);
    ShapeModel model = model_of(sections);
    for (const std::string& one : sections.left()) {
        if (unknown != nullptr) {
            unknown->push_back(one);
        } else {
            log_warning("model", "left out: {}", one);
        }
    }
    try {
        must_fit(model);
    } catch (const std::invalid_argument& error) {
        throw std::runtime_error(error.what());
    }
    return model;
}

void save_shape_model(const std::filesystem::path& path, const ShapeModel& model) { write_file(path, packed(model)); }

ShapeModel load_shape_model(const std::filesystem::path& path, std::vector<std::string>* unknown) {
    const InputFile file(path);
    try {
        return unpacked(file.read(0, file.size()), unknown);
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace engine
