// The list of debug lines: what is put in comes out again, in the same order, and an emptied list keeps its memory.
#include <print>
#include <span>

#include "engine/draw/debug_lines.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    constexpr Colour red{255, 0, 0}, blue{0, 0, 255};
    const Place a{1, 2, 3}, b{400000.25, 5, 6};  // 400 km away: only a double still knows the quarter of a metre

    DebugLines lines;
    CHECK(lines.lines().empty());
    std::println("1 of 4: a new list is empty");

    lines.line(a, b, red);
    CHECK(lines.lines().size() == 1);
    CHECK(lines.lines()[0].from == a);
    CHECK(lines.lines()[0].to == b);
    CHECK(lines.lines()[0].colour == red);
    CHECK(!lines.lines()[0].through_walls);  // a line hides behind walls unless one asks for more
    std::println("2 of 4: a line comes out as it went in");

    lines.line(b, a, blue, true);
    const DebugLines& only_to_read = lines;
    const std::span<const DebugLine> both = only_to_read.lines();
    CHECK(both.size() == 2);
    CHECK(both[0].colour == red);
    CHECK(both[1].from == b);
    CHECK(both[1].colour == blue);
    CHECK(both[1].through_walls);
    std::println("3 of 4: two lines stay in order");

    const DebugLine* const memory = both.data();
    lines.clear();
    CHECK(lines.lines().empty());
    lines.line(a, b, blue);
    lines.line(a, b, blue);
    CHECK(lines.lines().data() == memory);  // or every frame would ask for memory again
    std::println("4 of 4: an emptied list keeps its memory");
    std::println("Step 1 is done!");
}
