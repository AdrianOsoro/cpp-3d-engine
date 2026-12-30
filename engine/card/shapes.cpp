#include "engine/card/shapes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>

#include "engine/base/must.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kShapeVert[] =
#include "shape.vert.inc"
    ;
constexpr std::uint32_t kShapeFrag[] =
#include "shape.frag.inc"
    ;

constexpr std::uint32_t kMovesVert[] =
#include "shape_moves.vert.inc"
    ;
constexpr std::uint32_t kMovesFrag[] =
#include "shape_moves.frag.inc"
    ;

struct Group {  // the second uniform in shape.glsl
    std::array<float, 4> shift;
    std::array<std::uint32_t, 4> first;
};

// By how much the placement makes things larger, the way in which it does so most.
float largest(const Placement& at) {
    float most = 0;
    for (std::size_t column = 0; column < 3; ++column) {
        most = std::max(most, at.m[column] * at.m[column] + at.m[4 + column] * at.m[4 + column] + at.m[8 + column] * at.m[8 + column]);
    }
    return std::sqrt(most);
}

Caster ball_round(std::span<const ShapeCorner> corners) {
    Vec3 low = corners[0].at, high = low;
    for (const ShapeCorner& corner : corners) {
        low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)};
        high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
    }
    Caster around{.middle = (low + high) * 0.5F, .radius = 0};
    for (const ShapeCorner& corner : corners) {
        const Vec3 way = corner.at - around.middle;
        around.radius = std::max(around.radius, std::sqrt(dot(way, way)));
    }
    return around;
}

}  // namespace

Shapes::Programs Shapes::programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time) {
    return {make_scene_pipeline(device, "shapes", make_shader(device, "shapes", kShapeVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 2, .uniforms = 2}),
                                make_shader(device, "shapes", kShapeFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 10, .buffers = 2, .uniforms = 2}), false, samples, over_time),
            over_time ? make_moving_pipeline(device, "shapes that move", make_shader(device, "shapes that move", kMovesVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 4, .uniforms = 2}),
                                             make_shader(device, "shapes that move", kMovesFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 10, .buffers = 2, .uniforms = 3}), samples)
                      : CardPipeline{}};
}

