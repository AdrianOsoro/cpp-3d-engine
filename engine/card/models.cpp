#include "engine/card/models.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <tuple>

#include "engine/base/must.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kModelVert[] =
#include "model.vert.inc"
    ;
constexpr std::uint32_t kModelFrag[] =
#include "model.frag.inc"
    ;

constexpr std::uint32_t kGlassFrag[] =
#include "model_glass.frag.inc"
    ;

constexpr std::uint32_t kMovesVert[] =
#include "model_moves.vert.inc"
    ;
constexpr std::uint32_t kMovesFrag[] =
#include "model_moves.frag.inc"
    ;

constexpr std::uint32_t kCornersOfBox = 36;

using Word = std::array<std::uint32_t, 4>;  // see model.vert
struct Group {                              // the second uniform there
    std::uint32_t first_placement, first_thing, parts, colours;
    std::uint32_t palette, clear, unused1 = 0, unused2 = 0;
    std::array<float, 4> shift;
};
static_assert(sizeof(Group) == 3 * sizeof(Word));

Word word(Vec3 v, std::uint32_t last) { return {std::bit_cast<std::uint32_t>(v.x), std::bit_cast<std::uint32_t>(v.y), std::bit_cast<std::uint32_t>(v.z), last}; }

// A box round all the glass of a thing, which stands as the first part that has some.
Placement round_glass(const Models::Kept& model, std::span<const Placement> parts) {
    const Models::Kept::Glass& first = model.glass.front();
    const Placement into_first = into_box(parts[first.part], {-1, -1, -1}, {1, 1, 1});
    Vec3 low = first.low, high = first.high;
    for (const Models::Kept::Glass& glass : std::span(model.glass).subspan(1)) {
        for (unsigned corner = 0; corner < 8; ++corner) {
            const Vec3 at = into_first.put(parts[glass.part].put({(corner & 1U) != 0 ? glass.low.x : glass.high.x, (corner & 2U) != 0 ? glass.low.y : glass.high.y, (corner & 4U) != 0 ? glass.low.z : glass.high.z}));
            low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
            high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
        }
    }
    return into_box(parts[first.part], low, high);
}

}  // namespace

Models::Programs Models::programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time) {
    const CardShader corners = make_shader(device, "models", kModelVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 2});
    const CardShader sides = make_shader(device, "models", kModelFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = 2, .uniforms = 2});
    const CardShader glass = make_shader(device, "models of glass", kGlassFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = 2, .uniforms = 2});
    return {make_scene_pipeline(device, "models", corners, sides, Cover::whole, samples, over_time), make_scene_pipeline(device, "models of glass", corners, glass, Cover::clear, samples, over_time),
            over_time ? make_moving_pipeline(device, "models that move", make_shader(device, "models that move", kMovesVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 4, .uniforms = 2}),
                                             make_shader(device, "models that move", kMovesFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = 2, .uniforms = 3}), Cover::whole, samples)
                      : CardPipeline{}};
}

