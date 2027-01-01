#include "engine/card/card_painter.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"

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
    p.glow_programs = std::make_unique<GlowPrograms>(p.device);
    p.use_daylight(day);
    p.shadow_programs = std::make_unique<AllShadowPrograms>(p.device);
    p.puff_programs = std::make_unique<PuffPrograms>();
    p.waters = std::make_unique<Waters>(p.device);
    p.models = std::make_unique<Models>(p.device, p.samples);
    p.shapes = std::make_unique<Shapes>(p.device, p.samples);
    p.surroundings = std::make_unique<Surroundings>(p.device);
    use_patterns({});
    p.lit_cells = std::make_unique<CardLitCells>(p.device);
    p.probes = std::make_unique<CardProbes>(p.device);
    p.index_up_to(1);
    p.views.push_back({kFirstView, p.new_view(width, height)});
    p.first_view = p.view_in_use = p.views.front().state.get();
}

CardPainter::ViewState::ViewState(Parts& parts) : glow(parts.device), eye(parts.device), shadows(parts.device), lamps(parts.device), models(parts.device, *parts.models), shapes(parts.device, *parts.shapes), puffs(parts.device) {}

CardPainter::~CardPainter() = default;

std::unique_ptr<CardPainter::ViewState> CardPainter::Parts::new_view(int wide, int high) {
    auto made = std::make_unique<ViewState>(*this);
    if (smooths) {
        made->smoother = std::make_unique<TimeSmoother>(device);
    }
    resize(*made, wide, high);
    return made;
}

void CardPainter::begin_view(ViewId view, int width, int height) {
    Parts& p = *parts_;
    if (std::ranges::contains(p.views, view, &Parts::View::id)) {
        throw std::invalid_argument("a view with this number has begun already");
    }
    p.views.push_back({view, p.new_view(width, height)});
}

void CardPainter::use_view(ViewId view) {
    const auto found = std::ranges::find(parts_->views, view, &Parts::View::id);
    if (found == parts_->views.end()) {
        throw std::invalid_argument("no view with this number has begun");
    }
    parts_->view_in_use = found->state.get();
}

ViewId CardPainter::view() const {
    return std::ranges::find(parts_->views, parts_->view_in_use, [](const Parts::View& one) { return one.state.get(); })->id;
}

// The card may still be drawing it: SDL keeps its memory until the last picture that uses it is finished.
void CardPainter::forget_view(ViewId view) {
    Parts& p = *parts_;
    const auto found = std::ranges::find(p.views, view, &Parts::View::id);
    if (view == kFirstView || found == p.views.end()) {
        throw std::invalid_argument(view == kFirstView ? "the first view stays" : "no view with this number has begun");
    }
    if (p.view_in_use == found->state.get()) {
        p.view_in_use = p.first_view;
    }
    p.views.erase(found);
}

bool CardPainter::Parts::begin_picture(ViewState& view) {
    const bool begins = view.frame == frame_number;
    frame_number += begins ? 1U : 0U;
    view.frame = frame_number;
    return begins;
}

