// The parts of the lab that need no graphics card: the list of the scenes, and the comparison with approved pictures.
#include <filesystem>
#include <fstream>
#include <print>
#include <stdexcept>
#include <string>

#include "engine/tests/check.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/small_picture.hpp"

using namespace lab;

namespace {

std::unique_ptr<Scene> none(engine::Host&) { return nullptr; }

void test_scenes() {
    CHECK(scenes().empty());
    const SceneEntry second{"Second", "", none};
    const SceneEntry first{"First", "", none};
    CHECK(scenes().size() == 2 && scenes()[0] == &first && scenes()[1] == &second);  // by name, not by who came first
    const SceneEntry again{"First", "", none};
    CHECK(throws<std::logic_error>([] { static_cast<void>(scenes()); }));
}

PlainPicture grey(int width, int height, std::uint8_t light) {
    return {width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(3 * width * height), light)};
}

void test_differences() {
    PlainPicture large = grey(80, 40, 100);
    CHECK(made_small(large).width == 20 && made_small(large).height == 10);
    const PlainPicture right = made_small(large);
    CHECK(right.rgb[0] == 100 && differences(right, right).empty());

    large.rgb[0] = 101;  // the last digit of one point
    CHECK(differences(made_small(large), right).empty());
    for (std::size_t y = 0; y < 4; ++y) {  // a square of the size of one small point
        for (std::size_t i = 0; i < 12; ++i) {
            large.rgb[y * 240 + i] = 200;
        }
    }
    CHECK(differences(made_small(large), right).starts_with("the point 0, 0 by 100"));
    CHECK(!differences(grey(20, 10, 102), right).empty());  // all a little lighter
    CHECK(!differences(grey(10, 20, 100), right).empty());
}

void test_files() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "engine_lab_test";
    std::filesystem::create_directories(folder);
    PlainPicture picture = grey(5, 3, 0);
    for (std::size_t i = 0; i < picture.rgb.size(); ++i) {
        picture.rgb[i] = static_cast<std::uint8_t>(i + 5);  // line ends, blanks and nothing among them
    }
    save_ppm(folder / "a.ppm", picture);
    const PlainPicture read = load_ppm(folder / "a.ppm");
    CHECK(read.width == 5 && read.height == 3 && read.rgb == picture.rgb);
    std::filesystem::resize_file(folder / "a.ppm", std::filesystem::file_size(folder / "a.ppm") - 1);
    CHECK(throws<std::runtime_error>([&] { static_cast<void>(load_ppm(folder / "a.ppm")); }));
    std::ofstream(folder / "b.ppm") << "P6\n-5 3\n255\n";
    CHECK(throws<std::runtime_error>([&] { static_cast<void>(load_ppm(folder / "b.ppm")); }));
    CHECK(throws<std::runtime_error>([&] { static_cast<void>(load_ppm(folder / "none.ppm")); }));
    CHECK(throws<std::runtime_error>([&] { save_ppm(folder / "no" / "folder.ppm", picture); }));
    std::filesystem::remove_all(folder);
}

}  // namespace

int main() {
    test_scenes();
    test_differences();
    test_files();
    std::println("the lab's list and pictures: all good");
}
