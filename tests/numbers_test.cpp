// Numbers from the command line. A seed with a typing mistake must not quietly build another world over this one.
#include <cstdint>
#include <limits>

#include "app/numbers.hpp"
#include "check.hpp"

namespace {

template <typename Number>
bool refuses(std::string_view text, Number lowest, Number highest) {
    return throws<std::invalid_argument>([&] { read_number("it", text, lowest, highest); });
}

}  // namespace

int main() {
    constexpr std::uint64_t kMost = std::numeric_limits<std::uint64_t>::max();
    CHECK(read_number<std::uint64_t>("SEED", "18446744073709551615", 0, kMost) == kMost);
    for (const std::string_view bad : {"", "abc", "12abc", "-1", " 1", "1.5", "99999999999999999999999"}) {
        CHECK(refuses<std::uint64_t>(bad, 0, kMost));
    }
    CHECK(read_number("it", "-5", -5, 5) == -5);
    CHECK(refuses("6", -5, 5) && refuses("-6", -5, 5) && refuses("99999999999", -5, 5));
    CHECK(read_number("it", "2.5", 0.0, 3.0) == 2.5);
    for (const std::string_view bad : {"nan", "inf", "3.1", "2.5x", ""}) {
        CHECK(refuses(bad, 0.0, 3.0));
    }
    CHECK(read_numbers("it", "1,-2", 2, -5, 5) == (std::vector{1, -2}));
    for (const std::string_view bad : {"1", "1,2,3", "1,", ",", "1,2zz", "1, 2"}) {
        CHECK(throws<std::invalid_argument>([&] { read_numbers("it", bad, 2, -5, 5); }));
    }
}
