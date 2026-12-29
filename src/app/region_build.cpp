#include "app/region_build.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <numeric>
#include <optional>
#include <print>
#include <span>
#include <chrono>
#include <string>
#include <thread>
#include <string_view>
#include <vector>

#include "net/send_extras.hpp"
#include "net/send_grid.hpp"

namespace {

// Every chunk carries a mark that says what it was built as, written as 64 bits of bedrock or air, 8 by 8, on its
// underside, where nobody sees it. The server saves a chunk's blocks and its mark together but saves chunks at different
// times, so after a crash some may be new and others old or empty: the region is finished only if every mark is the one
// that belongs there. A list of the marks in a file of ours would not know what the server had saved, and would take 8 KB
// for every region.
constexpr int kSide = 8;
constexpr int kChunks = region_size / 16;
constexpr int kInAll = kChunks * kChunks;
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

void write_mark(Bridge& bridge, const World& world, int chunk, std::uint64_t mark, BlockId block) {
    std::array<BlockId, section_cells> cells;
    cells.fill(untouched);
    for (int bit = 0; bit < 64; ++bit) {
        cells[static_cast<std::size_t>(mark_cell(bit))] = (mark >> bit & 1) != 0 ? block : air;
    }
    bridge.set_section(mark_section(site_of(world), chunk), cells);
}

// The marks of all chunks, the last one first, because that one is missing whenever a build did not get to its end.
// Stops at the first that `goes_on` refuses, so a region that was never built costs one look.
void read_marks(Bridge& bridge, const Site& site, const std::function<bool(int chunk, std::uint64_t mark)>& goes_on) {
    constexpr BlockId kBlock = 1;
    bridge.define_palette(std::array{std::string("minecraft:air"), std::string(kMarkBlock)});
    std::deque<std::uint32_t> under_way;
    int next = kInAll - 1, chunk = next;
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
        going = going && goes_on(chunk--, mark);
        at_once = bridge.max_waiting();
    }
    bridge.finish();  // lets go of the chunks, which would otherwise stay loaded for as long as this program runs
}

// FNV-1a, a whole number at a time.
class Hash {
public:
    void mix(std::uint64_t value) { hash_ = (hash_ ^ value) * 0x100000001b3; }
    void mix(std::string_view text) {
        for (const char c : text) {
            mix(static_cast<unsigned char>(c));
        }
        mix(0x100);
    }
    std::uint64_t mark() const { return hash_ == 0 ? 1 : hash_; }  // no mark at all reads as 0

private:
    std::uint64_t hash_ = 0xcbf29ce484222325;
};

std::uint64_t together(std::span<const std::uint64_t> marks) {
    Hash hash;
    for (const std::uint64_t mark : marks) {
        hash.mix(mark);
    }
    return hash.mark();
}

// As every version before the marks of single chunks made it.
std::uint64_t old_mark(const World& world, std::span<const PlacedExtra> extras) {
    Hash hash;
    for (const std::string& state : world.palette().states()) {
        hash.mix(state);
    }
    const Vec3 count = world.grid().sections();
    for (int z = 0; z < count.z; ++z) {
        for (int x = 0; x < count.x; ++x) {
            for (int y = 0; y < count.y; ++y) {
                for (const BlockId cell : world.grid().section(x, y, z)) {
                    hash.mix(cell);
                }
            }
        }
    }
    for (const PlacedExtra& extra : extras) {
        wire::Writer bytes;
        extras_wire::write(bytes, extra);
        for (const std::uint8_t byte : bytes.bytes()) {
            hash.mix(byte);
        }
    }
    return hash.mark();
}

int chunk_of(const World& world, const Vec3& at) { return (at.z - world.z0()) / 16 * kChunks + (at.x - world.x0()) / 16; }

std::vector<int> all_chunks() {
    std::vector<int> all(static_cast<std::size_t>(kInAll));
    std::ranges::iota(all, 0);
    return all;
}

}  // namespace

