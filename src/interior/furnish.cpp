// What belongs in each kind of room, in the order in which people would carry it in: the big things first.
#include <algorithm>
#include <array>
#include <cmath>

#include "interior/pieces.hpp"

namespace interior {

namespace {

using enum Purpose;

const Wish kSolidWall{.where = Wish::wall, .glass = 4};
const Wish kMiddle{.where = Wish::middle};
const Wish kCorner{.where = Wish::corner, .glass = 3};

class Decorator {
public:
    explicit Decorator(Fitter& fitter) : f_(fitter), t_(fitter.taste()), rng_(fitter.rng()) {}

    void furnish(Purpose purpose) {
        switch (purpose) {
            case hall: entry(); break;
            case living: living_room(false); break;
            case living_kitchen: living_room(true); break;
            case studio: one_room_home(); break;
            case kitchen: cook(); break;
            case dining: dine(); break;
            case bedroom: sleep(true); break;
            case guest: sleep(false); break;
            case child: childs_room(); break;
            case bath: wash(); break;
            case toilet: small_toilet(); break;
            case study: work_at_home(); break;
            case dressing: dress(); break;
            case laundry: launder(); break;
            case storage: store(); break;
            case music: play_music(); break;
            case home_gym: exercise(); break;
            case corridor: passage(); break;
            case garage: tools(); break;
            case open_office: desks(); break;
            case meeting: meet(); break;
            case boss: rule(); break;
            case office_kitchen: tea_break(); break;
            case server: compute(); break;
            case reception: receive(); break;
            case lounge: rest(); break;
            case print_room: print(); break;
            case hotel_room: guest_room(false); break;
            case suite: guest_room(true); break;
            case cottage: one_room_cottage(); break;
            case hearth_kitchen: old_kitchen(); break;
            case parlour: old_parlour(); break;
            case chamber: old_chamber(); break;
            case smithy: workshop(0); break;
            case carpentry: workshop(1); break;
            case weaving: workshop(2); break;
            case pottery: workshop(3); break;
            case cobbler: workshop(4); break;
            case bakery: bake(); break;
            case apothecary: brew(); break;
            case old_shop: sell(); break;
            case tavern: serve(); break;
            case old_study: read(); break;
            case storehouse: old_stores(); break;
            case attic: under_the_roof(); break;
            case cellar: below_ground(); break;
        }
    }

private:
    bool chance(double p) { return rng_.chance(p); }
    // A wish to stand well away from the door, as beds and sofas do.
    Wish far_from_door(double weight = 0.35) const {
        return {.where = Wish::wall, .glass = 1.2, .bonus = [this, weight](const Place& p) { return weight * std::min(6.0, f_.from_door(p.i, p.j)); }};
    }
    Wish by_window(int wide) const {
        return {.where = Wish::wall, .glass = 0, .bonus = [this, wide](const Place& p) { return 1.2 * f_.glass_near(p, wide); }};
    }

    void greenery(int most) {
        for (int n = 0; n < most; ++n) {
            f_.put(f_.area() > 30 && n == 0 ? big_plant() : plant(rng_.pick(0, 9)), {.where = Wish::corner, .glass = 0});
        }
    }
    void finish(int pictures, bool drapes) {
        if (drapes) {
            f_.curtains();
        }
        f_.pictures(pictures);
    }

    void seats_and_screen() {
        const Wish wish{.where = Wish::wall, .glass = 5, .bonus = [this](const Place& p) { return -0.1 * std::abs(3 - f_.from_door(p.i, p.j)); }};
        const int seats = f_.area() > 34 ? 4 : 3;
        if (t_.old()) {
            f_.put_first({sofa(3, true), sofa(2, false)}, far_from_door());
            return;
        }
        if (!f_.put_first({screen_and_sofa(seats, 5), screen_and_sofa(seats, 4), screen_and_sofa(3, 4), screen_and_sofa(3, 3), screen_and_sofa(2, 3)}, wish)) {
            f_.put_first({corner_sofa(4, 2), corner_sofa(3, 1), sofa(3, true), sofa(2, false)}, far_from_door());
            f_.put_first({television(3), television(2)}, kSolidWall);
        }
    }

