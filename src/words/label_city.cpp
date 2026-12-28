#include <array>
#include <cstdlib>
#include <format>
#include <string>

#include "words/australia.hpp"
#include "words/labels.hpp"
#include "words/letters.hpp"
#include "words/signs.hpp"
#include "words/stories.hpp"

namespace {

// The street grid of every modern city, as in src/metro.
constexpr int kBlock = 64, kFirst = 64, kLast = 448, kMiddle = 256;
constexpr int kKerb = 6, kBoulevardKerb = 15;

int kerb_of(int line) { return line == kMiddle ? kBoulevardKerb : kKerb; }

class CityLabels {
public:
    CityLabels(World& world, const Atlas& atlas)
        : w_(world), atlas_(atlas), rx_(world.x0() / region_size), rz_(world.z0() / region_size),
          y_(atlas.city(rx_, rz_)->ground), name_(names::city(atlas.seed(), rx_, rz_)) {}

    void run() {
        corners();
        for (const Dir side : all_dirs) {
            gate(side);
        }
        plaza_book();
        fill_blanks(w_, atlas_.seed(), name_);
    }

private:
    std::string street(int line, bool runs_east) const {
        if (line == kMiddle) {
            if (names::australia::is_here(rx_, rz_)) {
                return runs_east ? "Commercial Rd" : "Royal Pde";
            }
            return runs_east ? "Linden Boulevard" : "Grand Boulevard";
        }
        return names::street(atlas_.seed(), rx_, rz_, (line - kFirst) / kBlock, runs_east);
    }

    // Names on two opposite corners of every crossing, on the outer edge of the pavement where nobody walks.
    void corners() {
        for (int line_x = kFirst; line_x <= kLast; line_x += kBlock) {
            for (int line_z = kFirst; line_z <= kLast; line_z += kBlock) {
                const std::string north_south = street(line_x, false), east_west = street(line_z, true);
                for (const int side : {-1, 1}) {
                    for (const auto& [in_x, in_z] : {std::pair{0, 0}, {1, 0}, {0, 1}, {1, 1}, {-1, 0}, {0, -1}}) {
                        const int x = w_.x0() + line_x + side * (kerb_of(line_x) - in_x), z = w_.z0() + line_z - side * (kerb_of(line_z) - in_z);
                        if (street_sign(w_, x, y_ + 1, z, north_south, east_west)) {
                            break;
                        }
                    }
                }
            }
        }
    }

    // A board across the boulevard where the freeway comes in: the city's name for those who arrive, and the next city for
    // those who leave.
    void gate(Dir side) {
        constexpr int kIn = 22, kPost = kBoulevardKerb + 2, kBeam = 8;
        const Dir along = right_of_reader(side);
        const int cx = w_.x0() + kMiddle + dx(side) * (kMiddle - kIn), cz = w_.z0() + kMiddle + dz(side) * (kMiddle - kIn);
        const auto each = [&](auto visit) {
            for (int i = -kPost; i <= kPost; ++i) {
                for (int h = 1; h <= kBeam + kLetterHeight + 2; ++h) {
                    if (h >= kBeam || std::abs(i) == kPost) {
                        visit(cx + dx(along) * i, y_ + h, cz + dz(along) * i, i, h);
                    }
                }
            }
        };
        bool room = true;
        each([&](int x, int y, int z, int, int h) { room = room && (w_.get(x, y, z) == air || h == 1); });
        if (!room) {
            return;
        }
        const BlockId post = w_.id("light_gray_concrete"), light = w_.id("sea_lantern");
        const Mix face(w_.id(kFaces[static_cast<std::size_t>(atlas_.city(rx_, rz_)->character)])), ink(w_.id("white_concrete"));
        each([&](int x, int y, int z, int i, int h) {
            if (std::abs(i) == kPost || h == kBeam) {
                w_.set(x, y, z, std::abs(i) != kPost && i % 8 == 0 ? light : post);
            }
        });
        const auto board = [&](Dir reader, std::string_view text) {
            letter_board(w_, cx + dx(reader), y_ + kBeam, cz + dz(reader), reader, text, {face, ink, 1});
        };
        const std::string next = next_city(side);
        board(side, name_);
        board(opposite(side), next.empty() ? "GOODBYE" : next);
        // The same to read on foot.
        for (const int post_side : {-1, 1}) {
            const int px = cx + dx(along) * post_side * kPost, pz = cz + dz(along) * post_side * kPost;
            hang_sign(w_, px + dx(side), y_ + 2, pz + dz(side), side, {"Welcome to", name_}, night_sign());
            hang_sign(w_, px - dx(side), y_ + 2, pz - dz(side), opposite(side), next.empty() ? Lines{"Goodbye!"} : Lines{"Next city:", next, distance_text(kNextCity)}, night_sign());
        }
    }

    std::string next_city(Dir side) const {
        const int rx = rx_ + 2 * dx(side), rz = rz_ + 2 * dz(side);
        return atlas_.city(rx, rz) ? names::city(atlas_.seed(), rx, rz) : std::string();
    }

    // The town's history, to read on the plaza by the central crossing.
    void plaza_book() {
        const std::uint64_t place = names::at(atlas_.seed(), w_.x0(), 1, w_.z0());
        for (int out = 4; out <= 14; ++out) {
            const int x = w_.x0() + kMiddle - kBoulevardKerb - out, z = w_.z0() + kMiddle + kBoulevardKerb + out;
            if (book(w_, x, y_ + 1, z, Dir::east, names::australia::is_here(rx_, rz_) ? story(place, name_) : town_history(place, name_))) {
                return;
            }
        }
    }

    static constexpr double kNextCity = 2.0 * region_size;
    static constexpr std::array<std::string_view, 5> kFaces{"brown_concrete", "blue_concrete", "red_concrete", "cyan_concrete", "green_concrete"};

    World& w_;
    const Atlas& atlas_;
    int rx_, rz_, y_;
    std::string name_;
};

}  // namespace

void label_city(World& world, const Atlas& atlas) { CityLabels(world, atlas).run(); }