Contents contents_of(const World& world) {
    // By name, because the numbers of the palette shift as soon as one more kind of block is used anywhere in the region.
    std::vector<std::uint64_t> names;
    for (const std::string& state : world.palette().states()) {
        Hash name;
        name.mix(state);
        names.push_back(name.mark());
    }
    Contents contents{.extras = extras_of(world), .chunks = {}, .blocks_only = {}, .fingerprint = 0};
    std::vector<Hash> hashes(static_cast<std::size_t>(kInAll));
    for (int chunk = 0; chunk < kInAll; ++chunk) {
        Hash& hash = hashes[static_cast<std::size_t>(chunk)];
        hash.mix(static_cast<std::uint64_t>(world.bottom()));
        hash.mix(static_cast<std::uint64_t>(world.top()));
        for (int y = 0; y < world.grid().sections().y; ++y) {
            for (const BlockId cell : world.grid().section(chunk % kChunks, y, chunk / kChunks)) {
                hash.mix(cell < names.size() ? names[cell] : cell);
            }
        }
        contents.blocks_only.push_back(hash.mark());
    }
    for (const PlacedExtra& extra : contents.extras) {
        wire::Writer bytes;
        extras_wire::write(bytes, extra);
        for (const std::uint8_t byte : bytes.bytes()) {
            hashes[static_cast<std::size_t>(chunk_of(world, extra.at))].mix(byte);
        }
    }
    for (const Hash& hash : hashes) {
        contents.chunks.push_back(hash.mark());
    }
    contents.fingerprint = together(contents.chunks);
    return contents;
}

std::uint64_t fingerprint(const World& world) { return contents_of(world).fingerprint; }

bool has_marks(Bridge& bridge, int region_x, int region_z, int bottom, std::uint64_t fingerprint) {
    std::vector<std::uint64_t> found(static_cast<std::size_t>(kInAll));
    bool all = true;
    read_marks(bridge, {region_x * region_size, region_z * region_size, bottom}, [&](int chunk, std::uint64_t mark) {
        found[static_cast<std::size_t>(chunk)] = mark;
        return all = mark != 0;
    });
    return all && together(found) == fingerprint;
}

bool is_up_to_date(Bridge& bridge, const World& world) { return is_up_to_date(bridge, world, contents_of(world)); }

bool is_up_to_date(Bridge& bridge, const World& world, const Contents& contents) {
    return outdated_chunks(bridge, world, contents, std::nullopt).empty();
}

std::vector<int> outdated_chunks(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Built>& built) {
    const bool comparable = built && built->bottom == world.bottom() && built->top == world.top();
    std::vector<std::uint64_t> found(static_cast<std::size_t>(kInAll));
    std::vector<int> differing;
    bool words = true, all_marked = true;
    read_marks(bridge, site_of(world), [&](int chunk, std::uint64_t mark) {
        const auto i = static_cast<std::size_t>(chunk);
        found[i] = mark;
        all_marked = all_marked && mark != 0;
        words = words && mark == contents.chunks[i];
        // An older plugin, which cannot hold words, was given the other mark.
        if (mark != contents.chunks[i] && mark != contents.blocks_only[i]) {
            differing.push_back(chunk);
        }
        return all_marked && (differing.empty() || comparable);
    });
    // A server with an older plugin cannot hold the words, and building again would not change that.
    if (all_marked && differing.empty() && (words || !knows_extras(bridge))) {
        return {};
    }
    if (!all_marked || !comparable || together(found) != built->fingerprint) {
        return all_chunks();
    }
    differing.clear();
    for (int chunk = 0; chunk < kInAll; ++chunk) {
        if (found[static_cast<std::size_t>(chunk)] != contents.chunks[static_cast<std::size_t>(chunk)]) {
            differing.push_back(chunk);
        }
    }
    return differing;
}

bool takes_over_old_marks(Bridge& bridge, const World& world, const Contents& contents) {
    const std::uint64_t old = old_mark(world, contents.extras);
    std::vector<int> replaced;
    bool all = true;
    // Some may be replaced already, if that was cut off. Either kind proves that its chunk is right.
    read_marks(bridge, site_of(world), [&](int chunk, std::uint64_t mark) {
        if (mark != contents.chunks[static_cast<std::size_t>(chunk)]) {
            replaced.push_back(chunk);
            all = mark == old;
        }
        return all;
    });
    if (!all) {
        return false;
    }
    bridge.define_palette(std::array{std::string("minecraft:air"), std::string(kMarkBlock)});
    for (const int chunk : replaced) {
        write_mark(bridge, world, chunk, contents.chunks[static_cast<std::size_t>(chunk)], 1);
    }
    bridge.finish();
    return true;
}