    void living_room(bool with_kitchen) {
        if (with_kitchen) {
            kitchen_units();
        }
        seats_and_screen();
        if (f_.area() > 60 && t_.rich()) {
            chance(0.5) ? f_.put(grand_piano(), kMiddle) : f_.put(upright_piano(), kSolidWall);
        }
        if (with_kitchen || f_.area() > 40) {
            table(f_.area() > 45 ? 3 : 2);
        }
        if (t_.rich() || (t_.manner == Manner::classic && chance(0.5))) {
            f_.put(fireplace(true), kSolidWall);
        }
        if (f_.area() > 26 && chance(t_.rich() ? 0.7 : 0.25)) {
            f_.put_first({aquarium(4), aquarium(3)}, kSolidWall);
        }
        f_.put_first({bookcase(3, 3), bookcase(2, 3), bookcase(2, 2)}, kSolidWall);
        if (f_.area() > 24) {
            f_.put_first({armchair_and_lamp(), low_shelf(2)}, by_window(2));
        }
        if (f_.area() > 48) {
            f_.put_first({corner_sofa(3, 1), sofa(3, false), low_shelf(3)}, by_window(3));
        }
        f_.put(floor_lamp(t_.manner == Manner::classic || t_.manner == Manner::southern), kCorner);
        greenery(f_.area() > 30 ? 3 : 1);
        finish(f_.area() > 30 ? 3 : 2, true);
    }

    void kitchen_units() {
        const int most = t_.rich() ? 8 : f_.area() > 30 ? 6 : 5;
        for (int length = most; length >= 3; --length) {
            if (f_.put(kitchen_row(length, t_.old(), t_.rich()), {.where = Wish::wall, .glass = 1})) {
                return;
            }
        }
    }

    bool table(int length) {
        for (int n = length; n >= 1; --n) {
            if (f_.put(dining_table(n, true, t_.old()), kMiddle)) {
                return true;
            }
        }
        return f_.put_first({round_table(t_.old()), small_table()}, {.where = Wish::middle}) || f_.put(small_table(), by_window(3));
    }

    void cook() {
        f_.floor("$f");
        kitchen_units();
        if (f_.area() > 26 && t_.rich()) {
            f_.put_first({kitchen_island(4), kitchen_island(3), kitchen_island(2)}, kMiddle);
        } else if (f_.area() > 12) {
            f_.put_first({dining_table(2, true, false), small_table()}, kMiddle);
        }
        if (f_.area() > 14) {
            f_.put_first({pigeonholes(2), low_shelf(1)}, kSolidWall);
        }
        greenery(1);
        finish(1, true);
    }

    void dine() {
        f_.put(rug(std::min(f_.wide(), f_.deep()) > 5 ? 5 : 4, 3, true), kMiddle);
        table(t_.rich() ? 5 : 3);
        f_.put_first({low_shelf(3), low_shelf(2)}, kSolidWall);
        greenery(2);
        finish(2, true);
    }

    void one_room_home() {
        f_.put_first({double_bed(true, false), double_bed(false, false), single_bed(true), single_bed(false)}, far_from_door(0.5));
        kitchen_units();
        f_.put_first({wardrobe(2), wardrobe(1)}, kSolidWall);
        f_.put_first({screen_and_sofa(2, 3), sofa(2, false)}, far_from_door());
        f_.put_first({round_table(false), small_table()}, by_window(3));
        f_.put_first({desk(2, true), desk(1, true)}, by_window(2));
        greenery(1);
        finish(1, true);
    }

    void sleep(bool main) {
        const Wish wish{.where = Wish::wall, .glass = 2.5, .bonus = [this](const Place& p) { return 0.35 * std::min(6.0, f_.from_door(p.i, p.j)); }};
        const bool bench = main && t_.rich() && f_.area() > 28;
        if (main) {
            f_.put_first({double_bed(true, bench), double_bed(true, false), double_bed(false, false), single_bed(true), single_bed(false)}, wish);
        } else {
            f_.put_first({single_bed(true), single_bed(false)}, wish);
            if (f_.area() > 20) {
                f_.put(single_bed(false), wish);
            }
        }
        f_.put_first({wardrobe(main ? 3 : 2), wardrobe(2), wardrobe(1)}, kSolidWall);
        if (f_.area() > 14) {
            f_.put_first({desk(2, false), chest_of_drawers(2), chest_of_drawers(1)}, by_window(2));
        }
        if (f_.area() > 24) {
            f_.put_first({armchair_and_lamp(), bookcase(2, 2)}, by_window(2));
            f_.put_first({television(2), chest_of_drawers(2)}, kSolidWall);
        }
        greenery(1);
        finish(2, true);
    }

