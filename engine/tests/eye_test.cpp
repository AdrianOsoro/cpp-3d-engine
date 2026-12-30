// How far the eye opens, and that it gets there equally fast however many pictures there are a second.
#include <cmath>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/view/eye.hpp"

using namespace engine;

int main() {
    const EyeRules eye;
    CHECK(std::abs(eye_wants(eye, eye.usual) - 1) < 1e-5F);  // an ordinary day stays as it is
    CHECK(eye_wants(eye, 0) == eye.widest && eye_wants(eye, 1e9F) == eye.narrowest);
    float last = 1e9F;
    for (float middle = 0.03F; middle < 3; middle *= 1.1F) {
        const float wanted = eye_wants(eye, middle), shown = middle * wanted;
        CHECK(wanted < last && (middle < eye.usual ? shown > middle && shown < eye.usual : shown <= middle && shown >= eye.usual * 0.999F));  // nearer to the usual, never past it
        last = wanted;
    }
    for (const auto& [from, to] : {std::pair{1.0F, 8.0F}, {8.0F, 0.5F}}) {
        float many = from;
        for (int i = 0; i < 240; ++i) {
            const float next = eye_after(eye, many, to, 1.0F / 240);
            CHECK(from < to ? next > many && next < to : next < many && next > to);
            many = next;
        }
        const float once = eye_after(eye, from, to, 1);
        std::println("from {} towards {}: {:.4f} after a second in one picture, {:.4f} in 240", from, to, once, many);
        CHECK(std::abs(once / many - 1) < 1e-3F && std::abs(eye_after(eye, from, to, 100) / to - 1) < 1e-5F && eye_after(eye, from, to, 0) == from);
    }
}