ModelHandle Models::keep(const BoxModel& model) {
    must_fit(model);
    std::vector<Word> words;
    words.reserve(model.boxes.size() * 3 + 2 * model.palette.size());
    for (const ModelBox& box : model.boxes) {
        words.push_back(word(box.low, box.part));
        words.push_back(word(box.high, 0));
        const auto two = [&](std::size_t side) { return std::uint32_t{box.colour[side]} | std::uint32_t{box.colour[side + 1]} << 16; };
        words.push_back({two(0), two(2), two(4), 0});
    }
    for (const Material& m : model.palette) {
        words.push_back(word({m.red, m.green, m.blue}, std::bit_cast<std::uint32_t>(m.opacity + (m.glows ? 2.0F : 0.0F))));
        words.push_back(word({m.rough, m.metal, 0}, 0));
    }
    Kept kept{.buffer = {}, .boxes = static_cast<std::uint32_t>(model.boxes.size()), .parts = static_cast<std::uint32_t>(model.parts.size()), .colours = static_cast<std::uint32_t>(model.colours),
              .variants = static_cast<std::uint32_t>(model.variants), .glass = {}, .around = {}};
    // Round those boxes of a part that are `wanted`. Its `low` is above its `high` if there are none.
    const auto box_round = [&](std::size_t part, const auto& wanted) {
        Vec3 low{1e30F, 1e30F, 1e30F}, high = low * -1;
        for (const ModelBox& box : model.boxes) {
            if (box.part == part && wanted(box)) {
                low = {std::min(low.x, box.low.x), std::min(low.y, box.low.y), std::min(low.z, box.low.z)};
                high = {std::max(high.x, box.high.x), std::max(high.y, box.high.y), std::max(high.z, box.high.z)};
            }
        }
        return std::pair{low, high};
    };
    const auto ball = [](std::pair<Vec3, Vec3> box) {  // or -1 if there is none
        const auto [low, high] = box;
        const Vec3 half = (high - low) * 0.5F;
        return low.x > high.x ? Caster{{}, -1} : Caster{(low + high) * 0.5F, std::sqrt(dot(half, half))};
    };
    // Of any variant: each has its own colours, one after another.
    const auto clear = [&](const ModelBox& box) {
        return std::ranges::any_of(box.colour, [&](std::size_t colour) {
            for (; colour < model.palette.size(); colour += model.colours) {
                if (model.palette[colour].opacity < 1) {
                    return true;
                }
            }
            return false;
        });
    };
    for (std::uint32_t part = 0; part < kept.parts; ++part) {
        kept.around.push_back(ball(box_round(part, [](const ModelBox&) { return true; })));
        if (const auto box = box_round(part, clear); box.first.x <= box.second.x) {
            kept.glass.push_back({part, ball(box), box.first, box.second});
        }
    }
    if (kept.boxes > 0) {
        kept.buffer = filled(device_, "model", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, std::as_bytes(std::span(words)));
    }
    return kept_.add(std::move(kept));
}

// The card may still be drawing with it: SDL keeps its memory until the last picture that uses it is finished.
void Models::forget(ModelHandle model) { ENGINE_SHOULD(kept_.remove(model)); }

void ModelsInView::place(std::span<const ModelGroup> groups) { groups_.assign(groups.begin(), groups.end()); }

std::uint64_t ModelsInView::content() const {
    std::uint64_t sum = groups_.size();
    for (const ModelGroup& group : groups_) {
        sum = mixed(mixed(sum, static_cast<std::uint32_t>(group.model)), group.only_shadow ? 1 : 0);
        sum = mixed_bytes(mixed_bytes(mixed_bytes(sum, std::as_bytes(group.placements)), std::as_bytes(group.variants)), std::as_bytes(group.who));
    }
    return sum;
}