    void childs_room() {
        const bool baby = chance(0.2);
        if (baby) {
            f_.put(cot(), far_from_door());
        }
        if (!baby || f_.area() > 16) {
            f_.put_first({chance(0.4) ? bunk_bed() : single_bed(true), single_bed(true), single_bed(false)}, {.where = Wish::wall, .glass = 2, .bonus = far_from_door().bonus});
        }
        f_.put_first({desk(2, chance(0.5)), desk(1, false)}, by_window(2));
        f_.put_first({wardrobe(2), wardrobe(1)}, kSolidWall);
        f_.put(toys(rng_.pick(0, 5)), kCorner);
        f_.put(toys(rng_.pick(0, 5)), {.where = Wish::wall, .glass = 0.5});
        f_.put_first({bookcase(2, 2), bookcase(1, 2)}, kSolidWall);
        f_.put(rug(3, 3, true), kMiddle);
        finish(2, true);
    }

    void wash() {
        f_.floor("$f");
        const Wish away{.where = Wish::corner, .glass = 6, .bonus = [this](const Place& p) { return 0.3 * f_.from_door(p.i, p.j); }};
        if (f_.area() >= 15 || t_.rich()) {
            f_.put(bathtub(), {.where = Wish::wall, .glass = 1, .bonus = away.bonus});
        }
        f_.put(shower(t_.rich()), away);
        f_.put(interior::toilet(), {.where = Wish::wall, .glass = 1});
        f_.put_first({basin(f_.area() > 11 ? 3 : 2, t_.rich()), basin(1, false)}, kSolidWall);
        if (f_.area() >= 9 && chance(0.5)) {
            f_.put(washing_machine(), kSolidWall);
        }
        f_.put(towels(), kSolidWall);
        if (f_.area() > 10) {
            f_.put(plant(2), {.where = Wish::corner, .glass = 0});
        }
    }

    void small_toilet() {
        f_.floor("$f");
        f_.put(interior::toilet(), {.where = Wish::wall, .glass = 1, .bonus = [this](const Place& p) { return f_.from_door(p.i, p.j); }});
        f_.put(basin(1, false), kSolidWall);
    }

    void work_at_home() {
        f_.put_first({desk(3, true), desk(2, true), desk(1, true)}, by_window(3));
        f_.put_first({bookcase(4, 3), bookcase(3, 3), bookcase(2, 3), bookcase(1, 3)}, kSolidWall);
        if (f_.area() > 11) {
            f_.put_first({sofa(2, false), armchair_and_lamp()}, far_from_door());
        }
        f_.put_first({bookcase(2, 2), low_shelf(1)}, kSolidWall);
        greenery(1);
        finish(2, true);
    }

    void dress() {
        for (int n = 0; n < 4; ++n) {
            f_.put_first({wardrobe(3), wardrobe(2), chest_of_drawers(1)}, kSolidWall);
        }
        f_.put(rug(2, 2, false), kMiddle);
    }

    void launder() {
        f_.floor("$f");
        f_.put(washing_machine(), kSolidWall);
        f_.put(washing_machine(), kSolidWall);
        f_.put_first({basin(2, false), basin(1, false)}, kSolidWall);
        f_.put_first({pigeonholes(2), pigeonholes(1)}, kSolidWall);
    }

    void store() {
        for (int n = 0; n < 5; ++n) {
            f_.put_first({barrels(3, 2), pigeonholes(2), barrels(1, 2)}, kSolidWall);
        }
    }

    void play_music() {
        f_.put_first({grand_piano(), upright_piano()}, kMiddle);
        f_.put(upright_piano(), kSolidWall);
        f_.put_first({sofa(3, true), sofa(2, false)}, far_from_door());
        f_.put_first({bookcase(3, 3), bookcase(2, 3)}, kSolidWall);
        greenery(2);
        finish(3, true);
    }

