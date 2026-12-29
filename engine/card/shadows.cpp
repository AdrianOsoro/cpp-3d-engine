#include "engine/card/shadows.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace engine {

namespace {

constexpr std::uint32_t kShadowVert[] =
#include "shadow.vert.inc"
    ;
constexpr std::uint32_t kShadowFrag[] =
#include "shadow.frag.inc"
    ;
constexpr std::uint32_t kShadowCutOutFrag[] =
#include "shadow_cut_out.frag.inc"
    ;

constexpr auto kMapFormat = SDL_GPU_TEXTUREFORMAT_D16_UNORM;  // every card can draw and read it, and it is half as large as D32
constexpr double kHole = 1.0 / 8;                             // metres, see cut_out.frag
constexpr float kGrow = 0.04F;                                // of a texel, as in card_painter.cpp

struct Suns {  // see shadow.glsl
    std::array<float, 4> reach;
    std::array<std::array<float, 4>, kMostSunMaps> right, up, away, shift;
};
static_assert(sizeof(Suns) == 16 * (1 + 4 * kMostSunMaps));

Vec3 small(Place p) { return {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)}; }

CardPipeline map_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment) {
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex.get();
    info.fragment_shader = fragment.get();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;  // sides that face away from the sun are not even listed
    info.rasterizer_state.enable_depth_clip = false;          // what is nearer to the sun than the map begins counts as its beginning
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = kMapFormat;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    return make_pipeline(device, name, info);
}

// A bit for each Side that faces the sun.
unsigned lit_sides(Vec3 to_sun) {
    unsigned out = 0;
    for (const Side side : kSides) {
        const float along = axis_of(side) == 0 ? to_sun.x : axis_of(side) == 1 ? to_sun.y : to_sun.z;
        out |= (is_positive(side) ? along > 0 : along < 0) ? 1U << index_of(side) : 0U;
    }
    return out;
}

std::uint64_t mixed(std::uint64_t sum, std::uint64_t value) { return ((sum ^ value) * 0x9e3779b97f4a7c15U) ^ (sum >> 29); }

}  // namespace

Shadows::Shadows(SDL_GPUDevice* device) : device_(device) {
    const CardShader vertex = make_shader(device, "shadow", kShadowVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 2, .uniforms = 1});
    solid_ = map_pipeline(device, "shadow of solids", vertex, make_shader(device, "shadow of solids", kShadowFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}));
    cut_out_ = map_pipeline(device, "shadow with holes", vertex, make_shader(device, "shadow with holes", kShadowCutOutFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1}));
    SDL_GPUSamplerCreateInfo info{};
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_ = make_sampler(device, "shadow maps", info);
    use(ShadowQuality::off);
}

void Shadows::use(ShadowQuality quality) {
    if (maps_ && quality == quality_) {
        return;
    }
    const SunRules rules = sun_rules(quality);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = kMapFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = static_cast<Uint32>(rules.texels);  // without shadows one texel, because the programs want to be given something
    info.layer_count_or_depth = static_cast<Uint32>(std::max<std::size_t>(rules.maps, 1));
    info.num_levels = 1;
    maps_ = make_texture(device_, "shadow maps", info);  // for a moment both sets need room, so that the old one is still there if the card refuses
    quality_ = quality;
    rules_ = rules;
    turns_.forget_all();
    if (rules_.maps == 0) {
        casters_.clear();
        coarser_.clear();
    }
}

// The last map is looked at only beyond the one before it. A column of land that lies wholly nearer than that may be coarser in
// it, without its own faces ever being compared with that coarser form. (The eye may have moved a little since it was drawn.)
double Shadows::coarse_casters_within(Vec3 to_sun) const {
    if (rules_.maps < 2) {
        return 0;
    }
    const std::size_t last = rules_.maps - 1;
    return std::max(0.0, rules_.radius[last - 1] * kWhole - rules_.radius[last] * kMayMove[last]) / SunAxes(to_sun).stretch();
}

void Shadows::throw_from(std::span<const DrawItem> casters, std::span<const DrawItem> coarser) {
    if (rules_.maps == 0) {
        return;
    }
    // A mesh that has changed has another handle, so the same handle at the same place throws the same shadow.
    const auto take = [](std::vector<DrawItem>& to, std::span<const DrawItem> from) {
        const bool same = std::ranges::equal(to, from, [](const DrawItem& a, const DrawItem& b) { return a.mesh == b.mesh && a.corner == b.corner && a.cell == b.cell && a.skirts == b.skirts; });
        if (!same) {
            to.assign(from.begin(), from.end());
        }
        return same;
    };
    const bool same = take(casters_, casters), coarse_same = take(coarser_, coarser);
    if (!same || !coarse_same) {
        turns_.casters_changed();
    }
}

