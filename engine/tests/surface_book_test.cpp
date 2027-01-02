// Each surface gives one material, what nobody asks for any more goes, and nothing stays behind in the renderer, whatever goes wrong.
#include "engine/render/surface_book.hpp"

#include <limits>
#include <new>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "engine/measure/heap_count.hpp"
#include "engine/measure/heap_refuse.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/plain_renderer.hpp"

using namespace engine;

namespace {

Surface colour(int i) { return {.red = static_cast<float>(i % 100) * 0.01F, .green = static_cast<float>(i / 100) * 0.01F}; }

void test_each_once() {
    PlainRenderer renderer;
    {
        SurfaceBook book(renderer);
        const MaterialId red = book.of({.red = 1, .green = 0, .blue = 0}), steel = book.of({.metal = 1});
        CHECK(red != steel && red != MaterialId{} && book.of({.red = 1, .green = 0, .blue = 0}) == red && book.of({.metal = 1}) == steel);
        CHECK(renderer.kept_materials == 2 && book.size() == 2 && renderer.find(steel)->surface.metal == 1 && renderer.find(red)->surface.green == 0);
        CHECK(book.of({.holes = 0.5F}) != book.of({.varnish_rough = 0.5F}));  // also the last numbers count
        std::vector<MaterialId> all;
        for (int i = 0; i < 500; ++i) {
            all.push_back(book.of(colour(i)));
        }
        for (int i = 0; i < 500; ++i) {
            CHECK(book.of(colour(i)) == all[static_cast<std::size_t>(i)] && renderer.find(all[static_cast<std::size_t>(i)])->surface.red == colour(i).red);
        }
        CHECK(renderer.kept_materials == 504);
    }
    CHECK(renderer.kept_materials == 0);
}

void test_forgets() {
    PlainRenderer renderer;
    SurfaceBook book(renderer, 3);
    const MaterialId always = book.of(colour(1)), once = book.of(colour(2));
    for (int picture = 1; picture <= 3; ++picture) {
        book.next_picture();
        CHECK(book.of(colour(1)) == always && renderer.find(once) != nullptr);
    }
    book.next_picture();
    CHECK(renderer.find(once) == nullptr && renderer.find(always) != nullptr && book.size() == 1);
    CHECK(book.of(colour(2)) != once && renderer.kept_materials == 2);  // made anew, and the old number stays dead

    for (int picture = 0; picture < 1000; ++picture) {  // another colour in each picture
        book.next_picture();
        book.of(colour(10 + picture));
        CHECK(renderer.kept_materials <= 5);
    }
    SurfaceBook hasty(renderer, 0);  // never so soon that the picture that asked for it is without
    const MaterialId now = hasty.of(colour(3));
    hasty.next_picture();
    CHECK(renderer.find(now) != nullptr);
    hasty.next_picture();
    CHECK(renderer.find(now) == nullptr);
}

void test_still_picture() {
    PlainRenderer renderer;
    SurfaceBook book(renderer);
    const auto picture = [&] {
        book.next_picture();
        for (int i = 0; i < 2000; ++i) {
            book.of(colour(i % 300));
        }
    };
    picture();
    heap::Meter meter;
    for (int i = 0; i < 300; ++i) {
        picture();
    }
    CHECK(meter.next_frame().asked == 0 && renderer.kept_materials == 300);
}

void test_goes_wrong() {
    PlainRenderer renderer;
    renderer.room_for_materials = 2;
    std::optional<SurfaceBook> book(std::in_place, renderer);
    const MaterialId first = book->of(colour(1));
    book->of(colour(2));
    CHECK(throws<NoRoom>([&] { book->of(colour(3)); }) && throws<NoRoom>([&] { book->of(colour(3)); }) && book->size() == 2);
    CHECK(throws<std::invalid_argument>([&] { book->of({.red = std::numeric_limits<float>::quiet_NaN()}); }) && book->size() == 2);
    CHECK(book->of(colour(1)) == first);
    renderer.room_for_materials = 1000;
    CHECK(book->of(colour(3)) != MaterialId{} && book->size() == 3);

    // The heap refuses once, at each place where it is asked.
    int refused = 0;
    for (long after = 0;; ++after) {
        const std::size_t before = book->size();
        const int i = 100 + static_cast<int>(after);
        heap::refuse_after = after;
        const bool failed = throws<std::bad_alloc>([&] { book->of(colour(i)); });
        heap::refuse_after = -1;
        CHECK(renderer.kept_materials == book->size() && book->size() == before + (failed ? 0 : 1));
        if (!failed) {
            break;
        }
        ++refused;
    }
    CHECK(refused > 0);
    book.reset();
    CHECK(renderer.kept_materials == 0);
}

}  // namespace

int main() {
    test_each_once();
    test_forgets();
    test_still_picture();
    test_goes_wrong();
}
