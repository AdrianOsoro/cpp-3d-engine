// Which key does what: swapping, what can never be lost, and the text it is kept as.
#include "engine/platform/bindings.hpp"

#include <algorithm>
#include <map>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/play/keys.hpp"

using namespace engine;
using tools::Action;

namespace {

const Bindings kUsual(tools::kKeys);
constexpr Control kJump = control_of(Action::jump), kCrouch = control_of(Action::crouch), kUse = control_of(Action::use), kMenu = Control::menu;
using Inputs = std::vector<std::string>;

Bindings from_text(std::string_view text) {
    Bindings out = kUsual;
    Bindings::Reader reader(out);
    while (!text.empty()) {
        const std::size_t end = text.find('\n'), middle = text.find(" =");
        CHECK(text.starts_with("control ") && middle < end && end != std::string_view::npos);
        std::string_view input = text.substr(middle + 2, end - middle - 2);
        input.remove_prefix(input.starts_with(' ') ? 1 : 0);
        reader.line(text.substr(8, middle - 8), input);
        text.remove_prefix(end + 1);
    }
    return out;
}

// No input does two things, and the menu can always be reached.
void check_whole(const Bindings& bindings) {
    std::map<std::string, int> uses;
    for (std::size_t i = 0; i < kUsual.controls(); ++i) {
        for (const std::string& input : bindings.of(static_cast<Control>(i))) {
            CHECK(++uses[input] == 1);
        }
    }
    CHECK(std::ranges::contains(bindings.of(kMenu), kAlwaysMenu));
}

void test_names() {
    for (std::size_t i = 0; i < kUsual.controls(); ++i) {
        const auto control = static_cast<Control>(i);
        CHECK(!kUsual.name_of(control).empty() && kUsual.control_named(kUsual.name_of(control)) == control);
    }
    CHECK(!kUsual.control_named("dance"));
    CHECK(kUsual.name_of(control_of(Action::pick)) == "pick" && kUsual.name_of(Control::full_screen) == "full_screen" && kUsual.name_of(control_of(Action::borders)) == "borders" && kUsual.name_of(Control::trace) == "trace");
    CHECK(kUsual.name_of(Control::next) == "next" && kUsual.name_of(Control::previous) == "previous");
}

// The table of actions says of each that it has a key or is meant to have none; the engine's own all have one.
void test_usual_inputs() {
    const Bindings usual(tools::kKeys);
    for (std::size_t i = 0; i < usual.controls(); ++i) {
        const bool free = i >= kOwnControls && tools::kKeyRows.at(i - kOwnControls).free;
        CHECK(usual.of(static_cast<Control>(i)).empty() == free);
    }
    // One by hand on each side of the last actions, so that a list that has slipped is seen.
    CHECK(usual.of(control_of(Action::pick)) == Inputs({"mouse middle", "pad rightstick"}) && usual.of(control_of(Action::borders)) == Inputs{"key F6"} && usual.of(Control::trace) == Inputs{"key F8"});
    CHECK(usual.of(Control::next) == Inputs{"pad rightshoulder"} && usual.of(Control::previous) == Inputs{"pad leftshoulder"});
}

void test_binding() {
    Bindings b = kUsual;
    check_whole(b);
    // One control's key for another: they swap, and other devices are left alone.
    CHECK(b.bind(kJump, "key F") && b.of(kJump) == Inputs({"key F", "pad a"}) && b.of(control_of(Action::fly)) == Inputs({"key Space", "pad y"}));
    // Several keys give way to the new one.
    CHECK(b.bind(kCrouch, "key X") && b.of(kCrouch) == Inputs({"key X", "pad b"}));
    CHECK(b.bind(kUse, "key Q") && b.of(kUse) == Inputs({"key Q", "mouse right", "pad x", "pad lefttrigger"}));
    // One of its own.
    CHECK(b.bind(kCrouch, "key X") && b.of(kCrouch) == Inputs({"key X", "pad b"}));
    // Nothing to give in exchange: the other goes without.
    CHECK(b.bind(kJump, "mouse left") && b.of(control_of(Action::attack)) == Inputs{"pad righttrigger"});
    CHECK(b.bind(Control::next, "key W") && b.of(Control::forward).empty());
    check_whole(b);
    // The way to the menu stays, whatever else leads there.
    const Bindings before = b;
    CHECK(!b.bind(kJump, "key Escape") && !b.bind(kJump, "") && !b.bind(kJump, "key ") && !b.bind(kJump, "foot left") && b == before);
    CHECK(b.bind(kMenu, "key M") && b.of(kMenu) == Inputs({"key Escape", "key M", "pad start"}));
    CHECK(b.bind(kMenu, "key N") && b.of(kMenu) == Inputs({"key Escape", "key N", "pad start"}));
    CHECK(b.bind(kJump, "key N") && b.of(kMenu) == Inputs({"key Escape", "key F", "pad start"}));
    check_whole(b);
    CHECK(from_text(b.to_text()) == b);
}

void test_text() {
    CHECK(kUsual.to_text().empty() && from_text("") == kUsual);
    // By hand: a word that is no control, and a key that something else has already.
    const Bindings b = from_text("control dance = key D\ncontrol jump = key C\ncontrol jump = pad a\ncontrol fly =\ncontrol use = foot left\ncontrol menu = key C\n");
    CHECK(b.of(kJump) == Inputs{"pad a"} && b.of(kMenu) == Inputs({"key Escape", "key C"}) && b.of(control_of(Action::fly)).empty());
    CHECK(b.of(kUse) == kUsual.of(kUse) && b.of(kCrouch) == Inputs({"key Left Ctrl", "pad b"}));
    check_whole(b);
    // Names with signs of the text itself.
    Bindings odd = kUsual;
    CHECK(odd.bind(kJump, "key =") && odd.bind(kCrouch, "key ,") && odd.bind(kUse, "key Keypad |") && from_text(odd.to_text()) == odd);
}

// Whatever a player does in whatever order, it is whole and comes back from its text the same.
void test_any_order() {
    Dice dice;
    const std::vector<std::string> all{"key A", "key B", "key C", "key W", "key Space", "key Escape", "mouse left", "mouse right", "mouse 4", "pad a", "pad b", "pad start", "pad lefttrigger"};
    for (int round = 0; round < 200; ++round) {
        Bindings b = kUsual;
        for (int i = 0; i < 30; ++i) {
            const auto control = static_cast<Control>(dice.next(static_cast<std::uint32_t>(kUsual.controls())));
            const std::string& input = all[dice.next(static_cast<std::uint32_t>(all.size()))];
            CHECK(b.bind(control, input) == (input != kAlwaysMenu));
            CHECK(input == kAlwaysMenu || std::ranges::contains(b.of(control), input));
            check_whole(b);
        }
        CHECK(from_text(b.to_text()) == b);
    }
}

}  // namespace

int main() {
    test_names();
    test_usual_inputs();
    test_binding();
    test_text();
    test_any_order();
    std::println("which key does what: all good");
}
