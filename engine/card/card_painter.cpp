#include "engine/card/card_painter.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "engine/base/must.hpp"
#include "engine/base/profiler.hpp"
#include "engine/card/card_eye.hpp"
#include "engine/card/glow.hpp"
#include "engine/card/occlusion.hpp"
#include "engine/card/models.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/puffs.hpp"
#include "engine/card/shadows.hpp"
#include "engine/card/shapes.hpp"
#include "engine/card/water.hpp"

namespace engine {

namespace {

constexpr float kGrow = 0.04F;  // of a pixel, see rectangles.glsl. The card places corners to 1/256 of one, so this is plenty
constexpr float kGlow = 0.05F;  // how much of the light goes astray, see glow.hpp

}  // namespace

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
    use_patterns({});
    p.lamps = std::make_unique<Lamps>(p.device);
    p.puffs = std::make_unique<Puffs>(p.device);
    p.lit_cells = std::make_unique<CardLitCells>(p.device);
    p.index_up_to(1);
    p.resize(width, height);
}

CardPainter::~CardPainter() = default;

void CardPainter::Parts::find_old_place(const DrawItem& item, const Camera& camera) {
    const SeenThing now{item.thing, item.mesh, item.corner, item.cell};
    const Camera* const old = smoother->old_camera();
    const auto same = std::ranges::lower_bound(seen_before, now.key(), {}, &SeenThing::key);
    Placement then{{}};  // all 0: nobody knows
    bool known = false;
    if (old != nullptr && same != seen_before.end() && same->key() == now.key() && same->cell == item.cell) {
        const Vec3 way = item.corner - same->corner;
        const float wide = item.cell * static_cast<float>(kSectionEdge);  // farther than that nothing goes in one picture: it was put there
        if (dot(way, way) <= wide * wide) {
            const Vec3 shift_back = (same->corner - old->eye) - (item.corner - camera.eye);
            then = {{1, 0, 0, shift_back.x, 0, 1, 0, shift_back.y, 0, 0, 1, shift_back.z}};
            known = true;
        }
    }
    ++(known ? numbers.things_seen_before : numbers.things_begun_anew);
    old_places.push_back(then);
    seen_now.push_back(now);
}

