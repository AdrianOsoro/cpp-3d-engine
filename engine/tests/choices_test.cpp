// What creatures choose, as a text says it: the best score, no trembling between two, and mistakes in the text are found with the line they are in.
#include "engine/minds/choices.hpp"

#include <array>
#include <cstdio>
#include <stdexcept>
#include <string>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr std::array<std::string_view, 2> kInputs{"sure", "tired"};
constexpr std::string_view kGuard = R"(# a guard
patrol
  score 0.2

search            # looks round
  score 0.6
  when sure 0.2 to 0.5
chase
	score 1
	when sure 0.8 to 1
	when tired 1 to 0.5
	stays 2
)";

std::string complaint(std::string_view text) {
    try {
        const Choices choices(text, kInputs);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return {};
}
bool names(const std::string& text, std::string_view line, std::string_view what) { return text.contains(line) && text.contains(what); }

}  // namespace

int main() {
    const Choices guard(kGuard, kInputs);
    CHECK(guard.size() == 3 && guard.name(1) == "search" && guard.find("chase") == 2);
    const auto near = [](float a, float b) { return a > b - 1e-5F && a < b + 1e-5F; };
    CHECK(near(guard.score(0, std::array{0.0F, 0.0F}), 0.2F));
    CHECK(near(guard.score(1, std::array{0.35F, 0.0F}), 0.3F));  // half of it halfway
    CHECK(near(guard.score(2, std::array{1.0F, 0.75F}), 0.5F));  // falling
    CHECK(guard.score(2, std::array{1.0F, 1.0F}) == 0 && near(guard.score(2, std::array{5.0F, -3.0F}), 1));

    Decision now;
    const auto then = [&](float sure, float tired, float seconds) { now = guard.decide(std::array{sure, tired}, now, seconds); return guard.name(now.choice); };
    CHECK(then(0, 0, 0.1F) == "patrol" && then(0.5F, 0, 0.1F) == "search" && then(1, 0, 0.1F) == "chase" && now.since == 0);
    CHECK(then(0, 0, 1) == "chase" && then(0, 0, 1) == "chase");  // it stays at it for two seconds
    CHECK(then(0, 0, 0.1F) == "patrol");

    // Between two that are as good as equal nobody changes their mind all the time.
    now = {};
    int changes = 0;
    for (int i = 0; i < 1000; ++i) {
        const std::uint32_t before = now.choice;
        now = guard.decide(std::array{0.3F + (i % 2 == 0 ? 0.005F : -0.005F), 0.0F}, now, 0.1F);
        changes += now.choice != before ? 1 : 0;
    }
    CHECK(changes <= 1);

    CHECK(names(complaint("chase\n  when brave 0 to 1\n"), "line 2", "brave"));
    CHECK(names(complaint("chase\n\n  score much\n"), "line 3", "much"));
    CHECK(names(complaint("  score 1\n"), "line 1", "no choice"));
    CHECK(names(complaint("a\nb\na\n"), "line 3", "already"));
    CHECK(names(complaint("a\n  when sure 0 1\n"), "line 2", "NUMBER to NUMBER"));
    CHECK(names(complaint("a\n  when sure 1 to 1\n"), "line 2", "differ"));
    CHECK(names(complaint("a\n  score 1 2\n"), "line 2", "left"));
    CHECK(names(complaint("a\n  stay 1\n"), "line 2", "stay"));
    CHECK(names(complaint("a\n  score nan\n"), "line 2", "nan") && !complaint("").empty() && !complaint("# nothing\n").empty() && !complaint("a\n  when").empty());
    CHECK(throws<std::runtime_error>([&] { (void)guard.find("sleep"); }));
    std::puts("choices: all good");
}
