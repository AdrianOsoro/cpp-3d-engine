#include "engine/card/water.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "engine/card/view_state.hpp"
#include "engine/voxel/section.hpp"  // only how large cells and sections are

namespace engine {

namespace {

constexpr std::uint32_t kWorldVert[] =
#include "world.vert.inc"
    ;
constexpr std::uint32_t kShapeVert[] =
#include "shape.vert.inc"
    ;
constexpr std::uint32_t kModelVert[] =
#include "model.vert.inc"
    ;
constexpr std::uint32_t kWaterVert[] =
#include "water.vert.inc"
    ;
constexpr std::uint32_t kSurfaceVert[] =
#include "water_surface.vert.inc"
    ;
constexpr std::uint32_t kWaterFrag[] =
#include "water.frag.inc"
    ;
constexpr std::uint32_t kNothingFrag[] =
#include "shadow.frag.inc"
    ;

constexpr float kNever = 1e9F;  // metres

struct WaterNumbers {  // as in water.glsl
    std::array<float, 4> colour, rough;
    std::array<std::array<float, 4>, kWaveSizes> waves;
};
struct WaterFrame {
    std::array<WaterNumbers, kMostWaters> waters;
    std::array<float, 4> more;
};
static_assert(sizeof(WaterFrame) == (kMostWaters * 5 + 1) * 16);
struct SurfacePlace {  // as in water_surface.vert
    std::array<float, 4> corner, along, across;
};

SDL_GPUGraphicsPipelineCreateInfo as_the_land(const CardShader& vertex, const CardShader& fragment) {
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex.get();
    info.fragment_shader = fragment.get();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = kDepthFormat;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
    return info;
}

CardPipeline water_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, SDL_GPUSampleCount samples, bool over_time) {
    SDL_GPUGraphicsPipelineCreateInfo info = as_the_land(vertex, fragment);
    SDL_GPUColorTargetDescription target{};
    target.format = kLightFormat;
    // Its light is added to what it lets through: a mirror image is there even where nothing is hidden.
    target.blend_state.enable_blend = true;
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.color_blend_op = target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    const std::array<SDL_GPUColorTargetDescription, 2> targets{target, left_alone()};
    info.target_info.color_target_descriptions = targets.data();
    info.target_info.num_color_targets = over_time ? 2 : 1;
    info.multisample_state.sample_count = samples;
    return make_pipeline(device, name, info);
}

CardTexture send_waves(SDL_GPUDevice* device) {
    const WaveMap waves = make_waves();
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_SNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = static_cast<Uint32>(WaveMap::kEdge);
    info.layer_count_or_depth = 1;
    info.num_levels = static_cast<Uint32>(waves.levels.size());
    CardTexture map = make_texture(device, "waves", info);
    std::size_t bytes = 0;
    for (const auto& level : waves.levels) {
        bytes += std::span(level).size_bytes();
    }
    const CardTransfer way = make_transfer(device, "waves on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(bytes));
    auto* to = static_cast<WaveMap::Point*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    for (const auto& level : waves.levels) {
        to = std::ranges::copy(level, to).out;
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    Commands work(device);
    {
        const CopyPass pass(work.get(), "send the waves");
        SDL_GPUTextureTransferInfo from{way.get(), 0, 0, 0};
        SDL_GPUTextureRegion region{};
        region.texture = map.get();
        region.d = 1;
        for (const auto& level : waves.levels) {
            region.w = region.h = static_cast<Uint32>(WaveMap::kEdge >> region.mip_level);
            SDL_UploadToGPUTexture(pass.get(), &from, &region, false);
            from.offset += static_cast<Uint32>(std::span(level).size_bytes());
            ++region.mip_level;
        }
    }
    work.hand_in("the graphics card did not take the waves");
    return map;
}

double gap(double low, double high) { return std::max({low, -high, 0.0}); }  // from 0 to the nearest point between the two

}  // namespace

std::pair<Vec3, Vec3> box_of(const WaterSurface& surface, Place eye) {
    const Vec3 corner = surface.corner - eye, far = corner + surface.along + surface.across;
    const auto low = [](float a, float b, float c, float d) { return std::min({a, b, c, d}); };
    const auto high = [](float a, float b, float c, float d) { return std::max({a, b, c, d}); };
    const Vec3 a = corner + surface.along, b = corner + surface.across;
    return {{low(corner.x, a.x, b.x, far.x), low(corner.y, a.y, b.y, far.y), low(corner.z, a.z, b.z, far.z)}, {high(corner.x, a.x, b.x, far.x), high(corner.y, a.y, b.y, far.y), high(corner.z, a.z, b.z, far.z)}};
}

WaterPrograms Waters::programs(SDL_GPUSampleCount samples, bool over_time) const {
    if (!any()) {
        return {};
    }
    const CardShader fragment = make_shader(device_, "water", kWaterFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 9, .uniforms = 3});
    return {water_pipeline(device_, "water", make_shader(device_, "water", kWaterVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 1}), fragment, samples, over_time),
            water_pipeline(device_, "water surface", make_shader(device_, "water surface", kSurfaceVert, SDL_GPU_SHADERSTAGE_VERTEX, {.uniforms = 2}), fragment, samples, over_time)};
}

