#include <algorithm>
#include <stdexcept>
#include <unordered_map>

#include "engine/voxel/region_file.hpp"

namespace engine {

Region join_regions(std::span<const Region> regions) {
    if (regions.empty()) {
        throw std::runtime_error("no regions to join");
    }
    Region all;
    all.low = regions[0].low;
    all.high = regions[0].high;
    for (const Region& region : regions) {
        all.low = {std::min(all.low.x, region.low.x), std::min(all.low.y, region.low.y), std::min(all.low.z, region.low.z)};
        all.high = {std::max(all.high.x, region.high.x), std::max(all.high.y, region.high.y), std::max(all.high.z, region.high.z)};
    }
    const Box3 box = all.box();
    all.sections.resize(box.size());
    std::unordered_map<std::string, CellId> numbers;
    for (const Region& region : regions) {
        std::vector<CellId> new_ids;
        for (const std::string& name : region.names) {
            const auto [entry, added] = numbers.try_emplace(name, static_cast<CellId>(all.names.size()));
            if (added) {
                if (all.names.size() == kUnknown) {
                    throw std::runtime_error("the regions have too many names together");
                }
                all.names.push_back(name);
            }
            new_ids.push_back(entry->second);
        }
        const Box3 own = region.box();
        for (std::size_t i = 0; i < own.size(); ++i) {
            const Int3 place = own.place(i);
            PackedSection& to = all.sections[box.index(place)];
            to = region.sections[i].renumbered(new_ids);
            if (const int below = region.low.y - place.y * kSectionEdge; below > 0) {
                Cells cells;
                to.unpack(cells);
                std::fill_n(cells.begin(), cell_index(0, below, 0), kUnknown);
                to = PackedSection::pack(cells);
            }
        }
        for (int z = own.low.z; z < own.low.z + own.count.z; ++z) {
            for (int x = own.low.x; x < own.low.x + own.count.x; ++x) {
                for (int y = box.low.y; y < own.low.y; ++y) {
                    all.sections[box.index({x, y, z})] = PackedSection(kUnknown);
                }
            }
        }
        all.notes.insert(all.notes.end(), region.notes.begin(), region.notes.end());
    }
    return all;
}

}  // namespace engine
