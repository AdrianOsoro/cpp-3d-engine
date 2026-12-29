#include "engine/voxel/region_file.hpp"

#include <filesystem>
#include <functional>
#include <stdexcept>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

void fill(Cells& cells, const std::function<CellId(int, int, int)>& what) {
    for (int y = 0; y < 32; ++y) {
        for (int z = 0; z < 32; ++z) {
            for (int x = 0; x < 32; ++x) {
                cells[cell_index(x, y, z)] = what(x, y, z);
            }
        }
    }
}

void test_sections() {
    static Cells cells, back;
    Dice dice;
    const auto same_again = [&] {
        const PackedSection packed = PackedSection::pack(cells);
        back.fill(77);
        packed.unpack(back);
        CHECK(back == cells);
        if (!packed.same_everywhere()) {
            const PackedSection checked = PackedSection::from_bytes(Bytes(packed.bytes().begin(), packed.bytes().end()), 0xffff);
            CHECK(checked == packed);
        }
        return packed;
    };
    fill(cells, [](int, int, int) { return CellId{9}; });
    CHECK(same_again().same_everywhere() && same_again().everywhere() == 9);
    // From two numbers to so many that each needs 16 bits.
    for (const std::uint32_t kinds : {2U, 3U, 4U, 5U, 16U, 17U, 256U, 257U, 40000U}) {
        fill(cells, [&](int, int, int) { return static_cast<CellId>(dice.next(kinds)); });
        same_again();
    }
    fill(cells, [](int x, int y, int z) { return static_cast<CellId>(y << 10 | z << 5 | x); });
    CHECK(same_again().bytes().size() > 2 * kSectionCells);
    // Layers of ground take next to nothing.
    fill(cells, [](int, int y, int) { return static_cast<CellId>(y < 20 ? 1 : y == 20 ? 2 : kUnknown); });
    CHECK(same_again().bytes().size() < 400);
    // Many kinds in long runs.
    fill(cells, [](int, int y, int z) { return static_cast<CellId>(y * 32 + z); });
    same_again();
}

Region sample() {
    Region region;
    region.low = {-64, -48, 0};  // the heights need not be multiples of 32
    region.high = {-32, 80, 64};
    region.names = {"nothing", "stone", "grass", "sign"};
    CHECK((region.box().low == Int3{-2, -2, 0}) && (region.box().count == Int3{1, 5, 2}));
    static Cells cells;
    Dice dice;
    for (std::size_t i = 0; i < region.box().size(); ++i) {
        fill(cells, [&](int, int y, int) { return static_cast<CellId>(i == 3 ? 1 : i == 4 ? kUnknown : y < 9 ? 1 : dice.next(4)); });
        region.sections.push_back(PackedSection::pack(cells));
    }
    region.notes = {{{-50, -48, 3}, {1, 2, 3}}, {{-33, 79, 63}, {}}};
    return region;
}

void test_file(const std::filesystem::path& path) {
    const Region region = sample();
    save_region(path, region);
    CHECK(load_region(path) == region);
    const RegionFile file(path);
    for (std::size_t i = 0; i < region.box().size(); ++i) {
        CHECK(file.section(region.box().place(i)) == region.sections[i]);
    }
    CHECK(throws<std::out_of_range>([&] { file.section({5, 0, 0}); }));
    CHECK(file.notes() == region.notes);

    Region wrong = region;
    wrong.sections.pop_back();
    CHECK(throws<std::runtime_error>([&] { save_region(path, wrong); }));
    CHECK(load_region(path) == region);  // the good file is still there
}

