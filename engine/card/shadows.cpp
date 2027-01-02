#include "engine/card/shadows.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>

#include "engine/card/view_state.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/voxel/looks.hpp"  // only how large cells and sections are

namespace engine {

namespace {

// The edge of a shadow is as wide as the sun's disc makes it, for what moves so far above what its shadow falls on. Higher up the rim of it is cut off.
constexpr double kSoftUpTo = 80;  // metres
constexpr double kHole = 1.0 / 8;                             // metres, see cut_out.frag
constexpr int kBlock = 16;                                    // texels of the land's maps in a block of blocks_. Those of what moves have half as many texels, and blocks half as wide
constexpr float kGrow = 0.04F;                                // of a texel, as in draw_world.cpp

Vec3 small(Place p) { return {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)}; }

struct Cube {
    Place low;
    double edge;
};
Cube box_round(const Caster& ball, Place eye) { return {eye + (ball.middle - Vec3{ball.radius, ball.radius, ball.radius}), 2 * static_cast<double>(ball.radius)}; }

// A bit for each Side that faces the sun.
unsigned lit_sides(Vec3 to_sun) {
    unsigned out = 0;
    for (const Side side : kSides) {
        const float along = axis_of(side) == 0 ? to_sun.x : axis_of(side) == 1 ? to_sun.y : to_sun.z;
        out |= (is_positive(side) ? along > 0 : along < 0) ? 1U << index_of(side) : 0U;
    }
    return out;
}

}  // namespace

struct Shadows::Suns {  // see shadow.glsl
    std::array<float, 4> reach;
    std::array<std::array<float, 4>, kMostSunMaps + kMovingMaps> right, up, away, shift;  // first those of the land
    std::array<std::array<float, 4>, kMovingMaps> area;
    std::array<float, 4> wide;
};

Shadows::Shadows(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_ = make_sampler(device, "shadow maps", info);
    use(ShadowQuality::off);
}

void Shadows::use(ShadowQuality quality) {
    if (maps_ && quality == quality_) {
        return;
    }
    const SunRules rules = sun_rules(quality), moving_rules = moving_sun_rules(quality);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = kMapFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = static_cast<Uint32>(rules.texels);  // without shadows one texel, because the programs want to be given something
    info.layer_count_or_depth = static_cast<Uint32>(rules.maps + 1);  // one of them to draw on while the others are used
    info.num_levels = 1;
    // For a moment both sets need room, so that the old one is still there if the card refuses.
    CardTexture maps = make_texture(device_, "shadow maps", info);
    SDL_GPUTextureCreateInfo small = info;
    small.format = kBlocksFormat;
    small.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    small.width = small.height = static_cast<Uint32>(std::max(rules.texels / kBlock, 1));
    small.layer_count_or_depth = static_cast<Uint32>(kMostSunMaps + 1 + kMovingMaps);
    CardTexture blocks = make_texture(device_, "blocks of shadow maps", small);
    moving_maps_ = make_moving_maps(moving_rules, room_for_lamps_);
    maps_ = std::move(maps);
    blocks_ = std::move(blocks);
    quality_ = quality;
    rules_ = rules;
    moving_rules_ = moving_rules;
    now_ = {};
    lamp_sheets_ = {};
    for (std::size_t i = 0; i < kMostSunMaps; ++i) {
        now_.shown[i].sheet = static_cast<std::uint8_t>(i);
    }
    if (rules_.maps == 0) {
        casters_.clear();
        coarser_.clear();
        moving_.clear();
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
        now_.turns.casters_changed();
    }
}

void Shadows::throw_moving(std::span<const DrawItem> casters) {
    if (rules_.maps > 0) {
        moving_.assign(casters.begin(), casters.end());
    }
}

std::uint64_t Shadows::content() const {
    std::uint64_t sum = static_cast<std::uint64_t>(quality_);
    for (const DrawItem& item : moving_) {
        sum = mixed(sum, static_cast<std::uint32_t>(item.mesh));
        for (const double place : {item.corner.x, item.corner.y, item.corner.z, static_cast<double>(item.cell)}) {
            sum = mixed(sum, std::bit_cast<std::uint64_t>(place));
        }
    }
    return sum;
}

