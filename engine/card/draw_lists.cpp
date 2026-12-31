// What is to be drawn in this picture: from the sections and things that the game names to lists of commands on the card.
#include <algorithm>
#include <bit>
#include <cstring>

#include "engine/base/must.hpp"
#include "engine/card/models.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/puffs.hpp"
#include "engine/card/shadows.hpp"
#include "engine/card/shapes.hpp"
#include "engine/card/water.hpp"

namespace engine {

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
        static_cast<void>(ENGINE_SHOULD(found != nullptr));
        const Kept& mesh = found != nullptr ? *found : kNothing;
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
                numbers.triangles += std::size_t{to - from} * 2;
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

}  // namespace engine
