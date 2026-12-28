// What a block holds besides its state: the words on a sign, the patterns of a banner, the book on a lectern.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/grid.hpp"

// In the game's own order, which is also how colours are numbered in files and messages.
enum class Dye : std::uint8_t {
    white, orange, magenta, light_blue, yellow, lime, pink, gray, light_gray, cyan, purple, blue, brown, green, red, black
};
inline constexpr std::size_t kDyes = 16;
constexpr std::string_view name_of(Dye dye) {
    constexpr std::array<std::string_view, kDyes> names{"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray",
                                                        "light_gray", "cyan", "purple", "blue", "brown", "green", "red", "black"};
    return names[static_cast<std::size_t>(dye)];
}

struct SignSide {
    std::array<std::string, 4> lines;
    Dye ink = Dye::black;
    bool glowing = false;
    friend bool operator==(const SignSide&, const SignSide&) = default;
};
struct SignText {
    SignSide front, back;
    friend bool operator==(const SignText&, const SignText&) = default;
};
struct BannerPattern {
    std::string shape;  // the game's name, such as "stripe_top"
    Dye colour = Dye::white;
    friend bool operator==(const BannerPattern&, const BannerPattern&) = default;
};
struct BannerCloth {
    std::vector<BannerPattern> patterns;  // from the bottom layer up
    friend bool operator==(const BannerCloth&, const BannerCloth&) = default;
};
struct Book {
    std::string title, author;
    std::vector<std::string> pages;  // none means that no book lies there
    friend bool operator==(const Book&, const Book&) = default;
};

using Extra = std::variant<SignText, BannerCloth, Book>;

struct PlacedExtra {
    Vec3 at;
    Extra what;
    friend bool operator==(const PlacedExtra&, const PlacedExtra&) = default;
};

// The plugin and the file format check the same limits. Lengths are in bytes of UTF-8.
inline constexpr std::size_t kMostLineBytes = 64;
inline constexpr std::size_t kMostPatterns = 6;    // as many as a loom allows
inline constexpr std::size_t kMostPatternBytes = 32;
inline constexpr std::size_t kMostTitleBytes = 32;  // the game's own limit for a book's title
inline constexpr std::size_t kMostPages = 16;
inline constexpr std::size_t kMostPageBytes = 512;

// Why this cannot be sent or saved; empty if it can.
inline std::string_view problem_with(const Extra& extra) {
    const auto plain = [](std::string_view text, bool line_breaks) {
        return std::ranges::none_of(text, [&](char c) { return (c >= 0 && c < ' ' && !(line_breaks && c == '\n')) || c == '\x7f'; });
    };
    if (const auto* sign = std::get_if<SignText>(&extra)) {
        for (const SignSide* side : {&sign->front, &sign->back}) {
            for (const std::string& line : side->lines) {
                if (line.size() > kMostLineBytes) {
                    return "a line on a sign is too long";
                }
                if (!plain(line, false)) {
                    return "a sign has a control character";
                }
            }
        }
    } else if (const auto* cloth = std::get_if<BannerCloth>(&extra)) {
        if (cloth->patterns.size() > kMostPatterns) {
            return "a banner has too many patterns";
        }
        for (const BannerPattern& pattern : cloth->patterns) {
            if (pattern.shape.empty() || pattern.shape.size() > kMostPatternBytes ||
                !std::ranges::all_of(pattern.shape, [](char c) { return (c >= 'a' && c <= 'z') || c == '_'; })) {
                return "a banner's pattern is not a name";
            }
        }
    } else if (const auto* book = std::get_if<Book>(&extra)) {
        if (book->title.size() > kMostTitleBytes || book->author.size() > kMostTitleBytes) {
            return "a book's title or author is too long";
        }
        if (book->pages.size() > kMostPages) {
            return "a book has too many pages";
        }
        if (!plain(book->title, false) || !plain(book->author, false)) {
            return "a book's title has a control character";
        }
        for (const std::string& page : book->pages) {
            if (page.size() > kMostPageBytes || !plain(page, true)) {
                return "a page is too long or has a control character";
            }
        }
    }
    return {};
}

// Chunk by chunk, so that whoever applies them needs each chunk only once.
struct ByChunk {
    bool operator()(const Vec3& a, const Vec3& b) const {
        const auto key = [](const Vec3& v) { return std::array{v.z >> 4, v.x >> 4, v.y, v.z, v.x}; };
        return key(a) < key(b);
    }
};

class World;
// Everything the finished region's signs, banners and lecterns hold, in a fixed order. One that nobody wrote on is listed
// as empty, so that building over an older version also wipes what that one said.
std::vector<PlacedExtra> extras_of(const World& world);
