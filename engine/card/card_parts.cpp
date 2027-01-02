// What CardPainter and CardRenderer have in common: everything that is made once, one picture of a view from beginning to end, and what a game may ask for.
// The steps of a picture are in the other files that painter_parts.hpp names.
#include <algorithm>
#include <stdexcept>
#include <utility>

#include "engine/base/jobs.hpp"
#include "engine/base/profiler.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

CardParts::CardParts(Card& card, int most_samples, const Daylight& now) : device(card.device()), watch(device) {
    wanted_samples = most_samples >= 8 ? SDL_GPU_SAMPLECOUNT_8 : most_samples >= 4 ? SDL_GPU_SAMPLECOUNT_4 : most_samples >= 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
    while (wanted_samples != SDL_GPU_SAMPLECOUNT_1 &&
           !(SDL_GPUTextureSupportsSampleCount(device, kLightFormat, wanted_samples) && SDL_GPUTextureSupportsSampleCount(device, kDepthFormat, wanted_samples))) {
        wanted_samples = static_cast<SDL_GPUSampleCount>(wanted_samples - 1);
    }
    samples = wanted_samples;
    make_pipelines();
    glow_programs = std::make_unique<GlowPrograms>(device);
    use_daylight(now);
    shadow_programs = std::make_unique<AllShadowPrograms>(device);
    puff_programs = std::make_unique<PuffPrograms>();
    waters = std::make_unique<Waters>(device);
    models = std::make_unique<Models>(device, samples);
    shapes = std::make_unique<Shapes>(device, samples);
    surroundings = std::make_unique<Surroundings>(device);
    use_patterns(Patterns{});
    lit_cells = std::make_unique<CardLitCells>(device);
    probes = std::make_unique<CardProbes>(device);
    index_up_to(1);
}

CardView::CardView(CardParts& parts) : glow(parts.device), eye(parts.device), shadows(parts.device), lamps(parts.device), models(parts.device, *parts.models), shapes(parts.device, *parts.shapes), puffs(parts.device) {}

std::unique_ptr<CardView> CardParts::new_view(int wide, int high) {
    auto made = std::make_unique<CardView>(*this);
    if (smooths) {
        made->smoother = std::make_unique<TimeSmoother>(device);
    }
    resize(*made, wide, high);
    return made;
}

bool CardParts::begin_picture(CardView& view) {
    const bool begins = view.frame == frame_number;
    frame_number += begins ? 1U : 0U;
    view.frame = frame_number;
    return begins;
}