void ModelsInView::send(SDL_GPUCommandBuffer* buffer, const Camera& camera, bool before) {
    old_.begin(before);
    shown_.clear();
    panes_.clear();
    casters_.clear();
    triangles_ = calls_ = 0;
    std::size_t placements = 0, things = 0;
    for (const ModelGroup& group : groups_) {
        const Models::Kept* const model = all_.find(group.model);
        if (model == nullptr || group.placements.size() != group.variants.size() * model->parts || (!group.who.empty() && group.who.size() != group.variants.size())) {
            throw std::invalid_argument("a group of models does not fit its model");
        }
        shown_.push_back({model, static_cast<std::uint32_t>(placements), static_cast<std::uint32_t>(things), static_cast<std::uint32_t>(group.variants.size()), group.only_shadow, all_.programs().moving && !group.who.empty()});
        placements += group.placements.size();
        things += group.variants.size();
    }
    if (placements == 0) {
        shown_.clear();
        return;
    }
    if (placements > placement_room_ || things > thing_room_) {
        const std::size_t more_placements = std::bit_ceil(std::max<std::size_t>(placements, 256)), more_things = std::bit_ceil(std::max<std::size_t>(things, 256));
        placement_room_ = thing_room_ = 0;  // until there is all of it: the card may refuse one, and the next picture must not count on it
        const auto placement_bytes = static_cast<std::uint32_t>(more_placements * sizeof(Placement)), thing_bytes = static_cast<std::uint32_t>(more_things * 4);
        placements_ = make_buffer(device_, "placements of models", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, placement_bytes);
        variants_ = make_buffer(device_, "variants of models", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, thing_bytes);
        way_ = make_transfer(device_, "models on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, placement_bytes + thing_bytes);
        placement_room_ = more_placements;
        thing_room_ = more_things;
    }
    const auto variants_from = static_cast<std::uint32_t>(placement_room_ * sizeof(Placement));
    // `true`: other memory, should the card still be fetching those of the last picture.
    auto* const to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"));
    for (std::size_t g = 0; g < groups_.size(); ++g) {
        const ModelGroup& group = groups_[g];
        const Shown& shown = shown_[g];
        if (group.variants.empty()) {
            continue;
        }
        if (shown.model->parts > 0) {
            std::memcpy(to + shown.first_placement * sizeof(Placement), group.placements.data(), group.placements.size_bytes());
        }
        for (std::uint32_t i = 0; i < shown.things; ++i) {
            const std::uint32_t variant = group.variants[i] % shown.model->variants;
            std::memcpy(to + variants_from + (shown.first_thing + i) * sizeof(variant), &variant, sizeof(variant));
        }
        for (std::uint32_t i = 0; !shown.model->glass.empty() && !shown.only_shadow && i < shown.things; ++i) {
            // All its glass is drawn at once, so its place is the middle of all: a bus has windows at both ends.
            Vec3 low{1e30F, 1e30F, 1e30F}, high = low * -1;
            const std::span<const Placement> parts = group.placements.subspan(std::size_t{i} * shown.model->parts, shown.model->parts);
            for (const auto& [part, glass, part_low, part_high] : shown.model->glass) {
                const Vec3 at = parts[part].put(glass.middle);
                low = {std::min(low.x, at.x - glass.radius), std::min(low.y, at.y - glass.radius), std::min(low.z, at.z - glass.radius)};
                high = {std::max(high.x, at.x + glass.radius), std::max(high.y, at.y + glass.radius), std::max(high.z, at.z + glass.radius)};
            }
            const Vec3 middle = (low + high) * 0.5F, half = (high - low) * 0.5F;
            const float radius = std::max({half.x, half.y, half.z}), far = 0.01F * std::sqrt(dot(middle, middle));  // the picture may be shifted by a part of a pixel
            if (camera.sees(low - Vec3{far, far, far}, high + Vec3{far, far, far})) {
                panes_.push_back({dot(middle, middle), static_cast<std::uint32_t>(g), i, middle, radius, round_glass(*shown.model, parts)});
            }
        }
    }
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    for (std::size_t g = 0; g < groups_.size(); ++g) {
        const std::vector<Caster>& around = shown_[g].model->around;
        for (std::size_t i = 0; i < groups_[g].placements.size(); ++i) {
            if (const Caster& part = around[i % around.size()]; part.radius >= 0) {
                casters_.push_back({groups_[g].placements[i].put(part.middle), part.radius});
            }
        }
    }
    std::ranges::sort(panes_, {}, [](const PlacedPane& pane) { return std::tuple(-pane.distance, pane.shown, pane.thing); });  // not stable_sort(), which asks the heap for room
    if (all_.programs().moving) {
        for (const ModelGroup& group : groups_) {
            const std::size_t parts = group.variants.empty() ? 0 : group.placements.size() / group.variants.size();
            for (std::size_t i = 0; i < group.variants.size(); ++i) {
                old_.add(group.who.empty() ? 0 : group.who[i], static_cast<std::uint32_t>(group.model), group.placements.subspan(i * parts, parts));
            }
        }
        old_.send(buffer);
    }
    const CopyPass pass(buffer, "send models");
    const SDL_GPUTransferBufferLocation from_placements{way_.get(), 0}, from_variants{way_.get(), variants_from};
    const SDL_GPUBufferRegion to_placements{placements_.get(), 0, static_cast<std::uint32_t>(placements * sizeof(Placement))}, to_variants{variants_.get(), 0, static_cast<std::uint32_t>(things * 4)};
    SDL_UploadToGPUBuffer(pass.get(), &from_placements, &to_placements, true);
    SDL_UploadToGPUBuffer(pass.get(), &from_variants, &to_variants, true);
}

std::size_t ModelsInView::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Shown& shown, std::uint32_t first, std::uint32_t count, bool clear, Vec3 shift) const {
    const Models::Kept& model = *shown.model;
    if (model.boxes == 0 || count == 0) {
        return 0;
    }
    const Group group{shown.first_placement + first * model.parts, shown.first_thing + first, model.parts, model.colours, model.boxes * 3, clear ? 1U : 0U, 0, 0, four(shift, 0)};
    SDL_PushGPUVertexUniformData(buffer, 1, &group, sizeof(group));
    const std::array<SDL_GPUBuffer*, 4> read{model.buffer.get(), placements_.get(), variants_.get(), old_.buffer()};
    SDL_BindGPUVertexStorageBuffers(pass, 0, read.data(), old_.buffer() == nullptr ? 3 : 4);
    SDL_DrawGPUPrimitives(pass, model.boxes * kCornersOfBox, count, 0, 0);
    return std::size_t{model.boxes} * (kCornersOfBox / 3) * count;
}