std::optional<std::uint64_t> Shadows::list_casters(const CardPainter::Parts& parts, const SunTurn& turn) {
    const bool last = turn.map + 1 == rules_.maps;
    const bool holes = rules_.texel(turn.map) < kHole;  // in a coarser map they would only flicker
    const std::size_t blocks = parts.blocks.size(), places_before = places_.size();
    sorted_.resize(2 * blocks);
    for (std::vector<Command>& list : sorted_) {
        list.clear();
    }
    const unsigned lit = lit_sides(turn.axes.to_sun);
    std::uint64_t sum = 1;
    for (const DrawItem& item : last ? coarser_ : casters_) {
        const CardPainter::Parts::Kept* const found = parts.kept.find(item.mesh);
        if (found == nullptr || found->starts.back() == 0 || !sun_map_sees(turn.axes, rules_, turn.map, turn.middle, item.corner, static_cast<double>(item.cell) * kSectionEdge)) {
            continue;
        }
        const CardPainter::Parts::Kept& mesh = *found;
        sum = mixed(mixed(sum, static_cast<std::uint32_t>(item.mesh)), item.skirts);
        const auto instance = static_cast<std::uint32_t>(places_.size());
        const Vec3 low = item.corner - turn.middle;
        places_.push_back({low.x, low.y, low.z, item.cell / kFine});
        const auto add_sides = [&](std::vector<Command>& list, std::size_t part, unsigned wanted) {
            for (std::size_t side = 0; side < 6; ++side) {
                const std::uint32_t from = mesh.starts[part + side], to = mesh.starts[part + side + 1];
                if (from < to && (wanted >> side & 1) != 0) {
                    list.push_back({(to - from) * 6, 1, 0, static_cast<Sint32>((mesh.first + from) * 4), instance});
                }
            }
        };
        add_sides(sorted_[mesh.block], CardPainter::Parts::kSolid, lit);
        add_sides(sorted_[mesh.block], CardPainter::Parts::kSkirts, lit & item.skirts);
        add_sides(sorted_[mesh.block + (holes ? blocks : 0)], CardPainter::Parts::kCutOut, lit);
    }
    if (!turn.moved && sum == drawn_from_[turn.map]) {
        places_.resize(places_before);
        return std::nullopt;
    }
    for (std::size_t i = 0; i < sorted_.size(); ++i) {
        if (!sorted_[i].empty()) {
            runs_.push_back({static_cast<std::uint32_t>(i % blocks), static_cast<std::uint32_t>(commands_.size()), static_cast<std::uint32_t>(sorted_[i].size()), i >= blocks});
            commands_.insert(commands_.end(), sorted_[i].begin(), sorted_[i].end());
        }
    }
    return sum;
}

void Shadows::draw(SDL_GPUCommandBuffer* buffer, CardPainter::Parts& parts, Place eye) {
    CardNumbers& numbers = parts.numbers;
    numbers.shadow_maps = numbers.shadow_triangles = 0;
    numbers.shadow_bytes = rules_.maps * static_cast<std::size_t>(rules_.texels) * static_cast<std::size_t>(rules_.texels) * 2;
    places_.clear();
    commands_.clear();
    runs_.clear();
    jobs_.clear();
    std::array<SunTurn, kMostSunMaps> turns;
    coming_ = turns_;
    const std::size_t count = coming_.next(SunAxes(parts.day.to_sun), rules_, eye, turns);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t from = runs_.size();
        if (const std::optional<std::uint64_t> listed = list_casters(parts, turns[i])) {
            jobs_.push_back({turns[i], *listed, from, runs_.size()});
        }
    }
    send_lists(buffer);
    for (const Job& job : jobs_) {
        draw_map(buffer, parts, job);
    }
    numbers.shadow_maps = jobs_.size();
    for (const Command& command : commands_) {
        numbers.shadow_triangles += command.num_indices / 3;
    }
}

