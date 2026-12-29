// Letters, and what lies flat on top of a picture.
#include <algorithm>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "engine/draw/flat.hpp"
#include "engine/draw/letters.hpp"
#include "engine/draw/side_view.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

std::u32string signs(std::string_view text) {
    std::u32string out;
    while (!text.empty()) {
        out += take_sign(text);
    }
    return out;
}

void test_utf8() {
    CHECK(signs("a\u00e9\u014c\u20ac\U0001f600") == U"a\u00e9\u014c\u20ac\U0001f600");
    CHECK(signs("\xff" "a") == U"\ufffd" U"a");
    CHECK(signs("\xc3") == U"\ufffd" && signs("\xc3" "a") == U"\ufffd" U"a");  // cut off
    CHECK(signs("\xc0\xaf") == U"\ufffd\ufffd");                               // written longer than allowed
    CHECK(signs("\xed\xa0\x80").front() == U'\ufffd' && signs("\xf4\x90\x80\x80").front() == U'\ufffd');
}

bool same(const Letter& a, const Letter& b) { return a.columns == b.columns; }

void test_letters() {
    const Letter unknown = letter_of(U'?');
    CHECK(same(letter_of(U'\u4e00'), unknown) && same(letter_of(U'\n'), unknown));
    // Every letter that is offered differs from all others.
    std::set<std::array<std::uint16_t, Letter::kWide>> seen;
    std::u32string all = U"\u00c0\u00c1\u00c2\u00c3\u00c4\u00c5\u00c6\u00c7\u00c8\u00c9\u00ca\u00cb\u00cc\u00cd\u00ce\u00cf\u00d1\u00d2\u00d3\u00d4\u00d5\u00d6\u00d8\u00d9\u00da\u00db\u00dc\u00dd\u00df"
                         U"\u00e0\u00e1\u00e2\u00e3\u00e4\u00e5\u00e6\u00e7\u00e8\u00e9\u00ea\u00eb\u00ec\u00ed\u00ee\u00ef\u00f1\u00f2\u00f3\u00f4\u00f5\u00f6\u00f8\u00f9\u00fa\u00fb\u00fc\u00fd\u00ff"
                         U"\u0100\u0101\u0112\u0113\u012a\u012b\u014c\u014d\u016a\u016b\u010c\u010d\u0160\u0161\u017d\u017e\u0153\u2026\u20ac\u00a3\u00b0\u00b2\u00b7\u00d7";
    for (char32_t c = U' '; c <= U'~'; ++c) {
        all += c;
    }
    for (const char32_t sign : all) {
        const Letter letter = letter_of(sign);
        CHECK(seen.insert(letter.columns).second);
        CHECK(letter.width > 0 && letter.first >= 0 && letter.first + letter.width <= Letter::kWide);
    }
    CHECK(letter_of(U'i').width < letter_of(U'm').width);
    CHECK(letter_of(U'1').width == letter_of(U'8').width);  // numbers do not jump about
}

void test_text() {
    CHECK(text_width("", 3) == 0 && text_width("mm", 1) == 11 && text_width("mm\nm", 2) == 22);
    CHECK(text_height("a", 2) == 14 && text_height("a\nb", 1) == 7 + kLineStep);
    // At every size the text fills exactly the width that was foretold, and each point is a whole square.
    for (const int size : {1, 2, 5}) {
        constexpr int kWide = 300, kHigh = 100;
        std::vector<std::uint8_t> picture(kWide * kHigh * 3);
        Flat flat;
        flat.text(10, 20, size, "H\u00c9 8", {255, 0, 0}, false);
        paint(flat.boxes(), picture, kWide, kHigh);
        const auto red = [&](int x, int y) { return picture[static_cast<std::size_t>((y * kWide + x) * 3)] == 255; };
        int left = kWide, right = 0;
        for (int y = 0; y < kHigh; ++y) {
            for (int x = 0; x < kWide; ++x) {
                if (red(x, y)) {
                    left = std::min(left, x);
                    right = std::max(right, x + 1);
                    CHECK(red(10 + (x - 10) / size * size, y));
                }
            }
        }
        CHECK(left == 10 && right == 10 + text_width("H\u00c9 8", size));
    }
    // The shadow lies under all letters.
    Flat flat;
    flat.text(0, 0, 1, "ab", {255, 255, 255});
    const auto boxes = flat.boxes();
    const auto first_white = std::ranges::find(boxes, 255, [](const FlatBox& box) { return box.colour.red; });
    CHECK(first_white != boxes.begin() && std::all_of(first_white, boxes.end(), [](const FlatBox& box) { return box.colour.red == 255; }));
}

void test_paint() {
    std::vector<std::uint8_t> picture(4 * 4 * 3, 100);
    Flat flat;
    flat.box(-2, -2, 3, 3, {200, 0, 100, 255});
    flat.box(3, 3, 50, 50, {200, 0, 100, 128});
    flat.box(0, 0, 0, 9, {});
    CHECK(flat.boxes().size() == 2);
    paint(flat.boxes(), picture, 4, 4);
    CHECK(picture[0] == 200 && picture[1] == 0 && picture[3] == 100);
    CHECK(picture[45] == 150 && picture[46] == 50 && picture[47] == 100);
    flat.clear();
    flat.frame(0, 0, 4, 4, 1, {1, 1, 1});
    int area = 0;
    for (const FlatBox& box : flat.boxes()) {
        area += box.width * box.height;
    }
    CHECK(area == 12);  // no corner twice, or it would show where the colour lets light through
}

void test_side_view() {
    CHECK(side_view({}) == std::vector{FlatPart{}});
    const std::vector<Box> stairs{{{0, 0, 0}, {16, 8, 16}}, {{0, 8, 0}, {16, 16, 8}}};  // up to the north
    CHECK(side_view(stairs) == std::vector<FlatPart>({{0, 0, 16, 8}, {0, 8, 8, 16}}));
    const std::vector<Box> ladder{{{0, 0, 13}, {16, 16, 16}}};
    CHECK(side_view(ladder) == std::vector{FlatPart{}});  // from the front, not its thin side
    const std::vector<Box> post{{{6, 0, 6}, {10, 16, 10}}};
    CHECK(side_view(post) == std::vector<FlatPart>({{6, 0, 10, 16}}));
}

}  // namespace

int main() {
    test_utf8();
    test_letters();
    test_text();
    test_paint();
    test_side_view();
    std::println("letters and flat boxes are right");
}