void CardPainter::draw(const Camera& camera, std::span<const DrawItem> items) {
    const Timed timed("draw");
    Parts& p = *parts_;
    ViewState& view = *p.view_in_use;
    if (view.smoother) {
        view.smoother->open(camera);
    }
    p.list_commands(view, camera, items);
    if (!p.materials && view.numbers.commands > 0) {
        throw std::logic_error("use_materials() comes before draw()");
    }
    if (!view.picture) {
        throw std::logic_error("there is no picture to draw into, since the last resize() failed");
    }
    const bool new_frame = p.begin_picture(view);
    if (new_frame) {
        p.step_clouds(view);
    }
    Commands work(p.device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    {
        const Timed uploading("upload");
        p.flush(buffer);
        p.send_lists(view, buffer);
        const bool before = view.smoother && view.smoother->old_camera() != nullptr;
        view.models.send(buffer, before);
        view.shapes.send(buffer, camera, before);
        view.numbers.things_stiff = view.shapes.stiff();
        view.lamps.send(buffer, camera, view.shadows.light_lamps(view.lamps.all(), camera.eye));
        p.lit_cells->send(buffer);
        p.probes->send(buffer);
        view.puffs.send(buffer, *p.puff_programs, camera, p.samples, view.smoother != nullptr);
        view.numbers.things_seen_before += view.models.old().known() + view.shapes.old().known();
        view.numbers.things_begun_anew += view.models.old().begun() + view.shapes.old().begun();
        p.send_flat(view, buffer);
        p.fill_debug(view, camera);
        p.send_debug(view, buffer);
    }
    view.shadows.draw(buffer, p, view, camera.eye);
    if (view.smoother) {
        view.changes += view.numbers.shadow_maps + view.numbers.lamp_shadow_maps;  // of the land, that are drawn anew for this picture
        view.smoother->begin(camera, p.content_of(view, camera));
    }
    p.finish_picture(view, buffer, camera, p.draw_world(view, buffer, camera, new_frame));
    const Timed submitting("submit");
    view.shadows.handing_in();
    SDL_GPUFence* const fence = work.hand_in_with_fence("the graphics card did not take the picture");
    view.shadows.handed_in();
    view.eye.handed_in();
    if (view.smoother) {
        view.smoother->handed_in();
        if (view.occlusion) {
            view.occlusion->handed_in();
        }
        view.models.handed_in();
        view.shapes.handed_in();
        std::swap(view.seen_before, view.seen_now);
    }
    p.watch.handed_in(fence);
    view.drawn = true;
    if (view.overlay != nullptr) {
        view.overlay->handed_in();
    }
}

ModelHandle CardPainter::keep_model(const BoxModel& model) { return parts_->models->keep(model); }
void CardPainter::forget_model(ModelHandle model) { parts_->models->forget(model); }
void CardPainter::place_models(std::span<const ModelGroup> groups) { parts_->view_in_use->models.place(groups); }

ShapeHandle CardPainter::keep_shape(const Shape& shape) { return parts_->shapes->keep(shape); }
void CardPainter::forget_shape(ShapeHandle shape) { parts_->shapes->forget(shape); }
void CardPainter::change_shape(ShapeHandle shape, std::span<const ShapeCorner> corners) { parts_->shapes->change(shape, corners); }
TextureHandle CardPainter::keep_textures(std::span<const Image> layers) { return parts_->shapes->textures().keep(layers); }
TextureHandle CardPainter::keep_reliefs(std::span<const Relief> layers) { return parts_->shapes->textures().keep(layers); }
void CardPainter::forget_textures(TextureHandle textures) { parts_->shapes->textures().forget(textures); }
void CardPainter::place_shapes(std::span<const ShapeGroup> groups) { parts_->view_in_use->shapes.place(groups); }
void CardPainter::place_lamps(std::span<const Lamp> lamps) { parts_->view_in_use->lamps.place(lamps); }
void CardPainter::place_puffs(std::span<const Puff> puffs) { parts_->view_in_use->puffs.place(puffs); }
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
void CardPainter::lay_over(Overlay* overlay) const { parts_->first_view->overlay = overlay; }

void CardPainter::resize(int width, int height) { parts_->resize(*parts_->view_in_use, width, height); }
int CardPainter::width() const { return parts_->view_in_use->width; }
int CardPainter::height() const { return parts_->view_in_use->height; }
double CardPainter::share() const { return parts_->view_in_use->share; }
int CardPainter::scene_width() const { return parts_->view_in_use->scene.width; }
int CardPainter::scene_height() const { return parts_->view_in_use->scene.height; }

void CardPainter::draw_share(double share, Enlarge how) {
    Parts& p = *parts_;
    ViewState& view = *p.view_in_use;
    if (!(share >= 0.5 && share <= 1)) {
        throw std::invalid_argument("the scene can be drawn with 0.5 to 1 of the pixels");
    }
    if (share != view.share || how != view.how) {
        view.share = share;
        view.how = how;
        p.resize(view, view.width, view.height);
    }
}

void CardPainter::shift_scene(float right, float down) { parts_->view_in_use->shift = {right, down}; }

void CardPainter::smooth_over_time(bool wanted) {
    Parts& p = *parts_;
    if (wanted == p.smooths) {
        return;
    }
    SDL_GPUSampleCount samples = wanted ? SDL_GPU_SAMPLECOUNT_1 : p.wanted_samples;
    Parts::WorldPrograms programs = p.world_programs(samples, wanted);
    Models::Programs of_models = Models::programs(p.device, samples, wanted);
    Shapes::Programs of_shapes = Shapes::programs(p.device, samples, wanted);
    WaterPrograms of_waters = p.waters->programs(samples, wanted);
    if (wanted && !p.smooth_programs) {
        p.smooth_programs = std::make_unique<SmoothPrograms>(p.device);
    }
    std::vector<std::unique_ptr<TimeSmoother>> smoothers(p.views.size());
    for (std::unique_ptr<TimeSmoother>& one : smoothers) {
        one = wanted ? std::make_unique<TimeSmoother>(p.device) : nullptr;
    }
    const auto change = [&] {
        p.smooths = !p.smooths;
        std::swap(p.samples, samples);
        std::swap(p.programs, programs);
        p.models->change(of_models);
        p.shapes->change(of_shapes);
        p.waters->change(of_waters);
        for (std::size_t i = 0; i < smoothers.size(); ++i) {
            std::swap(p.views[i].state->smoother, smoothers[i]);
        }
        for (const Parts::View& one : p.views) {
            p.resize(*one.state, one.state->width, one.state->height);
        }
    };
    try {
        change();
    } catch (...) {
        change();  // back again. If there is not even room for that any more, that is what the caller hears
        throw;
    }
}
void CardPainter::draw_mirrors(bool wanted) {
    ViewState& view = *parts_->view_in_use;
    view.changes += wanted != view.mirrors ? 1U : 0U;
    view.mirrors = wanted;
}
void CardPainter::draw_occlusion(bool wanted) {
    Parts& p = *parts_;
    ViewState& view = *p.view_in_use;
    if (wanted == (view.occlusion != nullptr)) {
        return;
    }
    ++view.changes;
    std::unique_ptr<Occlusion> made;
    if (wanted) {
        if (!p.occlusion_programs) {
            p.occlusion_programs = std::make_unique<OcclusionPrograms>(p.device);
        }
        made = std::make_unique<Occlusion>(p.device);
        made->resize(view.scene);
    }
    view.occlusion = std::move(made);
}
bool CardPainter::smooths_over_time() const { return parts_->smooths; }
int CardPainter::samples() const { return 1 << static_cast<int>(parts_->samples); }  // SDL counts 1, 2, 4 and 8 as 0, 1, 2 and 3
void CardPainter::forget_pictures() {
    parts_->view_in_use->eye.forget();
    if (parts_->view_in_use->smoother) {
        parts_->view_in_use->smoother->forget();
    }
}

const CardNumbers& CardPainter::numbers() const {
    ViewState& view = *parts_->view_in_use;
    view.numbers.mesh_bytes = parts_->mesh_bytes;
    view.numbers.reserved_bytes = parts_->reserved_bytes;
    return view.numbers;
}
double CardPainter::seconds_until_done() const { return parts_->watch.seconds(); }

void CardPainter::put_on_top(const Flat& flat) {
    ViewState& view = *parts_->view_in_use;
    if (!std::ranges::equal(view.flat, flat.boxes())) {
        view.flat.assign(flat.boxes().begin(), flat.boxes().end());
        view.flat_changed = true;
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
    Parts& p = *parts_;
    if (waters.size() > kMostWaters) {
        throw std::invalid_argument("a painter can keep eight sorts of water");
    }
    ++p.changes;
    if (waters.empty()) {
        *p.waters = Waters(p.device);
        for (const Parts::View& one : p.views) {
            one.state->waters = {};
        }
    } else if (p.waters->any()) {
        p.waters->call_them(waters);
    } else {
        Waters made(p.device, waters, p.samples, p.smooths);
        std::vector<CardTexture> beds;
        for (const Parts::View& one : p.views) {
            beds.push_back(made.bed_picture(one.state->scene));
        }
        for (std::size_t i = 0; i < beds.size(); ++i) {  // only now that the card has given all
            p.views[i].state->waters.take_beds(std::move(beds[i]));
        }
        *p.waters = std::move(made);
    }
}
void CardPainter::lay_waters(std::span<const WaterSurface> surfaces, double seconds) { parts_->view_in_use->waters.lay(surfaces, seconds); }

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
    ViewState& view = *p.view_in_use;
    view.glow.use(wanted, view.eye.used(), view.scene);
    view.glows = wanted;
}

void CardPainter::adapt_eye(const std::optional<EyeRules>& eye) {
    Parts& p = *parts_;
    ViewState& view = *p.view_in_use;
    if (eye && !p.eye_program) {
        p.eye_program = std::make_unique<EyeProgram>(p.device);
    }
    const bool before = view.eye.used();
    view.eye.use(eye);
    if (before != view.eye.used()) {
        view.glow.use(view.glows, view.eye.used(), view.scene);
    }
}
void CardPainter::let_pass(double seconds) { parts_->view_in_use->eye.let_pass(seconds); }

ShadowQuality CardPainter::shadows() const { return parts_->view_in_use->shadows.quality(); }
void CardPainter::draw_shadows(ShadowQuality quality) { parts_->view_in_use->shadows.use(quality); }
double CardPainter::coarse_casters_within() const { return parts_->view_in_use->shadows.coarse_casters_within(parts_->day.to_sun); }
void CardPainter::throw_shadows(std::span<const DrawItem> casters, std::span<const DrawItem> coarser) { parts_->view_in_use->shadows.throw_from(casters, coarser); }

void CardPainter::throw_moving_shadows(std::span<const DrawItem> casters) { parts_->view_in_use->shadows.throw_moving(casters); }

void CardPainter::show_edges(const std::optional<BoxEdges>& edges) { parts_->view_in_use->framed = edges; }

void CardPainter::show_lines(const DebugLines& lines) { parts_->view_in_use->debug_list.assign(lines.lines().begin(), lines.lines().end()); }

std::vector<std::uint8_t> CardPainter::rgb() {
    Parts& p = *parts_;
    ViewState& view = *p.view_in_use;
    if (!view.drawn) {
        throw std::logic_error("nothing has been drawn at this size yet");
    }
    const std::size_t pixels = static_cast<std::size_t>(view.width) * static_cast<std::size_t>(view.height);
    const CardTransfer way = make_transfer(p.device, "picture on its way back", SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, static_cast<std::uint32_t>(pixels * 4));
    Commands work(p.device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    SDL_GPUTextureRegion from{};
    from.texture = view.picture.get();
    from.w = static_cast<Uint32>(view.width);
    from.h = static_cast<Uint32>(view.height);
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