void CardPainter::Parts::list_commands(const Camera& camera, std::span<const DrawItem> items) {
    section_places.clear();
    thing_places.clear();
    for (auto* const lists_of_blocks : {&solid_commands, &cut_out_commands, &thing_solid_commands, &thing_cut_out_commands}) {
        lists_of_blocks->resize(blocks.size());
        std::ranges::for_each(*lists_of_blocks, [](std::vector<Command>& list) { list.clear(); });
    }
    old_places.clear();
    seen_now.clear();
    if (smoother && smoother->old_camera() == nullptr) {
        seen_before.clear();
    }
    glass_commands.clear();
    glass_runs.clear();
    numbers.triangles = 0;
    numbers.sections = items.size();
    numbers.things_seen_before = numbers.things_begun_anew = 0;
    for (std::uint32_t i = 0; i < items.size(); ++i) {
        const DrawItem& item = items[i];
        const Kept* const found = kept.find(item.mesh);
        static constexpr Kept kNothing;  // for one that was given back: that is better than another mesh
        const Kept& mesh = ENGINE_SHOULD(found != nullptr) ? *found : kNothing;
        const Vec3 low = item.corner - camera.eye;
        section_places.push_back({low.x, low.y, low.z, item.cell / kFine});
        if (mesh.starts.back() == 0) {
            continue;
        }
        const bool moves = smoother && item.thing != 0;
        std::uint32_t place = i;
        if (moves) {
            place = static_cast<std::uint32_t>(items.size() + thing_places.size());
            thing_places.push_back(section_places.back());
            find_old_place(item, camera);
        }
        std::vector<Command>& solid = (moves ? thing_solid_commands : solid_commands)[mesh.block];
        std::vector<Command>& cut_out = (moves ? thing_cut_out_commands : cut_out_commands)[mesh.block];
        // Which sides can be seen from the eye at all: an east side only from further east than the section's west end.
        const float edge = item.cell * kSectionEdge;
        const std::array<bool, 6> seen{low.x < 0, low.x + edge > 0, low.y < 0, low.y + edge > 0, low.z < 0, low.z + edge > 0};
        std::uint32_t from = 0, to = 0;  // parts that follow one another go in one command
        const auto end_command = [&](std::vector<Command>& list) {
            if (to > from) {
                list.push_back({(to - from) * 6, 1, 0, static_cast<Sint32>((mesh.first + from) * 4), &list == &glass_commands ? i : place});
                numbers.triangles += (to - from) * 2;
            }
            from = to = 0;
        };
        const auto add = [&](std::vector<Command>& list, std::size_t part) {
            if (mesh.starts[part] == mesh.starts[part + 1]) {
                return;
            }
            if (mesh.starts[part] != to) {
                end_command(list);
                from = mesh.starts[part];
            }
            to = mesh.starts[part + 1];
        };
        const auto add_sides = [&](std::vector<Command>& list, std::size_t part, std::uint8_t wanted) {
            for (std::size_t side = 0; side < 6; ++side) {
                if (seen[side] && (wanted >> side & 1) != 0) {
                    add(list, part + side);
                }
            }
        };
        constexpr std::uint8_t kAll = 0x3f;
        add_sides(solid, kSolid, kAll);
        if (!waters->any()) {
            add(solid, kWater);
        }
        add_sides(solid, kSkirts, item.skirts);
        end_command(solid);
        add_sides(cut_out, kCutOut, kAll);
        end_command(cut_out);
        add(glass_commands, kGlass);
        end_command(glass_commands);
    }
    section_places.insert(section_places.end(), thing_places.begin(), thing_places.end());
    std::ranges::sort(seen_now, {}, &SeenThing::key);
    std::ranges::reverse(glass_commands);  // from far to near
    for (std::uint32_t i = 0; i < glass_commands.size(); ++i) {
        const std::uint32_t block = kept.find(items[glass_commands[i].first_instance].mesh)->block;
        if (glass_runs.empty() || glass_runs.back().block != block) {
            glass_runs.push_back({block, i, 0});
        }
        ++glass_runs.back().count;
    }
    waters->list(*this, camera, items);
    numbers.commands = glass_commands.size() + waters->commands().size();
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        numbers.commands += solid_commands[i].size() + cut_out_commands[i].size() + thing_solid_commands[i].size() + thing_cut_out_commands[i].size();
    }
}

void CardPainter::Parts::send_lists(SDL_GPUCommandBuffer* buffer) {
    if (numbers.commands == 0) {
        return;
    }
    const auto grow = [&](CardBuffer& to, std::size_t& room, std::size_t needed, std::size_t size, const char* name, SDL_GPUBufferUsageFlags usage) {
        if (needed > room) {
            const std::size_t larger = std::bit_ceil(std::max<std::size_t>(needed, 1024));
            to = make_buffer(device, name, usage, static_cast<std::uint32_t>(larger * size));
            room = larger;
        }
    };
    grow(places, place_room, section_places.size(), sizeof(PlaceOfSection), "places of sections", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    grow(commands, command_room, numbers.commands, sizeof(Command), "draw commands", SDL_GPU_BUFFERUSAGE_INDIRECT);
    if (!old_places.empty()) {
        grow(thens, then_room, old_places.size(), sizeof(Placement), "where things were", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    }
    const auto place_bytes = static_cast<std::uint32_t>(section_places.size() * sizeof(PlaceOfSection));
    const auto command_bytes = static_cast<std::uint32_t>(numbers.commands * sizeof(Command));
    const auto then_bytes = static_cast<std::uint32_t>(old_places.size() * sizeof(Placement));
    if (place_bytes + command_bytes + then_bytes > lists_room) {
        const std::uint32_t larger = std::bit_ceil(place_bytes + command_bytes + then_bytes);
        lists = make_transfer(device, "lists on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, larger);
        lists_room = larger;
    }
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device, lists.get(), true), "the way to the graphics card"));
    const auto put = [&](const auto& list) {
        if (!list.empty()) {
            std::memcpy(to, list.data(), list.size() * sizeof(list[0]));
            to += list.size() * sizeof(list[0]);
        }
    };
    put(section_places);
    // In the order in which draw_world() runs them.
    std::ranges::for_each(solid_commands, put);
    std::ranges::for_each(cut_out_commands, put);
    std::ranges::for_each(thing_solid_commands, put);
    std::ranges::for_each(thing_cut_out_commands, put);
    put(glass_commands);
    put(waters->commands());
    put(old_places);
    SDL_UnmapGPUTransferBuffer(device, lists.get());
    const CopyPass pass(buffer, "send places and commands");
    const SDL_GPUTransferBufferLocation from_places{lists.get(), 0}, from_commands{lists.get(), place_bytes};
    const SDL_GPUBufferRegion to_places{places.get(), 0, place_bytes}, to_commands{commands.get(), 0, command_bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from_places, &to_places, true);
    SDL_UploadToGPUBuffer(pass.get(), &from_commands, &to_commands, true);
    if (then_bytes > 0) {
        const SDL_GPUTransferBufferLocation from_thens{lists.get(), place_bytes + command_bytes};
        const SDL_GPUBufferRegion to_thens{thens.get(), 0, then_bytes};
        SDL_UploadToGPUBuffer(pass.get(), &from_thens, &to_thens, true);
    }
}