ShapeHandle Shapes::keep(const Shape& shape) {
    must_fit(shape);
    Kept kept;
    if (!shape.triangles.empty()) {
        kept.corners = filled(device_, "corners of a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, std::as_bytes(std::span(shape.corners)));
        kept.indices = filled(device_, "triangles of a shape", SDL_GPU_BUFFERUSAGE_INDEX, std::as_bytes(std::span(shape.triangles)));
        kept.count = static_cast<std::uint32_t>(shape.triangles.size());
        kept.many = shape.corners.size();
        kept.around = ball_round(shape.corners);
    }
    return kept_.add(std::move(kept));
}

// The card may still be drawing with it: SDL keeps its memory until the last picture that uses it is finished.
void Shapes::forget(ShapeHandle shape) { ENGINE_SHOULD(kept_.remove(shape)); }

void Shapes::change(ShapeHandle shape, std::span<const ShapeCorner> corners) {
    Kept* const kept = kept_.find(shape);
    if (!ENGINE_SHOULD(kept != nullptr && kept->many == corners.size()) || corners.empty()) {
        return;
    }
    kept->next.assign(corners.begin(), corners.end());
    kept->around = ball_round(corners);
    ++kept->changes;
}

// The new corners go where those before the last lay: the card may still be drawing with the last, and the next picture asks where they were.
void Shapes::send_changes(SDL_GPUCommandBuffer* buffer) {
    for (const ShapeGroup& group : groups_) {
        Kept* const kept = kept_.find(group.shape);
        if (kept == nullptr || kept->next.empty()) {
            continue;
        }
        const auto bytes = std::as_bytes(std::span(kept->next));
        const auto size = static_cast<std::uint32_t>(bytes.size());
        if (!kept->corners_before) {
            kept->corners_before = make_buffer(device_, "corners of a shape that changes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size);
            kept->way = make_transfer(device_, "corners on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size);
        }
        std::memcpy(check(SDL_MapGPUTransferBuffer(device_, kept->way.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
        SDL_UnmapGPUTransferBuffer(device_, kept->way.get());
        std::swap(kept->corners, kept->corners_before);
        const CopyPass pass(buffer, "send the corners of a shape");
        const SDL_GPUTransferBufferLocation from{kept->way.get(), 0};
        const SDL_GPUBufferRegion to{kept->corners.get(), 0, size};
        SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
        kept->next.clear();
        kept->changed = true;
    }
}

void Shapes::place(std::span<const ShapeGroup> groups) { groups_.assign(groups.begin(), groups.end()); }

std::uint64_t Shapes::content() const {
    std::uint64_t sum = groups_.size();
    for (const ShapeGroup& group : groups_) {
        sum = mixed(mixed(sum, static_cast<std::uint32_t>(group.shape)), group.only_shadow ? 1 : 0);
        const Kept* const shape = kept_.find(group.shape);
        sum = mixed(sum, shape == nullptr ? 0 : shape->changes);
        sum = mixed_bytes(mixed(mixed(sum, static_cast<std::uint32_t>(group.textures)), mixed(static_cast<std::uint32_t>(group.reliefs), group.layer)), std::as_bytes(group.things));
        sum = mixed_bytes(sum, std::as_bytes(group.who));
    }
    return sum;
}

void Shapes::send(SDL_GPUCommandBuffer* buffer, bool before) {
    old_.begin(before);
    for (const Shown& shown : shown_) {
        if (Kept* const shape = kept_.find(shown.handle); shape != nullptr) {
            shape->changed = false;
        }
    }
    send_changes(buffer);
    shown_.clear();
    casters_.clear();
    triangles_ = calls_ = 0;
    std::size_t sum = 0;
    for (const ShapeGroup& group : groups_) {
        const Kept* const shape = kept_.find(group.shape);
        if (!ENGINE_SHOULD(shape != nullptr) || shape->count == 0 || group.things.empty()) {
            continue;  // one that was given back: nothing is better than another shape
        }
        shown_.push_back({shape, group.shape, static_cast<std::uint32_t>(sum), static_cast<std::uint32_t>(group.things.size()), group.only_shadow, group.textures, group.reliefs, ENGINE_SHOULD(group.layer < std::max(textures_.layers(group.textures), textures_.layers(group.reliefs))) ? group.layer : 0,
                          programs_.moving && ENGINE_SHOULD(group.who.empty() || group.who.size() == group.things.size()) && !group.who.empty()});
        sum += group.things.size();
        for (const ShapeThing& thing : group.things) {
            casters_.push_back({thing.at.put(shape->around.middle), shape->around.radius * largest(thing.at)});
        }
    }
    if (sum == 0) {
        return;
    }
    if (sum > room_) {
        const std::size_t more = std::bit_ceil(std::max<std::size_t>(sum, 256));
        const auto bytes = static_cast<std::uint32_t>(more * sizeof(ShapeThing));
        room_ = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        things_ = make_buffer(device_, "things with a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, bytes);
        way_ = make_transfer(device_, "things with a shape on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
        room_ = more;
    }
    // `true`: other memory, should the card still be fetching those of the last picture.
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"));
    for (const ShapeGroup& group : groups_) {
        if (const Kept* const shape = kept_.find(group.shape); shape != nullptr && shape->count > 0 && !group.things.empty()) {
            std::memcpy(to, group.things.data(), group.things.size_bytes());
            to += group.things.size_bytes();
            const bool known = group.who.size() == group.things.size();
            for (std::size_t i = 0; programs_.moving && i < group.things.size(); ++i) {
                old_.add(known ? group.who[i] : 0, static_cast<std::uint32_t>(group.shape), {&group.things[i].at, 1});
            }
        }
    }
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    old_.send(buffer);
    const CopyPass pass(buffer, "send things with a shape");
    const SDL_GPUTransferBufferLocation from{way_.get(), 0};
    const SDL_GPUBufferRegion region{things_.get(), 0, static_cast<std::uint32_t>(sum * sizeof(ShapeThing))};
    SDL_UploadToGPUBuffer(pass.get(), &from, &region, true);
}

std::size_t Shapes::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Shown& shown, Vec3 shift) const {
    const Group group{four(shift, 0), {shown.first, shown.layer, 0, 0}};
    SDL_PushGPUVertexUniformData(buffer, 1, &group, sizeof(group));
    const Kept& shape = *shown.shape;
    const std::array<SDL_GPUBuffer*, 4> read{shape.corners.get(), things_.get(), old_.buffer(), (shape.changed ? shape.corners_before : shape.corners).get()};
    SDL_BindGPUVertexStorageBuffers(pass, 0, read.data(), old_.buffer() == nullptr ? 2 : 4);
    const SDL_GPUBufferBinding indices{shown.shape->indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_DrawGPUIndexedPrimitives(pass, shown.shape->count, shown.things, 0, 0, 0);
    return std::size_t{shown.shape->count} / 3 * shown.things;
}

void Shapes::draw_all(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, bool moving) {
    const auto wanted = [&](const Shown& shown) { return !shown.only_shadow && shown.moves == moving; };
    if (std::ranges::none_of(shown_, wanted)) {
        return;
    }
    const NamedWork work(buffer, moving ? "shapes that move" : "shapes");
    SDL_BindGPUGraphicsPipeline(pass, (moving ? programs_.moving : programs_.still).get());
    for (const Shown& shown : shown_) {
        if (wanted(shown)) {
            textures_.bind(pass, 8, shown.textures);
            textures_.bind_relief(pass, 9, shown.reliefs);
            triangles_ += draw(buffer, pass, shown, {});
            ++calls_;
        }
    }
}

void Shapes::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) { draw_all(buffer, pass, false); }
void Shapes::draw_moving(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) { draw_all(buffer, pass, true); }

std::size_t Shapes::draw_shadows(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Vec3 shift) const {
    std::size_t triangles = 0;
    for (const Shown& shown : shown_) {
        triangles += draw(buffer, pass, shown, shift);
    }
    return triangles;
}

void Shapes::draw_depths(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) const {
    for (const Shown& shown : shown_) {
        if (!shown.only_shadow) {
            draw(buffer, pass, shown, {});
        }
    }
}

bool Shapes::any_in_view() const {
    return std::ranges::any_of(shown_, [](const Shown& shown) { return !shown.only_shadow; });
}

}  // namespace engine
