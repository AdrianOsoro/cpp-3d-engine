#include "app/region_build.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "country/arrival.hpp"

namespace {

// Every chunk carries the version of the region it was built for, written as 64 bits of bedrock or air, 8 by 8, on its
// underside, where nobody sees it. The server saves a chunk's blocks and its mark together but saves chunks at different
// times, so after a crash some may be new and others old or empty: the region is finished only if all of them agree.
constexpr int kSide = 8;
constexpr int kChunks = region_size / 16;
constexpr int kSections = (top_y - bottom_y) / 16;
constexpr int kTopLayer = 15 * 256;  // of the section just below the region
constexpr std::string_view kMarkBlock = "minecraft:bedrock";

Vec3 mark_section(const World& world, int chunk) {
    return {world.x0() / 16 + chunk % kChunks, bottom_y / 16 - 1, world.z0() / 16 + chunk / kChunks};
}

int mark_cell(int bit) { return kTopLayer + bit / kSide * 16 + bit % kSide; }

void write_mark(Bridge& bridge, const World& world, int chunk, std::uint64_t mark, BlockId block) {
    std::array<BlockId, section_cells> cells;
    cells.fill(untouched);
    for (int bit = 0; bit < 64; ++bit) {
        cells[static_cast<std::size_t>(mark_cell(bit))] = (mark >> bit & 1) != 0 ? block : air;
    }
    bridge.set_section(mark_section(world, chunk), cells);
}

// The marks of all chunks, the last one first, because that one is missing whenever a build did not get to its end.
// Stops at the first that `goes_on` refuses, so a region that was never built costs one look.
void read_marks(Bridge& bridge, const World& world, const std::function<bool(std::uint64_t)>& goes_on) {
    constexpr BlockId kBlock = 1;
    bridge.define_palette(std::array{std::string("minecraft:air"), std::string(kMarkBlock)});
    std::deque<std::uint32_t> under_way;
    int next = kChunks * kChunks - 1;
    std::size_t at_once = 1;
    bool going = true;
    while (going || !under_way.empty()) {
        while (going && next >= 0 && under_way.size() < at_once) {
            under_way.push_back(bridge.request_section(mark_section(world, next--)));
        }
        if (under_way.empty()) {
            break;
        }
        const auto cells = bridge.read_section(under_way.front());
        under_way.pop_front();
        std::uint64_t mark = 0;
        for (int bit = 0; bit < 64; ++bit) {
            if (cells[static_cast<std::size_t>(mark_cell(bit))] == kBlock) {
                mark |= std::uint64_t{1} << bit;
            }
        }
        going = going && goes_on(mark);
        at_once = bridge.max_waiting();
    }
    bridge.finish();  // lets go of the chunks, which would otherwise stay loaded for as long as this program runs
}

}  // namespace

std::uint64_t fingerprint(const World& world) {
    // FNV-1a over the names, then over whole cells.
    std::uint64_t hash = 0xcbf29ce484222325;
    const auto mix = [&](std::uint64_t value) { hash = (hash ^ value) * 0x100000001b3; };
    for (const std::string& state : world.palette().states()) {
        for (const char c : state) {
            mix(static_cast<unsigned char>(c));
        }
        mix(0x100);
    }
    const Vec3 count = world.grid().sections();
    for (int z = 0; z < count.z; ++z) {
        for (int x = 0; x < count.x; ++x) {
            for (int y = 0; y < count.y; ++y) {
                for (const BlockId cell : world.grid().section(x, y, z)) {
                    mix(cell);
                }
            }
        }
    }
    // A region of ordinary colours keeps the mark it always had.
    for (const biome::Kind kind : world.biomes.cells()) {
        if (kind != biome::Kind::mild) {
            for (const biome::Kind each : world.biomes.cells()) {
                for (const char c : biome::colours_of(each).name) {
                    mix(static_cast<unsigned char>(c));
                }
            }
            break;
        }
    }
    return hash == 0 ? 1 : hash;  // no mark at all reads as 0
}

bool is_up_to_date(Bridge& bridge, const World& world) {
    const std::uint64_t wanted = fingerprint(world);
    bool all = true;
    read_marks(bridge, world, [&](std::uint64_t mark) { return all = mark == wanted; });
    return all;
}

bool is_finished(Bridge& bridge, const World& world) {
    int marked = 0, seen = 0;
    bool last_is_marked = false;
    read_marks(bridge, world, [&](std::uint64_t mark) {
        marked += mark != 0 ? 1 : 0;
        last_is_marked = last_is_marked || (seen == 0 && mark != 0);
        ++seen;
        return last_is_marked;
    });
    // Earlier versions of this program marked only the last chunk; what they built is kept too.
    return last_is_marked && (marked == seen || marked == 1);
}

BuildResult build_region(Bridge& bridge, const World& world, const Atlas& atlas) {
    std::vector<std::string> states(world.palette().states().begin(), world.palette().states().end());
    const auto known = std::ranges::find(states, kMarkBlock);
    const auto mark_block = static_cast<BlockId>(known - states.begin());
    if (known == states.end()) {
        states.emplace_back(kMarkBlock);
    }
    if (!bridge.set_biomes(world.x0() / 16, world.z0() / 16, world.biomes)) {
        std::println("  (this server has an older plugin, which cannot colour the grass; update it to see dry and cold land)");
    }
    bridge.define_palette(states);
    const std::uint64_t mark = fingerprint(world);
    for (int chunk = 0; chunk < kChunks * kChunks; ++chunk) {
        // Without a mark while it changes, so that a chunk saved halfway is known for what it is.
        write_mark(bridge, world, chunk, 0, mark_block);
        for (int y = 0; y < kSections; ++y) {
            const ConstSection cells = world.grid().section(chunk % kChunks, y, chunk / kChunks);
            if (std::ranges::any_of(cells, [](BlockId cell) { return cell != untouched; })) {
                bridge.set_section({world.x0() / 16 + chunk % kChunks, bottom_y / 16 + y, world.z0() / 16 + chunk / kChunks}, cells);
            }
        }
        if (chunk < kChunks * kChunks - 1) {
            write_mark(bridge, world, chunk, mark, mark_block);
        }
    }
    const BuildResult result = bridge.finish();
    // Before the last mark: with it, the region is never sent again, and this would never be made up for.
    if (const auto arrival = arrival_in(world, atlas)) {
        try {
            bridge.set_arrival(arrival->feet, arrival->yaw);
        } catch (const RequestError& error) {
            constexpr std::uint16_t kUnknownType = 3;
            if (error.code != kUnknownType) {
                throw;
            }
            std::println("  (this server has an older plugin, so logging in will not lead here; use scripts/play.sh)");
        }
    }
    write_mark(bridge, world, kChunks * kChunks - 1, mark, mark_block);
    bridge.finish();
    return result;
}
