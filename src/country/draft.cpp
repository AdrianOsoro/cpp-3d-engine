#include "country/draft.hpp"

#include <algorithm>
#include <array>
#include <format>

#include "core/block_state.hpp"

struct Draft::Known {
    struct Hash {
        using is_transparent = void;
        std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>{}(text); }
    };
    // Only ever looked up, never gone through, so its order does not matter.
    std::unordered_map<std::string, BlockId, Hash, std::equal_to<>> ids;
};

namespace {

constexpr bool runs_east_west(Dir d) { return d == Dir::east || d == Dir::west; }

struct Glyph {
    char letter;
    std::array<std::string_view, 5> rows;
};
constexpr std::array kGlyphs{
    Glyph{'0', {"###", "#.#", "#.#", "#.#", "###"}}, Glyph{'1', {".#.", "##.", ".#.", ".#.", "###"}}, Glyph{'2', {"###", "..#", "###", "#..", "###"}},
    Glyph{'3', {"###", "..#", "###", "..#", "###"}}, Glyph{'4', {"#.#", "#.#", "###", "..#", "..#"}}, Glyph{'5', {"###", "#..", "###", "..#", "###"}},
    Glyph{'6', {"###", "#..", "###", "#.#", "###"}}, Glyph{'7', {"###", "..#", "..#", ".#.", ".#."}}, Glyph{'8', {"###", "#.#", "###", "#.#", "###"}},
    Glyph{'9', {"###", "#.#", "###", "..#", "###"}}, Glyph{'A', {"###", "#.#", "###", "#.#", "#.#"}}, Glyph{'B', {"##.", "#.#", "##.", "#.#", "##."}},
    Glyph{'C', {"###", "#..", "#..", "#..", "###"}}, Glyph{'D', {"##.", "#.#", "#.#", "#.#", "##."}}, Glyph{'E', {"###", "#..", "##.", "#..", "###"}},
    Glyph{'F', {"###", "#..", "##.", "#..", "#.."}}, Glyph{'H', {"#.#", "#.#", "###", "#.#", "#.#"}}, Glyph{'I', {"###", ".#.", ".#.", ".#.", "###"}},
    Glyph{'L', {"#..", "#..", "#..", "#..", "###"}}, Glyph{'O', {"###", "#.#", "#.#", "#.#", "###"}}, Glyph{'P', {"###", "#.#", "###", "#..", "#.."}},
    Glyph{'R', {"##.", "#.#", "##.", "#.#", "#.#"}}, Glyph{'S', {"###", "#..", "###", "..#", "###"}}, Glyph{'T', {"###", ".#.", ".#.", ".#.", ".#."}},
    Glyph{'U', {"#.#", "#.#", "#.#", "#.#", "###"}}, Glyph{'V', {"#.#", "#.#", "#.#", "#.#", ".#."}}, Glyph{'X', {"#.#", "#.#", ".#.", "#.#", "#.#"}},
    Glyph{'Y', {"#.#", "#.#", ".#.", ".#.", ".#."}}};

}  // namespace

Draft::Draft(World& world, int x, int y, int z, Dir along, Dir across, Bounds bounds)
    : world_(&world), x_(x), y_(y), z_(z), along_(along), across_(across), bounds_(bounds), known_(std::make_shared<Known>()) {}

Draft Draft::part(int x, int y, int z, Dir along, Dir across) const {
    return Draft(*world_, wx(x, z), wy(y), wz(x, z), turned(along), turned(across), bounds_);
}

Dir Draft::turned(Dir local) const {
    switch (local) {
        case Dir::east: return along_;
        case Dir::west: return opposite(along_);
        case Dir::south: return across_;
        case Dir::north: return opposite(across_);
    }
    return along_;
}

