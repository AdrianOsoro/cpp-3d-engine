// The window onto a thing: a hand played by the test turns every knob there is, and each changes its own field and nothing else, within its limits.
#include "engine/view/thing_knobs.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/things/motion.hpp"

using namespace engine;

namespace {

enum class Mood : std::uint8_t { calm, cross, asleep };
struct Guard {
    Vec3 coat{0.5F, 0.5F, 0.5F}, looks{0, 0, 1};
    float reach = 6;
    double since = 1000;
    Mood mood = Mood::cross;
    bool armed = true;
    std::int16_t floor = -2;
    std::uint32_t coins = 7;
    std::int64_t debts = -5;
    Thing friend_of;
    std::array<float, 2> rests{1, 2};
};
struct Secret { int number = 3; };

Descriptions make_kinds() {
    Descriptions kinds;
    kinds.add_engine_kinds();
    kinds.add<Guard>("guard", field("coat", &Guard::coat).as_colour(), field("looks", &Guard::looks), field("reach", &Guard::reach).within(0, 50), field("since", &Guard::since),
                     field("mood", &Guard::mood).called({"calm", "cross", "asleep"}), field("armed", &Guard::armed), field("floor", &Guard::floor), field("coins", &Guard::coins), field("debts", &Guard::debts), field("friend_of", &Guard::friend_of), field("rests", &Guard::rests));
    return kinds;
}

// Turns the one knob it is told to, and writes down all that is there.
struct Hand final : Knobs {
    std::string wants;
    double to = 0;
    std::map<std::string, std::string> there;
    std::string under;
    bool is(const char* name, std::string shows) {
        const std::string full = under + "." + name;
        CHECK(there.emplace(full, std::move(shows)).second);  // one name only once under each heading
        return full == wants;
    }
    void heading(const char* words) override { under = words; }
    bool slide(const char* name, float& value, float least, float most) override {
        if (!is(name, std::format("{} from {} to {}", value, least, most))) {
            return false;
        }
        return value = static_cast<float>(to), true;
    }
    bool drag(const char* name, double& value, double) override { return is(name, std::format("{}", value)) ? (value = to, true) : false; }
    bool choose(const char* name, std::size_t& which, std::span<const std::string> words) override { return is(name, words[which]) ? (which = static_cast<std::size_t>(to), true) : false; }
    bool colour(const char* name, float& red, float&, float&) override { return is(name, "a colour") ? (red = static_cast<float>(to), true) : false; }
    bool tick(const char* name, bool& value) override { return is(name, value ? "on" : "off") ? (value = to != 0, true) : false; }
    bool press(const char*) override { return false; }
    void say(const char* name, const char* words) override { (void)is(name, words); }
    void graph(const char*, std::span<const float>, float) override {}
};

}  // namespace

int main() {
    const Descriptions kinds = make_kinds();
    Things things;
    const Thing other = things.make(Pose{});
    const Thing guard = things.make(posed({1, 2, 3}, 0.5F), Before{}, Guard{.friend_of = other}, Secret{});
    const auto turn = [&](const std::string& what, double to) {
        Hand hand;
        hand.wants = what, hand.to = to;
        const bool changed = show_thing(hand, kinds, things, guard);
        CHECK(changed == (!what.empty() && hand.there.contains(what)));
        return hand.there;
    };
    const auto seen = turn("", 0);
    CHECK(seen.at("guard.reach") == "6 from 0 to 50" && seen.at("guard.since") == "1000" && seen.at("guard.mood") == "cross" && seen.at("guard.coat") == "a colour" && seen.at("guard.looks z") == "1" && seen.at("guard.rests 2") == "2");
    CHECK(seen.at("guard.friend_of") == "thing 0, round 0" && seen.at("pose.at y") == "2" && seen.at("before.at") == "0,0,0" && seen.at("and besides.kinds of data").starts_with("1 "));

    const auto is = [&]() -> const Guard& { return *things.get<const Guard>(guard); };
    turn("guard.reach", 12.5);
    CHECK(is().reach == 12.5F);
    turn("guard.reach", 99);
    CHECK(is().reach == 50);  // a panel that lets go too far
    turn("guard.since", -1e200);
    CHECK(is().since == -1e200);
    turn("guard.mood", 2);
    CHECK(is().mood == Mood::asleep);
    turn("guard.armed", 0);
    CHECK(!is().armed);
    turn("guard.floor", -70000);
    CHECK(is().floor == -32768);
    turn("guard.floor", 11.6);
    CHECK(is().floor == 12);
    turn("guard.coins", -3);
    CHECK(is().coins == 0);
    turn("guard.coins", 1e12);
    CHECK(is().coins == 4294967295U);
    turn("guard.debts", -1e10);
    CHECK(is().debts == -10'000'000'000);
    turn("guard.debts", std::nan(""));
    CHECK(is().debts == 0);
    turn("guard.coat", 0.25);
    CHECK(is().coat == (Vec3{0.25F, 0.5F, 0.5F}));
    turn("guard.looks y", 3);
    CHECK(is().looks == (Vec3{0, 3, 1}));
    turn("guard.rests 1", -8);
    CHECK(is().rests[0] == -8 && is().rests[1] == 2);
    CHECK(is().friend_of == other && things.get<Secret>(guard)->number == 3);
    turn("pose.at z", 1e7 + 0.25);
    CHECK(things.get<Pose>(guard)->at == (Place{1, 2, 1e7 + 0.25}));
    CHECK(std::abs(compass(*things.get<Pose>(guard)) - 0.5F) < 1e-5F);
    turn("pose.turn round", 90);
    CHECK(std::abs(compass(*things.get<Pose>(guard)) - 1.5707963F) < 1e-5F);
    turn("pose.turn lifted", 30);
    CHECK(std::abs(ahead(*things.get<Pose>(guard)).y - 0.5F) < 1e-5F && std::abs(compass(*things.get<Pose>(guard)) - 1.5707963F) < 1e-5F);

    things.remove(guard);
    Hand hand;
    CHECK(!show_thing(hand, kinds, things, guard) && hand.there.at(".thing") == "it is gone");
}