std::uint64_t WatersInView::content() const {
    if (!any_in_view()) {
        return 0;
    }
    std::uint64_t sum = mixed(1, std::bit_cast<std::uint64_t>(seconds_));
    sum = mixed_bytes(sum, std::as_bytes(std::span(commands_)));
    for (const WaterSurface& one : seen_) {
        for (const double place : {one.corner.x, one.corner.y, one.corner.z}) {
            sum = mixed(sum, std::bit_cast<std::uint64_t>(place));
        }
        for (const Vec3 way : {one.along, one.across}) {
            sum = mixed(mixed(mixed(sum, std::bit_cast<std::uint32_t>(way.x)), std::bit_cast<std::uint32_t>(way.y)), std::bit_cast<std::uint32_t>(way.z));
        }
        sum = mixed(sum, static_cast<std::uint64_t>(one.water));
    }
    return sum;
}

Waters::Waters(SDL_GPUDevice* device, std::span<const Water> waters, SDL_GPUSampleCount samples, bool over_time) : device_(device), waters_(waters.begin(), waters.end()), programs_(programs(samples, over_time)) {
    const CardShader only_depths = make_shader(device_, "only depths", kNothingFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {});
    const auto bed = [&](const char* name, std::span<const std::uint32_t> vertex, const ShaderReads& reads) { return make_pipeline(device_, name, as_the_land(make_shader(device_, name, vertex, SDL_GPU_SHADERSTAGE_VERTEX, reads), only_depths)); };
    bed_ = bed("beds of the waters", kWorldVert, {.buffers = 3, .uniforms = 1});
    bed_of_shapes_ = bed("shapes in the waters", kShapeVert, {.buffers = 3, .uniforms = 2});
    bed_of_models_ = bed("models in the waters", kModelVert, {.buffers = 3, .uniforms = 2});
    SDL_GPUSamplerCreateInfo info{};
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    nearest_ = make_sampler(device_, "beds of the waters", info);
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    info.max_lod = 16;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    info.enable_anisotropy = true;  // water is mostly seen from the side, where a pixel covers a long strip of it
    info.max_anisotropy = 4;
    repeating_ = make_sampler(device_, "waves", info);
    wave_map_ = send_waves(device_);
}

CardTexture Waters::bed_picture(PictureSize scene) const {
    return make_texture(device_, "beds of the waters", kDepthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, scene.width, scene.height);
}

void WatersInView::lay(std::span<const WaterSurface> surfaces, double seconds) {
    laid_.assign(surfaces.begin(), surfaces.end());
    seconds_ = seconds;
}

void WatersInView::list(const CardParts& parts, const Camera& camera, std::span<const DrawItem> items) {
    commands_.clear();
    of_cells_ = 0;
    bed_runs_.clear();
    with_bed_.clear();
    seen_.clear();
    beds_end_ = kNever;
    if (!parts.waters->any()) {
        return;
    }
    std::ranges::copy_if(laid_, std::back_inserter(seen_), [&](const WaterSurface& one) {
        const auto [low, high] = box_of(one, camera.eye);
        return dot(one.corner - camera.eye, cross(one.along, one.across)) < 0 && camera.sees(low, high);
    });
    // Land in less detail has water that hides its bed (see Look::hides_ground). So before the nearest of it begins, one must not see
    // into the water any more, or a line would show there. Any land counts, not only water: it begins equally far away on all sides, so
    // the water does not change when the eye turns.
    float finest = std::numeric_limits<float>::max();
    const auto water_of = [&](const DrawItem& item) {
        const CardParts::Kept* const mesh = parts.kept.find(item.mesh);
        return mesh != nullptr && mesh->starts[CardParts::kWater + 1] > mesh->starts[CardParts::kWater] ? mesh : nullptr;
    };
    for (const DrawItem& item : items) {
        finest = water_of(item) != nullptr ? std::min(finest, item.cell) : finest;
    }
    for (std::uint32_t i = 0; i < items.size(); ++i) {
        const DrawItem& item = items[i];
        const Vec3 low = item.corner - camera.eye;
        const double edge = static_cast<double>(item.cell) * kSectionEdge;
        if (item.cell > finest) {
            const auto away = [&](float at) { return gap(static_cast<double>(at), static_cast<double>(at) + edge); };
            beds_end_ = std::min(beds_end_, static_cast<float>(std::hypot(away(low.x), away(low.y), away(low.z))));
        }
        const CardParts::Kept* const mesh = water_of(item);
        if (mesh == nullptr) {
            continue;
        }
        const std::uint32_t from = mesh->starts[CardParts::kWater], count = mesh->starts[CardParts::kWater + 1] - from;
        commands_.push_back({count * 6, 1, 0, static_cast<Sint32>((mesh->first + from) * 4), i});
        if (item.cell == finest) {
            // With those beside and below, where the banks may lie.
            const Int3 at{static_cast<int>(std::lround(item.corner.x / edge)), static_cast<int>(std::lround(item.corner.y / edge)), static_cast<int>(std::lround(item.corner.z / edge))};
            for (int n = 0; n < 18; ++n) {
                with_bed_.push_back({at.x + n % 3 - 1, at.y - n / 9, at.z + n / 3 % 3 - 1});
            }
        }
    }
    std::ranges::reverse(commands_);  // from far to near
    of_cells_ = commands_.size();
    find_beds(parts, items, static_cast<double>(finest) * kSectionEdge);
}

