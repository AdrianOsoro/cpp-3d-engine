#include "app/region_build.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "net/send_extras.hpp"

namespace {

// Every chunk carries the version of the region it was built for, written as 64 bits of bedrock or air, 8 by 8, on its
// underside, where nobody sees it. The server saves a chunk's blocks and its mark together but saves chunks at different
// times, so after a crash some may be new and others old or empty: the region is finished only if all of them agree.
constexpr int kSide = 8;
constexpr int kChunks = region_size / 16;
constexpr int kTopLayer = 15 * 256;  // of the section just below the region
constexpr std::string_view kMarkBlock = "minecraft:bedrock";

// Where a region lies, as far as its marks are concerned.
struct Site {
    int x0, z0, bottom;
};
Site site_of(const World& world) { return {world.x0(), world.z0(), world.bottom()}; }

Vec3 mark_section(const Site& site, int chunk) {
    return {site.x0 / 16 + chunk % kChunks, site.bottom / 16 - 1, site.z0 / 16 + chunk / kChunks};
}

int mark_cell(int bit) { return kTopLayer + bit / kSide * 16 + bit % kSide; }

std::array<BlockId, section_cells> mark_cells(std::uint64_t mark, BlockId block) {
    std::array<BlockId, section_cells> cells;
    cells.fill(untouched);
    for (int bit = 0; bit < 64; ++bit) {
        cells[static_cast<std::size_t>(mark_cell(bit))] = (mark >> bit & 1) != 0 ? block : air;
    }
    return cells;
}

// The marks of all chunks, the last one first, because that one is missing whenever a build did not get to its end.
// Stops at the first that `goes_on` refuses, so a region that was never built costs one look.
void read_marks(Bridge& bridge, const Site& site, const std::function<bool(std::uint64_t)>& goes_on) {
    constexpr BlockId kBlock = 1;
    bridge.define_palette(std::array{std::string("minecraft:air"), std::string(kMarkBlock)});
    std::deque<std::uint32_t> under_way;
    int next = kChunks * kChunks - 1;
    std::size_t at_once = 1;
    bool going = true;
    while (going || !under_way.empty()) {
        while (going && next >= 0 && under_way.size() < at_once) {
            under_way.push_back(bridge.request_section(mark_section(site, next--)));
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

// `only_blocks` is what an older plugin, which cannot hold words, was given instead.
bool marked_with(Bridge& bridge, const Site& site, std::uint64_t wanted, std::uint64_t only_blocks) {
    bool all = true, words = true;
    read_marks(bridge, site, [&](std::uint64_t mark) {
        words = words && mark == wanted;
        return all = mark == wanted || mark == only_blocks;
    });
    // A server with an older plugin cannot hold the words, and building again would not change that.
    return all && (words || !knows_extras(bridge));
}

}  // namespace

Contents contents_of(const World& world) {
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
    const auto mark = [&] { return hash == 0 ? 1 : hash; };  // no mark at all reads as 0
    Contents contents{extras_of(world), mark(), 0};
    for (const PlacedExtra& extra : contents.extras) {
        wire::Writer bytes;
        extras_wire::write(bytes, extra);
        for (const std::uint8_t byte : bytes.bytes()) {
            mix(byte);
        }
    }
    contents.fingerprint = mark();
    return contents;
}

std::uint64_t fingerprint(const World& world) { return contents_of(world).fingerprint; }

bool has_marks(Bridge& bridge, int region_x, int region_z, int bottom, std::uint64_t fingerprint) {
    return marked_with(bridge, {region_x * region_size, region_z * region_size, bottom}, fingerprint, fingerprint);
}

bool is_up_to_date(Bridge& bridge, const World& world) { return is_up_to_date(bridge, world, contents_of(world)); }

bool is_up_to_date(Bridge& bridge, const World& world, const Contents& contents) {
    return marked_with(bridge, site_of(world), contents.fingerprint, contents.blocks_only);
}

bool is_finished(Bridge& bridge, const World& world) {
    int marked = 0, seen = 0;
    bool last_is_marked = false;
    read_marks(bridge, site_of(world), [&](std::uint64_t mark) {
        marked += mark != 0 ? 1 : 0;
        last_is_marked = last_is_marked || (seen == 0 && mark != 0);
        ++seen;
        return last_is_marked;
    });
    // Earlier versions of this program marked only the last chunk; what they built is kept too.
    return last_is_marked && (marked == seen || marked == 1);
}

BuildResult build_region(Bridge& bridge, const World& world, const std::optional<Arrival>& arrival, const std::optional<Heights>& before) {
    return build_region(bridge, world, contents_of(world), arrival, before);
}

BuildResult build_region(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Arrival>& arrival, const std::optional<Heights>& before) {
    const std::vector<PlacedExtra>& extras = contents.extras;
    const bool words = extras.empty() || knows_extras(bridge);
    std::vector<std::string> states(world.palette().states().begin(), world.palette().states().end());
    const auto known = std::ranges::find(states, kMarkBlock);
    const auto mark_block = static_cast<BlockId>(known - states.begin());
    if (known == states.end()) {
        states.emplace_back(kMarkBlock);
    }
    bridge.define_palette(states);
    const std::uint64_t mark = words ? contents.fingerprint : contents.blocks_only;
    const std::array<BlockId, section_cells> nothing{};
    static_assert(air == 0);
    // Without a mark while it changes, so that a chunk saved halfway is known for what it is.
    const auto no_mark = mark_cells(0, mark_block), new_mark = mark_cells(mark, mark_block);
    const bool whole = bridge.takes_chunks();
    std::vector<Bridge::SectionAt> sections;
    for (int chunk = 0; chunk < kChunks * kChunks; ++chunk) {
        const Vec3 marked = mark_section(site_of(world), chunk);
        sections.assign({{marked.y, no_mark}});
        for (int y = 0; y < world.grid().sections().y; ++y) {
            const ConstSection cells = world.grid().section(chunk % kChunks, y, chunk / kChunks);
            if (std::ranges::any_of(cells, [](BlockId cell) { return cell != untouched; })) {
                sections.push_back({world.bottom() / 16 + y, cells});
            }
        }
        if (before) {
            // From the section with the old marks up to the old top. Where there is air already this costs next to nothing.
            for (int y = before->bottom / 16 - 1; y < before->top / 16; ++y) {
                if (y < world.bottom() / 16 - 1 || y >= world.top() / 16) {
                    sections.push_back({y, nothing});
                }
            }
        }
        if (chunk < kChunks * kChunks - 1) {
            sections.push_back({marked.y, new_mark});
        }
        if (whole) {
            bridge.set_chunk(marked.x, marked.z, sections);
        } else {
            for (const auto& [y, cells] : sections) {
                bridge.set_section({marked.x, y, marked.z}, cells);
            }
        }
    }
    const BuildResult result = bridge.finish();
    // Before the last mark: with it, the region is never sent again, and these would never be made up for.
    if (words) {
        send_extras(bridge, extras);
    } else {
        std::println("  (this server has an older plugin, so {} signs, banners and books stay empty)", extras.size());
    }
    if (arrival) {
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
    bridge.set_section(mark_section(site_of(world), kChunks * kChunks - 1), new_mark);
    bridge.finish();
    return result;
}