    void exercise() {
        f_.put(treadmill(), by_window(1));
        f_.put(treadmill(), by_window(1));
        f_.put(weights(), kSolidWall);
        if (f_.area() > 14) {
            f_.put(punchbag(f_.tall()), {.where = Wish::middle});
        }
        f_.put(mat(), kMiddle);
        f_.put(water_cooler(), kSolidWall);
    }

    void entry() {
        f_.put_first({coats(2), coats(1)}, kSolidWall);
        if (f_.area() > 9) {
            f_.put_first({low_shelf(2), low_shelf(1)}, kSolidWall);
            f_.put(plant(rng_.pick(0, 9)), {.where = Wish::corner, .glass = 0});
        }
        if (f_.area() > 14) {
            f_.put_first({wardrobe(3), wardrobe(2)}, kSolidWall);
        }
        f_.put(rug(2, 2, false), kMiddle);
        finish(f_.area() > 8 ? 2 : 1, false);
    }

    void passage() {
        // Only at its ends, so the way stays wide.
        greenery(f_.area() > 60 ? 4 : 2);
        if (f_.has_windows()) {
            f_.put_first({sofa(2, false)}, by_window(2));
        }
        finish(f_.area() / 14, false);
    }

    void tools() {
        // A car needs the whole middle, so everything hangs on or stands along the far wall.
        const Wish back{.where = Wish::wall, .glass = 1, .bonus = [this](const Place& p) { return p.in == opposite(f_.first_door_side()) ? 2.0 : 0.6 * f_.from_door(p.i, p.j); }};
        f_.put_first({tool_wall(3), tool_wall(2), tool_wall(1)}, back);
    }

    // ---- Work ----

    void desks() {
        f_.rug_everywhere_later = true;
        // Rows of desks as deep as the room allows, all turned the same way.
        const bool along = f_.wide() >= f_.deep();
        const Dir in = along ? Dir::north : Dir::west;
        const int rows = along ? f_.deep() : f_.wide(), length = along ? f_.wide() : f_.deep();
        constexpr int kRow = 6;
        const int pairs = length > 18 ? 4 : length > 10 ? 3 : 2;
        const int first = 1 + std::max(0, (rows - 2) % kRow - 4) / 2;
        for (int b = first; b + 3 < rows; b += kRow) {
            for (int a = 1; a + pairs <= length; a += pairs + 2) {
                // With the wall to the north a runs east; with it to the west, north.
                const Place place = along ? Place{a, b, in, false} : Place{b, length - 1 - a, in, false};
                if (!f_.put_at(desk_block(pairs), place)) {
                    f_.put_at(desk_block(2), place);
                }
            }
        }
        f_.put(copier(), kSolidWall);
        f_.put(water_cooler(), kSolidWall);
        f_.put_first({pigeonholes(4), pigeonholes(2)}, kSolidWall);
        if (f_.area() > 90) {
            f_.put_first({corner_sofa(4, 2), sofa(3, true)}, {.where = Wish::corner, .glass = 0.5});
            f_.put(round_table(false), kMiddle);
        }
        greenery(2 + f_.area() / 60);
        f_.pictures(2);
    }

    void meet() {
        f_.rug_everywhere_later = true;
        f_.put_first({wall_screen(3), wall_screen(2)}, kSolidWall);
        for (int length = std::min(8, std::max(f_.wide(), f_.deep()) - 2); length >= 1; --length) {
            if ((std::min(f_.wide(), f_.deep()) > 5 && f_.put(meeting_table(length, true), kMiddle)) || f_.put(meeting_table(length, false), kMiddle)) {
                break;
            }
        }
        greenery(2);
        f_.put(water_cooler(), kSolidWall);
    }