bool is_finished(Bridge& bridge, const World& world) {
    int marked = 0, seen = 0;
    bool last_is_marked = false;
    read_marks(bridge, site_of(world), [&](int, std::uint64_t mark) {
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
    return build_region(bridge, world, contents, arrival, before, all_chunks());
}

BuildResult build_region(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Arrival>& arrival, const std::optional<Heights>& before, std::span<const int> chunks) {
    std::vector<bool> goes(static_cast<std::size_t>(kInAll)), waits(static_cast<std::size_t>(kInAll));
    for (const int chunk : chunks) {
        goes[static_cast<std::size_t>(chunk)] = true;
    }
    std::vector<PlacedExtra> extras;
    for (const PlacedExtra& extra : contents.extras) {
        const auto chunk = static_cast<std::size_t>(chunk_of(world, extra.at));
        if (goes[chunk]) {
            extras.push_back(extra);
            waits[chunk] = true;
        }
    }
    constexpr int kLast = kInAll - 1;
    waits[kLast] = true;
    const bool words = contents.extras.empty() || knows_extras(bridge);
    std::vector<std::string> states(world.palette().states().begin(), world.palette().states().end());
    const auto known = std::ranges::find(states, kMarkBlock);
    const auto mark_block = static_cast<BlockId>(known - states.begin());
    if (known == states.end()) {
        states.emplace_back(kMarkBlock);
    }
    bridge.define_palette(states);
    const std::vector<std::uint64_t>& marks = words ? contents.chunks : contents.blocks_only;
    const std::array<BlockId, section_cells> nothing{};
    static_assert(air == 0);
    // From here until the end the last mark is missing, whichever chunks are sent: so a building that was cut off shows.
    write_mark(bridge, world, kLast, 0, mark_block);
    for (const int chunk : chunks) {
        // Without a mark while it changes, so that a chunk saved halfway is known for what it is.
        write_mark(bridge, world, chunk, 0, mark_block);
        for (int y = 0; y < world.grid().sections().y; ++y) {
            const ConstSection cells = world.grid().section(chunk % kChunks, y, chunk / kChunks);
            if (std::ranges::any_of(cells, [](BlockId cell) { return cell != untouched; })) {
                bridge.set_section({world.x0() / 16 + chunk % kChunks, world.bottom() / 16 + y, world.z0() / 16 + chunk / kChunks}, cells);
            }
        }
        if (before) {
            // From the section with the old marks up to the old top. Where there is air already this costs next to nothing.
            for (int y = before->bottom / 16 - 1; y < before->top / 16; ++y) {
                if (y < world.bottom() / 16 - 1 || y >= world.top() / 16) {
                    bridge.set_section({world.x0() / 16 + chunk % kChunks, y, world.z0() / 16 + chunk / kChunks}, nothing);
                }
            }
        }
        if (!waits[static_cast<std::size_t>(chunk)]) {
            write_mark(bridge, world, chunk, marks[static_cast<std::size_t>(chunk)], mark_block);
        }
        if (chunks.size() < 1024) {  // measuring only: slow enough to be killed between two chunks
            bridge.finish();
            std::println("  sent chunk {}", chunk);
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
    const BuildResult result = bridge.finish();
    // Before the marks of their chunks: with those they are never sent again, and would never be made up for.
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
    for (const int chunk : chunks) {
        if (waits[static_cast<std::size_t>(chunk)] && chunk != kLast) {
            write_mark(bridge, world, chunk, marks[static_cast<std::size_t>(chunk)], mark_block);
        }
    }
    bridge.finish();  // so that the last mark is not there before the server has confirmed all the others
    write_mark(bridge, world, kLast, marks[kLast], mark_block);
    bridge.finish();
    return result;
}

ReadBack read_back(Bridge& bridge, const World& world) {
    const Contents contents = contents_of(world);
    PerChunk differing;
    ReadBack result;
    result.blocks = count_differences(bridge, world.palette(), world.grid(), &differing);
    result.words = count_extra_differences(bridge, contents.extras, &differing);
    if (!differing.empty()) {
        read_marks(bridge, site_of(world), [&](int chunk, std::uint64_t mark) {
            const auto i = static_cast<std::size_t>(chunk);
            if (mark == contents.chunks[i] || mark == contents.blocks_only[i]) {
                const auto found = differing.find({world.x0() / 16 + chunk % kChunks, world.z0() / 16 + chunk / kChunks});
                result.changed_since += found == differing.end() ? 0 : found->second;
            }
            return true;
        });
    }
    return result;
}
