// engine_card_look with an eye that gets used to the light: each camera's picture is the same whichever came before it, and on a walk the eye goes on getting
// used to what it sees. The land is half black and half white.
#include <unistd.h>
#include <zlib.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <numeric>
#include <print>
#include <string>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/card/card.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/voxel/region_file.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

constexpr int kWidth = 160, kHeight = 100, kSkipped = 77;

void make_land(const fs::path& file) {
    Region region{.low = {0, 0, 0}, .high = {512, 32, 512}, .names = {"minecraft:air", "minecraft:black_concrete", "minecraft:white_concrete"}, .sections = {}, .notes = {}};
    Cells cells;
    for (std::size_t i = 0; i < region.box().size(); ++i) {
        const CellId ground = region.box().place(i).x < 8 ? 1 : 2;
        cells.fill(0);
        for (int z = 0; z < kSectionEdge; ++z) {
            for (int x = 0; x < kSectionEdge; ++x) {
                for (int y = 0; y < 8; ++y) {
                    cells[cell_index(x, y, z)] = ground;
                }
            }
        }
        region.sections.push_back(PackedSection::pack(cells));
    }
    save_region(file, region);
}

// The mean of all colours, 0 to 255, in a file as write_png() makes it: one piece of data, and each byte less the one of the pixel to its left.
double brightness(const fs::path& file) {
    const InputFile png_file(file);
    const Bytes png = png_file.read(0, static_cast<std::size_t>(fs::file_size(file)));
    constexpr std::size_t kLength = 33, kData = 41;  // behind the mark and the head
    CHECK(png.size() > kData);
    const std::size_t length = std::size_t{png[kLength]} << 24 | std::size_t{png[kLength + 1]} << 16 | std::size_t{png[kLength + 2]} << 8 | png[kLength + 3];
    constexpr std::size_t kRow = 1 + 3 * kWidth;
    Bytes rows(kRow * kHeight);
    uLongf size = rows.size();
    CHECK(png.size() >= kData + length && uncompress(rows.data(), &size, png.data() + kData, length) == Z_OK && size == rows.size());
    double sum = 0;
    for (std::size_t y = 0; y < kHeight; ++y) {
        for (std::size_t i = 4; i < kRow; ++i) {
            rows[y * kRow + i] = static_cast<std::uint8_t>(rows[y * kRow + i] + rows[y * kRow + i - 3]);
        }
        sum = std::accumulate(rows.begin() + static_cast<std::ptrdiff_t>(y * kRow + 1), rows.begin() + static_cast<std::ptrdiff_t>((y + 1) * kRow), sum);
    }
    return sum / (3 * kWidth * kHeight);
}

int look(const fs::path& folder, const std::string& environment, const std::string& cameras) {
    // The tool does not keep the driver until the end, so what that loses has no name by which leaks.supp could forgive it. Tests of the painter look for leaks.
    const int code = std::system(("cd '" + folder.string() + "' && EYE=1 PLAIN=clouds " + environment + " ASAN_OPTIONS=detect_leaks=0 '" LOOK "' . 160,100,1,256 " + cameras).c_str());
    return WIFEXITED(code) ? WEXITSTATUS(code) : -1;
}

}  // namespace

int main() {
    std::string why;
    if (const std::unique_ptr<Card> card = Card::open(Desktop::none, why)) {
        keep_driver_loaded();
    } else {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    const fs::path folder = fs::temp_directory_path() / ("engine_card_look_test_" + std::to_string(getpid()));
    fs::create_directories(folder);
    make_land(folder / "0_0.vox");
    const std::string black = "128,20,256,136,8,256 ", white = "384,20,256,392,8,256 ";
    CHECK(look(folder, "", black + "black_first.png " + white + "white_second.png") == 0);
    CHECK(look(folder, "", white + "white_first.png " + black + "black_second.png") == 0);
    CHECK(look(folder, "WALK=400", "236,20,256,244,8,256 walked.png") == 0);  // 47 metres, 27 of them over the white
    const auto of = [&](const char* name) { return brightness(folder / name); };
    const double black_first = of("black_first.png"), black_second = of("black_second.png"), white_first = of("white_first.png"), white_second = of("white_second.png"), walked = of("walked.png");
    std::println("black {:.2f} at first and {:.2f} after the white, white {:.2f} at first and {:.2f} after the black, {:.2f} after a walk there", black_first, black_second, white_first, white_second, walked);
    CHECK(std::abs(black_first - black_second) < 0.5 && std::abs(white_first - white_second) < 0.5);
    CHECK(std::abs(walked - white_first) < 3);
    fs::remove_all(folder);
}
