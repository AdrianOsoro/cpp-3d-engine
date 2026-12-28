#include "words/signs.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "core/connect.hpp"

namespace {

bool is_free(const World& world, int x, int y, int z) { return world.inside(x, y, z) && world.get(x, y, z) == air; }

std::string_view plain_name(std::string_view state) {
    state.remove_prefix(std::string_view("minecraft:").size());
    return state.substr(0, state.find('['));
}

bool holds_from_side(const World& world, int x, int y, int z) {
    const BlockId id = world.get(x, y, z);
    return id != air && id != untouched && is_sturdy(world.state(id));
}

bool holds_from_below(const World& world, int x, int y, int z) {
    const BlockId id = world.get(x, y, z);
    if (id == air || id == untouched) {
        return false;
    }
    const std::string_view state = world.state(id), name = plain_name(state);
    return is_sturdy(state) || name == "dirt_path" || name == "moss_block" || name.ends_with("_fence") || name.ends_with("_wall") || (name.ends_with("_slab") && state.contains("type=top"));
}

SignSide side_of(const Lines& lines, const SignLook& look) {
    SignSide side;
    side.ink = look.ink;
    side.glowing = look.glowing;
    const std::size_t count = std::min(lines.size(), side.lines.size());
    const std::size_t first = (side.lines.size() - count) / 2;
    for (std::size_t i = 0; i < count; ++i) {
        side.lines[first + i] = lines[i];
    }
    return side;
}

// Minecraft counts sixteenths of a turn clockwise from south.
int rotation_of(Dir faces) { return (static_cast<int>(faces) + 2) % 4 * 4; }

}  // namespace

int text_width(std::string_view text) {
    int width = 0;
    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xc0) == 0x80) {
            continue;  // the rest of a letter that takes several bytes
        }
        switch (c) {
            case 'i': case '.': case ',': case '\'': case ':': case ';': case '!': case '|': width += 2; break;
            case 'l': case '`': width += 3; break;
            case 't': case 'I': case ' ': case '(': case ')': case '[': case ']': case '"': case '*': case '{': case '}': width += 4; break;
            case 'k': case 'f': case '<': case '>': width += 5; break;
            case '@': case '~': width += 7; break;
            default: width += static_cast<unsigned char>(c) >= 0x80 ? 9 : 6;
        }
    }
    return width;
}

std::vector<std::string> wrapped(std::string_view text, int width) {
    std::vector<std::string> lines;
    while (!text.empty()) {
        const std::string_view word = text.substr(0, text.find(' '));
        text.remove_prefix(std::min(text.size(), word.size() + 1));
        if (word.empty()) {
            continue;
        }
        if (!lines.empty() && text_width(lines.back()) + text_width(" ") + text_width(word) <= width) {
            lines.back() += " " + std::string(word);
        } else {
            lines.emplace_back(word);
        }
    }
    return lines;
}

bool hang_sign(World& world, int x, int y, int z, Dir faces, const Lines& lines, const SignLook& look) {
    if (!is_free(world, x, y, z) || !holds_from_side(world, x - dx(faces), y, z - dz(faces))) {
        return false;
    }
    world.set(x, y, z, world.id(std::format("{}_wall_sign[facing={},waterlogged=false]", look.wood, name_of(faces))));
    world.write_on(x, y, z, SignText{side_of(lines, look), {}});
    return true;
}

bool stand_sign(World& world, int x, int y, int z, Dir faces, const Lines& lines, const SignLook& look, const Lines& back) {
    if (!is_free(world, x, y, z) || !is_free(world, x, y + 1, z) || !holds_from_below(world, x, y - 1, z)) {
        return false;
    }
    world.set(x, y, z, world.id(std::format("{}_sign[rotation={},waterlogged=false]", look.wood, rotation_of(faces))));
    world.write_on(x, y, z, SignText{side_of(lines, look), side_of(back.empty() ? lines : back, look)});
    return true;
}

bool shop_sign(World& world, int x, int y, int z, Dir street, std::string_view name, const SignLook& look) {
    if (!is_free(world, x, y, z) || !is_free(world, x, y - 1, z) || !holds_from_side(world, x - dx(street), y, z - dz(street))) {
        return false;
    }
    world.set(x, y, z, world.id(std::format("{}_wall_hanging_sign[facing={},waterlogged=false]", look.wood, name_of(turn(street, 1)))));
    const SignSide side = side_of(wrapped(name, kHangingSignWidth), look);
    world.write_on(x, y, z, SignText{side, side});
    return true;
}