BlockId Draft::id(std::string_view local_state) const {
    if (const auto found = known_->ids.find(local_state); found != known_->ids.end()) {
        return found->second;
    }
    BlockState state(local_state);
    const auto dir_of = [](std::string_view text) {
        const auto found = std::ranges::find(all_dirs, text, name_of);
        return found == std::end(all_dirs) ? Dir::north : *found;
    };
    if (const auto facing = state.properties.find("facing"); facing != state.properties.end() && facing->second != "up" && facing->second != "down") {
        facing->second = name_of(turned(dir_of(facing->second)));
    }
    if (const auto axis = state.properties.find("axis"); axis != state.properties.end() && axis->second != "y") {
        axis->second = (axis->second == "x") == runs_east_west(along_) ? "x" : "z";
    }
    if (state.name.ends_with("rail") && state.properties.contains("shape")) {
        std::string& shape = state.properties["shape"];
        if (shape == "north_south" || shape == "east_west") {
            shape = (shape == "east_west") == runs_east_west(along_) ? "east_west" : "north_south";
        }
    }
    // Seen in a mirror, a left hinge is a right one.
    const bool mirrored = across_ != turn(along_, 1);
    if (const auto hinge = state.properties.find("hinge"); mirrored && hinge != state.properties.end()) {
        hinge->second = hinge->second == "left" ? "right" : "left";
    }
    std::map<std::string, std::string, std::less<>> sides;
    for (const Dir d : all_dirs) {
        if (const auto side = state.properties.find(name_of(d)); side != state.properties.end()) {
            sides[std::string(name_of(turned(d)))] = side->second;
        }
    }
    for (const auto& [side, value] : sides) {
        state.properties[side] = value;
    }
    const BlockId block = world_->id(state.text());
    known_->ids.emplace(local_state, block);
    return block;
}

void Draft::box(int x0, int y0, int z0, int x1, int y1, int z1, const Mix& blocks) const {
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y) {
        for (int z = std::min(z0, z1); z <= std::max(z0, z1); ++z) {
            for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
                put(x, y, z, blocks);
            }
        }
    }
}

void Draft::walls(int x0, int y0, int z0, int x1, int y1, int z1, const Mix& blocks) const {
    box(x0, y0, z0, x1, y1, z0, blocks);
    box(x0, y0, z1, x1, y1, z1, blocks);
    box(x0, y0, z0, x0, y1, z1, blocks);
    box(x1, y0, z0, x1, y1, z1, blocks);
}

void Draft::door(int x, int y, int z, std::string_view kind, Dir facing, bool right_hinge) const {
    for (const std::string_view half : {"lower", "upper"}) {
        put(x, y + (half == "upper" ? 1 : 0), z,
            std::format("{}[facing={},half={},hinge={},open=false,powered=false]", kind, name_of(facing), half, right_hinge ? "right" : "left"));
    }
}

void Draft::stairs_up(int x, int y, int z, Dir up, int steps, int width, std::string_view family, std::string_view below) const {
    const BlockId step = id(std::format("{}_stairs[facing={},half=bottom]", family, name_of(up))), fill = id(below);
    const Dir side = turn(up, 1);
    for (int i = 0; i < steps; ++i) {
        for (int w = 0; w < width; ++w) {
            const int cx = x + dx(up) * i + dx(side) * w, cz = z + dz(up) * i + dz(side) * w;
            for (int k = 1; k <= i; ++k) {
                put(cx, y + k, cz, fill);
            }
            put(cx, y + 1 + i, cz, step);
            clear(cx, y + 2 + i, cz, cx, y + 4 + i, cz);
        }
    }
}

void Draft::write(int x, int y, int z, std::string_view text, std::string_view state, bool standing, int scale) const {
    const BlockId block = id(state);
    // In a mirrored draft letters are drawn from the other end, or they would read backwards in the world.
    const bool mirrored = across_ != turn(along_, 1);
    const int width = (static_cast<int>(text.size()) * glyph_width - 1) * scale;
    int start = 0;
    for (const char letter : text) {
        const auto glyph = std::ranges::find(kGlyphs, letter, &Glyph::letter);
        for (int row = 0; row < 5 * scale && glyph != kGlyphs.end(); ++row) {
            for (int column = 0; column < 3 * scale; ++column) {
                if (glyph->rows[static_cast<std::size_t>(row / scale)][static_cast<std::size_t>(column / scale)] == '#') {
                    const int off = mirrored ? width - 1 - start - column : start + column;
                    put(x + off, standing ? y + 5 * scale - 1 - row : y, standing ? z : z + row, block);
                }
            }
        }
        start += glyph_width * scale;
    }
}