    void rule() {
        f_.rug_everywhere_later = true;
        f_.put_first({boss_desk(), desk(3, true), desk(2, true)}, {.where = Wish::middle, .bonus = [this](const Place& p) { return 0.5 * f_.from_door(p.i, p.j); }});
        f_.put_first({bookcase(4, 3), bookcase(3, 3), bookcase(2, 3)}, kSolidWall);
        f_.put_first({corner_sofa(3, 1), sofa(3, true), sofa(2, false)}, far_from_door(0.1));
        f_.put(low_shelf(2), kSolidWall);
        greenery(2);
        finish(2, false);
    }

    void tea_break() {
        f_.floor("$f");
        kitchen_units();
        f_.put(fridge(), kSolidWall);
        for (int n = 0; n < std::max(1, f_.area() / 16); ++n) {
            f_.put_first({round_table(false), small_table()}, {.where = Wish::middle});
        }
        f_.put_first({sofa(3, true), sofa(2, false)}, by_window(2));
        greenery(2);
        finish(1, false);
    }

    void compute() {
        f_.floor("smooth_stone");
        for (int n = 0; n < 6; ++n) {
            f_.put_first({server_rack(5), server_rack(3), server_rack(2)}, {.where = Wish::wall, .glass = 6});
        }
        const Piece row = server_rack(3);
        f_.put(row, kMiddle);
    }

    void receive() {
        f_.put_first({reception_desk(5), reception_desk(4), reception_desk(3)}, {.where = Wish::wall, .glass = 2, .bonus = [this](const Place& p) { return p.in == opposite(f_.first_door_side()) ? 2.0 : 0.0; }});
        f_.put_first({sofa(4, true), sofa(3, true), sofa(2, false)}, by_window(3));
        f_.put_first({sofa(3, true), sofa(2, false)}, by_window(3));
        f_.put(water_cooler(), kSolidWall);
        greenery(4);
        finish(3, false);
    }

    void rest() {
        for (int n = 0; n < 1 + std::min(f_.area() / 40, 7); ++n) {
            f_.put_first({corner_sofa(4, 2), sofa(3, true), sofa(2, false)}, by_window(3));
        }
        f_.put(round_table(false), kMiddle);
        f_.put_first({bookcase(3, 2), low_shelf(2)}, kSolidWall);
        greenery(3);
        finish(2, false);
    }

    void print() {
        f_.put(copier(), kSolidWall);
        f_.put(copier(), kSolidWall);
        f_.put_first({pigeonholes(4), pigeonholes(3), pigeonholes(2)}, kSolidWall);
        f_.put_first({pigeonholes(3), pigeonholes(2), pigeonholes(1)}, kSolidWall);
    }

    // ---- Guests ----

    void guest_room(bool big) {
        const Wish wish{.where = Wish::wall, .glass = 3, .bonus = far_from_door(0.2).bonus};
        f_.put_first({double_bed(true, big), double_bed(true, false), double_bed(false, false), single_bed(false)}, wish);
        f_.put_first({television(2), desk(2, true)}, {.where = Wish::wall, .glass = 3});
        f_.put_first({wardrobe(2), wardrobe(1)}, kSolidWall);
        if (big) {
            f_.put_first({sofa(3, true), sofa(2, false)}, by_window(3));
        }
        f_.put_first({armchair_and_lamp(), desk(1, false)}, by_window(2));
        greenery(1);
        finish(1, true);
    }

    // ---- Villages and old towns ----

    void old_kitchen() {
        f_.put_first({kitchen_row(4, true, false), kitchen_row(3, true, false)}, {.where = Wish::wall, .glass = 1});
        table(f_.area() > 34 ? 3 : 2);
        f_.put_first({barrels(3, 2), barrels(2, 2), barrels(1, 1)}, kSolidWall);
        f_.put_first({firewood(2), firewood(1)}, kSolidWall);
        if (f_.area() > 22) {
            f_.put_first({shelf_of(3, 4), shelf_of(2, 4)}, kSolidWall);
        }
        greenery(1);
        finish(0, t_.wealth != Wealth::poor);
    }

    void one_room_cottage() {
        f_.put_first({single_bed(false)}, {.where = Wish::wall, .glass = 2, .bonus = far_from_door(0.3).bonus});
        f_.put_first({kitchen_row(3, true, false), kitchen_row(2, true, false)}, {.where = Wish::wall, .glass = 1});
        f_.put_first({round_table(true), small_table()}, kMiddle);
        if (f_.area() > 14) {
            f_.put(single_bed(false), {.where = Wish::wall, .glass = 2, .bonus = far_from_door(0.3).bonus});
        }
        f_.put_first({barrels(2, 2), barrels(1, 1)}, kSolidWall);
        f_.put_first({firewood(2), firewood(1)}, kSolidWall);
    }

