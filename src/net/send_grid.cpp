#include "net/send_grid.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <print>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace {

template <typename Visit>
void for_each_section(const Grid& grid, Visit visit) {
    const Vec3 count = grid.sections();
    const Vec3 origin = grid.origin_section();
    for (int z = 0; z < count.z; ++z) {
        for (int x = 0; x < count.x; ++x) {
            for (int y = 0; y < count.y; ++y) {
                visit(Vec3{origin.x + x, origin.y + y, origin.z + z}, grid.section(x, y, z));
            }
        }
    }
}

bool all_are(ConstSection cells, BlockId block) {
    return std::ranges::all_of(cells, [block](BlockId cell) { return cell == block; });
}

}  // namespace

BuildResult send_grid(Bridge& bridge, const Palette& palette, const Grid& grid, EmptySections empty) {
    bridge.define_palette(palette.states());
    for_each_section(grid, [&](Vec3 position, ConstSection cells) {
        if (all_are(cells, untouched) || (empty == EmptySections::skip && all_are(cells, air))) {
            return;
        }
        bridge.set_section(position, cells);
    });
    return bridge.finish();
}

std::size_t count_differences(Bridge& bridge, const Palette& palette, const Grid& grid, PerChunk* by_chunk) {
    bridge.define_palette(palette.states());  // the last one sent may have been for something else
    struct Read {
        std::uint32_t request;
        ConstSection expected;
        Vec3 section;
    };
    struct Kind {
        std::size_t count = 0;
        Vec3 example{};
    };
    std::map<std::pair<BlockId, BlockId>, Kind> kinds;
    std::deque<Read> under_way;
    std::size_t differences = 0;
    const auto finish_one = [&] {
        const auto [request, expected, section] = under_way.front();
        under_way.pop_front();
        const auto actual = bridge.read_section(request);
        for (std::size_t i = 0; i < section_cells; ++i) {
            if (expected[i] == untouched || bridge.first_name(expected[i]) == actual[i]) {
                continue;
            }
            ++differences;
            if (by_chunk != nullptr) {
                ++(*by_chunk)[{section.x, section.z}];
            }
            Kind& kind = kinds[{expected[i], actual[i]}];
            if (kind.count++ == 0) {
                const int cell = static_cast<int>(i);
                kind.example = {section.x * 16 + (cell & 15), section.y * 16 + (cell >> 8), section.z * 16 + (cell >> 4 & 15)};
            }
        }
    };
    for_each_section(grid, [&](Vec3 position, ConstSection expected) {
        if (under_way.size() >= bridge.max_waiting()) {
            finish_one();
        }
        under_way.push_back({bridge.request_section(position), expected, position});
    });
    while (!under_way.empty()) {
        finish_one();
    }
    std::vector<std::pair<std::pair<BlockId, BlockId>, Kind>> sorted(kinds.begin(), kinds.end());
    std::ranges::sort(sorted, std::greater{}, [](const auto& entry) { return entry.second.count; });
    const auto name = [&](BlockId block) { return block >= palette.states().size() ? std::string("something else") : palette.states()[block]; };
    for (const auto& [pair, kind] : sorted | std::views::take(12)) {
        std::println("  {} x {} became {}, first at {} {} {}", kind.count, name(pair.first), name(pair.second), kind.example.x,
                     kind.example.y, kind.example.z);
    }
    return differences;
}
