// Leaving out the corners that a way does not need.
#include "engine/base/shortcuts.hpp"

#include <vector>

#include "engine/tests/check.hpp"

using engine::corners_that_stay;
using Points = std::vector<std::size_t>;

int main() {
    const auto always = [](std::size_t, std::size_t) { return true; };
    const auto never = [](std::size_t, std::size_t) { return false; };
    CHECK(corners_that_stay(0, always).empty());
    CHECK(corners_that_stay(1, always) == Points{0});
    CHECK(corners_that_stay(2, never) == (Points{0, 1}));
    CHECK(corners_that_stay(100, always) == (Points{0, 99}));
    CHECK(corners_that_stay(5, never) == (Points{0, 1, 2, 3, 4}));
    // Around one corner, wherever it is: exactly that one stays, and few questions are enough.
    for (std::size_t count = 3; count < 70; ++count) {
        for (std::size_t corner = 1; corner + 1 < count; ++corner) {
            int asked = 0;
            const Points kept = corners_that_stay(count, [&](std::size_t from, std::size_t to) {
                ++asked;
                CHECK(from + 1 < to && to < count);
                return to <= corner || from >= corner;
            });
            CHECK(kept == (Points{0, corner, count - 1}));
            CHECK(asked < 26);
        }
    }
}