std::uint64_t CardPainter::Parts::content_of(const Camera& camera) const {
    std::uint64_t sum = mixed(changes, reinterpret_cast<std::uintptr_t>(cloud_map.get()));
    const auto add = [&]<typename Number>(Number number) {
        if constexpr (sizeof(Number) == 8) {
            sum = mixed(sum, std::bit_cast<std::uint64_t>(number));
        } else {
            sum = mixed(sum, std::bit_cast<std::uint32_t>(number));
        }
    };
    const auto add_list = [&](const auto& list) { sum = mixed_bytes(sum, std::as_bytes(std::span(list))); };
    const auto add_place = [&](Place place) {
        add(place.x);
        add(place.y);
        add(place.z);
    };
    const auto add_vector = [&](Vec3 vector) {
        add(vector.x);
        add(vector.y);
        add(vector.z);
    };
    add_place(camera.eye);
    add_vector(camera.forward);
    add_vector(camera.right);
    add_vector(camera.up);
    add(camera.half_width);
    add(camera.half_height);
    add(camera.nearest);
    add_list(section_places);
    std::ranges::for_each(solid_commands, add_list);
    std::ranges::for_each(cut_out_commands, add_list);
    std::ranges::for_each(thing_solid_commands, add_list);
    std::ranges::for_each(thing_cut_out_commands, add_list);
    add_list(glass_commands);
    for (const SeenThing& one : seen_now) {  // someone else in the same place is not the same
        add(one.thing);
    }
    add_list(line_ends);
    add(static_cast<std::uint64_t>(hidden_ends));
    if (framed) {
        add_place(framed->low);
        add_place(framed->high);
    }
    add_list(shift);
    add(cloud_share);
    add(shadows->content());
    add(models->content());
    add(shapes->content());
    add(lamps->content());
    add(puffs->content());
    add(waters->content());
    return sum;
}

bool CardPainter::Parts::can_mirror() const { return mirrors && smoother && smoother->old_camera() != nullptr && occlusion && occlusion->half_wide() != nullptr; }

void CardPainter::Parts::bind_mirror(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const bool can = can_mirror();  // something has to lie there in any case
    const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{can ? smoother->smooth_before() : sky_table.get(), mixing.get()}, {can ? occlusion->half_wide() : sky_table.get(), nearest.get()}, {can ? occlusion->eighth_wide() : sky_table.get(), nearest.get()}}};
    SDL_BindGPUFragmentSamplers(pass, slot, read.data(), static_cast<Uint32>(read.size()));
}