// What may lie behind the water, as far as one can see into it. `whole`: metres along a section of the finest water.
void WatersInView::find_beds(const CardParts& parts, std::span<const DrawItem> items, double whole) {
    if (with_bed_.empty() && seen_.empty()) {
        return;
    }
    const auto order = [](const Int3& a, const Int3& b) { return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z); };
    std::ranges::sort(with_bed_, order);
    const auto twice = std::ranges::unique(with_bed_);
    with_bed_.erase(twice.begin(), twice.end());
    sorted_.resize(parts.blocks.size());
    std::ranges::for_each(sorted_, [](auto& list) { list.clear(); });
    for (std::uint32_t i = 0; i < items.size(); ++i) {
        const DrawItem& item = items[i];
        const CardParts::Kept* const mesh = parts.kept.find(item.mesh);
        if (mesh == nullptr || mesh->starts[CardParts::kCutOut] == 0) {
            continue;
        }
        const double edge = static_cast<double>(item.cell) * kSectionEdge;
        bool lies_there = false;
        if (!with_bed_.empty() && edge <= whole) {
            const auto part = [&](double at) { return static_cast<int>(std::floor((at + edge / 2) / whole)); };
            lies_there = std::ranges::binary_search(with_bed_, Int3{part(item.corner.x), part(item.corner.y), part(item.corner.z)}, order);
        }
        for (const WaterSurface& one : seen_) {
            constexpr double kBeside = 8;  // metres
            const auto beside = [&](double corner, float along, float across, double low) {
                const double a = std::min(0.0, static_cast<double>(along)) + std::min(0.0, static_cast<double>(across)), b = std::max(0.0, static_cast<double>(along)) + std::max(0.0, static_cast<double>(across));
                return low < corner + b + kBeside && low + edge > corner + a - kBeside;
            };
            lies_there = lies_there || (beside(one.corner.x, one.along.x, one.across.x, item.corner.x) && beside(one.corner.z, one.along.z, one.across.z, item.corner.z));
        }
        if (lies_there) {
            sorted_[mesh->block].push_back({mesh->starts[CardParts::kCutOut] * 6, 1, 0, static_cast<Sint32>(mesh->first * 4), i});
        }
    }
    for (std::uint32_t block = 0; block < sorted_.size(); ++block) {
        if (!sorted_[block].empty()) {
            bed_runs_.push_back({block, static_cast<std::uint32_t>(commands_.size()), static_cast<std::uint32_t>(sorted_[block].size())});
            commands_.insert(commands_.end(), sorted_[block].begin(), sorted_[block].end());
        }
    }
}

void WatersInView::run(SDL_GPURenderPass* pass, const CardParts& parts, const CardView& view, std::span<const Run> runs) const {
    for (const Run& one : runs) {
        const std::array<SDL_GPUBuffer*, 3> read{parts.blocks[one.block].buffer.get(), view.places.get(), parts.materials.get()};
        SDL_BindGPUVertexStorageBuffers(pass, 0, read.data(), 3);
        SDL_DrawGPUIndexedPrimitivesIndirect(pass, view.commands.get(), (first_command_ + one.first) * static_cast<std::uint32_t>(sizeof(Command)), one.count);
    }
}