std::uint64_t Shadows::find_casters(const CardParts& parts, const SunTurn& turn) {
    found_.clear();
    std::uint64_t sum = mixed(1, staying_);
    for (const DrawItem& item : turn.map + 1 == rules_.maps ? coarser_ : casters_) {
        const CardParts::Kept* const mesh = parts.kept.find(item.mesh);
        if (mesh != nullptr && mesh->starts.back() > 0 && sun_map_sees(turn.axes, rules_, turn.map, turn.middle, item.corner, static_cast<double>(item.cell) * kSectionEdge)) {
            sum = mixed(mixed(sum, static_cast<std::uint32_t>(item.mesh)), item.skirts);
            for (const double place : {item.corner.x, item.corner.y, item.corner.z, static_cast<double>(item.cell)}) {
                sum = mixed(sum, std::bit_cast<std::uint64_t>(place));
            }
            found_.push_back(item);
        }
    }
    return sum;
}

std::size_t Shadows::list(const CardParts& parts, const SunTurn& turn, std::span<const DrawItem> casters, std::size_t next, std::size_t triangles) {
    const bool holes = rules_.texel(turn.map) < kHole;  // in a coarser map they would only flicker
    const std::size_t blocks = parts.blocks.size();
    sorted_.resize(2 * blocks);
    for (std::vector<Command>& list : sorted_) {
        list.clear();
    }
    const unsigned lit = lit_sides(turn.axes.to_sun);
    std::size_t listed = 0;
    for (; next < casters.size() && listed < triangles; ++next) {
        const DrawItem& item = casters[next];
        listed += sort_in(parts, item, turn.middle, lit, holes);
    }
    list_sorted(blocks);
    return next;
}

std::size_t Shadows::sort_in(const CardParts& parts, const DrawItem& item, Place middle, unsigned sides, bool holes) {
    const CardParts::Kept* const found = parts.kept.find(item.mesh);
    if (found == nullptr) {
        return 0;
    }
    const CardParts::Kept& mesh = *found;
    const auto instance = static_cast<std::uint32_t>(places_.size());
    const Vec3 low = item.corner - middle;
    places_.push_back({low.x, low.y, low.z, item.cell / kFine});
    std::size_t listed = 0;
    const auto add_sides = [&](std::vector<Command>& list, std::size_t part, unsigned wanted) {
        for (std::size_t side = 0; side < 6; ++side) {
            const std::uint32_t from = mesh.starts[part + side], to = mesh.starts[part + side + 1];
            if (from < to && (wanted >> side & 1) != 0) {
                list.push_back({(to - from) * 6, 1, 0, static_cast<Sint32>((mesh.first + from) * 4), instance});
                listed += std::size_t{to - from} * 2;
            }
        }
    };
    add_sides(sorted_[mesh.block], CardParts::kSolid, sides);
    add_sides(sorted_[mesh.block], CardParts::kSkirts, sides & item.skirts);
    add_sides(sorted_[mesh.block + (holes ? parts.blocks.size() : 0)], CardParts::kCutOut, sides);
    return listed;
}

void Shadows::list_sorted(std::size_t blocks) {
    for (std::size_t i = 0; i < sorted_.size(); ++i) {
        if (!sorted_[i].empty()) {
            runs_.push_back({static_cast<std::uint32_t>(i % blocks), static_cast<std::uint32_t>(commands_.size()), static_cast<std::uint32_t>(sorted_[i].size()), i >= blocks});
            commands_.insert(commands_.end(), sorted_[i].begin(), sorted_[i].end());
        }
    }
}

