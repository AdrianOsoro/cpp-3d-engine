// Draws the world: land, models, things, sky, water and glass, one after another.
#include <algorithm>
#include <cmath>

#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

namespace {

constexpr float kGrow = 0.04F;  // of a pixel, see rectangles.glsl. The card places corners to 1/256 of one, so this is plenty

}  // namespace

struct CardPainter::Parts::Frames {  // what the programs are told of the eye and the light, see frames_of()
    FrameUniform frame;    // the true camera, for those that colour pixels
    FrameUniform leaning;  // for those that place corners
    FrameUniform for_sky;
};

struct CardPainter::Parts::WorldPass {
    SDL_GPUCommandBuffer* buffer;
    SDL_GPURenderPass* pass;
    std::uint32_t next = 0;  // so many commands have been run, in the order in which send_lists() has sent them
};

// The picture of the world, still as light: colours are made of it by finish_picture(). The order matters; each step says why it comes where it does.
SDL_GPUTexture* CardPainter::Parts::draw_world(ViewState& view, SDL_GPUCommandBuffer* buffer, const Camera& camera, bool new_frame) {
    take_surroundings(view, buffer, camera, new_frame);
    Frames frames = frames_of(view, camera);
    view.puffs.remember(frames.leaning, frames.frame);
    SDL_PushGPUVertexUniformData(buffer, 0, &frames.leaning, sizeof(frames.leaning));
    SDL_PushGPUFragmentUniformData(buffer, 0, &frames.frame, sizeof(frames.frame));
    view.shadows.tell_where(buffer, camera.eye);
    view.waters.draw_beds(buffer, *this, view, static_cast<std::uint32_t>(view.numbers.commands - view.waters.commands().size()));

    // The soft shade falls on what hides everything behind it. So water and glass come after it, into the light that it has left.
    const bool shades = view.occlusion && view.smoother && !view.smoother->rests();
    std::uint32_t next = 0;
    view.numbers.calls = 0;
    {
        const std::array<SDL_GPUColorTargetInfo, 2> targets = world_targets(view, nullptr);
        const SDL_GPUDepthStencilTargetInfo deep = world_depth(view, nullptr);
        const RenderPass world(buffer, "world", std::span(targets).first(view.moved ? 2 : 1), &deep);
        WorldPass to{buffer, world.get()};
        bind_world(view, to.pass);
        draw_land(view, to);
        draw_models_and_shapes(view, to, camera);
        draw_things(view, to);
        draw_sky(to, frames);
        if (!shades) {
            draw_after_solid(view, to, frames, camera);
        }
        next = to.next;
    }
    SDL_GPUTexture* lit = view.light.get();
    if (shades) {
        lit = view.occlusion->run(buffer, *occlusion_programs, camera, view.smoother->shift(), lit, view.depth.get(), nearest);
        if (any_after_solid(view)) {
            SDL_PushGPUFragmentUniformData(buffer, 0, &frames.frame, sizeof(frames.frame));  // the shade had its own there
            {
                const std::array<SDL_GPUColorTargetInfo, 2> targets = world_targets(view, lit);
                const SDL_GPUDepthStencilTargetInfo deep = world_depth(view, lit);
                const RenderPass world(buffer, "water and glass", targets, &deep);
                WorldPass to{buffer, world.get(), next};
                bind_world(view, to.pass);
                draw_after_solid(view, to, frames, camera);
            }
            if (view.waters.any_in_view()) {
                view.occlusion->look_again(buffer, *occlusion_programs, view.depth.get(), nearest);
            }
        }
    }
    view.numbers.triangles += view.models.triangles() + view.shapes.triangles();
    view.numbers.depth_triangles = view.shapes.ahead();
    view.numbers.calls += view.models.calls() + view.shapes.calls();
    return lit;
}

void CardPainter::Parts::bind_world(const ViewState& view, SDL_GPURenderPass* pass) const {
    bind_corners(pass);
    bind_light(view, pass);
    view.lamps.bind(pass);
    bind_patterns(pass);
    surroundings->bind(pass, 10);
    probes->bind(pass, 11);
}

bool CardPainter::Parts::any_after_solid(const ViewState& view) const { return view.waters.any_in_view() || view.framed || !view.line_ends.empty() || !view.glass_runs.empty() || view.models.any_clear() || view.shapes.any_clear(); }

