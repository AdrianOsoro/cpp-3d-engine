#include "app/region_build.hpp"

#include <array>
#include <print>
#include <vector>

#include "country/arrival.hpp"
#include "net/send_extras.hpp"
#include "net/send_grid.hpp"
#include "net/wire.hpp"

namespace {

// The version is written as 64 bits of bedrock or air, 8 by 8, on the underside of the region's last chunk, where nobody
// sees it. Keeping it in the world itself means it can never disagree with a world that was copied, reset or restored.
constexpr int kSide = 8;
constexpr int kChunks = region_size / 16;
constexpr int kTopLayer = 15 * 256;  // of the section just below the region
constexpr BlockId kBedrock = 1;

Vec3 mark_section(const World& world) { return {world.x0() / 16 + kChunks - 1, bottom_y / 16 - 1, world.z0() / 16 + kChunks - 1}; }

int mark_cell(int bit) { return kTopLayer + bit / kSide * 16 + bit % kSide; }

Palette mark_palette() {
    Palette palette;
    palette.add("minecraft:bedrock");
    return palette;
}

void write_mark(Bridge& bridge, const World& world, std::uint64_t mark) {
    std::array<BlockId, section_cells> cells;
    cells.fill(untouched);
    for (int bit = 0; bit < 64; ++bit) {
        cells[static_cast<std::size_t>(mark_cell(bit))] = (mark >> bit & 1) != 0 ? kBedrock : air;
    }
    bridge.define_palette(mark_palette().states());
    bridge.set_section(mark_section(world), cells);
    bridge.finish();
}

std::uint64_t read_mark(Bridge& bridge, const World& world) {
    bridge.define_palette(mark_palette().states());
    const auto cells = bridge.get_section(mark_section(world));
    std::uint64_t mark = 0;
    for (int bit = 0; bit < 64; ++bit) {
        if (cells[static_cast<std::size_t>(mark_cell(bit))] == kBedrock) {
            mark |= std::uint64_t{1} << bit;
        }
    }
    return mark;
}

// Whether this fingerprint covers what signs, banners and books say, or only the blocks.
enum class Covers : bool { blocks, everything };

std::uint64_t fingerprint(const World& world, Covers covers) {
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
    if (covers == Covers::everything) {
        for (const PlacedExtra& extra : extras_of(world)) {
            wire::Writer bytes;
            extras_wire::write(bytes, extra);
            for (const std::uint8_t byte : bytes.bytes()) {
                mix(byte);
            }
        }
    }
    return hash == 0 ? 1 : hash;  // no mark at all reads as 0
}

}  // namespace

std::uint64_t fingerprint(const World& world) { return fingerprint(world, Covers::everything); }

bool is_up_to_date(Bridge& bridge, const World& world) {
    const std::uint64_t mark = read_mark(bridge, world);
    // A server with an older plugin cannot hold the words, and building again would not change that.
    return mark == fingerprint(world) || (mark == fingerprint(world, Covers::blocks) && !knows_extras(bridge));
}

bool is_finished(Bridge& bridge, const World& world) { return read_mark(bridge, world) != 0; }

BuildResult build_region(Bridge& bridge, const World& world, const Atlas& atlas) {
    // Without a mark while it is under way, so a build that is interrupted is done again.
    write_mark(bridge, world, 0);
    const BuildResult result = send_grid(bridge, world.palette(), world.grid(), EmptySections::clear);
    const std::vector<PlacedExtra> extras = extras_of(world);
    const bool words = extras.empty() || knows_extras(bridge);
    if (words) {
        send_extras(bridge, extras);
    } else {
        std::println("  (this server has an older plugin, so {} signs, banners and books stay empty)", extras.size());
    }
    write_mark(bridge, world, fingerprint(world, words ? Covers::everything : Covers::blocks));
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
    return result;
}