void CardParts::draw(CardView& view, const Camera& camera, std::span<const DrawItem> items, bool new_frame) {
    const Timed timed("draw");
    if (view.smoother) {
        view.smoother->open(camera);
    }
    list_commands(view, camera, items);
    if (!materials && view.numbers.commands > 0) {
        throw std::logic_error("use_materials() comes before draw()");
    }
    if (!view.picture) {
        throw std::logic_error("there is no picture to draw into, since the last resize() failed");
    }
    if (new_frame) {
        step_clouds(view);
    }
    Commands work(device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    {
        const Timed uploading("upload");
        flush(buffer);
        send_lists(view, buffer);
        const bool before = view.smoother && view.smoother->old_camera() != nullptr;
        view.models.send(buffer, camera, before);
        view.shapes.send(buffer, camera, before);
        add_panes(view, camera);
        view.numbers.things_stiff = view.shapes.stiff();
        view.numbers.shape_bytes = shapes->bytes(), view.numbers.picture_bytes = shapes->textures().bytes();
        view.lamps.send(buffer, camera, view.shadows.light_lamps(view.lamps.all(), camera.eye), surroundings->from());
        lit_cells->send(buffer);
        probes->send(buffer);
        view.puffs.send(buffer, *puff_programs, camera, samples, view.smoother != nullptr);
        view.numbers.things_seen_before += view.models.old().known() + view.shapes.old().known();
        view.numbers.things_begun_anew += view.models.old().begun() + view.shapes.old().begun();
        send_flat(view, buffer);
        fill_debug(view, camera);
        send_debug(view, buffer);
    }
    view.shadows.draw(buffer, *this, view, camera.eye);
    if (view.smoother) {
        view.changes += view.numbers.shadow_maps + view.numbers.lamp_shadow_maps;  // of the land, that are drawn anew for this picture
        view.smoother->begin(camera, content_of(view, camera));
    }
    finish_picture(view, buffer, camera, draw_world(view, buffer, camera, new_frame));
    const Timed submitting("submit");
    view.shadows.handing_in();
    SDL_GPUFence* const fence = work.hand_in_with_fence("the graphics card did not take the picture");
    meshes_handed_in();
    shapes->handed_in();
    lit_cells->handed_in();
    probes->handed_in();
    surroundings->handed_in();
    view.flat_changed = false;
    view.shadows.handed_in();
    view.eye.handed_in();
    view.shapes.handed_in();
    if (view.smoother) {
        view.smoother->handed_in();
        if (view.occlusion) {
            view.occlusion->handed_in();
        }
        view.models.handed_in();
        std::swap(view.seen_before, view.seen_now);
    }
    watch.handed_in(fence);
    view.drawn = true;
    if (view.overlay != nullptr) {
        view.overlay->handed_in();
    }
}

void CardParts::draw_share(CardView& view, double share, Enlarge how) {
    if (!(share >= 0.5 && share <= 1)) {
        throw std::invalid_argument("the scene can be drawn with 0.5 to 1 of the pixels");
    }
    if (share != view.share || how != view.how) {
        view.share = share;
        view.how = how;
        resize(view, view.width, view.height);
    }
}

void CardParts::smooth_over_time(bool wanted) {
    if (wanted == smooths) {
        return;
    }
    SDL_GPUSampleCount other_samples = wanted ? SDL_GPU_SAMPLECOUNT_1 : wanted_samples;
    WorldPrograms of_world = world_programs(other_samples, wanted);
    Models::Programs of_models = Models::programs(device, other_samples, wanted);
    Shapes::Programs of_shapes = Shapes::programs(device, other_samples, wanted, shapes->programs().mapped.has_value());
    WaterPrograms of_waters = waters->programs(other_samples, wanted);
    if (wanted && !smooth_programs) {
        smooth_programs = std::make_unique<SmoothPrograms>(device);
    }
    std::vector<std::unique_ptr<TimeSmoother>> smoothers(views.size());
    for (std::unique_ptr<TimeSmoother>& one : smoothers) {
        one = wanted ? std::make_unique<TimeSmoother>(device) : nullptr;
    }
    const auto change = [&] {
        smooths = !smooths;
        std::swap(samples, other_samples);
        std::swap(programs, of_world);
        models->change(of_models);
        shapes->change(of_shapes);
        waters->change(of_waters);
        for (std::size_t i = 0; i < smoothers.size(); ++i) {
            std::swap(views[i].state->smoother, smoothers[i]);
        }
        for (const View& one : views) {
            resize(*one.state, one.state->width, one.state->height);
        }
    };
    try {
        change();
    } catch (...) {
        change();  // back again. If there is not even room for that any more, that is what the caller hears
        throw;
    }
}

// Made with the first material that has any, so that nobody else waits for them, and no frame.
void CardParts::read_maps() {
    if (shapes->programs().mapped) {
        return;
    }
    CardPipeline around = Surroundings::mapped_program(device);
    Shapes::MappedPrograms made = Shapes::mapped_programs(device, samples, smooths);
    CardPipeline of_sun = make_mapped_shadow_program(device, false), of_lamps = make_mapped_shadow_program(device, true);
    surroundings->take(std::move(around));
    shadow_programs->of_sun.shapes_mapped = std::move(of_sun);
    shadow_programs->of_lamps.shapes_mapped = std::move(of_lamps);
    shapes->take(std::move(made));
}

void CardParts::mirror_lamps(bool wanted) {
    for (View& one : views) {
        one.state->changes += wanted != lamps_mirrored ? 1U : 0U;
    }
    lamps_mirrored = wanted;
}

void CardParts::soften_shadows(bool wanted) {
    for (View& one : views) {
        one.state->changes += wanted != shadows_soften ? 1U : 0U;
    }
    shadows_soften = wanted;
}

void CardParts::draw_mirrors(CardView& view, bool wanted) {
    view.changes += wanted != view.mirrors ? 1U : 0U;
    view.mirrors = wanted;
}

void CardParts::draw_occlusion(CardView& view, bool wanted) {
    if (wanted == (view.occlusion != nullptr)) {
        return;
    }
    ++view.changes;
    std::unique_ptr<Occlusion> made;
    if (wanted) {
        if (!occlusion_programs) {
            occlusion_programs = std::make_unique<OcclusionPrograms>(device);
        }
        made = std::make_unique<Occlusion>(device);
        made->resize(view.scene);
    }
    view.occlusion = std::move(made);
}

void CardParts::throw_light(const LightProbes& light) {
    ++changes;
    probes->take(light);
}
void CardParts::mirror_around(const std::optional<MirrorBox>& box) {
    ++changes;
    surroundings->use(box);
}
void CardParts::forget_pictures(CardView& view) {
    view.eye.forget();
    if (view.smoother) {
        view.smoother->forget();
    }
}

void CardParts::use_patterns(const Patterns& now) {
    Jobs alone(1);
    use_patterns(with_smaller_ones(now, alone));
}
void CardParts::use_patterns(const PatternLevels& now) {
    Textures& textures = shapes->textures();
    if (!now.reliefs.empty() && now.reliefs.size() != now.images.size()) {
        throw std::invalid_argument("patterns need a relief each, or none at all");
    }
    const std::vector<Image> none{{1, 1, {188, 188, 188, 255}}};  // half the light: it changes nothing
    const TextureHandle fresh = textures.keep(now.images.empty() ? std::span(&none, 1) : std::span(now.images));
    TextureHandle reliefs{};
    if (!now.reliefs.empty()) {
        try {
            reliefs = textures.keep(now.reliefs);
        } catch (...) {
            textures.forget(fresh);
            throw;
        }
    }
    for (const TextureHandle old : {std::exchange(patterns, fresh), std::exchange(pattern_reliefs, reliefs)}) {
        if (old != TextureHandle{}) {
            textures.forget(old);
        }
    }
    ++changes;
}

void CardParts::use_waters(std::span<const Water> now) {
    if (now.size() > kMostWaters) {
        throw std::invalid_argument("a painter can keep eight sorts of water");
    }
    ++changes;
    if (now.empty()) {
        *waters = Waters(device);
        for (const View& one : views) {
            one.state->waters = {};
        }
    } else if (waters->any()) {
        waters->call_them(now);
    } else {
        Waters made(device, now, samples, smooths);
        std::vector<CardTexture> beds;
        beds.reserve(views.size());
        for (const View& one : views) {
            beds.push_back(made.bed_picture(one.state->scene));
        }
        for (std::size_t i = 0; i < beds.size(); ++i) {  // only now that the card has given all
            views[i].state->waters.take_beds(std::move(beds[i]));
        }
        *waters = std::move(made);
    }
}

void CardParts::draw_glow(CardView& view, bool wanted) {
    view.glow.use(wanted, view.eye.used(), view.scene);
    view.glows = wanted;
}

void CardParts::adapt_eye(CardView& view, const std::optional<EyeRules>& rules) {
    if (rules && !eye_program) {
        eye_program = std::make_unique<EyeProgram>(device);
    }
    const bool before = view.eye.used();
    view.eye.use(rules);
    const bool missing = (view.glows || view.eye.used()) && view.glow.small() == nullptr;  // the card refused them the last time
    if (before != view.eye.used() || missing) {
        view.glow.use(view.glows, view.eye.used(), view.scene);
    }
}

std::vector<std::uint8_t> CardParts::rgb(const CardView& view) const {
    if (!view.drawn) {
        throw std::logic_error("nothing has been drawn at this size yet");
    }
    const std::size_t pixels = static_cast<std::size_t>(view.width) * static_cast<std::size_t>(view.height);
    const CardTransfer way = make_transfer(device, "picture on its way back", SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, static_cast<std::uint32_t>(pixels * 4));
    Commands work(device);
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
    const bool done = SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    check(done, "the graphics card gave no picture");
    const auto* rgba = static_cast<const std::uint8_t*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the picture"));
    std::vector<std::uint8_t> out(pixels * 3);
    for (std::size_t i = 0; i < pixels; ++i) {
        std::copy_n(rgba + 4 * i, 3, out.data() + 3 * i);
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    return out;
}

}  // namespace engine