void CardPainter::Parts::bind_mirrored_clouds(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{mirrored_clouds.get(), mixing_sizes.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

void CardPainter::Parts::draw_world(SDL_GPUCommandBuffer* buffer, const Camera& camera) {
    const Place metres{std::floor(camera.eye.x), std::floor(camera.eye.y), std::floor(camera.eye.z)};
    const float grow = kGrow * 2 * camera.half_width / static_cast<float>(scene.width);
    Frame frame{four(camera.right, camera.half_width),
                four(camera.up, camera.half_height),
                four(camera.forward, camera.nearest),
                {static_cast<std::int32_t>(metres.x), static_cast<std::int32_t>(metres.y), static_cast<std::int32_t>(metres.z), 0},
                four(camera.eye - metres, grow),
                four(day.to_sun, day.haze_metres),
                four(day.sun_light, day.glowing),
                {},
                {day.exposure, cloud_share, static_cast<float>(lamps->count()), 0},
                four(day.clouds_see, static_cast<float>(lamps->shadowed())),
                lit_cells->frame(camera.eye),
                {}};
    if (can_mirror()) {
        const Camera& old = *smoother->old_camera();
        frame.before = {four(old.right, old.half_width), four(old.up, old.half_height), four(old.forward, old.nearest), four(camera.eye - old.eye, 1)};
        mirrored = (mirrored + 1) % 64;
        frame.shown[3] = static_cast<float>(std::fmod(static_cast<double>(mirrored) * 0.6180339887, 1.0));
    }
    std::ranges::transform(day.sky_light, frame.sky_light.begin(), [](Vec3 bright) { return four(bright, 0); });
    // A shifted scene is seen by a camera whose right and up lean a little forward: what is twice as deep then moves twice as many metres,
    // which is as many pixels. So the programs that place corners need not know of it. Those that colour pixels get the true camera,
    // and the sky one that looks past the middle, since it begins with a pixel and asks where that looks.
    const std::array<float, 2> own = smoother ? smoother->shift() : std::array<float, 2>{};
    const float to_right = 2 * (shift[0] + own[0]) / static_cast<float>(scene.width) * camera.half_width, to_top = -2 * (shift[1] + own[1]) / static_cast<float>(scene.height) * camera.half_height;
    Frame leaning = frame, for_sky = frame;
    leaning.right = four(camera.right + camera.forward * to_right, camera.half_width);
    leaning.up = four(camera.up + camera.forward * to_top, camera.half_height);
    for_sky.forward = four(camera.forward - camera.right * to_right - camera.up * to_top, camera.nearest);
    puffs->remember(leaning, frame);
    SDL_PushGPUVertexUniformData(buffer, 0, &leaning, sizeof(leaning));
    SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
    shadows->tell_where(buffer, camera.eye);
    waters->draw_beds(buffer, *this, static_cast<std::uint32_t>(numbers.commands - waters->commands().size()));

    std::array<SDL_GPUColorTargetInfo, 2> targets{};
    SDL_GPUColorTargetInfo& target = targets[0];
    targets[1].texture = moved.get();
    targets[1].load_op = SDL_GPU_LOADOP_CLEAR;  // to 0: the land
    targets[1].store_op = SDL_GPU_STOREOP_STORE;
    targets[1].cycle = false;  // see draw_picture(); as all others here
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;  // the sky fills what nothing else does
    target.cycle = false;
    if (edges) {
        target.texture = edges.get();
        target.store_op = SDL_GPU_STOREOP_RESOLVE;
        target.resolve_texture = light.get();
        target.cycle_resolve_texture = false;
    } else {
        target.texture = light.get();
        target.store_op = SDL_GPU_STOREOP_STORE;
    }
    SDL_GPUDepthStencilTargetInfo deep{};
    deep.texture = depth.get();
    deep.clear_depth = 0;
    deep.load_op = SDL_GPU_LOADOP_CLEAR;
    deep.store_op = smoother ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    deep.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    deep.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    deep.cycle = false;
    const RenderPass world(buffer, "world", std::span(targets).first(moved ? 2 : 1), &deep);
    SDL_GPURenderPass* const pass = world.get();
    numbers.calls = 0;
    std::uint32_t next = 0;
    const auto run = [&](std::uint32_t block, std::size_t count) {
        if (count == 0) {
            return;
        }
        const std::array<SDL_GPUBuffer*, 4> read{blocks[block].buffer.get(), places.get(), materials.get(), thens.get()};
        SDL_BindGPUVertexStorageBuffers(pass, 0, read.data(), old_places.empty() ? 3 : 4);
        SDL_BindGPUFragmentStorageBuffers(pass, 2, read.data(), 1);  // the lamps come first
        SDL_DrawGPUIndexedPrimitivesIndirect(pass, commands.get(), next * static_cast<std::uint32_t>(sizeof(Command)), static_cast<std::uint32_t>(count));
        next += static_cast<std::uint32_t>(count);
        ++numbers.calls;
    };
    const SDL_GPUBufferBinding corners{indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass, &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    const SDL_GPUTextureSamplerBinding of_sky{sky_table.get(), mixing.get()};
    SDL_BindGPUFragmentSamplers(pass, 0, &of_sky, 1);
    shadows->bind(pass);
    lit_cells->bind(pass);
    bind_mirror(pass, 4);
    bind_mirrored_clouds(pass, 7);
    lamps->bind(pass);
    shapes->textures().bind(pass, 8, patterns);
    shapes->textures().bind_relief(pass, 9, pattern_reliefs);
    SDL_BindGPUGraphicsPipeline(pass, programs.solid.get());
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        run(i, solid_commands[i].size());
    }
    SDL_BindGPUGraphicsPipeline(pass, programs.cut_out.get());
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        run(i, cut_out_commands[i].size());
    }
    // What stands still comes before the things that say where they were: whatever is drawn over one of those would else be taken for it.
    models->draw_solid(buffer, pass);
    shapes->draw(buffer, pass);
    SDL_BindGPUIndexBuffer(pass, &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);  // what follows needs it again
    if (smoother) {
        const Camera* const before = smoother->old_camera();
        const Camera& old = before != nullptr ? *before : camera;
        const std::array<std::array<float, 4>, 3> past{four(old.right, old.half_width), four(old.up, old.half_height), four(old.forward, old.nearest)};
        SDL_PushGPUFragmentUniformData(buffer, 2, past.data(), sizeof(past));
        models->draw_moving(buffer, pass);
        shapes->draw_moving(buffer, pass);
        SDL_BindGPUIndexBuffer(pass, &corners, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    }
    if (!old_places.empty()) {  // after all of the land: where that hides a thing, nothing of the thing may be written
        const NamedWork work(buffer, "things");
        const std::array<std::uint32_t, 4> first{static_cast<std::uint32_t>(section_places.size() - old_places.size()), 0, 0, 0};
        SDL_PushGPUVertexUniformData(buffer, 1, first.data(), sizeof(first));
        shapes->textures().bind(pass, 8, patterns);  // those of the shapes lay there
        shapes->textures().bind_relief(pass, 9, pattern_reliefs);
        SDL_BindGPUGraphicsPipeline(pass, programs.thing_solid.get());
        for (std::uint32_t i = 0; i < blocks.size(); ++i) {
            run(i, thing_solid_commands[i].size());
        }
        SDL_BindGPUGraphicsPipeline(pass, programs.thing_cut_out.get());
        for (std::uint32_t i = 0; i < blocks.size(); ++i) {
            run(i, thing_cut_out_commands[i].size());
        }
    }
    {
        const NamedWork work(buffer, "the sky");
        SDL_BindGPUGraphicsPipeline(pass, programs.sky.get());
        SDL_PushGPUFragmentUniformData(buffer, 0, &for_sky, sizeof(for_sky));
        const SDL_GPUTextureSamplerBinding of_clouds{cloud_map.get(), mixing.get()};
        SDL_BindGPUFragmentSamplers(pass, 1, &of_clouds, 1);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
    }
    numbers.calls += waters->draw(buffer, pass, *this, camera.eye);
    if (framed) {
        draw_outline(buffer, pass, camera);
    }
    if (!line_ends.empty()) {
        draw_debug(pass);
    }
    SDL_BindGPUFragmentSamplers(pass, 0, &of_sky, 1);
    shadows->bind(pass);  // the clouds lay there
    lit_cells->bind(pass);
    bind_mirror(pass, 4);
    bind_mirrored_clouds(pass, 7);
    if (!glass_runs.empty()) {
        // Panes side by side must not reach over each other, or their common edge would be tinted twice.
        leaning.eye_rest[3] = 0;
        SDL_PushGPUVertexUniformData(buffer, 0, &leaning, sizeof(leaning));
        SDL_BindGPUGraphicsPipeline(pass, programs.glass.get());
        for (const Run& one : glass_runs) {
            run(one.block, one.count);
        }
    }
    // After the panes of the land: right for whoever sits in a tram, wrong only where its window is seen through one of a house.
    models->draw_clear(buffer, pass);
    if (!smoother) {
        puffs->draw_in_scene(buffer, pass, *this, camera.eye);
    }
    numbers.triangles += models->triangles() + shapes->triangles();
    numbers.calls += models->calls() + shapes->calls();
}

void CardPainter::Parts::finish_picture(SDL_GPUCommandBuffer* buffer, const Camera& camera) {
    // Enlarging comes after the light has become screen colours, which is what its methods are made for, and before the letters.
    SDL_GPUTexture* lit = light.get();
    if (smoother) {
        if (occlusion && !smoother->rests()) {
            lit = occlusion->run(buffer, camera, smoother->shift(), lit, depth.get(), nearest);
        }
        if (!smoother->rests()) {
            puffs->draw_after(buffer, *this, camera.eye, lit);  // after the soft shade, which has nothing to do with smoke
        }
        lit = smoother->run(buffer, lit, depth.get(), moved.get());
    }
    glow->shrink(buffer, lit, mixing);
    const bool adapts = eye->used() && glow->small() != nullptr;
    if (adapts) {
        eye->run(buffer, glow->small(), day.exposure, nearest, mixing);
    }
    glow->spread(buffer, mixing);
    const std::array<float, 4> brightness{day.exposure, glow->picture() != nullptr ? kGlow : 0, adapts ? 1.0F : 0.0F, 0};
    SDL_PushGPUFragmentUniformData(buffer, 0, brightness.data(), sizeof(brightness));
    {
        SDL_GPUColorTargetInfo target{};
        target.texture = small ? small.get() : picture.get();
        target.load_op = SDL_GPU_LOADOP_DONT_CARE;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.cycle = false;
        const RenderPass colours(buffer, "light to colours", target);
        SDL_BindGPUGraphicsPipeline(colours.get(), finish.get());
        const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{lit, nearest.get()}, {glow->picture() != nullptr ? glow->picture() : cloud_map.get(), mixing.get()}, {adapts ? eye->picture() : cloud_map.get(), nearest.get()}}};
        SDL_BindGPUFragmentSamplers(colours.get(), 0, read.data(), 3);
        SDL_DrawGPUPrimitives(colours.get(), 3, 1, 0, 0);
    }
    if (small) {
        enlarger->run(buffer, small.get(), picture.get());
    }
    SDL_GPUColorTargetInfo target{};
    target.texture = picture.get();
    target.load_op = SDL_GPU_LOADOP_LOAD;
    target.store_op = SDL_GPU_STOREOP_STORE;
    if (!flat.empty()) {
        draw_flat(buffer, target);
    }
    if (overlay != nullptr && overlay->wanted()) {
        overlay->send(buffer);
        const RenderPass tools(buffer, "developers' tools", target);
        overlay->draw(buffer, tools.get());
    }
}