    void old_parlour() {
        f_.put_first({sofa(3, true), sofa(2, true), sofa(2, false)}, far_from_door());
        if (t_.rich() && f_.area() > 30) {
            f_.put(upright_piano(), kSolidWall);
        }
        table(t_.rich() ? 3 : 2);
        f_.put_first({bookcase(3, 2), bookcase(2, 2)}, kSolidWall);
        f_.put(armchair_and_lamp(), by_window(2));
        f_.put_first({low_shelf(2), chest_of_drawers(1)}, kSolidWall);
        f_.put(rug(3, 3, true), kMiddle);
        greenery(2);
        finish(2, true);
    }

    void old_chamber() {
        const Wish wish{.where = Wish::wall, .glass = 2, .bonus = far_from_door(0.2).bonus};
        if (t_.poor()) {
            const int beds = std::clamp(f_.area() / 9, 1, 3);
            for (int n = 0; n < beds; ++n) {
                f_.put(single_bed(false), wish);
            }
        } else {
            f_.put_first({double_bed(true, t_.rich()), double_bed(false, false), single_bed(true), single_bed(false)}, wish);
        }
        f_.put_first({wardrobe(2), wardrobe(1)}, kSolidWall);
        f_.put_first({chest_of_drawers(2), chest_of_drawers(1)}, kSolidWall);
        if (f_.area() > 18) {
            f_.put_first({cot(), single_bed(false)}, wish);
            f_.put_first({small_table(), desk(1, false)}, by_window(3));
        }
        if (f_.area() > 26 && t_.wealth != Wealth::poor) {
            f_.put_first({bookcase(2, 2), armchair_and_lamp()}, kSolidWall);
        }
        finish(1, t_.wealth != Wealth::poor);
    }

    void workshop(int trade) {
        if (trade == 0) {
            f_.put(forge(), {.where = Wish::wall, .glass = 4});
            f_.put(anvil_stand(), kMiddle);
        } else if (trade == 2) {
            f_.put(loom_and_wool(), by_window(2));
            f_.put(loom_and_wool(), by_window(2));
        } else if (trade == 3) {
            f_.put(oven(), {.where = Wish::wall, .glass = 4});
        }
        f_.put_first({work_bench(4, trade), work_bench(3, trade), work_bench(2, trade)}, by_window(3));
        f_.put_first({work_bench(3, trade), work_bench(2, trade), work_bench(1, trade)}, kSolidWall);
        static constexpr std::array<int, 5> kGoods{4, 1, 3, 0, 3};
        f_.put_first({crates(3, kGoods[static_cast<std::size_t>(trade)]), crates(2, kGoods[static_cast<std::size_t>(trade)])}, kSolidWall);
        f_.put_first({barrels(2, 2), barrels(1, 1)}, kSolidWall);
        if (f_.area() > 26) {
            f_.put_first({dining_table(2, false, true), dining_table(1, false, true)}, kMiddle);
        }
    }

    void bake() {
        f_.put(oven(), {.where = Wish::wall, .glass = 4, .bonus = far_from_door(0.3).bonus});
        shop_counter(0);
        f_.put_first({crates(3, 0), crates(2, 0)}, kSolidWall);
        f_.put_first({shelf_of(3, 0), shelf_of(2, 0)}, kSolidWall);
        f_.put_first({barrels(2, 2), barrels(1, 1)}, kSolidWall);
    }

    void brew() {
        f_.put(brewing_table(), kSolidWall);
        shop_counter(3);
        f_.put_first({shelf_of(4, 3), shelf_of(3, 3), shelf_of(2, 3)}, kSolidWall);
        f_.put_first({bookcase(2, 3), bookcase(1, 3)}, kSolidWall);
        greenery(3);
    }