// Regions with lists of names of their own become one world.
void test_join() {
    static Cells cells;
    Region left, right;
    left.low = {0, -16, 0};
    left.high = {32, 32, 32};
    left.names = {"nothing", "stone", "grass"};
    right.low = {32, 0, 0};
    right.high = {64, 64, 32};
    right.names = {"nothing", "sand", "stone"};
    fill(cells, [](int x, int y, int) { return static_cast<CellId>(y < 16 ? 0 : 1 + x % 2); });
    left.sections = {PackedSection::pack(cells), PackedSection(2)};
    fill(cells, [](int x, int, int) { return static_cast<CellId>(x == 5 ? kUnknown : x % 3); });
    right.sections = {PackedSection::pack(cells), PackedSection(2)};
    right.notes = {{{40, 1, 1}, {9}}};
    const Region both = join_regions({&left, 1});
    CHECK(both.names == left.names && both.sections[1] == left.sections[1]);
    const std::vector<Region> parts{left, right};
    const Region world = join_regions(parts);
    CHECK((world.low == Int3{0, -16, 0}) && (world.high == Int3{64, 64, 32}) && world.notes == right.notes);
    CHECK((world.names == std::vector<std::string>{"nothing", "stone", "grass", "sand"}));
    const auto at = [&](Int3 p) {
        world.sections[world.box().index(floor_div(p, 32))].unpack(cells);
        return cells[cell_index(p.x & 31, p.y & 31, p.z & 31)];
    };
    CHECK(at({0, -1, 0}) == 1 && at({1, -1, 0}) == 2 && at({3, 9, 3}) == 2);
    CHECK(at({33, 3, 0}) == 3 && at({34, 3, 0}) == 1 && at({32, 3, 0}) == 0 && at({37, 3, 0}) == kUnknown && at({50, 40, 0}) == 1);
    CHECK(at({0, -17, 0}) == kUnknown && at({40, -1, 0}) == kUnknown);  // nobody knows what is below a region
    CHECK(at({0, 40, 0}) == kEmpty);                                    // and above it is the sky
    CHECK(throws<std::runtime_error>([&] { join_regions({}); }));
}

// No damage may crash the program or go unseen.
void test_damage(const std::filesystem::path& path) {
    save_region(path, sample());
    const Bytes good = [&] { const InputFile file(path); return file.read(0, file.size()); }();
    const auto refused = [&](const Bytes& bytes) {
        write_file(path, bytes);
        return throws<std::runtime_error>([&] { load_region(path); });
    };
    CHECK(!refused(good));
    Dice dice;
    for (int i = 0; i < 1500; ++i) {
        Bytes bad = good;
        const std::size_t at = i < 400 ? static_cast<std::size_t>(i) : dice.next(static_cast<std::uint32_t>(bad.size()));
        bad[at] ^= static_cast<std::uint8_t>(1U << dice.next(8));
        CHECK(refused(bad));
    }
    for (std::size_t length = 0; length < good.size(); length += 1 + length / 7) {
        CHECK(refused(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(length))));
    }
    Bytes longer = good;
    longer.push_back(0);
    CHECK(refused(longer));

    // One damaged section leaves the others usable.
    Bytes bad = good;
    bad[good.size() - 60] ^= 1;
    write_file(path, bad);
    CHECK(!RegionFile(path).section({-2, -2, 0}).same_everywhere());
}

// Bytes that a checksum would let through but that are nonsense: unpack() relies on this check.
void test_nonsense() {
    Dice dice;
    static Cells cells;
    fill(cells, [&](int x, int, int) { return static_cast<CellId>(x % 5); });
    const PackedSection packed = PackedSection::pack(cells);
    const Bytes good(packed.bytes().begin(), packed.bytes().end());
    const auto refused = [](Bytes bytes, std::size_t names) { return throws<std::runtime_error>([&] { PackedSection::from_bytes(std::move(bytes), names); }); };
    CHECK(!refused(good, 5) && refused(good, 4) && refused({}, 5) && refused({0, 1, 2, 0}, 5));
    for (int i = 0; i < 3000; ++i) {
        Bytes bad = good;
        for (int n = 0; n < 3; ++n) {
            bad[n == 0 ? dice.next(14) : dice.next(static_cast<std::uint32_t>(bad.size()))] = static_cast<std::uint8_t>(dice.next(256));
        }
        try {
            PackedSection::from_bytes(std::move(bad), 5).unpack(cells);  // the debug build's sanitizer watches this
        } catch (const std::runtime_error&) {
        }
    }
}

}  // namespace

int main() {
    const auto path = std::filesystem::temp_directory_path() / "engine_region_file_test.vox";
    test_sections();
    test_file(path);
    test_join();
    test_damage(path);
    test_nonsense();
    std::filesystem::remove(path);
}
