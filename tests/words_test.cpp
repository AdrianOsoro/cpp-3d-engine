// Names, signs and books: always the same, never too long for their sign, and never left hanging in the air.
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "core/connect.hpp"
#include "country/region.hpp"
#include "net/send_extras.hpp"
#include "words/australia.hpp"
#include "words/labels.hpp"
#include "words/letters.hpp"
#include "words/names.hpp"
#include "words/signs.hpp"
#include "words/stories.hpp"

namespace {

constexpr int kSeed = 1;

void extras_have_the_documented_bytes() {
    wire::Writer out;
    extras_wire::write(out, {{1, -2, 3}, BannerCloth{{{"cross", Dye::red}}}});
    const wire::Bytes expected{0, 0, 0, 1, 0xff, 0xff, 0xff, 0xfe, 0, 0, 0, 3,  // place
                               2, 1, 0, 5, 'c', 'r', 'o', 's', 's', 14};        // banner, one pattern
    CHECK(std::ranges::equal(out.bytes(), expected));
}

void extras_survive_the_trip() {
    SignText sign;
    sign.front = {{"", "Fern & Söhne", "↑ 480 m", ""}, Dye::white, true};
    sign.back.lines[3] = "x";
    const std::vector<PlacedExtra> all{{{-5, 70, 512}, sign}, {{0, 64, 0}, BannerCloth{{{"stripe_top", Dye::lime}, {"border", Dye::black}}}}, {{1, 2, 3}, Book{"T", "A", {"one\ntwo", ""}}}, {{9, 9, 9}, Book{}}};
    wire::Writer out;
    for (const PlacedExtra& extra : all) {
        extras_wire::write(out, extra);
    }
    wire::Reader in(out.bytes());
    for (const PlacedExtra& extra : all) {
        const auto answer = extras_wire::read(in);
        CHECK(answer.present && answer.extra == extra);
    }
    CHECK(in.empty());
}

void oversized_extras_are_refused() {
    const auto refused = [](Extra what) {
        World world;
        CHECK(!problem_with(what).empty());
        CHECK(throws<std::invalid_argument>([&] { world.write_on(1, 80, 1, what); }));
        CHECK(throws<wire::FormatError>([&] {
            wire::Writer out;
            extras_wire::write(out, {{0, 0, 0}, what});
        }));
    };
    SignText sign;
    sign.front.lines[2] = std::string(kMostLineBytes + 1, 'a');
    refused(sign);
    sign.front.lines[2] = "two\nlines";
    refused(sign);
    refused(BannerCloth{std::vector<BannerPattern>(kMostPatterns + 1, {"cross", Dye::red})});
    refused(BannerCloth{{{"Not A Name", Dye::red}}});
    refused(Book{std::string(kMostTitleBytes + 1, 'a'), "", {"x"}});
    refused(Book{"", "", std::vector<std::string>(kMostPages + 1, "x")});
    refused(Book{"", "", {std::string(kMostPageBytes + 1, 'a')}});
}

void only_words_with_a_block_count() {
    World world;
    world.set(10, 80, 10, world.id("stone"));
    CHECK(!hang_sign(world, 12, 80, 10, Dir::east, {"nothing behind"}));
    CHECK(hang_sign(world, 11, 80, 10, Dir::east, {"one", "two"}));
    CHECK(!hang_sign(world, 11, 80, 10, Dir::east, {"taken"}));
    CHECK(stand_sign(world, 10, 81, 10, Dir::south, {"front"}, {}, {"back"}));
    world.set(20, 80, 20, world.id("oak_sign[rotation=0]"));  // nobody wrote on this one
    auto extras = extras_of(world);
    CHECK(extras.size() == 3);
    const auto& front = std::get<SignText>(extras[0].what).front;
    CHECK(front.lines[1] == "one" && front.lines[2] == "two" && front.lines[0].empty());
    CHECK(std::get<SignText>(extras[1].what).back.lines[1] == "back");
    CHECK(extras[2].what == Extra(SignText{}));
    world.set(11, 80, 10, world.id("dirt"));
    CHECK(extras_of(world).size() == 2);
    CHECK(book(world, 11, 81, 10, Dir::north, story(3, "Testford")));
    world.set(11, 81, 10, world.id("oak_wall_sign[facing=north]"));  // the text of a book does not fit here
    extras = extras_of(world);
    CHECK(extras[1].what == Extra(SignText{}));
}

void letters_are_even() {
    CHECK(letters_width("I") == 1 && letters_width("AB") == 7 && letters_width("") == 0);
    World world;
    const Mix ink(world.id("stone"));
    for (int i = 0; i <= static_cast<int>(Picture::ball); ++i) {
        pictogram(world, 10 + 10 * i, 80, 10, Dir::south, static_cast<Picture>(i), ink);
    }
    // Read from the south, letters run from west to east.
    CHECK(big_letters(world, 10, 100, 10, Dir::south, "L", ink) == 3);
    CHECK(world.get(10, 104, 10) != air && world.get(12, 104, 10) == air && world.get(12, 100, 10) != air);
    CHECK(big_letters(world, 40, 100, 10, Dir::north, "L", ink) == 3);
    CHECK(world.get(40, 104, 10) != air && world.get(38, 100, 10) != air && world.get(42, 100, 10) == air);
}

void names_differ_and_repeat() {
    const std::uint64_t seed = Atlas(kSeed).seed();
    CHECK(seed == names::seed_of(kSeed));
    CHECK(names::seed_of(2) != seed);
    std::map<std::string, std::pair<int, int>> villages, cities;
    constexpr int kFar = 14;
    for (int x = -kFar; x <= kFar; ++x) {
        for (int z = -kFar; z <= kFar; ++z) {
            const std::string village = names::village(seed, x, z), city = names::city(seed, 2 * x, 2 * z);
            CHECK(village == names::village(seed, x, z) && city == names::city(seed, 2 * x, 2 * z));
            CHECK(text_width(village) <= kSignWidth && static_cast<int>(city.size()) <= names::kMostCityLetters);
            // The same name may return, but far away.
            for (const auto& [name, known, where] : {std::tuple{village, &villages, "village"}, std::tuple{city, &cities, "city"}}) {
                const auto [entry, is_new] = known->try_emplace(name, x, z);
                if (!is_new) {
                    const auto [ox, oz] = entry->second;
                    if (std::max(std::abs(ox - x), std::abs(oz - z)) < 5) {
                        std::println("{} {} at {},{} and {},{}", where, name, ox, oz, x, z);
                        CHECK(false);
                    }
                }
            }
        }
    }
    std::println("{} village names and {} city names in {} places", villages.size(), cities.size(), (2 * kFar + 1) * (2 * kFar + 1));
    for (int x = -4; x <= 4; x += 2) {
        std::set<std::string> streets;
        for (int n = 0; n < 7; ++n) {
            streets.insert(names::street(seed, x, 2, n, true));
            streets.insert(names::street(seed, x, 2, n, false));
        }
        CHECK(streets.size() == 14);
    }
    CHECK(names::freeway(0, 0, true) == "F2" && names::freeway_number(2, 0, false) == 5 && names::freeway_number(-2, 0, false) == 3);
}

void words_fit_their_signs() {
    for (std::uint64_t i = 0; i < 4000; ++i) {
        for (const std::string& text : {names::shop(i, static_cast<names::Shop>(i % 25)), names::inn(i)}) {
            const auto lines = wrapped(text, kHangingSignWidth);
            CHECK(lines.size() <= 4);
            for (const std::string& line : lines) {
                if (text_width(line) > kHangingSignWidth) {
                    std::println("'{}' is too wide in '{}'", line, text);
                    CHECK(false);
                }
            }
        }
        CHECK(problem_with(story(i, "Hollowmarch")).empty() && problem_with(town_history(i, "Hollowmarch")).empty());
        CHECK(text_width(names::family_name(i) + "'s") <= kSignWidth);
    }
}

void victoria_has_its_own_names() {
    namespace au = names::australia;
    for (const std::uint64_t seed : {names::seed_of(1), names::seed_of(77)}) {
        CHECK(names::city(seed, -2, 0) == "Melbourne" && names::village(seed, -2, 1) == "St Kilda" && names::freeway(-1, 0, true) == "M1");
        CHECK(names::city(seed, 0, 0) != "" && !au::is_here(0, 0));  // the old capital is not Australian
    }
    std::set<std::string> towns;
    int count = 0;
    for (int x = -8; x <= 4; ++x) {
        for (int z = -6; z <= 6; ++z) {
            const std::string town(au::town(x, z));
            if (town.empty()) {
                continue;
            }
            ++count;
            towns.insert(town);
            CHECK(text_width(town) <= kSignWidth);
            CHECK(x % 2 != 0 || z % 2 != 0 || static_cast<int>(town.size()) <= names::kMostCityLetters);
            std::set<std::string> streets;
            for (int n = 0; n < 7; ++n) {
                streets.insert(names::street(1, x, z, n, true));
                streets.insert(names::street(1, x, z, n, false));
            }
            CHECK(streets.size() == 14);
        }
    }
    CHECK(static_cast<int>(towns.size()) == count && count == 48);
    for (const au::RailLine& line : au::suburban_lines()) {
        CHECK(line.stations.back() == line.name);
        for (const std::string_view station : line.stations) {
            CHECK(!station.empty() && wrapped(station).size() <= 2);
        }
    }
    CHECK(problem_with(au::guide()).empty());
}

void melbourne_gets_signs_where_it_says() {
    World world(names::australia::kMelbourneX, names::australia::kMelbourneZ);
    const int x0 = world.x0(), z0 = world.z0(), y = 68;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            world.set(x0 + x, y, z0 + z, world.id("andesite"));
        }
    }
    world.set(x0 + 40, y + 3, z0 + 40, world.id("white_concrete"));
    world.set(x0 + 40, y + 4, z0 + 40, world.id("lime_concrete"));
    const std::vector<StreetCorner> corners{{x0 + 200, z0 + 200, 10, 6, "Swanston St", "Lt Bourke St"}};
    const std::vector<TramStopSign> stops{{x0 + 44, z0 + 36, "Bourke St Mall", "86"}};
    label_melbourne(world, y, corners, stops);
    const auto extras = extras_of(world);
    int tram = 0, street = 0, books = 0;
    for (const PlacedExtra& extra : extras) {
        if (const auto* sign = std::get_if<SignText>(&extra.what)) {
            tram += sign->front.lines[0] == "Tram stop" || sign->front.lines[1] == "Tram stop";
            street += std::ranges::any_of(sign->front.lines, [](const std::string& line) { return line == "Swanston St" || line == "Lt Bourke St"; });
        }
        books += std::holds_alternative<Book>(extra.what);
    }
    CHECK(tram == 4 && street == 8 && books == 1);
}