bool street_sign(World& world, int x, int y, int z, std::string_view north_south, std::string_view east_west) {
    constexpr int kPlate = 3;  // height of the plates above the foot
    for (int h = 0; h <= kPlate + 1; ++h) {
        if (!is_free(world, x, y + h, z)) {
            return false;
        }
    }
    if (!holds_from_below(world, x, y - 1, z) || !std::ranges::all_of(all_dirs, [&](Dir d) { return is_free(world, x + dx(d), y + kPlate, z + dz(d)); })) {
        return false;
    }
    for (int h = 0; h < kPlate; ++h) {
        world.set(x, y + h, z, world.id("polished_deepslate_wall"));
    }
    world.set(x, y + kPlate, z, world.id("polished_deepslate"));
    world.set(x, y + kPlate + 1, z, world.id("polished_deepslate_slab[type=bottom]"));
    const SignLook plate{"warped", Dye::white, true};
    for (const Dir d : all_dirs) {
        // A plate lies along the street it names, so it is read from the side.
        hang_sign(world, x + dx(d), y + kPlate, z + dz(d), d, wrapped(dx(d) != 0 ? north_south : east_west), plate);
    }
    return true;
}

std::string distance_text(double blocks) {
    if (blocks < 995) {
        return std::format("{} m", std::max(10, static_cast<int>(std::lround(blocks / 10)) * 10));
    }
    return std::format("{:.1f} km", blocks / 1000);
}

Dir direction_to(double from_x, double from_z, double to_x, double to_z) {
    const double x = to_x - from_x, z = to_z - from_z;
    return std::abs(x) > std::abs(z) ? (x > 0 ? Dir::east : Dir::west) : (z > 0 ? Dir::south : Dir::north);
}

bool finger_post(World& world, int x, int y, int z, const std::vector<Direction>& directions, const SignLook& look) {
    // Plates hang on all four sides in one or two rows. Each side tells the directions from its reader's own view.
    constexpr std::size_t kOnePlate = 4;
    if (directions.empty() || directions.size() > 2 * kOnePlate || !holds_from_below(world, x, y - 1, z)) {
        return false;
    }
    const int rows = directions.size() > kOnePlate ? 2 : 1;
    for (int h = 0; h <= rows + 2; ++h) {
        if (!is_free(world, x, y + h, z)) {
            return false;
        }
    }
    for (int h = 0; h < rows; ++h) {
        if (!std::ranges::all_of(all_dirs, [&](Dir d) { return is_free(world, x + dx(d), y + 1 + h, z + dz(d)); })) {
            return false;
        }
    }
    world.set(x, y, z, world.id("cobblestone_wall"));
    for (int h = 1; h <= rows; ++h) {
        world.set(x, y + h, z, world.id("stripped_spruce_log[axis=y]"));
    }
    world.set(x, y + rows + 1, z, world.id("spruce_fence"));
    world.set(x, y + rows + 2, z, world.id("lantern[hanging=false]"));
    for (const Dir faces : all_dirs) {
        for (int row = 0; row < rows; ++row) {
            Lines lines;
            for (std::size_t i = static_cast<std::size_t>(row) * kOnePlate; i < std::min(directions.size(), static_cast<std::size_t>(row + 1) * kOnePlate); ++i) {
                const Direction& to = directions[i];
                // Ahead of the reader is behind the plate.
                static constexpr std::array<std::string_view, 4> kArrows{"↑", "→", "↓", "←"};
                const int quarter = (static_cast<int>(to.way) - static_cast<int>(opposite(faces)) + 4) % 4;
                if (directions.size() <= 2) {
                    lines.push_back(std::format("{} {}", kArrows[static_cast<std::size_t>(quarter)], to.text));
                    lines.push_back(to.blocks >= 0 ? distance_text(to.blocks) : "");
                    continue;
                }
                std::string line = std::format("{} {}", kArrows[static_cast<std::size_t>(quarter)], to.text);
                if (to.blocks >= 0) {
                    const std::string full = line + " " + distance_text(to.blocks);
                    line = text_width(full) <= kSignWidth ? full : line;
                }
                lines.push_back(std::move(line));
            }
            hang_sign(world, x + dx(faces), y + rows - row, z + dz(faces), faces, lines, look);
        }
    }
    return true;
}