void Shadows::draw(SDL_GPUCommandBuffer* buffer, const CardParts& parts, CardView& view, Place eye) {
    CardNumbers& numbers = view.numbers;
    const auto texels = static_cast<std::size_t>(rules_.texels);
    numbers.shadow_maps = numbers.moving_shadow_maps = numbers.lamp_shadow_maps = numbers.shadow_triangles = 0;
    const auto moving_texels = static_cast<std::size_t>(moving_rules_.texels);
    numbers.shadow_bytes = rules_.maps == 0 ? 0 : (rules_.maps + 1) * texels * texels * 2 + (moving_rules_.maps + (room_for_lamps_ ? kShadowedLamps : 0)) * moving_texels * moving_texels * 2 + (kMostSunMaps + 1 + kMovingMaps) * (texels / kBlock) * (texels / kBlock) * 4;
    places_.clear();
    commands_.clear();
    runs_.clear();
    jobs_.clear();
    if (open_ && now_.making) {  // the card refused the last picture, so nobody knows what is on the spare sheet
        now_.turns.forget(now_.making->turn.map);
        now_.making.reset();
    }
    if (open_) {
        for (LampSheet& sheet : lamp_sheets_) {
            sheet.casters = 0;
        }
    }
    open_ = true;
    if (staying_ != view.shapes.staying()) {
        staying_ = view.shapes.staying();
        now_.turns.casters_changed();
    }
    coming_ = now_;
    std::array<SunTurn, kMostSunMaps> turns;
    const std::size_t count = coming_.turns.next(SunAxes(parts.day.to_sun), rules_, eye, turns, coming_.making.has_value());
    for (const SunTurn& turn : std::span(turns).first(count)) {
        Shown& shown = coming_.shown[turn.map];
        const std::uint64_t sum = find_casters(parts, turn);
        if (turn.at_once) {
            if (coming_.making && coming_.making->turn.map == turn.map) {
                coming_.making.reset();
            }
            const std::size_t from = runs_.size();
            list(parts, turn, found_, 0, SIZE_MAX);
            jobs_.push_back({turn, shown.sheet, true, false, staying_ != 0, from, runs_.size()});
            shown = {turn.axes, turn.middle, shown.sheet, sum};
            ++numbers.shadow_maps;
        } else if (turn.moved || sum != shown.casters) {
            coming_.making = Making{.turn = turn, .casters = sum};
            std::swap(making_from_, found_);
        }
    }
    numbers.shadow_maps += draw_portion(parts, eye) ? 1 : 0;
    const std::size_t of_land = jobs_.size();
    draw_moving(parts, view, eye);
    numbers.moving_shadow_maps = jobs_.size() - of_land;
    list_lamps(parts, view, eye);
    send_lists(buffer);
    for (const Job& job : jobs_) {
        numbers.shadow_triangles += draw_map(buffer, parts, view, job, eye);
        if (job.whole) {
            note_blocks(buffer, parts, job);
        }
    }
    for (std::size_t sheet = 0; sheet < lamp_sheets_.size(); ++sheet) {
        if (lamp_sheets_[sheet].draws) {
            numbers.shadow_triangles += draw_lamp(buffer, parts, view, sheet, eye);
            ++numbers.lamp_shadow_maps;
        }
    }
    for (const Command& command : commands_) {
        numbers.shadow_triangles += command.num_indices / 3;
    }
}

void Shadows::draw_moving(const CardParts& parts, const CardView& view, Place eye) {
    moving_now_ = {};
    const std::array<std::span<const Caster>, 2> models{view.models.casters(), view.shapes.casters()};
    if (moving_.empty() && models[0].empty() && models[1].empty()) {
        return;
    }
    moving_axes_ = SunAxes(parts.day.to_sun);
    const SunAxes& axes = moving_axes_;
    const double widened = kSoftUpTo * static_cast<double>(kSunWide) * axes.stretch() * axes.stretch();
    for (std::size_t map = 0; map < moving_rules_.maps; ++map) {
        const double margin = 3 * moving_rules_.texel(map) + widened;
        Moving& now = moving_now_[map];
        now.middle = sun_map_middle(axes, moving_rules_, map, eye);
        found_.clear();
        for (const DrawItem& item : moving_) {
            const double edge = static_cast<double>(item.cell) * kSectionEdge;
            const CardParts::Kept* const mesh = parts.kept.find(item.mesh);
            if (mesh != nullptr && mesh->starts.back() > 0 && sun_map_sees(axes, moving_rules_, map, now.middle, item.corner, edge)) {
                found_.push_back(item);
                add_to_area(now.area, axes, eye, item.corner, edge, margin);
            }
        }
        bool any_model = false;
        for (const std::span<const Caster> balls : models) {
            for (const Caster& ball : balls) {
                const auto [low, edge] = box_round(ball, eye);
                if (!ball.stays && sun_map_sees(axes, moving_rules_, map, now.middle, low, edge)) {
                    any_model = true;
                    add_to_area(now.area, axes, eye, low, edge, margin);
                }
            }
        }
        if (!found_.empty() || any_model) {
            const SunTurn turn{.map = map, .axes = axes, .middle = now.middle};
            const std::size_t from = runs_.size();
            list(parts, turn, found_, 0, SIZE_MAX);
            jobs_.push_back({turn, static_cast<std::uint8_t>(map), true, true, any_model, from, runs_.size()});
        }
    }
}