void ModelsInView::draw_solid(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) {
    if (shown_.empty()) {
        return;
    }
    const NamedWork work(buffer, "models");
    SDL_BindGPUGraphicsPipeline(pass, all_.programs().solid.get());
    for (const Shown& shown : shown_) {
        if (!shown.only_shadow && !shown.moves) {
            triangles_ += draw(buffer, pass, shown, 0, shown.things, false);
            ++calls_;
        }
    }
}

void ModelsInView::draw_moving(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) {
    const auto wanted = [](const Shown& shown) { return shown.moves && !shown.only_shadow; };
    if (std::ranges::none_of(shown_, wanted)) {
        return;
    }
    const NamedWork work(buffer, "models that move");
    SDL_BindGPUGraphicsPipeline(pass, all_.programs().moving.get());
    for (const Shown& shown : shown_) {
        if (wanted(shown)) {
            triangles_ += draw(buffer, pass, shown, 0, shown.things, false);
            ++calls_;
        }
    }
}

void ModelsInView::draw_clear(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, std::size_t first, std::size_t count) {
    const NamedWork work(buffer, "models of glass");
    SDL_BindGPUGraphicsPipeline(pass, all_.programs().clear.get());
    for (const PlacedPane& pane : std::span(panes_).subspan(first, count)) {
        triangles_ += draw(buffer, pass, shown_[pane.shown], pane.thing, 1, true);
        ++calls_;
    }
}

std::size_t ModelsInView::draw_shadows(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Vec3 shift) const {
    std::size_t triangles = 0;
    for (const Shown& shown : shown_) {
        triangles += draw(buffer, pass, shown, 0, shown.things, false, shift);
    }
    return triangles;
}

void ModelsInView::draw_depths(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) const {
    for (const Shown& shown : shown_) {
        if (!shown.only_shadow) {
            draw(buffer, pass, shown, 0, shown.things, false);
        }
    }
}

bool ModelsInView::any_in_view() const {
    return std::ranges::any_of(shown_, [](const Shown& shown) { return !shown.only_shadow; });
}

}  // namespace engine