// Every sign of a whole region is readable and holds on to something, and a second run says the same.
void a_region_is_labelled(int region_x, int region_z) {
    const Atlas atlas(kSeed);
    const auto world = std::make_unique<World>(region_x, region_z), again = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, kSeed);
    generate_region(*again, Atlas(kSeed), kSeed);
    const auto extras = extras_of(*world);
    CHECK(extras == extras_of(*again));
    std::map<std::string, int> kinds;
    int blank = 0, wide = 0, loose = 0;
    for (const PlacedExtra& extra : extras) {
        const Vec3& at = extra.at;
        const BlockState state(world->state(world->get(at.x, at.y, at.z)));
        ++kinds[state.name.contains("hanging") ? "hanging signs" : state.ends_with("_wall_sign") ? "wall signs" : state.ends_with("_sign") ? "standing signs" : state.ends_with("banner") ? "banners" : "books"];
        const auto holds = [&](int x, int y, int z) {
            const BlockId id = world->get(x, y, z);
            return id != air && !world->state(id).contains("water");
        };
        if (state.ends_with("_wall_sign") || state.ends_with("_wall_banner")) {
            const Dir faces = state.get("facing") == "north" ? Dir::north : state.get("facing") == "east" ? Dir::east : state.get("facing") == "south" ? Dir::south : Dir::west;
            const std::string& behind = world->state(world->get(at.x - dx(faces), at.y, at.z - dz(faces)));
            if (!is_sturdy(behind)) {
                std::println("{} at {} {} {} hangs on {}", world->state(world->get(at.x, at.y, at.z)), at.x, at.y, at.z, behind);
                ++loose;
            }
        } else if (!state.ends_with("hanging_sign")) {
            loose += !holds(at.x, at.y - 1, at.z);
        }
        if (const auto* sign = std::get_if<SignText>(&extra.what)) {
            blank += *sign == SignText{};
            for (const SignSide* side : {&sign->front, &sign->back}) {
                for (const std::string& line : side->lines) {
                    if (text_width(line) > (state.ends_with("hanging_sign") ? kHangingSignWidth : kSignWidth)) {
                        std::println("too wide at {} {} {}: '{}'", at.x, at.y, at.z, line);
                        ++wide;
                    }
                }
            }
        } else if (const auto* there = std::get_if<Book>(&extra.what)) {
            blank += there->pages.empty();
        }
    }
    std::print("region {},{} '{}':", region_x, region_z, names::settlement(atlas, region_x, region_z));
    for (const auto& [kind, count] : kinds) {
        std::print(" {} {},", count, kind);
    }
    std::println(" {} blank, {} too wide, {} loose", blank, wide, loose);
    CHECK(!extras.empty() && blank == 0 && wide == 0 && loose == 0);
}

}  // namespace

int main() {
    extras_have_the_documented_bytes();
    extras_survive_the_trip();
    oversized_extras_are_refused();
    only_words_with_a_block_count();
    letters_are_even();
    names_differ_and_repeat();
    words_fit_their_signs();
    victoria_has_its_own_names();
    melbourne_gets_signs_where_it_says();
    a_region_is_labelled(0, 0);
    a_region_is_labelled(2, 0);
    a_region_is_labelled(1, 0);
    a_region_is_labelled(-1, 1);  // Brighton
    a_region_is_labelled(-4, 0);  // Melton
}
