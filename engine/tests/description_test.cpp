// What a struct consists of, and its values as words: every value comes back to the last bit, and whatever is wrong is said and changes nothing.
#include "engine/things/description.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/things/family.hpp"
#include "engine/things/motion.hpp"

using namespace engine;

namespace {

enum class Mood : std::uint8_t { calm, cross, asleep };
struct Guard {
    Vec3 looks{0, 0, 1};
    float reach = 6;
    double since = 0;
    Mood mood = Mood::cross;
    bool armed = true;
    std::int16_t floor = -2;
    std::uint32_t coins = 7;
    Thing friend_of;
    std::array<float, 3> rests{1, 2, 3};
};
struct Empty {};

const Description& describe(Descriptions& kinds) {
    return kinds.add<Guard>("guard", field("looks", &Guard::looks), field("reach", &Guard::reach).within(0, 50), field("since", &Guard::since), field("mood", &Guard::mood).called({"calm", "cross", "asleep"}),
                            field("armed", &Guard::armed), field("floor", &Guard::floor), field("coins", &Guard::coins), field("friend_of", &Guard::friend_of), field("rests", &Guard::rests));
}

template <typename T>
std::byte* bytes_of(T& value) { return reinterpret_cast<std::byte*>(&value); }

void test_words() {
    Descriptions kinds;
    const Description& what = describe(kinds);
    Guard guard;
    const auto says = [&](std::string_view name) { return to_words(*what.find(name), bytes_of(guard)); };
    const auto put = [&](std::string_view name, std::string_view words) { from_words(*what.find(name), words, bytes_of(guard)); };
    CHECK(says("looks") == "0,0,1" && says("reach") == "6" && says("mood") == "cross" && says("armed") == "on" && says("floor") == "-2" && says("friend_of") == "none" && says("rests") == "1;2;3");
    put("looks", "1,-0.5,2e-3"), put("reach", "0.1"), put("since", "-1e300"), put("mood", "asleep"), put("armed", "off"), put("floor", "-32768"), put("coins", "4294967295"), put("rests", "4;0.5;-6");
    CHECK(guard.looks == (Vec3{1, -0.5F, 2e-3F}) && guard.reach == 0.1F && guard.since == -1e300 && guard.mood == Mood::asleep && !guard.armed && guard.floor == -32768 && guard.coins == 4294967295U && guard.rests[2] == -6);

    const Guard before = guard;
    for (const auto& [name, words] : std::array<std::array<std::string_view, 2>, 21>{{{"reach", "50.1"}, {"reach", "-1"}, {"reach", ""}, {"reach", "1x"}, {"reach", "nan"}, {"reach", "1,2"}, {"since", "inf"}, {"looks", "1,2"}, {"looks", "1,2,3,4"}, {"looks", "1,,3"}, {"mood", "angry"}, {"mood", "3"},
                                                                              {"armed", "yes"}, {"floor", "32768"}, {"floor", "1.5"}, {"coins", "-1"}, {"coins", "4294967296"}, {"friend_of", "7"}, {"rests", "1;2"}, {"rests", "1;2;3;4"}, {"rests", "9;9;x"}}}) {
        CHECK(throws<std::invalid_argument>([&] { put(name, words); }));
    }
    CHECK(std::memcmp(&before, &guard, sizeof guard) == 0);

    // Any number at all comes back as it was.
    Dice dice;
    for (int i = 0; i < 20'000; ++i) {
        const std::uint32_t bits = dice.next(0xffff) << 16 | dice.next(0xffff);
        const auto value = std::bit_cast<float>(bits);
        if (std::isfinite(value)) {
            guard.looks = {value, -value, 1};
            const Vec3 was = guard.looks;
            put("looks", says("looks"));
            CHECK(std::bit_cast<std::uint32_t>(guard.looks.x) == bits && guard.looks == was);
        }
    }
}

void test_turns() {
    Descriptions kinds;
    kinds.add_engine_kinds();
    const Description& pose = *kinds.of<Pose>();
    Pose p{{1.5, -2, 1e7 + 0.125}, looking(0.7F, 0.3F)}, copy;
    for (const Field& field : pose.fields) {
        from_words(field, to_words(field, bytes_of(p)), bytes_of(copy));
    }
    CHECK(copy.at == p.at && copy.turn == p.turn);
    from_words(*pose.find("turn"), "90", bytes_of(copy));
    CHECK(std::abs(compass(copy) - 1.5707963F) < 1e-5F);  // east
    from_words(*pose.find("turn"), "0,0,0.9,0.9", bytes_of(copy));
    CHECK(std::abs(dot(copy.turn, copy.turn) - 1) < 1e-5F);
    CHECK(throws<std::invalid_argument>([&] { from_words(*pose.find("turn"), "0,0,0,0", bytes_of(copy)); }));
    CHECK(kinds.of<Before>()->follows && !pose.follows && kinds.find("hangs")->fields.size() == 3);
}

struct Holed { float a = 1; float forgotten = 2; float c = 3; };
struct Tailed { double a = 1; float forgotten = 2; float also = 3; };
struct Padded { std::uint8_t a = 1; double b = 2; std::uint8_t c = 3; };
void test_mistakes() {
    Descriptions kinds;
    CHECK(throws<std::logic_error>([&] { kinds.add<Holed>("holed", field("a", &Holed::a), field("c", &Holed::c)); }));
    CHECK(throws<std::logic_error>([&] { kinds.add<Tailed>("tailed", field("a", &Tailed::a)); }));
    CHECK(throws<std::logic_error>([&] { kinds.add<Holed>("holed", field("a", &Holed::a), field("b", &Holed::a), field("c", &Holed::c)); }));
    CHECK(throws<std::logic_error>([&] { kinds.add<Padded>("Padded", field("a", &Padded::a), field("b", &Padded::b), field("c", &Padded::c)); }));  // a capital
    CHECK(throws<std::logic_error>([&] { kinds.add<Padded>("padded", field("a", &Padded::a), field("a", &Padded::b), field("c", &Padded::c)); }));
    CHECK(kinds.all().empty());
    kinds.add<Padded>("padded", field("c", &Padded::c), field("a", &Padded::a), field("b", &Padded::b));  // in any order, and padding is no hole
    CHECK(kinds.of<Padded>()->fields[1].name == "b" && kinds.find("padded") == kinds.of<Padded>() && kinds.of<Holed>() == nullptr && kinds.find("none") == nullptr);
    CHECK(throws<std::logic_error>([&] { kinds.add<Padded>("again", field("a", &Padded::a), field("b", &Padded::b), field("c", &Padded::c)); }));
    kinds.add<Empty>("empty");
    CHECK(kinds.of<Empty>()->fields.empty());
}

}  // namespace

int main() {
    test_words();
    test_turns();
    test_mistakes();
}
