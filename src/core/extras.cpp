#include "core/extras.hpp"

#include <optional>

#include "core/world.hpp"

namespace {

// An empty extra of the kind that this block can hold.
std::optional<Extra> blank_for(std::string_view state) {
    const std::string_view name = state.substr(0, state.find('['));
    if (name.ends_with("_sign")) {
        return SignText{};
    }
    if (name.ends_with("_banner")) {
        return BannerCloth{};
    }
    if (name == "minecraft:lectern") {
        return Book{};
    }
    return std::nullopt;
}

}  // namespace

std::vector<PlacedExtra> extras_of(const World& world) {
    std::vector<std::optional<Extra>> blanks;
    std::vector<std::uint8_t> holds;  // the same as yes or no, which is quicker to look up for every block
    for (const std::string& state : world.palette().states()) {
        blanks.push_back(blank_for(state));
        holds.push_back(blanks.back().has_value() ? 1 : 0);
    }
    std::vector<PlacedExtra> found;
    if (std::ranges::none_of(blanks, [](const auto& blank) { return blank.has_value(); })) {
        return found;
    }
    const Vec3 count = world.grid().sections();
    for (int i = 0; i < count.x * count.y * count.z; ++i) {
        const Vec3 section{i / count.y % count.x, i % count.y, i / count.y / count.x};
        const ConstSection cells = world.grid().section(section.x, section.y, section.z);
        for (std::size_t cell = 0; cell < cells.size(); ++cell) {
            const BlockId id = cells[cell];
            if (id >= blanks.size() || !holds[id]) {
                continue;
            }
            const int at = static_cast<int>(cell);
            const Vec3 place{world.x0() + section.x * 16 + (at & 15), world.bottom() + section.y * 16 + (at >> 8), world.z0() + section.z * 16 + (at >> 4 & 15)};
            // Something built later may have replaced the block that was written on.
            const auto written = world.written().find(place);
            const bool fits = written != world.written().end() && written->second.index() == blanks[id]->index();
            found.push_back({place, fits ? written->second : *blanks[id]});
        }
    }
    std::ranges::sort(found, ByChunk{}, &PlacedExtra::at);
    return found;
}
