// The list of debug lines: what is put in comes out again, in the same order, and an emptied list keeps its memory.
#include <algorithm>
#include <cmath>
#include <print>
#include <span>
#include <string_view>

#include "engine/draw/debug_lines.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    constexpr Colour red{255, 0, 0}, blue{0, 0, 255};
    const Place a{1, 2, 3}, b{400000.25, 5, 6};  // 400 km away: only a double still knows the quarter of a metre

    DebugLines lines;
    CHECK(lines.lines().empty());
    std::println("1 of 8: a new list is empty");

    lines.line(a, b, red);
    CHECK(lines.lines().size() == 1);
    CHECK(lines.lines()[0].from == a);
    CHECK(lines.lines()[0].to == b);
    CHECK(lines.lines()[0].colour == red);
    CHECK(!lines.lines()[0].through_walls);  // a line hides behind walls unless one asks for more
    std::println("2 of 8: a line comes out as it went in");

    lines.line(b, a, blue, true);
    const DebugLines& only_to_read = lines;
    const std::span<const DebugLine> both = only_to_read.lines();
    CHECK(both.size() == 2);
    CHECK(both[0].colour == red);
    CHECK(both[1].from == b);
    CHECK(both[1].colour == blue);
    CHECK(both[1].through_walls);
    std::println("3 of 8: two lines stay in order");

    const DebugLine* const memory = both.data();
    lines.clear();
    CHECK(lines.lines().empty());
    lines.line(a, b, blue);
    lines.line(a, b, blue);
    CHECK(lines.lines().data() == memory);  // or every frame would ask for memory again
    std::println("4 of 8: an emptied list keeps its memory");

    // Every line of a box is one of its edges: its ends differ in exactly one of the three directions.
    lines.clear();
    lines.box({0, 0, 0}, {1, 2, 4}, red, true);
    CHECK(lines.lines().size() == 12);
    double length = 0;
    for (std::size_t i = 0; i < 12; ++i) {
        const DebugLine& edge = lines.lines()[i];
        const Vec3 way = edge.to - edge.from;
        CHECK((way.x != 0) + (way.y != 0) + (way.z != 0) == 1);
        CHECK(edge.through_walls && edge.colour == red);
        length += static_cast<double>(std::abs(way.x + way.y + way.z));
        for (std::size_t j = 0; j < i; ++j) {
            CHECK(!(lines.lines()[j].from == edge.from && lines.lines()[j].to == edge.to));
        }
    }
    CHECK(length == 4 * (1 + 2 + 4));
    std::println("5 of 8: a box has its twelve edges");

    lines.clear();
    lines.cross(b, 2, blue);
    CHECK(lines.lines().size() == 3);
    for (const DebugLine& one : lines.lines()) {
        CHECK(dot(one.to - one.from, one.to - one.from) == 4 && dot(one.from - b, one.from - b) == 1);
    }
    std::println("6 of 8: a cross has three lines through its middle");

    // Three closed circles: every line begins where another of the same circle ends.
    lines.clear();
    lines.sphere(b, 3, blue);
    CHECK(!lines.lines().empty());
    for (const DebugLine& one : lines.lines()) {
        CHECK(std::abs(dot(one.from - b, one.from - b) - 9) < 1e-3F);
        CHECK(std::ranges::count(lines.lines(), one.from, &DebugLine::to) >= 1);
        const Vec3 from = one.from - b, to = one.to - b;
        CHECK((from.x == 0 && to.x == 0) || (from.y == 0 && to.y == 0) || (from.z == 0 && to.z == 0));
    }
    std::println("7 of 8: a sphere has three round circles");

    // "-" is one bar of 5 x 1 points, so its outline is 12 points long.
    const auto outline = [&](std::string_view words) {
        lines.clear();
        lines.text({0, 0, 0}, words, {1, 0, 0}, {0, 1, 0}, red);
        double sum = 0;
        for (const DebugLine& one : lines.lines()) {
            sum += static_cast<double>(std::sqrt(dot(one.to - one.from, one.to - one.from)));
        }
        return sum;
    };
    CHECK(outline("-") == 12);
    CHECK(lines.lines().size() == 4);
    CHECK(outline(" ") == 0);
    CHECK(outline("--") == 24);
    double left = 1e9, right = -1e9, top = -1e9, bottom = 1e9;
    CHECK(outline("H\nH") > 0);
    for (const DebugLine& one : lines.lines()) {
        for (const Place& end : {one.from, one.to}) {
            left = std::min(left, end.x);
            right = std::max(right, end.x);
            top = std::max(top, end.y);
            bottom = std::min(bottom, end.y);
        }
    }
    CHECK(left == 0 && right == text_width("H", 1) && top == 0 && bottom == -text_height("H\nH", 1));
    std::println("8 of 8: letters have outlines, and take the room that flat text takes");
}