void CardPainter::Parts::draw_after_solid(ViewState& view, WorldPass& to, Frames& frames, const Camera& camera) {
    SDL_GPUCommandBuffer* const buffer = to.buffer;
    view.numbers.calls += view.waters.draw(buffer, to.pass, *this, view, camera.eye);
    if (view.framed) {
        draw_outline(view, buffer, to.pass, camera);
    }
    if (!view.line_ends.empty()) {
        draw_debug(view, to.pass);
    }
    bind_light(view, to.pass);  // again: the clouds lay there
    draw_glass(view, to, frames);
    // After the panes of the land: right for whoever sits in a tram, wrong only where its window is seen through one of a house.
    view.models.draw_clear(buffer, to.pass);
    view.shapes.draw_clear(buffer, to.pass);
    if (!view.smoother) {
        view.puffs.draw_in_scene(buffer, to.pass, *this, view, camera.eye);
    }
}

// Lit as the world is, but for the lamps: which of them reach where is only known for what the eye sees.
void CardPainter::Parts::take_surroundings(ViewState& view, SDL_GPUCommandBuffer* buffer, const Camera& camera, bool new_frame) {
    const std::size_t sides = surroundings->sides_due(new_frame);
    if (sides == 0) {
        return;
    }
    for (std::size_t i = 0; i < sides; ++i) {
        const Camera there = surroundings->next_side();
        FrameUniform frame = frame_of(view, there);
        frame.shown[2] = frame.clouds_see[3] = 0;
        SDL_PushGPUVertexUniformData(buffer, 0, &frame, sizeof(frame));
        SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
        view.shadows.tell_where(buffer, there.eye);
        surroundings->take(buffer, [&](SDL_GPURenderPass* pass) {
            bind_light(view, pass);
            view.lamps.bind(pass);
            probes->bind(pass, 10);
            view.shapes.draw_surrounding(buffer, pass, camera.eye - there.eye);
        });
    }
    surroundings->finish(buffer);
}

FrameUniform CardPainter::Parts::frame_of(const ViewState& view, const Camera& camera) const {
    const Place metres{std::floor(camera.eye.x), std::floor(camera.eye.y), std::floor(camera.eye.z)};
    std::array<std::array<float, 4>, 6> sky_light{};
    std::ranges::transform(day.sky_light, sky_light.begin(), [](Vec3 bright) { return four(bright, 0); });
    const float grow = kGrow * 2 * camera.half_width / static_cast<float>(view.scene.width);
    return {four(camera.right, camera.half_width),
                four(camera.up, camera.half_height),
                four(camera.forward, camera.nearest),
                {static_cast<std::int32_t>(metres.x), static_cast<std::int32_t>(metres.y), static_cast<std::int32_t>(metres.z), tight_curves ? 1 : 0},
                four(camera.eye - metres, grow),
                four(day.to_sun, day.haze_metres),
                four(day.sun_light, day.glowing),
                sky_light,
                {film ? day.exposure : -day.exposure, cloud_share, static_cast<float>(view.lamps.count()), 0},
                four(day.clouds_see, static_cast<float>(view.lamps.shadowed())),
                lit_cells->frame(camera.eye),
                {},
                surroundings->frame(camera.eye),
                probes->frame(camera.eye)};
}

CardPainter::Parts::Frames CardPainter::Parts::frames_of(ViewState& view, const Camera& camera) {
    FrameUniform frame = frame_of(view, camera);
    if (can_mirror(view)) {
        const Camera& old = *view.smoother->old_camera();
        frame.before = {four(old.right, old.half_width), four(old.up, old.half_height), four(old.forward, old.nearest), four(camera.eye - old.eye, 1)};
        view.mirrored = (view.mirrored + 1) % 64;
        frame.shown[3] = static_cast<float>(std::fmod(static_cast<double>(view.mirrored) * 0.6180339887, 1.0));
    }
    // A shifted scene is seen by a camera whose right and up lean a little forward: what is twice as deep then moves twice as many metres,
    // which is as many pixels. So the programs that place corners need not know of it. Those that colour pixels get the true camera,
    // and the sky one that looks past the middle, since it begins with a pixel and asks where that looks.
    const std::array<float, 2> own = view.smoother ? view.smoother->shift() : std::array<float, 2>{};
    const float to_right = 2 * (view.shift[0] + own[0]) / static_cast<float>(view.scene.width) * camera.half_width, to_top = -2 * (view.shift[1] + own[1]) / static_cast<float>(view.scene.height) * camera.half_height;
    Frames out{frame, frame, frame};
    out.leaning.right = four(camera.right + camera.forward * to_right, camera.half_width);
    out.leaning.up = four(camera.up + camera.forward * to_top, camera.half_height);
    out.for_sky.forward = four(camera.forward - camera.right * to_right - camera.up * to_top, camera.nearest);
    return out;
}