void CardPainter::Parts::draw_flat(SDL_GPUCommandBuffer* buffer, const SDL_GPUColorTargetInfo& target) {
    const RenderPass on_top(buffer, "menu and letters", target);
    SDL_GPURenderPass* const pass = on_top.get();
    SDL_BindGPUGraphicsPipeline(pass, flat_boxes.get());
    const std::array<float, 4> size{static_cast<float>(width), static_cast<float>(height), 0, 0};
    SDL_PushGPUVertexUniformData(buffer, 0, size.data(), sizeof(size));
    SDL_GPUBuffer* const read = flat_buffer.get();
    SDL_BindGPUVertexStorageBuffers(pass, 0, &read, 1);
    SDL_DrawGPUPrimitives(pass, 6, static_cast<Uint32>(flat.size()), 0, 0);
}

void CardPainter::Parts::send_flat(SDL_GPUCommandBuffer* buffer) {
    if (!flat_changed || flat.empty()) {
        return;
    }
    const auto bytes = static_cast<std::uint32_t>(flat.size() * sizeof(FlatBox));
    if (flat.size() > flat_room) {
        const std::size_t larger = std::bit_ceil(std::max<std::size_t>(flat.size(), 1024));
        flat_buffer = make_buffer(device, "flat boxes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(larger * sizeof(FlatBox)));
        flat_room = larger;
    }
    const CardTransfer way = make_transfer(device, "flat boxes on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"), flat.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device, way.get());
    const CopyPass pass(buffer, "send flat boxes");
    const SDL_GPUTransferBufferLocation from{way.get(), 0};
    const SDL_GPUBufferRegion to{flat_buffer.get(), 0, bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    flat_changed = false;
}

void CardPainter::Parts::draw_outline(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Camera& camera) {
    const Vec3 low = framed->low - camera.eye, high = framed->high - camera.eye;
    const float strip = std::max(1.0F, static_cast<float>(scene.height) / 540);  // pixels
    const std::array<float, 8> box{low.x, low.y, low.z, strip / static_cast<float>(scene.width), high.x, high.y, high.z, strip / static_cast<float>(scene.height)};
    SDL_PushGPUVertexUniformData(buffer, 1, box.data(), sizeof(box));
    SDL_BindGPUGraphicsPipeline(pass, programs.lines.get());
    SDL_DrawGPUPrimitives(pass, 12 * 6, 1, 0, 0);
}

// Two ends for each line. The eye is taken away here and not on the card: these are doubles, and only the small rest becomes floats,
// so a line does not shake 200 km from the middle of the world.
void CardPainter::Parts::fill_debug(const Camera& camera) {
    line_ends.clear();
    for (const bool through_walls : {false, true}) {
        for (const DebugLine& line : debug_list) {
            if (line.through_walls == through_walls) {
                line_ends.push_back({line.from - camera.eye, line.colour});
                line_ends.push_back({line.to - camera.eye, line.colour});
            }
        }
        if (!through_walls) {
            hidden_ends = line_ends.size();
        }
    }
}

void CardPainter::Parts::send_debug(SDL_GPUCommandBuffer* buffer) {
    if (line_ends.empty()) {
        return;
    }
    const Timed timed("send debug lines");
    const auto bytes = static_cast<std::uint32_t>(line_ends.size() * sizeof(LineEnd));
    if (line_ends.size() > line_room) {
        const std::size_t room = std::bit_ceil(std::max<std::size_t>(line_ends.size(), 1024));
        const auto room_bytes = static_cast<std::uint32_t>(room * sizeof(LineEnd));
        line_room = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        line_buffer = make_buffer(device, "debug lines", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, room_bytes);
        line_way = make_transfer(device, "debug lines on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, room_bytes);
        line_room = room;
    }
    // `true`: other memory, should the card still be fetching the lines of the last picture.
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, line_way.get(), true), "the way to the graphics card"), line_ends.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device, line_way.get());
    const CopyPass pass(buffer, "send debug lines");
    const SDL_GPUTransferBufferLocation from{line_way.get(), 0};
    const SDL_GPUBufferRegion to{line_buffer.get(), 0, bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
}