// The looks that go through a surface fill a pyramid with its tip in the eye. What lies outside of one of its four sides is never behind the water. A little wider, for
// where the edge of a surface cuts through a point of the picture. Water of cells has too many pieces for that: behind it all may lie.
bool WatersInView::may_hold(const Caster& ball, Place eye) const {
    const float far = ball.radius + 0.01F * length(ball.middle);
    return of_cells_ > 0 || std::ranges::any_of(seen_, [&](const WaterSurface& one) {
        const Vec3 a = one.corner - eye, b = a + one.along, c = b + one.across, d = a + one.across, middle = (a + c) * 0.5F;
        const auto within = [&](Vec3 from, Vec3 to) {
            const Vec3 side = cross(from, to);
            const float towards = dot(side, middle) < 0 ? -1.0F : 1.0F;
            return towards * dot(side, ball.middle) >= -far * length(side);
        };
        return within(a, b) && within(b, c) && within(c, d) && within(d, a);
    });
}

void WatersInView::draw_beds(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const CardView& view, Place eye, std::uint32_t first_command) {
    first_command_ = first_command, bed_triangles_ = 0;
    const bool shapes = view.shapes.any_in_view(), models = view.models.any_in_view(), water = any_in_view();
    bed_seen_ = water && (!bed_runs_.empty() || shapes || models);
    if (!bed_seen_) {
        return;
    }
    SDL_GPUDepthStencilTargetInfo target{};
    target.texture = beds_.get();
    target.clear_depth = 0;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    target.cycle = false;  // see draw_picture()
    const RenderPass pass(buffer, "beds of the waters", target);
    const SDL_GPUBufferBinding corners{parts.indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass.get(), &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_BindGPUGraphicsPipeline(pass.get(), parts.waters->bed_.get());
    run(pass.get(), parts, view, bed_runs_);
    if (shapes) {
        SDL_BindGPUGraphicsPipeline(pass.get(), parts.waters->bed_of_shapes_.get());
        bed_triangles_ = view.shapes.draw_depths(buffer, pass.get(), [&](const Caster& ball) { return may_hold(ball, eye); });
    }
    if (models) {
        SDL_BindGPUGraphicsPipeline(pass.get(), parts.waters->bed_of_models_.get());
        view.models.draw_depths(buffer, pass.get());
    }
}

void WatersInView::tell(SDL_GPUCommandBuffer* buffer, const Waters& all, Place eye, float ends_at) const {
    WaterFrame frame{};
    for (std::size_t i = 0; i < frame.waters.size(); ++i) {
        const Water& water = all.waters_[std::min(i, all.waters_.size() - 1)];
        WaterNumbers& to = frame.waters[i];
        to.colour = {water.red, water.green, water.blue, std::log(10.0F) / std::max(water.sees, 0.01F)};
        to.rough = {water.rough, 0, 0, 0};
        std::ranges::transform(places_of_waves(water, eye, seconds_), to.waves.begin(), [](const WavePlace& at) { return std::bit_cast<std::array<float, 4>>(at); });
    }
    frame.more = {ends_at, bed_seen_ ? 1.0F : 0.0F, 0, 0};
    SDL_PushGPUFragmentUniformData(buffer, 2, &frame, sizeof(frame));
}

void WatersInView::begin(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardParts& parts, const CardView& view, Place eye, PaneKind kind) const {
    const bool cells = kind == PaneKind::water_of_cells;
    const SDL_GPUTextureSamplerBinding of_sky{parts.sky_table.get(), parts.mixing.get()};
    const std::array<SDL_GPUTextureSamplerBinding, 2> pictures{{{parts.waters->wave_map_.get(), parts.waters->repeating_.get()}, {beds_.get(), parts.waters->nearest_.get()}}};
    SDL_BindGPUGraphicsPipeline(pass, (cells ? parts.waters->programs_.cells : parts.waters->programs_.surfaces).get());
    parts.bind_corners(pass);
    SDL_BindGPUFragmentSamplers(pass, 0, &of_sky, 1);
    view.shadows.bind(pass);
    parts.bind_mirrored_clouds(pass, 3);
    SDL_BindGPUFragmentSamplers(pass, 4, pictures.data(), pictures.size());
    parts.bind_mirror(view, pass, 6);
    tell(buffer, *parts.waters, eye, cells ? beds_end_ : kNever);
}

std::size_t WatersInView::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardParts& parts, const CardView& view, Place eye, const Pane& water) const {
    if (water.kind == PaneKind::water_of_cells) {
        const Run one{water.block, water.first, water.count};
        run(pass, parts, view, {&one, 1});
        return 1;
    }
    for (const WaterSurface& one : std::span(seen_).subspan(water.first, water.count)) {
        const SurfacePlace place{four(one.corner - eye, static_cast<float>(std::clamp<int>(one.water, 1, kMostWaters) - 1)), four(one.along, 0), four(one.across, 0)};
        SDL_PushGPUVertexUniformData(buffer, 1, &place, sizeof(place));
        SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    }
    return water.count;
}

}  // namespace engine
