// A game names its own actions in one table, and the engine never has to know them. Here is a game about a car, which shares
// nothing with a game about walking. That a wrong table is refused is seen when this file is compiled.
#include "engine/platform/action_table.hpp"

#include <algorithm>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "engine/menu/settings.hpp"
#include "engine/platform/bindings.hpp"
#include "engine/tests/check.hpp"
#include "engine/tools/play/keys.hpp"

using namespace engine;

namespace {

using Inputs = std::vector<std::string>;

enum class Car : std::uint8_t { brake, horn, lights, count };
constexpr std::array kCarRows{
    row(Car::brake, "brake", "Brake", {"key S", "pad lefttrigger"}),
    row(Car::horn, "horn", "Horn", {"key H"}),
    row(Car::lights, "lights", "Lights", {}, may_be_free),
};
constexpr ActionTable kCar(kCarRows, Car::count);

// What is wrong with some rows, as the compiler would find it.
template <std::size_t N>
constexpr std::string_view wrong(const std::array<ActionRow, N>& rows, std::size_t count = N) { return problem_in(rows, count); }
constexpr ActionRow kBrake = kCarRows[0], kHorn = kCarRows[1], kLights = kCarRows[2];
static_assert(wrong(kCarRows).empty() && wrong(std::array<ActionRow, 0>{}).empty());
static_assert(!wrong(std::array{kHorn, kBrake, kLights}).empty(), "in another order");
static_assert(!wrong(std::array{kBrake, kHorn}, 3).empty(), "one is missing at the end");
static_assert(!wrong(std::array{kBrake, kLights}).empty(), "one is missing in the middle");
static_assert(!wrong(std::array{row(Car::brake, "", "Brake", {"key S"})}).empty(), "no name");
static_assert(!wrong(std::array{row(Car::brake, "brake", "", {"key S"})}).empty(), "no label");
static_assert(!wrong(std::array{row(Car::brake, "brake", "Brake", {})}).empty(), "no key, and nobody says that this is meant");
static_assert(!wrong(std::array{row(Car::brake, "brake", "Brake", {"S"})}).empty(), "no such device");
static_assert(!wrong(std::array{row(Car::brake, "brake = x", "Brake", {"key S"})}).empty(), "a name that the settings file could not hold");
static_assert(!wrong(std::array{kBrake, row(Car::horn, "brake", "Horn", {"key H"})}).empty(), "a name twice");
static_assert(!wrong(std::array{kBrake, row(Car::horn, "horn", "Brake", {"key H"})}).empty(), "a label twice");
static_assert(!wrong(std::array{kBrake, row(Car::horn, "horn", "Horn", {"key S"})}).empty(), "a key twice");
static_assert(!wrong(std::array{row(Car::brake, "menu", "Brake", {"key S"})}).empty(), "a name of the engine's own");
static_assert(!wrong(std::array{row(Car::brake, "brake", "Brake", {"key Escape"})}).empty(), "the key that always leads to the menu");

static_assert(!problem_in(std::span(kOwnRows).first(kOwnControls - 1), kOwnControls, {}).empty(), "the engine's own rows are held to the same");

// And no table can be made of them at all.
template <const auto& rows, auto count>
concept Taken = requires { typename std::bool_constant<(ActionTable(rows, count), true)>; };
constexpr std::array kShort{kBrake, kHorn};
static_assert(Taken<kCarRows, Car::count> && !Taken<kShort, Car::count>);

void test_another_game() {
    const Bindings car(kCar);
    CHECK(car.of(control_of(Car::brake)) == Inputs({"key S", "pad lefttrigger"}) && car.of(control_of(Car::lights)).empty());
    // What the game wants for itself the engine's own controls do without; the rest of them stays.
    CHECK(car.of(Control::back).empty() && car.of(Control::forward) == Inputs{"key W"} && car.of(Control::menu) == Inputs({"key Escape", "pad start"}));
    CHECK(car.controls() == kOwnControls + 3 && car.name_of(control_of(Car::horn)) == "horn" && car.label_of(control_of(Car::horn)) == "Horn");
    CHECK(car.control_named("lights") == control_of(Car::lights) && !car.control_named("jump"));

    Bindings changed(kCar);
    CHECK(changed.bind(control_of(Car::lights), "key L") && changed.bind(control_of(Car::horn), "key S") && changed != car && changed.usual() == car);
    const Settings kept{.bindings = changed};
    CHECK(settings_from(to_text(kept), {.bindings = car}) == kept);
    CHECK(changed.of(control_of(Car::brake)) == Inputs({"key H", "pad lefttrigger"}));

    Actions actions;
    actions.press(Car::horn);
    actions.hold(Car::brake);
    CHECK(actions.was_pressed(Car::horn) && actions.is_held(Car::horn) && actions.is_held(Car::brake) && !actions.was_pressed(Car::brake));
    CHECK(!actions.is_held(Car::lights) && !actions.is_held(Control::menu) && !actions.is_held(Control::back));
}

// The game about the city, as it was before it had a table: nobody's keys or settings file may change.
void test_the_city() {
    struct Was {
        std::string_view name, label;
        Inputs inputs;
    };
    const std::vector<Was> before{
        {"forward", "Forward", {"key W"}}, {"back", "Back", {"key S"}}, {"left", "Left", {"key A"}}, {"right", "Right", {"key D"}},
        {"jump", "Jump", {"key Space", "pad a"}}, {"crouch", "Crouch", {"key Left Ctrl", "key C", "pad b"}},
        {"sprint", "Run", {"key Left Shift", "key Right Shift", "pad leftstick"}}, {"use", "Use, put down", {"mouse right", "key E", "pad x", "pad lefttrigger"}},
        {"attack", "Take away", {"mouse left", "pad righttrigger"}}, {"fly", "Fly", {"key F", "pad y"}}, {"menu", "Menu", {"key Escape", "pad start"}},
        {"full_screen", "Full screen", {"key F11"}}, {"numbers", "Numbers", {"key F3", "pad back"}}, {"fewer_pixels", "Sharpness", {"key F4"}},
        {"pick", "Take same kind", {"mouse middle", "pad rightstick"}}, {"borders", "Land borders", {"key F6"}}, {"trace", "Write a trace", {"key F8"}},
        {"next", "Next item", {"pad rightshoulder"}}, {"previous", "Previous item", {"pad leftshoulder"}},
    };
    const Bindings city(tools::kKeys);
    CHECK(city.controls() == before.size());
    std::set<Control> seen;
    for (const Was& was : before) {
        const std::optional<Control> control = city.control_named(was.name);
        CHECK(control && seen.insert(*control).second && city.label_of(*control) == was.label && city.of(*control) == was.inputs);
    }
    // A file as the program wrote it until now.
    const Settings old = settings_from("view = 1024\ncontrol jump = key J\ncontrol jump = pad a\ncontrol crouch = key X\ncontrol fly =\ncontrol menu = key Escape\ncontrol menu = key M\ncontrol previous = key Q\n",
                                       {.bindings = city});
    const auto of = [&](std::string_view name) { return old.bindings.of(*old.bindings.control_named(name)); };
    CHECK(old.view == 1024 && of("jump") == Inputs({"key J", "pad a"}) && of("crouch") == Inputs{"key X"} && of("fly").empty());
    CHECK(of("menu") == Inputs({"key Escape", "key M"}) && of("previous") == Inputs{"key Q"} && of("use") == before[7].inputs);
    CHECK(settings_from(to_text(old), {.bindings = city}) == old);
}

}  // namespace

int main() {
    test_another_game();
    test_the_city();
    std::println("a game's own actions: all good");
}