bool banner(World& world, int x, int y, int z, Dir faces, Dye cloth, std::vector<BannerPattern> patterns) {
    if (!is_free(world, x, y, z) || !is_free(world, x, y + 1, z) || !holds_from_below(world, x, y - 1, z)) {
        return false;
    }
    world.set(x, y, z, world.id(std::format("{}_banner[rotation={}]", name_of(cloth), rotation_of(faces))));
    world.write_on(x, y, z, BannerCloth{std::move(patterns)});
    return true;
}

bool hang_banner(World& world, int x, int y, int z, Dir faces, Dye cloth, std::vector<BannerPattern> patterns) {
    if (!is_free(world, x, y, z) || !is_free(world, x, y - 1, z) || !holds_from_side(world, x - dx(faces), y, z - dz(faces))) {
        return false;
    }
    world.set(x, y, z, world.id(std::format("{}_wall_banner[facing={}]", name_of(cloth), name_of(faces))));
    world.write_on(x, y, z, BannerCloth{std::move(patterns)});
    return true;
}

Crest crest(std::uint64_t place) {
    static constexpr std::array kCloths{Dye::red, Dye::blue, Dye::green, Dye::black, Dye::purple, Dye::cyan, Dye::brown};
    static constexpr std::array kMetals{Dye::yellow, Dye::white, Dye::light_gray, Dye::orange};
    static constexpr std::array<std::string_view, 10> kFields{"stripe_center", "stripe_middle", "cross", "straight_cross", "half_vertical", "half_horizontal", "diagonal_left", "stripe_downright", "triangle_bottom", "small_stripes"};
    static constexpr std::array<std::string_view, 5> kCharges{"rhombus", "circle", "flower", "triangle_top", "square_top_left"};
    static constexpr std::array<std::string_view, 3> kRims{"border", "curly_border", "stripe_bottom"};
    Rng rng(mix_bits(place ^ 0xc4e5));
    const Dye cloth = rng.of(kCloths), metal = rng.of(kMetals);
    Crest out{cloth, {{std::string(rng.of(kFields)), metal}}};
    const bool contrast = rng.chance(0.5);
    out.patterns.push_back({std::string(rng.of(kCharges)), contrast ? cloth : metal});
    out.patterns.push_back({std::string(rng.of(kRims)), metal});
    return out;
}

bool notice_board(World& world, int x, int y, int z, Dir faces, const std::vector<Lines>& notices, int columns, const SignLook& look) {
    constexpr int kRows = 2;
    const Dir along = turn(faces, -1);  // the reader's right
    const int left = -(columns / 2), right = left + columns - 1;
    const auto px = [&](int i, int out) { return x + dx(along) * i + dx(faces) * out; };
    const auto pz = [&](int i, int out) { return z + dz(along) * i + dz(faces) * out; };
    for (int i = left; i <= right; ++i) {
        for (int h = 0; h <= kRows + 1; ++h) {
            if (!is_free(world, px(i, 0), y + h, pz(i, 0)) || !is_free(world, px(i, 1), y + h, pz(i, 1))) {
                return false;
            }
        }
    }
    if (!holds_from_below(world, px(left, 0), y - 1, pz(left, 0)) || !holds_from_below(world, px(right, 0), y - 1, pz(right, 0))) {
        return false;
    }
    const BlockId planks = world.id(look.wood + "_planks"), post = world.id(look.wood + "_fence");
    const BlockId roof = world.id(look.wood == "warped" ? "smooth_stone_slab[type=bottom]" : "dark_oak_slab[type=bottom]");
    for (int i = left; i <= right; ++i) {
        if (i == left || i == right) {
            world.set(px(i, 0), y, pz(i, 0), post);
        }
        for (int h = 1; h <= kRows; ++h) {
            world.set(px(i, 0), y + h, pz(i, 0), planks);
        }
        world.set(px(i, 0), y + kRows + 1, pz(i, 0), roof);
    }
    for (std::size_t n = 0; n < notices.size() && n < static_cast<std::size_t>(columns * kRows); ++n) {
        const int column = left + static_cast<int>(n) % columns, row = static_cast<int>(n) / columns;
        if (!notices[n].empty()) {
            hang_sign(world, px(column, 1), y + kRows - row, pz(column, 1), faces, notices[n], look);
        }
    }
    return true;
}

bool book(World& world, int x, int y, int z, Dir faces, const Book& what) {
    if (!is_free(world, x, y, z) || !is_free(world, x, y + 1, z) || !holds_from_below(world, x, y - 1, z)) {
        return false;
    }
    world.set(x, y, z, world.id(std::format("lectern[facing={},has_book=true,powered=false]", name_of(faces))));
    world.write_on(x, y, z, what);
    return true;
}