void CardPainter::Parts::draw_debug(SDL_GPURenderPass* pass) {
    const Timed timed("draw debug lines");
    const auto run = [&](const CardPipeline& pipeline, std::size_t from, std::size_t to) {  // ends, not lines
        if (from == to) {
            return;
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
        SDL_GPUBuffer* const read = line_buffer.get();
        SDL_BindGPUVertexStorageBuffers(pass, 0, &read, 1);
        SDL_DrawGPUPrimitives(pass, static_cast<std::uint32_t>(to - from), 1, static_cast<std::uint32_t>(from), 0);
    };
    run(programs.debug, 0, hidden_ends);
    run(programs.debug_through, hidden_ends, line_ends.size());
}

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
        p.shapes->send(buffer, before);
        p.lamps->send(buffer, camera, p.shadows->light_lamps(p.lamps->all(), camera.eye));
        p.lit_cells->send(buffer);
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
    p.draw_world(buffer, camera);
    p.finish_picture(buffer, camera);
    const Timed submitting("submit");
    p.shadows->handing_in();
    SDL_GPUFence* const fence = work.hand_in_with_fence("the graphics card did not take the picture");
    p.shadows->handed_in();
    p.eye->handed_in();
    if (p.smoother) {
        p.smoother->handed_in();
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