void Shadows::send_lists(SDL_GPUCommandBuffer* buffer) {
    if (commands_.empty()) {
        return;
    }
    const auto grow = [&](CardBuffer& to, std::size_t& room, std::size_t needed, std::size_t size, const char* name, SDL_GPUBufferUsageFlags usage) {
        if (needed > room) {
            const std::size_t larger = std::bit_ceil(std::max<std::size_t>(needed, 4096));
            to = make_buffer(device_, name, usage, static_cast<std::uint32_t>(larger * size));
            room = larger;  // only now: the card may have refused
        }
    };
    grow(place_buffer_, place_room_, places_.size(), sizeof(PlaceOfSection), "places of what throws shadows", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    grow(command_buffer_, command_room_, commands_.size(), sizeof(Command), "draw commands of shadows", SDL_GPU_BUFFERUSAGE_INDIRECT);
    const auto place_bytes = static_cast<std::uint32_t>(places_.size() * sizeof(PlaceOfSection)), command_bytes = static_cast<std::uint32_t>(commands_.size() * sizeof(Command));
    if (place_bytes + command_bytes > way_room_) {
        const std::uint32_t larger = std::bit_ceil(place_bytes + command_bytes);
        way_ = make_transfer(device_, "lists of shadows on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, larger);
        way_room_ = larger;
    }
    auto* const to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"));
    std::memcpy(to, places_.data(), place_bytes);
    std::memcpy(to + place_bytes, commands_.data(), command_bytes);
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send what throws shadows");
    const SDL_GPUTransferBufferLocation from_places{way_.get(), 0}, from_commands{way_.get(), place_bytes};
    const SDL_GPUBufferRegion to_places{place_buffer_.get(), 0, place_bytes}, to_commands{command_buffer_.get(), 0, command_bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from_places, &to_places, true);
    SDL_UploadToGPUBuffer(pass.get(), &from_commands, &to_commands, true);
}

void Shadows::draw_map(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts, const Job& job) const {
    const Place middle = job.turn.middle, metres{std::floor(middle.x), std::floor(middle.y), std::floor(middle.z)};
    const auto radius = static_cast<float>(rules_.radius[job.turn.map]);
    const SunAxes& axes = job.turn.axes;
    const Frame frame{four(small(axes.right), radius),
                      four(small(axes.up), radius),
                      four(small(axes.away), radius * static_cast<float>(kDeep)),
                      {static_cast<std::int32_t>(metres.x), static_cast<std::int32_t>(metres.y), static_cast<std::int32_t>(metres.z), 0},
                      four(middle - metres, kGrow * static_cast<float>(rules_.texel(job.turn.map))),
                      {}, {}, {}, {}};  // these programs ask for no light
    SDL_PushGPUVertexUniformData(buffer, 0, &frame, sizeof(frame));
    SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
    SDL_GPUDepthStencilTargetInfo target{};
    target.texture = maps_.get();
    target.layer = static_cast<Uint8>(job.turn.map);
    target.clear_depth = 1;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    target.cycle = false;  // the other maps in it are still needed
    constexpr std::array<const char*, kMostSunMaps> kNames{"shadow map 1", "shadow map 2", "shadow map 3", "shadow map 4"};
    const RenderPass map(buffer, kNames[job.turn.map], target);
    SDL_GPURenderPass* const pass = map.get();
    const SDL_GPUBufferBinding corners{parts.indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass, &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    for (const Run& run : std::span(runs_).subspan(job.runs_from, job.runs_to - job.runs_from)) {
        SDL_BindGPUGraphicsPipeline(pass, run.cut_out ? cut_out_.get() : solid_.get());
        const std::array<SDL_GPUBuffer*, 2> read{parts.blocks[run.block].buffer.get(), place_buffer_.get()};
        SDL_BindGPUVertexStorageBuffers(pass, 0, read.data(), 2);
        SDL_DrawGPUIndexedPrimitivesIndirect(pass, command_buffer_.get(), run.first * static_cast<std::uint32_t>(sizeof(Command)), run.count);
    }
}

void Shadows::handing_in() {
    for (const Job& job : jobs_) {
        turns_.forget(job.turn.map);
    }
}

void Shadows::handed_in() {
    turns_ = coming_;
    for (const Job& job : jobs_) {
        drawn_from_[job.turn.map] = job.casters;
    }
}

void Shadows::tell_where(SDL_GPUCommandBuffer* buffer, Place eye) const {
    Suns suns{{static_cast<float>(kWhole), static_cast<float>(kGone), static_cast<float>(kDeep), static_cast<float>(rules_.maps)}, {}, {}, {}, {}};
    for (std::size_t i = 0; i < rules_.maps; ++i) {
        const SunTurns::Map& map = coming_.map(i);
        suns.right[i] = four(small(map.axes.right), 0);
        suns.up[i] = four(small(map.axes.up), map.axes.steep_right);
        suns.away[i] = four(small(map.axes.away), map.axes.steep_up);
        suns.shift[i] = four(small(map.axes.seen(*map.middle, eye)), static_cast<float>(rules_.radius[i]));
    }
    SDL_PushGPUFragmentUniformData(buffer, 1, &suns, sizeof(suns));
}

void Shadows::bind(SDL_GPURenderPass* pass) const {
    const SDL_GPUTextureSamplerBinding read{maps_.get(), sampler_.get()};
    SDL_BindGPUFragmentSamplers(pass, 1, &read, 1);
}

}  // namespace engine
