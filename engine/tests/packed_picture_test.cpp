// Pictures packed for the graphics card, without one: blocks written by hand from the format's definition, how good each kind of picture is afterwards,
// every size down to a single point, the same bytes everywhere, and blocks that are broken. card_packed_picture_test lets a card read them.
#include "engine/view/packed_picture.hpp"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/packed_pictures.hpp"
#include "engine/view/packed_blocks.hpp"

using namespace engine;
using namespace packed_pictures;

namespace {

// Written by hand: where each number begins, how many bits it has and what it is, as the tables of the Khronos Data Format Specification say. This knows
// nothing of BitsOut and BitsIn, and so the two cannot be wrong together.
struct Field {
    int at, bits, value;
};
blocks::ColourBlock by_hand(std::initializer_list<Field> fields) {
    blocks::ColourBlock out{};
    for (const Field& f : fields) {
        for (int i = 0; i < f.bits; ++i) {
            if ((f.value & (1 << i)) != 0) {
                out[static_cast<std::size_t>((f.at + i) / 8)] |= static_cast<std::uint8_t>(1 << (f.at + i) % 8);
            }
        }
    }
    return out;
}

void test_mode_6_by_hand() {
    // Red from 2 * 10 + 1 = 21 to 2 * 100 = 200, green from 255 to 0, blue 1 to 0, solid from 101 to 254.
    const blocks::ColourPoints p = blocks::unpack(by_hand({{0, 7, 0x40}, {7, 7, 10}, {14, 7, 100}, {21, 7, 127}, {28, 7, 0}, {35, 7, 0}, {42, 7, 0}, {49, 7, 50}, {56, 7, 127}, {63, 1, 1}, {64, 1, 0},
                                                           {65, 3, 7}, {68, 4, 5}, {72, 4, 15}, {124, 4, 8}}));
    CHECK((p[0] == Point{105, 135, 1, 173}));   // 30 of 64 along: (34 * 21 + 30 * 200 + 32) / 64 = 105.4; (34 * 255 + 32) / 64 = 135.9; (34 * 101 + 30 * 254 + 32) / 64 = 173.2
    CHECK((p[1] == Point{80, 171, 1, 151}));    // 21: (43 * 21 + 21 * 200 + 32) / 64 = 80.2; 43 * 255 = 10965 and 32, by 64: 171.8; (43 * 101 + 21 * 254 + 32) / 64 = 151.7
    CHECK((p[2] == Point{200, 0, 0, 254}));
    CHECK((p[3] == Point{21, 255, 1, 101}));
    CHECK((p[15] == Point{116, 120, 0, 182}));  // 34: (30 * 21 + 34 * 200 + 32) / 64 = 116.6
}

void test_mode_1_by_hand() {
    // Parting 13: the two upper rows and the two lower ones. 6 bits and the shared one, widened from 7 bits to 8 by the highest again.
    // Above red from (32 * 2 + 0) = 64 -> 129 to 0, below blue from 63 * 2 + 1 = 127 -> 255 to (16 * 2 + 1) = 33 -> 66; what is 0 becomes 1 -> 2 there.
    const blocks::ColourPoints p = blocks::unpack(by_hand({{0, 2, 2}, {2, 6, 13}, {8, 6, 32}, {68, 6, 63}, {74, 6, 16}, {81, 1, 1}, {82, 2, 1}, {84, 3, 7}, {87, 3, 4}, {105, 3, 2}, {126, 2, 3}}));
    CHECK((p[0] == Point{111, 0, 0, 255}));  // 9 of 64 along: (55 * 129 + 32) / 64 = 111.4
    CHECK((p[1] == Point{0, 0, 0, 255}));
    CHECK((p[2] == Point{54, 0, 0, 255}));   // 37: (27 * 129 + 32) / 64 = 54.9
    CHECK((p[3] == Point{129, 0, 0, 255}));
    CHECK((p[8] == Point{2, 2, 202, 255}));  // 18: (46 * 255 + 18 * 66 + 32) / 64 = 202.3
    CHECK((p[15] == Point{2, 2, 175, 255}));  // 27: (37 * 255 + 27 * 66 + 32) / 64 = 175.8
    CHECK((p[9] == Point{2, 2, 255, 255}));
}

void test_mode_5_by_hand() {
    // Green goes by itself (2): what is written as the fourth is green, and what is written as green is how solid it is.
    const blocks::ColourPoints p = blocks::unpack(by_hand({{0, 6, 0x20}, {6, 2, 2}, {8, 7, 64}, {15, 7, 0}, {22, 7, 127}, {29, 7, 127}, {36, 7, 1}, {43, 7, 1}, {50, 8, 10}, {58, 8, 250},
                                                           {66, 1, 1}, {67, 2, 3}, {97, 1, 0}, {98, 2, 2}, {126, 2, 3}}));
    CHECK((p[0] == Point{87, 10, 2, 255}));  // (43 * 129 + 32) / 64 = 87.2
    CHECK((p[1] == Point{0, 171, 2, 255}));  // 43: (21 * 10 + 43 * 250 + 32) / 64 = 171.75
    CHECK((p[2] == Point{129, 10, 2, 255}));
    CHECK((p[15] == Point{129, 250, 2, 255}));
}

void test_mode_7_by_hand() {
    // Parting 0: the two columns to the right are the second line. 5 bits and one of each end, widened from 6 bits to 8.
    // On the left red from 31 * 2 + 1 = 63 -> 255 to 0, on the right how solid from 16 * 2 + 1 = 33 -> 134 to 10 * 2 = 20 -> 81, and what is 0 becomes 1 -> 4 where the bit is set.
    const blocks::ColourPoints p = blocks::unpack(by_hand({{0, 8, 0x80}, {8, 6, 0}, {14, 5, 31}, {84, 5, 16}, {89, 5, 10}, {94, 1, 1}, {96, 1, 1}, {98, 1, 1}, {99, 2, 3}, {101, 2, 0}, {103, 2, 3}, {127, 1, 1}}));
    CHECK((p[0] == Point{171, 3, 3, 3}));    // 21: (43 * 255 + 32) / 64 = 171.8; (43 * 4 + 32) / 64 = 3.2
    CHECK((p[1] == Point{0, 0, 0, 0}));
    CHECK((p[2] == Point{4, 4, 4, 134}));
    CHECK((p[3] == Point{0, 0, 0, 81}));
    CHECK((p[15] == Point{3, 3, 3, 117}));  // 21: (43 * 134 + 21 * 81 + 32) / 64 = 117.1
}

void test_numbers_by_hand() {
    // Three bits for each point, from the lowest of the third byte on: 0, 1, 2, 7, 0, ...: 0b111'010'001'000 = 0xe88.
    const blocks::NumberPoints falls = blocks::unpack(blocks::NumberBlock{200, 60, 0x88, 0x0e}), grows = blocks::unpack(blocks::NumberBlock{60, 200, 0x88, 0x0e});
    CHECK(falls[0] == 200 && falls[1] == 60 && falls[2] == 180 && falls[3] == 80 && falls[15] == 200);  // (6 * 200 + 60) / 7, (200 + 6 * 60) / 7
    CHECK(grows[0] == 60 && grows[1] == 200 && grows[2] == 88 && grows[3] == 255 && grows[15] == 60);   // (4 * 60 + 200) / 5
    CHECK(blocks::unpack(blocks::NumberBlock{60, 200, 0, 0, 0, 0, 0, 0xc0})[15] == 0);                   // 6, in the highest three bits
}

// What can be had without any mistake is.
void test_exact() {
    for (int value = 0; value < 256; ++value) {
        const auto v = static_cast<std::uint8_t>(value), w = static_cast<std::uint8_t>(255 - value), u = static_cast<std::uint8_t>(value * 7);
        blocks::ColourPoints one;
        one.fill({v, w, u, static_cast<std::uint8_t>(value % 3 == 0 ? 255 : value)});
        CHECK(blocks::unpack(blocks::pack(one, PackedFor::eye)) == one && blocks::unpack(blocks::pack(one, PackedFor::numbers)) == one);
        blocks::NumberPoints two;
        for (std::size_t i = 0; i < two.size(); ++i) {
            two[i] = i % 3 == 0 ? v : u;
        }
        CHECK(blocks::unpack(blocks::pack(two)) == two);
        two = {0, 255, v, v, v, v, 0, 0, 255, v, v, v, v, v, v, v};
        CHECK(blocks::unpack(blocks::pack(two)) == two);
    }
}

constexpr int kEdge = 256;

double colours(Jobs& jobs, const char* what, const Image& image, PackedFor judge, const std::vector<std::size_t>& which, double least) {
    const PictureView view = view_of(image);
    const PackedPicture packed = pack_colours({&view, 1}, jobs, judge);
    const double reached = likeness(image, unpacked(packed.sizes[0], packed.packing, jobs), which);
    std::println("{:<34} {:5.1f} dB, at least {:.0f}", what, reached, least);
    CHECK(reached >= least);
    return reached;
}

void test_quality(Jobs& jobs) {
    const std::vector<std::size_t> rgb{0, 1, 2}, solid{3};
    colours(jobs, "paint that gets lighter", ramp(kEdge), PackedFor::eye, rgb, 52);
    colours(jobs, "noise", noise(kEdge), PackedFor::eye, rgb, 14);
    colours(jobs, "noise, as numbers", noise(kEdge), PackedFor::numbers, rgb, 15);
    colours(jobs, "lettering", lettering(kEdge), PackedFor::eye, rgb, 36);
    colours(jobs, "leaves, their colour", leaves(kEdge), PackedFor::eye, rgb, 38);
    colours(jobs, "leaves, their holes", leaves(kEdge), PackedFor::eye, solid, 38);
    const Image normals = ball(kEdge);
    const PictureView view = view_of(normals);
    const PackedPicture two = pack_two_numbers({&view, 1}, 0, 1, jobs), one = pack_one_number({&view, 1}, 2, jobs);
    const double flat = likeness(normals, unpacked(two.sizes[0], two.packing, jobs), {0, 1});
    Image third = unpacked(one.sizes[0], one.packing, jobs);
    for (std::size_t i = 0; i < third.rgba.size(); i += 4) {
        CHECK(third.rgba[i + 1] == 0 && third.rgba[i + 2] == 0 && third.rgba[i + 3] == 255);
        third.rgba[i + 2] = third.rgba[i];
    }
    const double up = likeness(normals, third, {2});
    std::println("normals of a ball, x and y as two  {:5.1f} dB, at least 50\n                   z as one        {:5.1f} dB, at least 45", flat, up);
    CHECK(flat >= 50 && up >= 45);
}

// Of a solid picture nothing may become a little less so, or it would be seen through.
void test_solid_stays_solid(Jobs& jobs) {
    for (const Image& image : {ramp(64), noise(64), lettering(64)}) {
        const PictureView view = view_of(image);
        const Image back = unpacked(pack_colours({&view, 1}, jobs).sizes[0], Packing::colours, jobs);
        for (std::size_t i = 3; i < back.rgba.size(); i += 4) {
            CHECK(back.rgba[i] == 255);
        }
    }
}

// Sizes that are no multiple of 4, and all down to one point.
void test_sizes(Jobs& jobs) {
    for (const auto& [width, height] : {std::pair{37, 23}, {1, 1}, {1, 9}, {130, 3}, {64, 64}}) {
        const Image image = picture(width, height, [&](int x, int y) { return Point{byte(static_cast<float>(40 + x)), byte(static_cast<float>(200 - 2 * y)), 90, 255}; });
        const std::vector<Image> sizes = with_smaller_ones(image);
        const PackedPicture all = pack_colours(views_of(sizes), jobs), two = pack_two_numbers(views_of(sizes), 1, 0, jobs);
        CHECK(all.sizes.size() == sizes.size() && two.sizes.size() == sizes.size());
        for (std::size_t i = 0; i < sizes.size(); ++i) {
            CHECK(all.sizes[i].blocks.size() == packed_bytes(Packing::colours, sizes[i].width, sizes[i].height));
            const Image back = unpacked(all.sizes[i], all.packing, jobs), numbers = unpacked(two.sizes[i], two.packing, jobs);
            CHECK(back.width == sizes[i].width && back.height == sizes[i].height && back.rgba.size() == sizes[i].rgba.size());
            for (std::size_t n = 0; n < back.rgba.size(); ++n) {
                CHECK(std::abs(back.rgba[n] - sizes[i].rgba[n]) <= 3);
            }
            const int most = i == 0 ? 1 : 4;  // a small one has all that there is within a few points, and only seven steps for it
            for (std::size_t n = 0; n < back.rgba.size(); n += 4) {
                CHECK(std::abs(numbers.rgba[n] - sizes[i].rgba[n + 1]) <= most && std::abs(numbers.rgba[n + 1] - sizes[i].rgba[n]) <= most);
            }
        }
    }
    CHECK(packed_bytes(Packing::colours, 1, 1) == 16 && packed_bytes(Packing::two_numbers, 5, 4) == 32 && packed_bytes(Packing::one_number, 9, 9) == 72);
}

// The same with one thread and with many; and the same as when this was written, on whatever computer and however it was built.
void test_same_everywhere(Jobs& jobs) {
    Dice dice{5};
    const Image mixed = picture(64, 64, [&](int x, int y) {
        const auto some = [&](int base, std::uint32_t grain) { return static_cast<std::uint8_t>(base + static_cast<int>(dice.next(grain))); };
        return y < 32 ? Point{some(x, 9), some(2 * y, 5), some(x + y, 20), 255} : x < 32 ? Point{some(0, 256), some(0, 256), some(0, 256), some(0, 256)} : Point{some(x, 3), some(y, 3), 9, some(3 * x, 60)};
    });
    const PictureView view = view_of(mixed);
    Jobs one(1);
    std::uint64_t told = 14695981039346656037U;
    for (const PackedFor judge : {PackedFor::eye, PackedFor::numbers}) {
        const PackedPicture many = pack_colours({&view, 1}, jobs, judge);
        CHECK(many.sizes[0].blocks == pack_colours({&view, 1}, one, judge).sizes[0].blocks);
        for (const std::uint8_t b : many.sizes[0].blocks) {
            told = (told ^ b) * 1099511628211U;  // FNV-1a
        }
    }
    const PackedPicture two = pack_two_numbers({&view, 1}, 0, 3, jobs);
    CHECK(two.sizes[0].blocks == pack_two_numbers({&view, 1}, 0, 3, one).sizes[0].blocks);
    for (const std::uint8_t b : two.sizes[0].blocks) {
        told = (told ^ b) * 1099511628211U;
    }
    constexpr std::uint64_t kThen = 0x705504a94199f9ee;  // whoever packs in another way on purpose writes the new number here
    std::println("all blocks together: {:#018x}", told);
    CHECK(told == kThen);
}

void test_broken(Jobs& jobs) {
    Dice dice{3};
    for (int round = 0; round < 20'000; ++round) {  // whatever a block holds, the sanitizers have nothing to say
        blocks::ColourBlock colours;
        for (std::uint8_t& b : colours) {
            b = static_cast<std::uint8_t>(dice.next(256));
        }
        colours[0] = static_cast<std::uint8_t>(round % 9 == 8 ? 0 : (dice.next(256) << (round % 9 + 1) | 1U << round % 9));
        static_cast<void>(blocks::unpack(colours));
        static_cast<void>(blocks::unpack(blocks::NumberBlock{colours[0], colours[1], colours[2], colours[3], colours[4], colours[5], colours[6], colours[7]}));
    }
    CHECK(blocks::unpack(blocks::ColourBlock{})[7] == Point{});  // a block that says nothing
    PackedSize size{8, 5, std::vector<std::uint8_t>(64)};
    CHECK(unpacked(size, Packing::colours, jobs).rgba.size() == 160);
    const auto refused = [&](PackedSize wrong, Packing packing) { return throws<std::invalid_argument>([&] { static_cast<void>(unpacked(wrong, packing, jobs)); }); };
    CHECK(refused(size, Packing::one_number));
    size.blocks.pop_back();
    CHECK(refused(size, Packing::colours) && refused(size, Packing::two_numbers) && refused({0, 4, {}}, Packing::colours) && refused({-4, -4, std::vector<std::uint8_t>(16)}, Packing::colours));
    CHECK(refused({1 << 30, 1 << 30, {}}, Packing::colours));

    const Image image = ramp(8);
    const PictureView good = view_of(image), half{4, 4, good.points.first(64)}, cut{8, 8, good.points.first(252)};
    const auto pack = [&](std::initializer_list<PictureView> sizes) { return throws<std::invalid_argument>([&] { static_cast<void>(pack_colours(std::vector(sizes), jobs)); }); };
    CHECK(pack({}) && pack({cut}) && pack({good, good}) && pack({good, {4, 2, good.points.first(32)}}) && pack({{0, 0, {}}}) && !pack({good, half}));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(pack_one_number({&good, 1}, 4, jobs)); }));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(pack_two_numbers({&good, 1}, 0, -1, jobs)); }));
}

}  // namespace

int main() {
    Jobs jobs;
    test_mode_6_by_hand();
    test_mode_1_by_hand();
    test_mode_5_by_hand();
    test_mode_7_by_hand();
    test_numbers_by_hand();
    test_exact();
    test_quality(jobs);
    test_solid_stays_solid(jobs);
    test_sizes(jobs);
    test_broken(jobs);
    test_same_everywhere(jobs);
    std::println("packed pictures: all good");
}