bool Shadows::draw_portion(const CardParts& parts, Place eye) {
    if (!coming_.making) {
        return false;
    }
    Making& making = *coming_.making;
    const std::size_t map = making.turn.map;
    Shown& shown = coming_.shown[map];
    const bool hurry = sun_map_left(shown.axes, rules_, map, shown.middle, eye) > 1;  // the old map will not do any longer
    if (!jobs_.empty() && !hurry) {
        return false;  // this picture has enough to do
    }
    // Some of the land may have been replaced since the map was begun, and would leave a hole in the shadow. Then it is begun anew. But
    // not for ever: while much is loading a hole for a few pictures is better than an old map.
    constexpr int kMostBegun = 3;
    const auto gone = [&](const DrawItem& item) { return parts.kept.find(item.mesh) == nullptr; };
    if (making.begun < kMostBegun && std::ranges::any_of(std::span(making_from_).subspan(making.next), gone)) {
        making.casters = find_casters(parts, making.turn);
        std::swap(making_from_, found_);
        making.next = 0;
        ++making.begun;
    }
    const std::size_t from = runs_.size();
    const bool begins = making.next == 0;
    making.next = list(parts, making.turn, making_from_, making.next, hurry ? SIZE_MAX : kPortion[map]);
    jobs_.push_back({making.turn, coming_.spare, begins, false, begins && staying_ != 0, from, runs_.size(), making.next == making_from_.size()});
    if (making.next < making_from_.size()) {
        return false;
    }
    shown = {making.turn.axes, making.turn.middle, std::exchange(coming_.spare, shown.sheet), making.casters};
    coming_.making.reset();
    return true;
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

std::size_t Shadows::draw_map(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const CardView& view, const Job& job, Place eye) const {
    const Place middle = job.turn.middle, metres{std::floor(middle.x), std::floor(middle.y), std::floor(middle.z)};
    const SunRules& rules = job.moving ? moving_rules_ : rules_;
    const auto radius = static_cast<float>(rules.radius[job.turn.map]);
    const SunAxes& axes = job.turn.axes;
    const FrameUniform frame{four(small(axes.right), radius),
                      four(small(axes.up), radius),
                      four(small(axes.away), radius * static_cast<float>(kDeep)),
                      whole_metres(metres, 0),
                      four(middle - metres, kGrow * static_cast<float>(rules.texel(job.turn.map))),
                      {}, {}, {}, {}, {}, {}, {}, {}, {}};  // these programs ask for no light
    SDL_PushGPUVertexUniformData(buffer, 0, &frame, sizeof(frame));
    SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
    SDL_GPUDepthStencilTargetInfo target{};
    target.texture = job.moving ? moving_maps_.get() : maps_.get();
    target.layer = job.sheet;
    target.clear_depth = 1;
    target.load_op = job.begins ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    target.cycle = false;  // the other maps in it are still needed
    constexpr std::array<const char*, kMostSunMaps> kNames{"shadow map 1", "shadow map 2", "shadow map 3", "shadow map 4"};
    constexpr std::array<const char*, kMovingMaps> kMovingNames{"moving shadows 1", "moving shadows 2", "moving shadows 3"};
    const RenderPass map(buffer, job.moving ? kMovingNames[job.turn.map] : kNames[job.turn.map], target);
    SDL_GPURenderPass* const pass = map.get();
    draw_runs(pass, parts, job.runs_from, job.runs_to, false);
    if (!job.models) {
        return 0;
    }
    SDL_BindGPUGraphicsPipeline(pass, parts.shadow_programs->of_sun.models.get());
    const std::size_t of_models = job.moving ? view.models.draw_shadows(buffer, pass, eye - middle) : 0;
    return of_models + view.shapes.draw_shadows(buffer, pass, parts.shadow_programs->of_sun, eye - middle, job.moving ? ShapesInView::Which::others : ShapesInView::Which::staying, [&](const Caster& ball) {
        const auto [low, edge] = box_round(ball, eye);
        return sun_map_sees(axes, rules, job.turn.map, middle, low, edge);
    }, ShapesInView::allowed_of_sun(static_cast<float>(rules.texel(job.turn.map))));
}

void Shadows::note_blocks(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const Job& job) const {
    SDL_GPUColorTargetInfo target{};
    target.texture = blocks_.get();
    target.layer_or_depth_plane = job.sheet + (job.moving ? static_cast<Uint32>(kMostSunMaps + 1) : 0U);
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    const std::array<std::int32_t, 4> which{job.sheet, job.moving ? kBlock / 2 : kBlock, 0, 0};
    SDL_PushGPUFragmentUniformData(buffer, 0, which.data(), sizeof(which));
    const RenderPass pass(buffer, "blocks of a shadow map", target);
    SDL_BindGPUGraphicsPipeline(pass.get(), parts.shadow_programs->blocks.get());
    const SDL_GPUTextureSamplerBinding read{job.moving ? moving_maps_.get() : maps_.get(), sampler_.get()};
    SDL_BindGPUFragmentSamplers(pass.get(), 0, &read, 1);
    SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
}

void Shadows::draw_runs(SDL_GPURenderPass* pass, const CardParts& parts, std::size_t from, std::size_t to, bool of_lamp) const {
    const ShadowPrograms& programs = of_lamp ? parts.shadow_programs->of_lamps : parts.shadow_programs->of_sun;
    const SDL_GPUBufferBinding corners{parts.indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass, &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    for (const Run& run : std::span(runs_).subspan(from, to - from)) {
        SDL_BindGPUGraphicsPipeline(pass, run.cut_out ? programs.cut_out.get() : programs.solid.get());
        const std::array<SDL_GPUBuffer*, 2> read{parts.blocks[run.block].buffer.get(), place_buffer_.get()};
        SDL_BindGPUVertexStorageBuffers(pass, 0, read.data(), 2);
        SDL_DrawGPUIndexedPrimitivesIndirect(pass, command_buffer_.get(), run.first * static_cast<std::uint32_t>(sizeof(Command)), run.count);
    }
}

void Shadows::handing_in() {
    for (const Job& job : jobs_) {
        if (!job.moving && job.turn.at_once) {  // the others are drawn on the spare sheet
            now_.turns.forget(job.turn.map);
        }
    }
}

void Shadows::handed_in() {
    now_ = coming_;
    open_ = false;
}

Shadows::Suns Shadows::suns_from(Place eye, float wide, float turn) const {
    static_assert(sizeof(Suns) == 16 * (1 + 4 * (kMostSunMaps + kMovingMaps) + kMovingMaps + 1));
    Suns suns{{static_cast<float>(kWhole), static_cast<float>(kGone), static_cast<float>(kDeep), static_cast<float>(rules_.maps)}, {}, {}, {}, {}, {}, {wide, turn, 0, 0}};
    for (std::size_t i = 0; i < rules_.maps; ++i) {
        const Shown& map = coming_.shown[i];
        suns.right[i] = four(small(map.axes.right), map.sheet);
        suns.up[i] = four(small(map.axes.up), map.axes.steep_right);
        suns.away[i] = four(small(map.axes.away), map.axes.steep_up);
        suns.shift[i] = four(small(map.axes.seen(map.middle, eye)), static_cast<float>(rules_.radius[i]));
    }
    const SunAxes& axes = moving_axes_;
    for (std::size_t map = 0; map < moving_rules_.maps; ++map) {
        const Moving& now = moving_now_[map];
        const std::size_t i = kMostSunMaps + map;
        suns.right[i] = four(small(axes.right), static_cast<float>(map));
        suns.up[i] = four(small(axes.up), axes.steep_right);
        suns.away[i] = four(small(axes.away), axes.steep_up);
        suns.shift[i] = four(small(axes.seen(now.middle, eye)), static_cast<float>(moving_rules_.radius[map]));
        suns.area[map] = {now.area.low[0], now.area.low[1], now.area.high[0], now.area.high[1]};
    }
    return suns;
}

void Shadows::tell_where(SDL_GPUCommandBuffer* buffer, Place eye, float wide, float turn) const {
    const Suns suns = suns_from(eye, wide, turn);
    SDL_PushGPUFragmentUniformData(buffer, 1, &suns, sizeof(suns));
}

void Shadows::tell_corners_where(SDL_GPUCommandBuffer* buffer, Place eye) const {
    const Suns suns = suns_from(eye, 0, 0);
    SDL_PushGPUVertexUniformData(buffer, 1, &suns, sizeof(suns));
}

void Shadows::bind(SDL_GPURenderPass* pass) const {
    const std::array<SDL_GPUTextureSamplerBinding, 2> read{{{maps_.get(), sampler_.get()}, {moving_maps_.get(), sampler_.get()}}};
    SDL_BindGPUFragmentSamplers(pass, 1, read.data(), 2);
}

void Shadows::bind_blocks(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{blocks_.get(), sampler_.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

void Shadows::bind_for_corners(SDL_GPURenderPass* pass) const {
    const std::array<SDL_GPUTextureSamplerBinding, 2> read{{{maps_.get(), sampler_.get()}, {moving_maps_.get(), sampler_.get()}}};
    SDL_BindGPUVertexSamplers(pass, 0, read.data(), 2);
}

}  // namespace engine
