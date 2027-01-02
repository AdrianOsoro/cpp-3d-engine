// What is to be drawn in this picture: from the sections and things that the game names to lists of commands on the card.
#include <algorithm>
#include <bit>
#include <cstring>

#include "engine/base/must.hpp"
#include "engine/card/view_state.hpp"
#include "engine/voxel/looks.hpp"  // only how large cells and sections are

namespace engine {

void CardParts::list_commands(CardView& view, const Camera& camera, std::span<const DrawItem> items) {
    view.section_places.clear();
    view.thing_places.clear();
    for (auto* const lists_of_blocks : {&view.solid_commands, &view.cut_out_commands, &view.thing_solid_commands, &view.thing_cut_out_commands}) {
        lists_of_blocks->resize(blocks.size());
        std::ranges::for_each(*lists_of_blocks, [](std::vector<Command>& list) { list.clear(); });
    }
    view.old_places.clear();
    view.seen_now.clear();
    if (view.smoother && view.smoother->old_camera() == nullptr) {
        view.seen_before.clear();
    }
    view.glass_commands.clear();
    view.panes.clear();
    view.numbers.triangles = 0;
    view.numbers.sections = items.size();
    view.numbers.things_seen_before = view.numbers.things_begun_anew = 0;
    for (std::uint32_t i = 0; i < items.size(); ++i) {
        const DrawItem& item = items[i];
        const Kept* const found = kept.find(item.mesh);
        static constexpr Kept kNothing;  // for one that was given back: that is better than another mesh
        static_cast<void>(ENGINE_SHOULD(found != nullptr));
        const Kept& mesh = found != nullptr ? *found : kNothing;
        const Vec3 low = item.corner - camera.eye;
        view.section_places.push_back({low.x, low.y, low.z, item.cell / kFine});
        if (mesh.starts.back() == 0) {
            continue;
        }
        const bool moves = view.smoother && item.thing != 0;
        std::uint32_t place = i;
        if (moves) {
            place = static_cast<std::uint32_t>(items.size() + view.thing_places.size());
            view.thing_places.push_back(view.section_places.back());
            find_old_place(view, item, camera);
        }
        std::vector<Command>& solid = (moves ? view.thing_solid_commands : view.solid_commands)[mesh.block];
        std::vector<Command>& cut_out = (moves ? view.thing_cut_out_commands : view.cut_out_commands)[mesh.block];
        // Which sides can be seen from the eye at all: an east side only from further east than the section's west end.
        const float edge = item.cell * kSectionEdge;
        const std::array<bool, 6> seen{low.x < 0, low.x + edge > 0, low.y < 0, low.y + edge > 0, low.z < 0, low.z + edge > 0};
        std::uint32_t from = 0, to = 0;  // parts that follow one another go in one command
        const auto end_command = [&](std::vector<Command>& list) {
            if (to > from) {
                list.push_back({(to - from) * 6, 1, 0, static_cast<Sint32>((mesh.first + from) * 4), place});
                view.numbers.triangles += std::size_t{to - from} * 2;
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
    }
    view.section_places.insert(view.section_places.end(), view.thing_places.begin(), view.thing_places.end());
    std::ranges::sort(view.seen_now, {}, &SeenThing::key);
    view.waters.list(*this, camera, items);
    list_panes(view, camera, items);
    view.numbers.commands = view.glass_commands.size() + view.waters.commands().size();
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        view.numbers.commands += view.solid_commands[i].size() + view.cut_out_commands[i].size() + view.thing_solid_commands[i].size() + view.thing_cut_out_commands[i].size();
    }
}

void CardParts::list_panes(CardView& view, const Camera& camera, std::span<const DrawItem> items) {
    std::vector<Pane>& here = view.panes_here;
    std::uint32_t water = 0;  // commands
    for (auto i = static_cast<std::uint32_t>(items.size()); i-- > 0;) {
        const bool wet = water < view.waters.of_cells() && view.waters.commands()[water].first_instance == i;
        const Kept* const mesh = kept.find(items[i].mesh);
        if (mesh == nullptr || (mesh->glass.empty() && !wet)) {
            continue;
        }
        const Vec3 corner = items[i].corner - camera.eye;
        const float sixteenth = items[i].cell / kFine;
        here.clear();
        for (const Panes& glass : mesh->glass) {
            const Pane pane{.low = corner + glass.low * sixteenth, .high = corner + glass.high * sixteenth, .kind = PaneKind::glass_of_cells, .block = mesh->block, .first = static_cast<std::uint32_t>(&glass - mesh->glass.data())};
            const auto across = [&](Vec3 v) { return axis_of(glass.side) == 0 ? v.x : axis_of(glass.side) == 1 ? v.y : v.z; };
            if (is_positive(glass.side) ? across(pane.low) < 0 : across(pane.high) > 0) {  // else all of it looks away
                here.push_back(pane);
            }
        }
        if (wet) {
            here.push_back({.low = corner + mesh->water.low * sixteenth, .high = corner + mesh->water.high * sixteenth, .kind = PaneKind::water_of_cells, .block = mesh->block, .first = water++});
        }
        view.panes.sort_section(here);
        for (Pane& pane : here) {
            if (pane.kind == PaneKind::glass_of_cells) {
                const Panes& glass = mesh->glass[pane.first];
                pane.first = static_cast<std::uint32_t>(view.glass_commands.size());
                view.glass_commands.push_back({glass.count * 6, 1, 0, static_cast<Sint32>((mesh->first + glass.first) * 4), i});
                view.numbers.triangles += std::size_t{glass.count} * 2;
            }
        }
        view.panes.add_section(here);
    }
}

void CardParts::add_panes(CardView& view, const Camera& camera) {
    const std::span<const WaterSurface> surfaces = view.waters.surfaces();
    for (std::uint32_t i = 0; i < surfaces.size(); ++i) {
        const auto [low, high] = box_of(surfaces[i], camera.eye);
        view.panes.add_surface({.low = low, .high = high, .kind = PaneKind::water_surface, .first = i});
    }
    const auto add = [&](std::span<const PlacedPane> panes, PaneKind kind) {
        for (std::uint32_t i = 0; i < panes.size(); ++i) {
            const Vec3 round{panes[i].radius, panes[i].radius, panes[i].radius};
            view.panes.add_thing({.low = panes[i].middle - round, .high = panes[i].middle + round, .kind = kind, .first = i}, panes[i].into);
        }
    };
    if (view.framed) {
        view.panes.add_thing({.low = view.framed->low - camera.eye, .high = view.framed->high - camera.eye, .kind = PaneKind::outline});
    }
    add(view.models.panes(), PaneKind::model);
    add(view.shapes.panes(), PaneKind::shape);
}

void CardParts::find_old_place(CardView& view, const DrawItem& item, const Camera& camera) {
    const SeenThing now{item.thing, item.mesh, item.corner, item.cell};
    const Camera* const old = view.smoother->old_camera();
    const auto same = std::ranges::lower_bound(view.seen_before, now.key(), {}, &SeenThing::key);
    Placement then{{}};  // all 0: nobody knows
    bool known = false;
    if (old != nullptr && same != view.seen_before.end() && same->key() == now.key() && same->cell == item.cell) {
        const Vec3 way = item.corner - same->corner;
        const float wide = item.cell * static_cast<float>(kSectionEdge);  // farther than that nothing goes in one picture: it was put there
        if (dot(way, way) <= wide * wide) {
            const Vec3 shift_back = (same->corner - old->eye) - (item.corner - camera.eye);
            then = {{1, 0, 0, shift_back.x, 0, 1, 0, shift_back.y, 0, 0, 1, shift_back.z}};
            known = true;
        }
    }
    ++(known ? view.numbers.things_seen_before : view.numbers.things_begun_anew);
    view.old_places.push_back(then);
    view.seen_now.push_back(now);
}

void CardParts::send_lists(CardView& view, SDL_GPUCommandBuffer* buffer) {
    if (view.numbers.commands == 0) {
        return;
    }
    const auto grow = [&](CardBuffer& to, std::size_t& room, std::size_t needed, std::size_t size, const char* name, SDL_GPUBufferUsageFlags usage) {
        if (needed > room) {
            const std::size_t larger = std::bit_ceil(std::max<std::size_t>(needed, 1024));
            to = make_buffer(device, name, usage, static_cast<std::uint32_t>(larger * size));
            room = larger;
        }
    };
    grow(view.places, view.place_room, view.section_places.size(), sizeof(PlaceOfSection), "places of sections", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    grow(view.commands, view.command_room, view.numbers.commands, sizeof(Command), "draw commands", SDL_GPU_BUFFERUSAGE_INDIRECT);
    if (!view.old_places.empty()) {
        grow(view.thens, view.then_room, view.old_places.size(), sizeof(Placement), "where things were", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    }
    const auto place_bytes = static_cast<std::uint32_t>(view.section_places.size() * sizeof(PlaceOfSection));
    const auto command_bytes = static_cast<std::uint32_t>(view.numbers.commands * sizeof(Command));
    const auto then_bytes = static_cast<std::uint32_t>(view.old_places.size() * sizeof(Placement));
    if (place_bytes + command_bytes + then_bytes > view.lists_room) {
        const std::uint32_t larger = std::bit_ceil(place_bytes + command_bytes + then_bytes);
        view.lists = make_transfer(device, "lists on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, larger);
        view.lists_room = larger;
    }
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device, view.lists.get(), true), "the way to the graphics card"));
    const auto put = [&](const auto& list) {
        if (!list.empty()) {
            std::memcpy(to, list.data(), list.size() * sizeof(list[0]));
            to += list.size() * sizeof(list[0]);
        }
    };
    put(view.section_places);
    // In the order in which draw_world() runs them.
    std::ranges::for_each(view.solid_commands, put);
    std::ranges::for_each(view.cut_out_commands, put);
    std::ranges::for_each(view.thing_solid_commands, put);
    std::ranges::for_each(view.thing_cut_out_commands, put);
    put(view.glass_commands);  // these two by their place in PaneOrder
    put(view.waters.commands());
    put(view.old_places);
    SDL_UnmapGPUTransferBuffer(device, view.lists.get());
    const CopyPass pass(buffer, "send places and commands");
    const SDL_GPUTransferBufferLocation from_places{view.lists.get(), 0}, from_commands{view.lists.get(), place_bytes};
    const SDL_GPUBufferRegion to_places{view.places.get(), 0, place_bytes}, to_commands{view.commands.get(), 0, command_bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from_places, &to_places, true);
    SDL_UploadToGPUBuffer(pass.get(), &from_commands, &to_commands, true);
    if (then_bytes > 0) {
        const SDL_GPUTransferBufferLocation from_thens{view.lists.get(), place_bytes + command_bytes};
        const SDL_GPUBufferRegion to_thens{view.thens.get(), 0, then_bytes};
        SDL_UploadToGPUBuffer(pass.get(), &from_thens, &to_thens, true);
    }
}

std::uint64_t CardParts::content_of(const CardView& view, const Camera& camera) const {
    std::uint64_t sum = mixed(changes + view.changes, reinterpret_cast<std::uintptr_t>(cloud_map.get()));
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
    add_list(view.section_places);
    std::ranges::for_each(view.solid_commands, add_list);
    std::ranges::for_each(view.cut_out_commands, add_list);
    std::ranges::for_each(view.thing_solid_commands, add_list);
    std::ranges::for_each(view.thing_cut_out_commands, add_list);
    add_list(view.glass_commands);
    for (const SeenThing& one : view.seen_now) {  // someone else in the same place is not the same
        add(one.thing);
    }
    add_list(view.line_ends);
    add(static_cast<std::uint64_t>(view.hidden_ends));
    if (view.framed) {
        add_place(view.framed->low);
        add_place(view.framed->high);
    }
    add_list(view.shift);
    add(cloud_share);
    add(view.shadows.content());
    add(view.models.content());
    add(view.shapes.content());
    add(view.lamps.content());
    add(view.puffs.content());
    add(view.waters.content());
    return sum;
}

}  // namespace engine