std::array<SDL_GPUColorTargetInfo, 2> CardPainter::Parts::world_targets(const ViewState& view, SDL_GPUTexture* onto) const {
    std::array<SDL_GPUColorTargetInfo, 2> targets{};
    SDL_GPUColorTargetInfo& target = targets[0];
    targets[1].texture = view.moved.get();
    targets[1].load_op = SDL_GPU_LOADOP_CLEAR;  // to 0: the land
    targets[1].store_op = SDL_GPU_STOREOP_STORE;
    targets[1].cycle = false;  // see draw_picture(); as all others here
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;  // the sky fills what nothing else does
    target.cycle = false;
    if (view.edges) {
        target.texture = view.edges.get();
        target.store_op = SDL_GPU_STOREOP_RESOLVE;
        target.resolve_texture = view.light.get();
        target.cycle_resolve_texture = false;
    } else {
        target.texture = view.light.get();
        target.store_op = SDL_GPU_STOREOP_STORE;
    }
    if (onto != nullptr) {
        target.texture = onto;
        target.load_op = targets[1].load_op = SDL_GPU_LOADOP_LOAD;
    }
    return targets;
}

SDL_GPUDepthStencilTargetInfo CardPainter::Parts::world_depth(const ViewState& view, SDL_GPUTexture* onto) const {
    SDL_GPUDepthStencilTargetInfo deep{};
    deep.texture = view.depth.get();
    deep.clear_depth = 0;
    deep.load_op = SDL_GPU_LOADOP_CLEAR;
    deep.store_op = view.smoother ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    deep.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    deep.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    deep.cycle = false;
    if (onto != nullptr) {
        deep.load_op = SDL_GPU_LOADOP_LOAD;
    }
    return deep;
}

void CardPainter::Parts::bind_corners(SDL_GPURenderPass* pass) const {
    const SDL_GPUBufferBinding corners{indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass, &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);
}

// All that the land and its glass read to know how much light falls on them.
void CardPainter::Parts::bind_light(const ViewState& view, SDL_GPURenderPass* pass) const {
    const SDL_GPUTextureSamplerBinding of_sky{sky_table.get(), mixing.get()};
    SDL_BindGPUFragmentSamplers(pass, 0, &of_sky, 1);
    view.shadows.bind(pass);
    lit_cells->bind(pass);
    bind_mirror(view, pass, 4);
    bind_mirrored_clouds(pass, 7);
}

bool CardPainter::Parts::can_mirror(const ViewState& view) const { return view.mirrors && view.smoother && view.smoother->old_camera() != nullptr && view.occlusion && view.occlusion->half_wide() != nullptr; }

void CardPainter::Parts::bind_mirror(const ViewState& view, SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const bool can = can_mirror(view);  // something has to lie there in any case
    const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{can ? view.smoother->smooth_before() : sky_table.get(), mixing.get()}, {can ? view.occlusion->half_wide() : sky_table.get(), nearest.get()}, {can ? view.occlusion->eighth_wide() : sky_table.get(), nearest.get()}}};
    SDL_BindGPUFragmentSamplers(pass, slot, read.data(), static_cast<Uint32>(read.size()));
}