    void shop_counter(int trade) {
        const Wish wish{.where = Wish::wall, .glass = 0.5, .bonus = [this](const Place& p) { return (p.in == opposite(f_.first_door_side()) ? 1.5 : 0.0) + 0.3 * f_.from_door(p.i, p.j); }};
        for (int wide = std::clamp(std::min(f_.wide(), f_.deep()) - 2, 2, 6); wide >= 2; --wide) {
            if (f_.put(counter_with_goods(wide, trade), wish)) {
                return;
            }
        }
    }

    void sell() {
        static constexpr std::array<int, 4> kTrades{1, 2, 4, 5};
        const int trade = kTrades[static_cast<std::size_t>(rng_.pick(0, 3))];
        shop_counter(trade);
        for (int n = 0; n < 3; ++n) {
            f_.put_first({shelf_of(4, trade), shelf_of(3, trade), shelf_of(2, trade)}, {.where = Wish::wall, .glass = 1});
        }
        f_.put_first({barrels(2, 2), barrels(1, 1)}, kSolidWall);
        f_.put(rug(3, 2, true), kMiddle);
    }

    void serve() {
        // The bar at the back, casks behind it, tables wherever there is room.
        shop_counter(0);
        f_.put_first({barrels(4, 2), barrels(3, 2), barrels(2, 2)}, kSolidWall);
        const int tables = std::clamp(f_.area() / 16, 1, 6);
        for (int n = 0; n < tables; ++n) {
            f_.put_first({tavern_table(), round_table(true), small_table()}, {.where = Wish::middle, .bonus = [this, n](const Place& p) { return 0.45 * unit_at(static_cast<std::uint64_t>(n), p.i, 0, p.j) * f_.wide(); }});
        }
        f_.put_first({barrels(2, 2), barrels(1, 1)}, kSolidWall);
    }

    void read() {
        f_.put_first({desk(2, false), desk(1, false)}, by_window(2));
        for (int n = 0; n < 3; ++n) {
            f_.put_first({bookcase(4, 3), bookcase(3, 3), bookcase(2, 3), bookcase(1, 3)}, kSolidWall);
        }
        f_.put(armchair_and_lamp(), by_window(2));
        f_.put(rug(3, 3, true), kMiddle);
        finish(1, true);
    }

    void old_stores() {
        for (int n = 0; n < 3 + f_.area() / 12; ++n) {
            f_.put_first({crates(rng_.pick(2, 4), rng_.pick(0, 5)), barrels(3, 2), crates(2, n), barrels(1, 2)}, {.where = Wish::wall, .glass = 1});
        }
        if (f_.area() > 40) {
            f_.put(crates(4, 3), kMiddle);
            f_.put(crates(3, 0), kMiddle);
        }
    }

    void under_the_roof() {
        for (int n = 0; n < 2 + f_.area() / 14; ++n) {
            f_.put_first({crates(rng_.pick(1, 3), rng_.pick(0, 5)), chest_of_drawers(1), barrels(1, 1)}, {.where = Wish::wall, .glass = 1});
        }
        if (f_.area() > 24) {
            f_.put(single_bed(false), {.where = Wish::wall, .glass = 1});
        }
    }

    void below_ground() {
        for (int n = 0; n < 3; ++n) {
            f_.put_first({barrels(3, 2), barrels(2, 2), barrels(1, 2)}, kSolidWall);
        }
        f_.put_first({shelf_of(3, 4), shelf_of(2, 4)}, kSolidWall);
        f_.put_first({crates(2, 2), crates(1, 2)}, kSolidWall);
    }

    Fitter& f_;
    const Taste& t_;
    Rng& rng_;
};

}  // namespace

Furnished furnish_room(Blocks& blocks, Wording& wording, const Room& room, const Taste& taste, std::uint64_t seed) {
    Fitter fitter(blocks, wording, room, taste, seed);
    if (fitter.area() == 0) {
        return {{room.x0, room.floor + 1, room.z0}, 0, false};
    }
    fitter.lights();
    Decorator(fitter).furnish(room.purpose);
    if (fitter.rug_everywhere_later) {
        fitter.rug_everywhere("gray_carpet");
    }
    fitter.hide_lamps_in_floor("$d_carpet");
    return fitter.result();
}

}  // namespace interior
