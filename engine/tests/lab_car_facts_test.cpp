// The text beside the model of a car: what is right is read, and whatever is missing, damaged or cannot be is refused in words.
#include <print>
#include <stdexcept>
#include <string>

#include "engine/tests/check.hpp"
#include "engine/tools/lab/car_facts.hpp"

using namespace lab;

namespace {

const std::string kBox = "box -1 0.25 -2.5 1 2 3.25\n", kMass = "mass 2300\n";
std::string wheels(int count, const std::string& size = "0.375 0.25") {
    std::string out;
    for (int i = 0; i < count; ++i) {
        out += "wheel " + std::string(i % 2 == 0 ? "-0.75" : "0.75") + " 0.375 " + (i < 2 ? "-1.5 " : "1.5 ") + size + "\n";
    }
    return out;
}
bool refused(const std::string& text) {
    return throws<std::runtime_error>([&] { static_cast<void>(read_car_facts(text)); });
}

void test_right() {
    for (const std::string& text : {kBox + wheels(4) + kMass, kMass + wheels(4) + kBox}) {
        const CarFacts got = read_car_facts(text);
        CHECK(got.low.x == -1 && got.low.y == 0.25F && got.low.z == -2.5F && got.high.x == 1 && got.high.y == 2 && got.high.z == 3.25F && got.mass == 2300);
        CHECK(got.wheels[0].at.x == -0.75F && got.wheels[1].at.x == 0.75F && got.wheels[1].at.z == -1.5F && got.wheels[2].at.z == 1.5F && got.wheels[3].radius == 0.375F && got.wheels[3].wide == 0.25F);
    }
}

void test_wrong() {
    const std::string whole = kBox + wheels(4) + kMass;
    CHECK(refused("") && refused(wheels(4) + kMass) && refused(kBox + wheels(3) + kMass) && refused(kBox + wheels(5) + kMass) && refused(kBox + wheels(4)));
    CHECK(refused(whole + "wings 2\n") && refused(kBox + wheels(4) + "mass heavy\n") && refused("box 1 2\n" + wheels(4) + kMass));
    CHECK(refused(kBox + wheels(4) + "mass -5\n") && refused(kBox + wheels(4) + "mass nan\n") && refused(kBox + wheels(4) + "mass inf\n"));
    CHECK(refused("box 1 0.25 -2.5 -1 2 3.25\n" + wheels(4) + kMass) && refused("box -100 0.25 -2.5 1 2 3.25\n" + wheels(4) + kMass));
    CHECK(refused(kBox + wheels(4, "0 0.25") + kMass) && refused(kBox + wheels(4, "0.375 0") + kMass) && refused(kBox + wheels(4, "50 0.25") + kMass) && refused(kBox + wheels(4, "0.375 50") + kMass));
    for (std::size_t length = 0; length + kMass.size() < whole.size(); ++length) {  // a file that was cut off
        CHECK(refused(whole.substr(0, length)));
    }
}

}  // namespace

int main() {
    test_right();
    test_wrong();
    std::println("the facts of a car: all good");
}