void CardPainter::Parts::bind_mirrored_clouds(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{mirrored_clouds.get(), mixing_sizes.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

// What lies on the faces of the land: the pictures, and what stands out of them.
void CardPainter::Parts::bind_patterns(SDL_GPURenderPass* pass) const {
    shapes->textures().bind(pass, 8, patterns);
    shapes->textures().bind_relief(pass, 9, pattern_reliefs);
}

// Runs the next commands, which all use this block.
void CardPainter::Parts::run_commands(ViewState& view, WorldPass& to, std::uint32_t block, std::size_t count) {
    if (count == 0) {
        return;
    }
    const std::array<SDL_GPUBuffer*, 4> read{blocks[block].buffer.get(), view.places.get(), materials.get(), view.thens.get()};
    SDL_BindGPUVertexStorageBuffers(to.pass, 0, read.data(), view.old_places.empty() ? 3 : 4);
    SDL_BindGPUFragmentStorageBuffers(to.pass, 2, read.data(), 1);  // the lamps come first
    SDL_DrawGPUIndexedPrimitivesIndirect(to.pass, view.commands.get(), to.next * static_cast<std::uint32_t>(sizeof(Command)), static_cast<std::uint32_t>(count));
    to.next += static_cast<std::uint32_t>(count);
    ++view.numbers.calls;
}

void CardPainter::Parts::draw_land(ViewState& view, WorldPass& to) {
    SDL_BindGPUGraphicsPipeline(to.pass, programs.solid.get());
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        run_commands(view, to, i, view.solid_commands[i].size());
    }
    SDL_BindGPUGraphicsPipeline(to.pass, programs.cut_out.get());
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        run_commands(view, to, i, view.cut_out_commands[i].size());
    }
}

void CardPainter::Parts::draw_models_and_shapes(ViewState& view, WorldPass& to, const Camera& camera) {
    // What stands still comes before the things that say where they were: whatever is drawn over one of those would else be taken for it.
    view.shapes.draw_ahead(to.buffer, to.pass);
    view.models.draw_solid(to.buffer, to.pass);
    view.shapes.draw(to.buffer, to.pass);
    bind_corners(to.pass);  // what follows needs it again
    if (view.smoother) {
        const Camera* const before = view.smoother->old_camera();
        const Camera& old = before != nullptr ? *before : camera;
        const std::array<std::array<float, 4>, 3> past{four(old.right, old.half_width), four(old.up, old.half_height), four(old.forward, old.nearest)};
        SDL_PushGPUFragmentUniformData(to.buffer, 2, past.data(), sizeof(past));
        view.models.draw_moving(to.buffer, to.pass);
        view.shapes.draw_moving(to.buffer, to.pass);
        bind_corners(to.pass);
    }
}

// After all of the land: where that hides a thing, nothing of the thing may be written.
void CardPainter::Parts::draw_things(ViewState& view, WorldPass& to) {
    if (view.old_places.empty()) {
        return;
    }
    const NamedWork work(to.buffer, "things");
    const std::array<std::uint32_t, 4> first{static_cast<std::uint32_t>(view.section_places.size() - view.old_places.size()), 0, 0, 0};
    SDL_PushGPUVertexUniformData(to.buffer, 1, first.data(), sizeof(first));
    bind_patterns(to.pass);  // those of the shapes lay there
    SDL_BindGPUGraphicsPipeline(to.pass, programs.thing_solid.get());
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        run_commands(view, to, i, view.thing_solid_commands[i].size());
    }
    SDL_BindGPUGraphicsPipeline(to.pass, programs.thing_cut_out.get());
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        run_commands(view, to, i, view.thing_cut_out_commands[i].size());
    }
}

void CardPainter::Parts::draw_sky(const WorldPass& to, const Frames& frames) const {
    const NamedWork work(to.buffer, "the sky");
    SDL_BindGPUGraphicsPipeline(to.pass, programs.sky.get());
    SDL_PushGPUFragmentUniformData(to.buffer, 0, &frames.for_sky, sizeof(frames.for_sky));
    const SDL_GPUTextureSamplerBinding of_clouds{cloud_map.get(), mixing.get()};
    SDL_BindGPUFragmentSamplers(to.pass, 1, &of_clouds, 1);
    SDL_DrawGPUPrimitives(to.pass, 3, 1, 0, 0);
    SDL_PushGPUFragmentUniformData(to.buffer, 0, &frames.frame, sizeof(frames.frame));
}

void CardPainter::Parts::draw_glass(ViewState& view, WorldPass& to, Frames& frames) {
    if (view.glass_runs.empty()) {
        return;
    }
    // Panes side by side must not reach over each other, or their common edge would be tinted twice.
    frames.leaning.eye_rest[3] = 0;
    SDL_PushGPUVertexUniformData(to.buffer, 0, &frames.leaning, sizeof(frames.leaning));
    SDL_BindGPUGraphicsPipeline(to.pass, programs.glass.get());
    for (const Run& one : view.glass_runs) {
        run_commands(view, to, one.block, one.count);
    }
}

}  // namespace engine
