#include "engine/card/card_painter.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/card/card_eye.hpp"
#include "engine/card/glow.hpp"
#include "engine/card/occlusion.hpp"
#include "engine/card/models.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/puffs.hpp"
#include "engine/card/shadows.hpp"
#include "engine/card/shapes.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/card/water.hpp"

namespace engine {

CardPainter::CardPainter(Card& card, int width, int height, int samples, Vec3 to_sun) : CardPainter(card, width, height, samples, daylight_at(to_sun)) {}

CardPainter::CardPainter(Card& card, int width, int height, int samples, const Daylight& day) : parts_(std::make_unique<Parts>(card)) {
    Parts& p = *parts_;
    p.wanted_samples = samples >= 8 ? SDL_GPU_SAMPLECOUNT_8 : samples >= 4 ? SDL_GPU_SAMPLECOUNT_4 : samples >= 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
    while (p.wanted_samples != SDL_GPU_SAMPLECOUNT_1 &&
           !(SDL_GPUTextureSupportsSampleCount(p.device, kLightFormat, p.wanted_samples) && SDL_GPUTextureSupportsSampleCount(p.device, kDepthFormat, p.wanted_samples))) {
        p.wanted_samples = static_cast<SDL_GPUSampleCount>(p.wanted_samples - 1);
    }
    p.samples = p.wanted_samples;
    p.make_pipelines();
    p.glow = std::make_unique<Glow>(p.device);
    p.eye = std::make_unique<CardEye>(p.device);
    p.use_daylight(day);
    p.shadows = std::make_unique<Shadows>(p.device);
    p.waters = std::make_unique<Waters>(p.device);
    p.models = std::make_unique<Models>(p.device, p.samples);
    p.shapes = std::make_unique<Shapes>(p.device, p.samples);
    p.surroundings = std::make_unique<Surroundings>(p.device);
    use_patterns({});
    p.lamps = std::make_unique<Lamps>(p.device);
    p.puffs = std::make_unique<Puffs>(p.device);
    p.lit_cells = std::make_unique<CardLitCells>(p.device);
    p.probes = std::make_unique<CardProbes>(p.device);
    p.index_up_to(1);
    p.resize(width, height);
}

CardPainter::~CardPainter() = default;

void CardPainter::draw(const Camera& camera, std::span<const DrawItem> items) {
    const Timed timed("draw");
    Parts& p = *parts_;
    if (p.smoother) {
        p.smoother->open(camera);
    }
    p.list_commands(camera, items);
    if (!p.materials && p.numbers.commands > 0) {
        throw std::logic_error("use_materials() comes before draw()");
    }
    if (!p.picture) {
        throw std::logic_error("there is no picture to draw into, since the last resize() failed");
    }
    p.step_clouds();
    Commands work(p.device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    {
        const Timed uploading("upload");
        p.flush(buffer);
        p.send_lists(buffer);
        const bool before = p.smoother && p.smoother->old_camera() != nullptr;
        p.models->send(buffer, before);
        p.shapes->send(buffer, camera, before);
        p.numbers.things_stiff = p.shapes->stiff();
        p.lamps->send(buffer, camera, p.shadows->light_lamps(p.lamps->all(), camera.eye));
        p.lit_cells->send(buffer);
        p.probes->send(buffer);
        p.puffs->send(buffer, camera, p.samples, p.smoother != nullptr);
        p.numbers.things_seen_before += p.models->old().known() + p.shapes->old().known();
        p.numbers.things_begun_anew += p.models->old().begun() + p.shapes->old().begun();
        p.send_flat(buffer);
        p.fill_debug(camera);
        p.send_debug(buffer);
    }
    p.shadows->draw(buffer, p, camera.eye);
    if (p.smoother) {
        p.changes += p.numbers.shadow_maps + p.numbers.lamp_shadow_maps;  // of the land, that are drawn anew for this picture
        p.smoother->begin(camera, p.content_of(camera));
    }
    p.finish_picture(buffer, camera, p.draw_world(buffer, camera));
    const Timed submitting("submit");
    p.shadows->handing_in();
    SDL_GPUFence* const fence = work.hand_in_with_fence("the graphics card did not take the picture");
    p.shadows->handed_in();
    p.eye->handed_in();
    if (p.smoother) {
        p.smoother->handed_in();
        if (p.occlusion) {
            p.occlusion->handed_in();
        }
        p.models->handed_in();
        p.shapes->handed_in();
        std::swap(p.seen_before, p.seen_now);
    }
    p.watch.handed_in(fence);
    p.drawn = true;
    if (p.overlay != nullptr) {
        p.overlay->handed_in();
    }
}

ModelHandle CardPainter::keep_model(const BoxModel& model) { return parts_->models->keep(model); }
void CardPainter::forget_model(ModelHandle model) { parts_->models->forget(model); }
void CardPainter::place_models(std::span<const ModelGroup> groups) { parts_->models->place(groups); }

ShapeHandle CardPainter::keep_shape(const Shape& shape) { return parts_->shapes->keep(shape); }
void CardPainter::forget_shape(ShapeHandle shape) { parts_->shapes->forget(shape); }
void CardPainter::change_shape(ShapeHandle shape, std::span<const ShapeCorner> corners) { parts_->shapes->change(shape, corners); }
TextureHandle CardPainter::keep_textures(std::span<const Image> layers) { return parts_->shapes->textures().keep(layers); }
TextureHandle CardPainter::keep_reliefs(std::span<const Relief> layers) { return parts_->shapes->textures().keep(layers); }
void CardPainter::forget_textures(TextureHandle textures) { parts_->shapes->textures().forget(textures); }
void CardPainter::place_shapes(std::span<const ShapeGroup> groups) { parts_->shapes->place(groups); }
void CardPainter::place_lamps(std::span<const Lamp> lamps) { parts_->lamps->place(lamps); }
void CardPainter::place_puffs(std::span<const Puff> puffs) { parts_->puffs->place(puffs); }
void CardPainter::light_cells(const LitCellsNews& news) {
    ++parts_->changes;
    parts_->lit_cells->take(news);
}
void CardPainter::throw_light(const LightProbes& light) {
    ++parts_->changes;
    parts_->probes->take(light);
}
void CardPainter::mirror_around(const std::optional<MirrorBox>& box) {
    ++parts_->changes;
    parts_->surroundings->use(box);
}
void CardPainter::use_daylight(const Daylight& day) {
    ++parts_->changes;
    parts_->use_daylight(day);
}
void CardPainter::lay_over(Overlay* overlay) const { parts_->overlay = overlay; }

void CardPainter::resize(int width, int height) { parts_->resize(width, height); }
int CardPainter::width() const { return parts_->width; }
int CardPainter::height() const { return parts_->height; }
double CardPainter::share() const { return parts_->share; }
int CardPainter::scene_width() const { return parts_->scene.width; }
int CardPainter::scene_height() const { return parts_->scene.height; }

void CardPainter::draw_share(double share, Enlarge how) {
    Parts& p = *parts_;
    if (!(share >= 0.5 && share <= 1)) {
        throw std::invalid_argument("the scene can be drawn with 0.5 to 1 of the pixels");
    }
    if (share != p.share || how != p.how) {
        p.share = share;
        p.how = how;
        p.resize(p.width, p.height);
    }
}

void CardPainter::shift_scene(float right, float down) { parts_->shift = {right, down}; }

void CardPainter::smooth_over_time(bool wanted) {
    Parts& p = *parts_;
    if (wanted == smooths_over_time()) {
        return;
    }
    SDL_GPUSampleCount samples = wanted ? SDL_GPU_SAMPLECOUNT_1 : p.wanted_samples;
    Parts::WorldPrograms programs = p.world_programs(samples, wanted);
    Models::Programs of_models = Models::programs(p.device, samples, wanted);
    Shapes::Programs of_shapes = Shapes::programs(p.device, samples, wanted);
    Waters::Programs of_waters = p.waters->programs(samples, wanted);
    std::unique_ptr<TimeSmoother> smoother = wanted ? std::make_unique<TimeSmoother>(p.device) : nullptr;
    const auto change = [&] {
        std::swap(p.samples, samples);
        std::swap(p.programs, programs);
        p.models->change(of_models);
        p.shapes->change(of_shapes);
        p.waters->change(of_waters);
        std::swap(p.smoother, smoother);
        p.resize(p.width, p.height);
    };
    try {
        change();
    } catch (...) {
        change();  // back again. If there is not even room for that any more, that is what the caller hears
        throw;
    }
}
void CardPainter::draw_mirrors(bool wanted) {
    parts_->changes += wanted != parts_->mirrors ? 1U : 0U;
    parts_->mirrors = wanted;
}
void CardPainter::draw_occlusion(bool wanted) {
    Parts& p = *parts_;
    if (wanted == (p.occlusion != nullptr)) {
        return;
    }
    ++p.changes;
    std::unique_ptr<Occlusion> made;
    if (wanted) {
        made = std::make_unique<Occlusion>(p.device);
        made->resize(p.scene);
    }
    p.occlusion = std::move(made);
}
bool CardPainter::smooths_over_time() const { return parts_->smoother != nullptr; }
int CardPainter::samples() const { return 1 << static_cast<int>(parts_->samples); }  // SDL counts 1, 2, 4 and 8 as 0, 1, 2 and 3
void CardPainter::forget_pictures() {
    parts_->eye->forget();
    if (parts_->smoother) {
        parts_->smoother->forget();
    }
}

const CardNumbers& CardPainter::numbers() const { return parts_->numbers; }
double CardPainter::seconds_until_done() const { return parts_->watch.seconds(); }

void CardPainter::put_on_top(const Flat& flat) {
    Parts& p = *parts_;
    if (!std::ranges::equal(p.flat, flat.boxes())) {
        p.flat.assign(flat.boxes().begin(), flat.boxes().end());
        p.flat_changed = true;
    }
}

void CardPainter::use_patterns(const Patterns& patterns) {
    Parts& p = *parts_;
    Textures& kept = p.shapes->textures();
    if (!patterns.reliefs.empty() && patterns.reliefs.size() != patterns.images.size()) {
        throw std::invalid_argument("patterns need a relief each, or none at all");
    }
    const Image none{1, 1, {188, 188, 188, 255}};  // half the light: it changes nothing
    const TextureHandle fresh = kept.keep(patterns.images.empty() ? std::span(&none, 1) : std::span(patterns.images));
    TextureHandle reliefs{};
    if (!patterns.reliefs.empty()) {
        try {
            reliefs = kept.keep(patterns.reliefs);
        } catch (...) {
            kept.forget(fresh);
            throw;
        }
    }
    for (const TextureHandle old : {std::exchange(p.patterns, fresh), std::exchange(p.pattern_reliefs, reliefs)}) {
        if (old != TextureHandle{}) {
            kept.forget(old);
        }
    }
    ++p.changes;
}

void CardPainter::use_waters(std::span<const Water> waters) {
    ++parts_->changes;
    parts_->waters->use(waters, parts_->samples, smooths_over_time(), parts_->scene);
}
void CardPainter::lay_waters(std::span<const WaterSurface> surfaces, double seconds) { parts_->waters->lay(surfaces, seconds); }

void CardPainter::draw_film(bool wanted) {
    ++parts_->changes;
    parts_->film = wanted;
}
void CardPainter::calm_curves(bool wanted) {
    ++parts_->changes;
    parts_->tight_curves = wanted;
}

void CardPainter::draw_glow(bool wanted) {
    Parts& p = *parts_;
    p.glow->use(wanted, p.eye->used(), p.scene);
    p.glows = wanted;
}

void CardPainter::adapt_eye(const std::optional<EyeRules>& eye) {
    Parts& p = *parts_;
    const bool before = p.eye->used();
    p.eye->use(eye);
    if (before != p.eye->used()) {
        p.glow->use(p.glows, p.eye->used(), p.scene);
    }
}
void CardPainter::let_pass(double seconds) { parts_->eye->let_pass(seconds); }

ShadowQuality CardPainter::shadows() const { return parts_->shadows->quality(); }
void CardPainter::draw_shadows(ShadowQuality quality) { parts_->shadows->use(quality); }
double CardPainter::coarse_casters_within() const { return parts_->shadows->coarse_casters_within(parts_->day.to_sun); }
void CardPainter::throw_shadows(std::span<const DrawItem> casters, std::span<const DrawItem> coarser) { parts_->shadows->throw_from(casters, coarser); }

void CardPainter::throw_moving_shadows(std::span<const DrawItem> casters) { parts_->shadows->throw_moving(casters); }

void CardPainter::show_edges(const std::optional<BoxEdges>& edges) { parts_->framed = edges; }

void CardPainter::show_lines(const DebugLines& lines) { parts_->debug_list.assign(lines.lines().begin(), lines.lines().end()); }

std::vector<std::uint8_t> CardPainter::rgb() {
    Parts& p = *parts_;
    if (!p.drawn) {
        throw std::logic_error("nothing has been drawn at this size yet");
    }
    const std::size_t pixels = static_cast<std::size_t>(p.width) * static_cast<std::size_t>(p.height);
    const CardTransfer way = make_transfer(p.device, "picture on its way back", SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, static_cast<std::uint32_t>(pixels * 4));
    Commands work(p.device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    SDL_GPUTextureRegion from{};
    from.texture = p.picture.get();
    from.w = static_cast<Uint32>(p.width);
    from.h = static_cast<Uint32>(p.height);
    from.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = way.get();
    SDL_DownloadFromGPUTexture(CopyPass(buffer, "fetch the picture").get(), &from, &to);
    SDL_GPUFence* const fence = work.hand_in_with_fence("the graphics card gave no picture");
    const bool done = SDL_WaitForGPUFences(p.device, true, &fence, 1);
    SDL_ReleaseGPUFence(p.device, fence);
    check(done, "the graphics card gave no picture");
    const auto* rgba = static_cast<const std::uint8_t*>(check(SDL_MapGPUTransferBuffer(p.device, way.get(), false), "the picture"));
    std::vector<std::uint8_t> out(pixels * 3);
    for (std::size_t i = 0; i < pixels; ++i) {
        std::copy_n(rgba + 4 * i, 3, out.data() + 3 * i);
    }
    SDL_UnmapGPUTransferBuffer(p.device, way.get());
    return out;
}

}  // namespace engine
