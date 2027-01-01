// What a game asked of its pictures against what there is: every difference has its sentence, and where there is none nothing is said.
#include "engine/app/effects.hpp"

#include <string>
#include <string_view>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

void says(const Effects& asked, const Effects& done, const std::vector<std::string_view>& parts, std::string_view refused = {}) {
    const std::vector<std::string> said = not_done(asked, done, refused);
    CHECK(said.size() == parts.size());
    for (std::size_t i = 0; i < said.size(); ++i) {
        CHECK(said[i].contains(parts[i]));
    }
}

}  // namespace

int main() {
    const Effects all{.smooth_over_time = true, .occlusion = true, .mirrors = true};
    const Effects all_done{.samples = 1, .smooth_over_time = true, .occlusion = true, .mirrors = true}, none_done{.samples = 4};
    says({}, none_done, {});
    says(all, all_done, {});
    says({.samples = 4}, none_done, {});
    says({.samples = 1, .smooth_over_time = true}, {.samples = 1, .smooth_over_time = true}, {});
    // One needs the other.
    says({.samples = 8, .smooth_over_time = true}, {.samples = 1, .smooth_over_time = true}, {"the 8 samples"});
    says({.occlusion = true, .mirrors = true}, none_done, {"soft shade", "mirror only the sky"});
    says({.smooth_over_time = true, .mirrors = true}, {.samples = 1, .smooth_over_time = true}, {"need the soft shade"});
    says({.samples = 3}, {.samples = 2}, {"3 samples were asked for and there are 2"});
    // The card refuses.
    says({.samples = 8}, {.samples = 4}, {"8 samples were asked for and there are 4: the card"});
    says({}, {.samples = 2}, {"4 samples were asked for and there are 2: the card"});
    says(all, none_done, {"with 4 samples: no room", "needs edges", "need edges"}, "no room");
    says(all, {.samples = 1, .smooth_over_time = true}, {"close together: no room", "need the soft shade"}, "no room");
    for (const auto& [asked, near] : {std::pair{-5, 1}, {0, 1}, {1, 1}, {2, 2}, {3, 2}, {4, 4}, {7, 4}, {8, 8}, {100, 8}}) {
        CHECK(samples_near(asked) == near);
    }
}
