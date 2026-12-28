#include "real/landmarks/statues.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <optional>
#include <tuple>
#include <utility>

#include "core/connect.hpp"
#include "real/houses.hpp"
#include "real/landmarks/figures.hpp"
#include "real/site.hpp"
#include "real/streets.hpp"

namespace real::statues {

namespace {

using Draw = std::function<void(const Place&)>;
// One work or several of a kind. `name` is part of the name in the data.
struct Work {
    std::string_view name;
    int reach;
    Origin origin;
    std::string_view figure;
    Draw draw;
};

constexpr std::string_view kGranite = "polished_andesite", kGrey = "polished_tuff", kPale = "polished_diorite", kSandstone = "cut_sandstone";

bool has(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}

using Figure = void (*)(const Place&, const Stuff&, Pose);
Draw on_plinth(std::vector<int> halves, std::string_view stone, Stuff s, Figure figure, Pose pose) {
    return [=](const Place& p) {
        int h = 0;
        for (const int half : halves) {
            h = p.courses(h, {half}, stone);
        }
        figure(p.at(0, h, 0), s, pose);
    };
}
Draw beast(Animal kind, Stuff s) {
    return [=](const Place& p) {
        for (int f = -2; f <= 2; ++f) {
            p.put(0, 0, f, "polished_blackstone");
        }
        animal(p.at(0, 1, 0), s, kind);
    };
}
// Those who ran, bowled and kicked at the sports grounds: people of our own on a low dark plinth.
Draw player(Pose pose, bool ball) {
    return [=](const Place& p) {
        const int h = p.courses(0, {1, 0}, "polished_blackstone");
        person(p.at(0, h, 0), bronze("exposed"), pose);
        if (ball) {
            p.put(1, 1, 1, "brown_terracotta");
        }
    };
}
void stele(const Place& p) {
    p.put(0, 0, 0, "polished_andesite");
    p.put(0, 1, 0, "polished_andesite");
}

const std::vector<Work>& works() {
    static const Stuff kOld = bronze("dark"), kBrown = bronze("exposed"), kGreen = bronze("oxidized");
    constexpr auto kOldWork = Origin::old_work, kOwn = Origin::own, kMarker = Origin::marker;
    static const std::vector<Work> kWorks{
        // ---- The nineteenth and early twentieth century, after the originals ----
        {"Burke and Wills Monument", 2, kOldWork, "Burke standing, his arm on the shoulder of Wills, who sits with a journal; bronze on rough granite with four reliefs", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1, 1}, kGranite);
             for (const int side : {-1, 1}) {
                 p.put(side, 2, 0, "waxed_exposed_cut_copper");
                 p.put(0, 2, side, "waxed_exposed_cut_copper");
             }
             hero(p.at(-1, h, 0), kOld);
             p.put(0, h + 2, 0, kOld.bar(p.right()));  // the arm
             seated(p.at(1, h, 0), kOld);
             p.put(1, h + 1, 1, kOld.shelf(false));    // the open book
         }},
        {"Matthew Flinders", 3, kOldWork, "Flinders in the bow of a boat that two seamen bring ashore; bronze on granite", [](const Place& p) {
             const int h = p.courses(0, {2, 2}, kGranite);
             const Dir r = p.right();
             for (int f = -2; f <= 2; ++f) {
                 p.put(0, h, f, kBrown.cut);
                 if (f < 2) {
                     p.put(1, h, f, kBrown.stairs(opposite(r), true));
                     p.put(-1, h, f, kBrown.stairs(r, true));
                 }
             }
             p.put(0, h, 3, kBrown.stairs(opposite(p.out), true));
             p.put(0, h + 1, 2, kBrown.cut);
             p.put(0, h + 1, 3, kBrown.slab());
             hero(p.at(0, h + 1, 0), kBrown, Pose::folded);
             person(p.at(2, h, -1), kBrown);
             person(p.at(-2, h, -1), kBrown);
         }},
        {"Redmond Barry", 1, kOldWork, "standing in his robe, a hand held out; bronze on granite", on_plinth({1, 1, 0}, kGranite, kOld, hero, Pose::reaching)},
        {"Queen Victoria Memorial", 4, kOldWork, "the Queen in marble with orb and sceptre, below her four women and lions, on stepped granite", [](const Place& p) {
             int h = p.courses(0, {4, 3}, kGrey);
             for (int q = 0; q < 4; ++q) {
                 const Place side = p.turned(q);
                 side.put(0, h, 2, kGrey);
                 robed(side.at(0, h, 3), marble());
             }
             for (const int side : {-1, 1}) {
                 for (const int end : {-1, 1}) {
                     p.put(side * 2, h, end * 3, "smooth_quartz");
                     p.put(side * 2, h + 1, end * 3, marble().slab());
                     p.put(side * 2, h, end * 2, marble().stairs(end == 1 ? p.out : opposite(p.out)));
                 }
             }
             h = p.courses(h, {1, 1, 1, 1}, kGrey);
             p.courses(h, {1}, "smooth_quartz");
             robed(p.at(0, h + 1, 0), marble(), Pose::raising);
             p.put(-1, h + 3, 1, "gold_block");
         }},
        {"Joan of Arc", 3, kOldWork, "the Maid in armour on her horse, the banner held high; bronze on stone", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1}, kPale);
             rider(p.at(0, h, 0), kBrown, Pose::raising);
             p.put(1, h + 4, 0, kBrown.stick());
             p.put(1, h + 5, 0, kBrown.stick());
             p.put(1, h + 5, -1, kBrown.flat(p.right()));
             p.put(1, h + 4, -1, kBrown.flat(p.right()));
         }},
        {"St George and the Dragon", 3, kOldWork, "the saint on a rearing horse strikes down at the dragon; bronze on granite", [](const Place& p) {
             const int h = p.courses(0, {2, 2, 1}, kGranite);
             const Dir r = p.right();
             rearing(p.at(0, h, -1), kOld);
             p.put(1, h, -1, kGreen.stairs(p.out));  // the dragon winds under the hooves
             p.put(1, h, 0, kGreen.cut);
             p.put(0, h, 1, kGreen.cut);
             p.put(1, h, 1, kGreen.stairs(opposite(r)));
             p.put(0, h, 2, kGreen.full);
             p.put(0, h + 1, 2, kGreen.slab());
             p.put(-1, h, 1, kGreen.flat(opposite(r)));
             for (int k = 1; k <= 5; ++k) {
                 p.put(1, h + k, 0, kOld.stick());
             }
         }},
        {"King Edward VII", 3, kOldWork, "the King on his charger with a field marshal's baton; bronze on a high granite pedestal with two spouting lions", [](const Place& p) {
             int h = p.courses(0, {3}, "stone_bricks");
             h = p.courses(h, {2, 1, 1, 1}, kGranite);
             for (const int side : {-1, 1}) {
                 p.put(side * 2, 2, 0, "waxed_exposed_cut_copper");
             }
             rider(p.at(0, h, 0), kOld, Pose::reaching);
         }},
        {"Marquis of Linlithgow", 3, kOldWork, "the first Governor-General on horseback, plumed hat; bronze on granite", [](const Place& p) {
             const int h = p.courses(0, {3, 2, 1, 1}, kGrey);
             rider(p.at(0, h, 0), kGreen, Pose::still);
             p.put(0, h + 3, 0, kGreen.slab());
         }},
        {"Sir William John Clarke", 2, kOldWork, "his bust on a marble pedestal; below it a woman with a wreath and a young man with a scroll in bronze", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1}, "smooth_quartz");
             p.courses(h, {0, 0}, "smooth_quartz");
             bust(p.at(0, h + 2, 0), kOld);
             person(p.at(1, 1, 2), kOld, Pose::raising);
             seated(p.at(-1, 1, 1), kOld);
         }},
        {"Higinbotham", 1, kOldWork, "standing in judge's robes; bronze on granite", on_plinth({1, 1, 0}, kGranite, kOld, hero, Pose::still)},
        {"Robert Burns", 1, kOldWork, "standing in tails and breeches, arms folded; bronze on a square granite pedestal", on_plinth({1, 1, 0}, kGrey, kGreen, hero, Pose::folded)},
        {"Ormond", 1, kOldWork, "standing with a scroll; bronze on granite", on_plinth({1, 1, 0}, kGranite, kOld, hero, Pose::reaching)},
        {"John Wesley", 1, kOldWork, "the preacher with one hand raised; bronze on stone", on_plinth({1, 1, 0}, kPale, kGreen, hero, Pose::raising)},
        {"FitzGibbon", 1, kOldWork, "in a barrister's gown and wig; bronze on Harcourt granite", on_plinth({1, 1, 0}, kGrey, kOld, hero, Pose::still)},
        {"Fawkner", 1, kOwn, "a man in a coat; bronze on slate", on_plinth({1, 1}, "deepslate_tiles", kBrown, person, Pose::still)},
        {"John Batman Memorial [2]", 1, kOwn, "a man in a coat who points at the ground; bronze", on_plinth({1, 0}, "deepslate_tiles", kBrown, person, Pose::reaching)},
        {"John Batman Memorial", 1, kOldWork, "a bluestone obelisk on two plinths", [](const Place& p) {
             int h = p.courses(0, {1, 1, 0, 0, 0}, kGrey);
             p.put(0, h, 0, "andesite_wall");
         }},
        {"Adam Lindsay Gordon", 2, kOldWork, "the poet seated with a book and a pencil, his saddle under the chair; bronze on sandstone", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1}, kSandstone);
             seated(p.at(0, h, 0), kOld);
             p.put(0, h + 1, 1, kOld.shelf(false));
             p.put(0, h, -1, kOld.stairs(p.out));
         }},
        {"General Charles Gordon", 2, kOldWork, "standing over a broken cannon with cane and Bible; bronze on limestone with four reliefs", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1, 0}, "smooth_sandstone");
             for (int q = 0; q < 4; ++q) {
                 p.turned(q).put(0, 2, 1, "waxed_weathered_cut_copper");
             }
             p.put(0, h - 1, 1, "smooth_sandstone");
             hero(p.at(0, h, 0), kOld, Pose::folded);
             p.put(0, h, 1, kOld.bar(p.right()));
             p.put(1, h - 1, 0, "smooth_sandstone");
             p.put(1, h, 0, kOld.stick());
         }},
        {"Edith Cavell", 1, kOldWork, "marble bust on a granite pedestal with bronze reliefs", [](const Place& p) {
             const int h = p.courses(0, {1, 0, 0}, kGranite);
             bust(p.at(0, h, 0), marble());
         }},
        {"Eight Hour Day", 2, kOldWork, "a granite column with a gilded 888 and a bronze globe", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1}, kGranite);
             for (int k = h; k < h + 6; ++k) {
                 p.put(0, k, 0, kGranite);
             }
             p.put(0, h + 6, 0, "gold_block");
             p.put(0, h + 7, 0, "waxed_weathered_copper");
         }},
        {"Pioneer Monument", 2, kOldWork, "a sandstone obelisk over the first graves", [](const Place& p) { obelisk(p, kSandstone, 6); }},
        {"South African War Memorial (", 2, kOldWork, "a sandstone spire like that of a church on granite, with bronze plaques", [](const Place& p) {
             const int h = p.courses(0, {2, 2, 1, 1, 1}, kSandstone);
             for (int q = 0; q < 4; ++q) {
                 p.turned(q).put(0, 3, 1, "waxed_exposed_cut_copper");
             }
             for (int k = h; k < h + 5; ++k) {
                 p.put(0, k, 0, kSandstone);
             }
             p.put(0, h + 5, 0, "sandstone_wall");
         }},
        {"South African War Memorial", 2, kOldWork, "an obelisk", [](const Place& p) { obelisk(p, kGrey, 7); }},
        {"Exhibition Fountain", 7, kOldWork, "the city's largest: three basins, sea-people below, dancing boys above", [](const Place& p) {
             basin(p, 7, "smooth_sandstone");
             for (int q = 0; q < 4; ++q) {
                 p.turned(q).put(0, 0, 4, "smooth_sandstone");
                 hero(p.turned(q).at(0, 1, 4), sandstone(), Pose::raising);
             }
             p.courses(0, {2, 1}, "smooth_sandstone");
             bowls(p, 3, "smooth_sandstone", 2);
             for (int q = 0; q < 4; ++q) {
                 child(p.turned(q).at(0, 4, 2), sandstone(), Pose::raising);
             }
         }},
        {"French Fountain", 3, kOldWork, "three youths hold dolphins under a scallop shell; bronze", [](const Place& p) {
             basin(p, 3, "smooth_sandstone");
             p.courses(0, {1}, kGranite);
             for (const int q : {0, 1, 3}) {
                 child(p.turned(q).at(0, 1, 1), kGreen);
             }
             p.put(0, 1, 0, kGreen.full);
             p.put(0, 2, 0, kGreen.full);
             bowls(p, 1, "waxed_oxidized_cut_copper", 3);
         }},
        {"Stanford Fountain", 3, kOldWork, "bluestone carved by a prisoner: a boy on the upper bowl, birds and fish below", [](const Place& p) {
             basin(p, 3, std::string(kGrey));
             bowls(p, 1, std::string(kGrey), 0);
             p.put(0, 2, 0, kGrey);
             child(p.at(0, 3, 0), bluestone(), Pose::raising);
             for (int q = 0; q < 4; ++q) {
                 p.turned(q).put(0, 2, 1, "andesite_slab[type=bottom,waterlogged=false]");
             }
         }},
        {"River God", 3, kOldWork, "a bearded giant holds a shell above his head, on rocks", [](const Place& p) {
             basin(p, 3, std::string(kGrey));
             rockery(p, 2, 2);
             p.courses(0, {0, 0}, kGrey);
             hero(p.at(0, 2, 0), sandstone(), Pose::raising);
             bowls(p, 1, "smooth_sandstone", 5);
         }},
        {"Grey Street Fountain", 3, kOldWork, "three bowls, each smaller than the one below; fired clay", [](const Place& p) {
             basin(p, 3, "smooth_sandstone");
             bowls(p, 2, "smooth_sandstone", 0);
         }},
        {"Macpherson Robertson Fountain", 6, kOldWork, "two pools, one in the other, and a column with a bronze boy who catches a dolphin", [](const Place& p) {
             basin(p, 6, std::string(kGranite));
             basin(p.at(0, 1, 0), 3, std::string(kGranite));
             p.courses(0, {3}, kGranite);
             basin(p.at(0, 1, 0), 3, std::string(kGranite));
             for (int h = 1; h <= 4; ++h) {
                 p.put(0, h, 0, kGranite);
             }
             child(p.at(0, 5, 0), kGreen, Pose::raising);
         }},
        {"Boy and Urn", 2, kOldWork, "a small bronze boy with an urn on his shoulder, on rocks", [](const Place& p) {
             basin(p, 2, "cobbled_deepslate");
             p.courses(0, {0, 0}, "basalt[axis=y]");
             child(p.at(0, 2, 0), kGreen, Pose::raising);
         }},
        {"Boy on a Turtle", 1, kOldWork, "a boy rides a turtle; bronze", [](const Place& p) {
             p.courses(0, {1}, kGrey);
             p.put(0, 1, 0, kGreen.cut);
             p.put(0, 1, 1, kGreen.slab());
             p.put(0, 1, -1, kGreen.slab());
             child(p.at(0, 2, 0), kGreen);
         }},
        {"Man with the Donkey", 2, kOldWork, "Simpson leads his donkey with a wounded man on its back; bronze on granite", [](const Place& p) {
             const int h = p.courses(0, {2, 1}, kGranite);
             p.put(0, h - 1, 2, kGranite);
             p.put(0, h - 1, -2, kGranite);
             animal(p.at(0, h, 0), kBrown, {3, true, false, false, true});
             upper_body(p.at(0, h + 2, 0), kBrown);
             person(p.at(1, h, 1), kBrown);
         }},
        {"The Court Favourite", 1, kOldWork, "a youth plays with a lion cub; bronze", [](const Place& p) {
             p.courses(0, {1, 1}, kGrey);
             person(p.at(0, 2, 0), kOld, Pose::raising);
             p.put(0, 2, 1, kOld.stairs(opposite(p.out)));
         }},
        {"Statue of Meditation", 1, kOldWork, "a seated woman in a heavy robe; marble", [](const Place& p) {
             p.courses(0, {1}, "polished_diorite");
             seated(p.at(0, 1, 0), marble());
         }},
        {"Gillott", 1, kOldWork, "marble bust with the mayor's chain", [](const Place& p) {
             bust(p.at(0, p.courses(0, {1, 0}, kGranite), 0), marble());
         }},
        {"Dr Louis Smith", 1, kOldWork, "bronze bust on granite", [](const Place& p) { bust(p.at(0, p.courses(0, {1, 0}, kGranite), 0), kOld); }},
        {"William Cook Memorial", 1, kOldWork, "a small shrine with a drinking fountain and a bust on top", [](const Place& p) {
             p.courses(0, {1}, kGrey);
             for (const int a : {-1, 1}) {
                 for (const int b : {-1, 1}) {
                     for (int h = 1; h <= 2; ++h) {
                         p.put(a, h, b, "granite_wall");
                     }
                 }
             }
             p.put(0, 1, 0, "polished_granite");
             p.courses(3, {1}, kGrey);
             bust(p.at(0, 4, 0), marble());
         }},
        {"Temperance Fountain", 1, kOldWork, "a stone canopy on four pillars, a woman with an anchor on top", [](const Place& p) {
             p.courses(0, {1}, kSandstone);
             for (const int a : {-1, 1}) {
                 for (const int b : {-1, 1}) {
                     for (int h = 1; h <= 2; ++h) {
                         p.put(a, h, b, "sandstone_wall");
                     }
                 }
             }
             p.put(0, 1, 0, "smooth_sandstone");
             p.courses(3, {1}, kSandstone);
             person(p.at(0, 4, 0), sandstone());
         }},
        {"Farnex Hercules", 1, kOldWork, "copy of an ancient bust: strong shoulders, head turned; marble on two granite blocks", [](const Place& p) {
             p.courses(0, {0, 0}, kGranite);
             bust(p.at(0, 2, 0), marble());
             p.put(1, 2, 0, marble().stairs(opposite(p.right()), true));
             p.put(-1, 2, 0, marble().stairs(p.right(), true));
         }},
        {"Apollo Belvedere", 1, kOldWork, "copy of an ancient bust; marble on granite", [](const Place& p) {
             p.courses(0, {0, 0}, kGranite);
             bust(p.at(0, 2, 0), marble());
             p.put(-1, 2, 0, marble().stairs(p.right(), true));
         }},
        {"The Water Nymph", 1, kOldWork, "a kneeling young woman, arms at her hair, on a sandstone pedestal; bronze", [](const Place& p) {
             p.courses(0, {1, 0}, kSandstone);
             p.put(0, 2, 0, kGreen.cut);
             p.put(0, 2, 1, kGreen.stairs(opposite(p.out)));
             p.put(0, 1, 1, kSandstone);
             p.put(0, 3, 0, kGreen.full);
             p.put(1, 3, 0, kGreen.stairs(opposite(p.right()), true));
             p.put(-1, 3, 0, kGreen.stairs(p.right(), true));
             p.put(0, 4, 0, kGreen.head);
         }},
        {"Janet Lady Clarke", 3, kOldWork, "a round open pavilion on columns under a green dome", [](const Place& p) {
             rotunda(p, 3, 4, "smooth_quartz", "waxed_oxidized_cut_copper");
             p.courses(0, {0, 0}, kGrey);
         }},
        {"Lake Waterfall", 2, kOwn, "rocks with a shallow pool", [](const Place& p) { rockery(p, 2, 3); }},
        {"Georges Fountain", 1, kOwn, "a small bowl on a stem", [](const Place& p) { bowls(p, 1, std::string(kGrey), 0); }},
        {"Horse Hitching Post", 1, kOldWork, "an eight-sided stone post with a ring", [](const Place& p) {
             p.put(0, 0, 0, kGrey);
             p.put(0, 1, 0, "andesite_wall");
         }},
        {"Burke & Wills Cairn", 1, kOldWork, "a cairn of rough stones", [](const Place& p) { p.courses(0, {1, 1, 0, 0}, "cobblestone"); }},
        {"Captain Cook Memorial", 1, kOldWork, "the captain standing; bronze on granite", on_plinth({1, 1, 0}, kGranite, kOld, hero, Pose::reaching)},
        {"Untitled (Charity", 1, kOldWork, "a woman with children; stone", on_plinth({1}, kSandstone, sandstone(), robed, Pose::still)},
        {"Atlantes", 2, kOldWork, "two giants who carry a gate; stone", [](const Place& p) {
             for (const int side : {-2, 2}) {
                 p.put(side, 0, 0, kSandstone);
                 hero(p.at(side, 1, 0), sandstone(), Pose::folded);
             }
             for (int a = -2; a <= 2; ++a) {
                 p.put(a, 5, 0, kSandstone);
             }
             p.put(-1, 0, 0, kSandstone);
             p.put(0, 0, 0, kSandstone);
             p.put(1, 0, 0, kSandstone);
         }},
        {"Rowing Association", 1, kOldWork, "a grey granite stone with bronze plaques", [](const Place& p) {
             p.courses(0, {1, 0, 0, 0}, kGrey);
             p.put(0, 2, 0, "waxed_exposed_cut_copper");
         }},
        // ---- Own figures ----
        {"John Monash", 3, kOwn, "a rider; bronze on granite", [](const Place& p) {
             const int h = p.courses(0, {3, 1, 1, 1}, kGranite);
             rider(p.at(0, h, 0), kOld, Pose::still);
         }},
        {"Cenotaph", 2, kOwn, "a tall pillar with bronze bearers at its top", [](const Place& p) {
             const int h = p.courses(0, {2, 1, 1, 1, 1, 1, 1, 1, 1, 1}, kGrey);
             for (int f = -1; f <= 1; ++f) {
                 p.put(-1, h, f, kGreen.cut);
                 p.put(1, h, f, kGreen.cut);
                 p.put(0, h, f, kGreen.cut);
                 p.put(0, h + 1, f, kGreen.full);
             }
         }},
        {"Eternal Flame", 1, kOwn, "a flame in a stone square", [](const Place& p) {
             p.courses(0, {1}, kGrey);
             p.put(0, 0, 0, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
         }},
        {"Larry La", 1, kOwn, "a small dog in bronze", [](const Place& p) {
             p.put(0, 0, 0, "polished_blackstone");
             p.put(0, 0, -1, "polished_blackstone");
             p.put(0, 1, -1, kBrown.slab());
             p.put(0, 1, 0, kBrown.cut);
             p.put(0, 2, 0, kBrown.head);
         }},
        {"Three Businessmen", 2, kOwn, "three thin men in a row with their boxes; bronze", [](const Place& p) {
             for (int a = -2; a <= 2; ++a) {
                 p.put(a, 0, 0, "polished_blackstone");
             }
             for (const int a : {-2, 0, 2}) {
                 p.put(a, 1, 0, kBrown.post);
                 p.put(a, 2, 0, kBrown.full);
                 p.put(a, 3, 0, kBrown.head);
                 p.put(a, 1, 1, "waxed_exposed_cut_copper_slab[type=bottom,waterlogged=false]");
                 p.put(a, 0, 1, "polished_blackstone");
             }
         }},
        {"The Public Purse", 1, kOwn, "a round red purse to sit on", [](const Place& p) {
             p.courses(0, {1}, kGranite);
             for (int a = -1; a <= 1; ++a) {
                 p.put(a, 1, -1, "granite_stairs[facing=" + std::string(name_of(opposite(p.out))) + ",half=bottom,shape=straight,waterlogged=false]");
             }
         }},
        {"John Mockridge Fountain", 5, kOwn, "a wall of ribbed bronze over a long trough", [](const Place& p) {
             for (int a = -5; a <= 5; ++a) {
                 for (int h = 0; h <= 3; ++h) {
                     p.put(a, h, -1, a == -5 || a == 5 ? "smooth_stone" : a % 2 == 0 ? "waxed_weathered_cut_copper" : "waxed_weathered_copper");
                 }
                 p.put(a, 0, 1, "smooth_stone");
                 p.put(a, 0, 0, a == -5 || a == 5 ? "smooth_stone" : "water[level=0]");
                 p.put(a, -1, 0, "smooth_stone");
             }
         }},
        {"Frog", 1, kOwn, "a green frog, two blocks high", [](const Place& p) {
             p.courses(0, {1}, kGreen.cut);
             p.put(0, 1, 0, kGreen.full);
             p.put(0, 1, -1, kGreen.stairs(p.out));
             p.put(1, 1, 0, kGreen.slab());
             p.put(-1, 1, 0, kGreen.slab());
             p.put(0, 1, 1, kGreen.slab());
         }},
        {"The Phoenix", 1, kOwn, "a bird with spread wings", [](const Place& p) {
             p.courses(0, {0}, kGrey);
             bird(p.at(0, 1, 0), kOld, 3);
         }},
        {"The Genie", 2, kOwn, "a crouching cat to climb on; bronze", beast({3, false, false, true, true}, bronze("exposed"))},
        {"The Pathfinder", 1, kOwn, "an athlete with outstretched arms; bronze", on_plinth({1, 0}, kGrey, bronze("weathered"), person, Pose::reaching)},
        {"Water Children", 1, kOwn, "two children by the water; bronze", [](const Place& p) {
             p.courses(0, {1}, "cobblestone");
             child(p.at(-1, 1, 0), kBrown);
             child(p.at(1, 1, 0), kBrown, Pose::raising);
         }},
        {"Wombat", 1, kOwn, "a wombat; bronze", beast({2, false, false, false, false}, bronze("exposed"))},
        {"Coat of Arms", 1, kMarker, "brass tiles in the paving", [](const Place& p) {
             p.put(1, -1, 0, "waxed_chiseled_copper");
             p.put(-1, -1, 0, "waxed_chiseled_copper");
             stele(p);
         }},
        {"Walker and His Tucker Bag", 1, kOwn, "a walker of steel", on_plinth({1}, "smooth_stone", painted("light_gray"), person, Pose::walking)},
        {"Butterfly Girl", 1, kOwn, "a figure with coloured wings", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             person(p.at(0, 1, 0), painted("pink"));
             for (const int side : {-1, 1}) {
                 p.put(side, 2, 0, "magenta_stained_glass");
                 p.put(side, 3, 0, "orange_stained_glass");
             }
         }},
        {"Technoman", 1, kOwn, "a man of iron blocks", on_plinth({1}, "smooth_stone", painted("gray"), person, Pose::folded)},
        {"Settler", 1, kOwn, "a settler with a bundle", on_plinth({1}, "smooth_stone", painted("brown"), person, Pose::reaching)},
        {"Melbourne Beauty", 1, kOwn, "a woman in a red dress", on_plinth({1}, "smooth_stone", painted("red"), robed, Pose::raising)},
        {"Queen Bee", 1, kOwn, "a golden bee", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             p.put(0, 1, 0, "polished_blackstone_wall");
             p.put(0, 2, -1, "black_concrete");
             p.put(0, 2, 0, "gold_block");
             p.put(0, 2, 1, "yellow_concrete");
             p.put(1, 2, 0, "white_stained_glass");
             p.put(-1, 2, 0, "white_stained_glass");
         }},
        {"Walking Sun", 1, kOwn, "a yellow disc on legs", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             p.put(-1, 1, 0, "end_stone_brick_wall");
             p.put(1, 1, 0, "end_stone_brick_wall");
             for (int a = -1; a <= 1; ++a) {
                 for (int h = 2; h <= 4; ++h) {
                     p.put(a, h, 0, "yellow_concrete");
                 }
             }
         }},
        {"Ophelia", 1, kOwn, "a bright face of coloured tiles", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             static constexpr std::array<std::string_view, 4> kTiles{"red_concrete", "yellow_concrete", "light_blue_concrete", "white_concrete"};
             for (int h = 1; h <= 3; ++h) {
                 for (int a = -1; a <= 1; ++a) {
                     p.put(a, h, 0, kTiles[hash_at(p.seed, a, h, 0) % kTiles.size()]);
                 }
             }
         }},
        {"Red Centre", 1, kOwn, "a stand of red rods like desert grass", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             for (int a = -1; a <= 1; ++a) {
                 for (int b = -1; b <= 1; ++b) {
                     for (int h = 1; h <= 2 + static_cast<int>(hash_at(p.seed, a, 0, b) % 3); ++h) {
                         p.put(a, h, b, "red_nether_brick_wall");
                     }
                 }
             }
         }},
        {"Birds", 1, kOwn, "coloured birds on posts", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             for (const auto& [r, h, colour] : {std::tuple{-1, 2, "red_concrete"}, {0, 4, "lime_concrete"}, {1, 3, "light_blue_concrete"}}) {
                 for (int k = 1; k < h; ++k) {
                     p.put(r, k, 0, "andesite_wall");
                 }
                 p.put(r, h, 0, colour);
             }
         }},
        {"Urban Wheel", 1, kOwn, "a blue wheel with a yellow hub", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             for (int a = -1; a <= 1; ++a) {
                 for (int h = 1; h <= 3; ++h) {
                     p.put(a, h, 0, a == 0 && h == 2 ? "yellow_concrete" : "blue_concrete");
                 }
             }
         }},
        {"Shelter", 1, kOwn, "a small roof over a figure", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             child(p.at(0, 1, 0), painted("orange"));
             for (const int side : {-1, 1}) {
                 for (int h = 1; h <= 3; ++h) {
                     p.put(side, h, 0, "andesite_wall");
                 }
             }
             for (int a = -1; a <= 1; ++a) {
                 p.put(a, 4, 0, "red_concrete");
             }
         }},
        {"The Travellers", 1, kOwn, "a traveller with a case; steel", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             person(p.at(0, 1, 0), painted("light_blue"), Pose::reaching);
             p.put(1, 1, 0, "brown_terracotta");
         }},
        {"Weathervanes", 1, kOwn, "two vanes on tall poles", [](const Place& p) {
             p.courses(0, {1}, kGrey);
             for (const int side : {-1, 1}) {
                 for (int h = 1; h <= 5 + side; ++h) {
                     p.put(side, h, 0, "iron_bars");
                 }
                 p.put(side, 6 + side, 0, "gold_block");
             }
         }},
        {"Phar Lap", 2, kOwn, "a racehorse; bronze", beast({3, true, true, false, true}, bronze("exposed"))},
        {"Makybe Diva", 2, kOwn, "a racehorse; bronze", beast({3, true, true, false, true}, bronze("weathered"))},
        {"War Horses", 2, kOwn, "a horse; bronze", beast({3, true, true, false, true}, bronze("weathered"))},
        {"Horses head", 1, kOwn, "a horse's head; bronze", [](const Place& p) {
             p.courses(0, {1, 0}, kGrey);
             p.put(0, 2, 0, kOld.cut);
             p.put(0, 3, 0, kOld.full);
             p.put(0, 3, 1, kOld.slab(true));
         }},
        {"Tiger", 2, kOwn, "a striped animal; painted red", beast({3, false, true, true, true}, painted("red"))},
        {"Skink", 2, kOwn, "a long lizard", beast({4, false, true, false, false}, bronze("oxidized"))},
        {"Dog Object", 2, kOwn, "a large dog of timber", beast({3, true, true, false, true}, bronze("exposed"))},
        {"Eel Trap", 1, kOwn, "a woven trap, longer than a person", [](const Place& p) {
             p.courses(0, {1}, "smooth_stone");
             for (int f = -1; f <= 1; ++f) {
                 p.put(0, 1, f, "waxed_exposed_copper_grate[waterlogged=false]");
             }
         }},
        {"Shark", 2, kOwn, "a fish on a post", [](const Place& p) { p.put(0, 0, 0, kGrey), fish(p.at(0, 1, 0), painted("light_gray")); }},
        {"John Dory", 2, kOwn, "a fish on a post", [](const Place& p) { p.put(0, 0, 0, kGrey), fish(p.at(0, 1, 0), painted("yellow")); }},
        {"Conger Eel", 2, kOwn, "a fish on a post", [](const Place& p) { p.put(0, 0, 0, kGrey), fish(p.at(0, 1, 0), painted("gray")); }},
        {"Bat Ray", 2, kOwn, "a fish on a post", [](const Place& p) { p.put(0, 0, 0, kGrey), fish(p.at(0, 1, 0), painted("blue")); }},
        {"Bunjil", 2, kOwn, "a great white bird", [](const Place& p) { p.courses(0, {1, 0}, kGrey), bird(p.at(0, 2, 0), painted("white"), 5); }},
        {"Eagle", 1, kOwn, "a bird with spread wings", [](const Place& p) { p.courses(0, {1}, kGrey), bird(p.at(0, 1, 0), painted("brown"), 2); }},
        {"Cow Up A Tree", 2, kOwn, "a cow high on a bare trunk", [](const Place& p) {
             for (int h = 0; h < 5; ++h) {
                 p.put(0, h, 0, "stripped_dark_oak_log[axis=y]");
             }
             animal(p.at(0, 5, 0), painted("white"), {3, false, true, false, true});
         }},
        {"Federation Bells", 2, kOwn, "upturned bells on posts of different height", [](const Place& p) {
             for (int a = -2; a <= 2; a += 2) {
                 for (int b = -2; b <= 2; b += 2) {
                     const int high = 1 + static_cast<int>(hash_at(p.seed, a, 1, b) % 3);
                     for (int h = 0; h < high; ++h) {
                         p.put(a, h, b, a == 0 && b == 2 ? kGrey : std::string_view("andesite_wall"));
                     }
                     p.put(a, high, b, "waxed_exposed_cut_copper_slab[type=bottom,waterlogged=false]");
                 }
             }
         }},
        {"Diana and the Hounds", 1, kOldWork, "the huntress with a raised arm and two hounds; bronze", [](const Place& p) {
             p.courses(0, {1}, kGrey);
             person(p.at(0, 1, 0), kGreen, Pose::raising);
             p.put(0, 1, 1, kGreen.stairs(opposite(p.out)));
         }},
        // ---- Whole buildings that others make, and works that lie flat: a plaque only ----
        {"Shrine of Remembrance", 1, kMarker, "a plaque; the Shrine itself is a building", stele},
        {"Clocktower", 1, kMarker, "a plaque; the tower itself is a building", stele},
        {"Ventilation Stack", 1, kMarker, "a plaque; the stack itself is a building", stele},
        {"Webb Bridge", 1, kMarker, "a plaque at the bridge", stele},
        {"Catani Archway", 1, kMarker, "a plaque at the arch", stele},
        {"Temple of the Winds", 3, kOldWork, "a round open temple on columns", [](const Place& p) { rotunda(p, 3, 4, "smooth_quartz", "smooth_quartz"), stele(p); }},
        {"Bandstand", 3, kOldWork, "an open bandstand with a pointed roof", [](const Place& p) { rotunda(p, 3, 3, "stone_bricks", "waxed_oxidized_cut_copper"), stele(p); }},
        {"MPavil", 1, kMarker, "a plaque at the pavilion", stele},
        {"Hosier Lane", 1, kMarker, "a plaque; the lane's walls are the work", stele},
        {"Street Art", 1, kMarker, "a plaque; the walls are the work", stele},
    };
    return kWorks;
}

// Works without a drawing of their own, by what the data calls them.
struct Plan {
    int reach;
    Origin origin;
    std::string figure;
    Draw draw;
};
Plan by_sort(const Spot& s, std::uint64_t seed) {
    static constexpr std::array<std::string_view, 3> kStones{kGranite, kGrey, kPale};
    static constexpr std::array<std::string_view, 3> kAges{"exposed", "dark", "oxidized"};
    const std::string_view stone = kStones[seed / 3 % kStones.size()];
    const Stuff metal = bronze(kAges[seed / 11 % kAges.size()]);
    static constexpr std::array kPoses{Pose::still, Pose::reaching, Pose::raising, Pose::walking};
    const Pose pose = kPoses[seed / 17 % kPoses.size()];
    if (has(s.detail, {"mural", "graffiti", "paving", "inlay", "plaque", "window", "art_nouveau", "architecture", "model", "land_art", "bricks", "relief", "garden"}) || s.name.contains("Mural") || s.name.contains("Garden")) {
        return {1, Origin::marker, "a plaque; the work lies flat or covers a wall or a garden", stele};
    }
    if (s.kind == SpotKind::fountain) {
        return {3, Origin::own, "a round basin with a bowl", [stone](const Place& p) { basin(p, 3, std::string(stone)), bowls(p, 1, std::string(stone), 0); }};
    }
    if (s.detail.contains("bust")) {
        return {1, Origin::own, "a bronze bust on stone", [stone, metal](const Place& p) { bust(p.at(0, p.courses(0, {1, 0}, stone), 0), metal); }};
    }
    if (has(s.detail, {"cairn", "stone"})) {
        return {1, Origin::own, "a cairn", [](const Place& p) { p.courses(0, {1, 1, 0}, "cobblestone"); }};
    }
    // The sports ground's people stand east of the city, round the Melbourne Cricket Ground.
    constexpr double kSports = 1000;
    if (s.kind == SpotKind::statue && !s.detail.contains("sculpture") && s.at.x > kSports && std::abs(s.at.z) < kSports) {
        return {1, Origin::own, "a sportsman or sportswoman of our own; bronze on a dark plinth", player(pose, seed / 23 % 2 == 0)};
    }
    if (s.kind == SpotKind::statue) {
        return {1, Origin::own, "a figure of our own; bronze on stone", on_plinth({1, 0}, stone, metal, person, pose)};
    }
    if (s.kind == SpotKind::memorial || has(s.detail, {"obelisk", "cenotaph", "monument"})) {
        const int high = 3 + static_cast<int>(seed / 5 % 3);
        return {2, Origin::own, "an obelisk on steps", [stone, high](const Place& p) { obelisk(p, stone, high); }};
    }
    if (has(s.detail, {"seat"})) {
        return {1, Origin::own, "a seat of coloured stone", [stone](const Place& p) {
                    p.courses(0, {1}, stone);
                    for (int a = -1; a <= 1; ++a) {
                        p.put(a, 1, -1, bluestone().stairs(opposite(p.out)));
                    }
                }};
    }
    return {1, Origin::own, "a shape of our own", abstract};
}

Plan plan_of(const Spot& s, std::uint64_t seed) {
    for (const Work& w : works()) {
        // "Cenotaph" and "Eagle" are names, but also words in the names of others.
        const bool whole = w.name == "Cenotaph" || w.name == "Eagle" || w.name == "Frog" || w.name == "Bandstand" || w.name == "Settler";
        if (whole ? s.name == w.name : s.name.contains(w.name)) {
            return {w.reach, w.origin, std::string(w.figure), w.draw};
        }
    }
    return by_sort(s, seed);
}

// The name in lines as wide as a sign, longest words kept whole.
std::vector<std::string> lines_of(std::string_view name) {
    constexpr std::size_t kWide = 15;
    std::vector<std::string> lines;
    while (!name.empty()) {
        const std::string_view word = name.substr(0, name.find(' '));
        name.remove_prefix(std::min(name.size(), word.size() + 1));
        if (!lines.empty() && lines.back().size() + 1 + word.size() <= kWide) {
            lines.back() += " " + std::string(word);
        } else {
            lines.emplace_back(word);
        }
    }
    return lines;
}

void hang(const Place& p, int r, int h, int f, const std::vector<std::string>& lines, std::size_t from) {
    ::SignText text;
    text.front.ink = Dye::white;
    const std::size_t rows = text.front.lines.size(), count = std::min(rows, lines.size() - from);
    for (std::size_t i = 0; i < count; ++i) {
        text.front.lines[(rows - count) / 2 + i] = lines[from + i];
    }
    p.put(r, h, f, "dark_oak_wall_sign[facing=" + std::string(name_of(p.out)) + ",waterlogged=false]");
    p.sketch.words.push_back({p.spot(r, h, f), text});
}

// On the front of the plinth, at the height of a reader's chest where the plinth is that high.
void plaque(const Place& p, int reach, std::string_view name) {
    const auto lines = lines_of(name);
    const auto face = [&](int r, int h) {
        for (int f = reach; f >= -reach; --f) {
            if (!p.get(r, h, f).empty()) {
                return is_sturdy("minecraft:" + std::string(p.get(r, h, f))) ? f : -reach - 1;
            }
        }
        return -reach - 1;
    };
    constexpr std::size_t kRows = 4;
    int h = face(0, 1) >= face(0, 0) - 1 && face(0, 1) >= -reach ? 1 : 0;
    int f = face(0, h);
    if (f < -reach) {  // nothing to hang it on: a low stone before the figure
        h = 0;
        f = reach;
        p.put(0, 0, f, kGrey);
    }
    if (lines.size() <= kRows) {
        hang(p, 0, h, f + 1, lines, 0);
    } else if (h == 1 && face(0, 0) == f) {
        hang(p, 0, 1, f + 1, lines, 0);
        hang(p, 0, 0, f + 1, lines, kRows);
    } else {  // side by side; a reader's left is the figure's right
        if (face(1, h) != f) {
            p.put(1, h, f, kGrey);
        }
        hang(p, 1, h, f + 1, lines, 0);
        hang(p, 0, h, f + 1, lines, kRows);
    }
}

Sketch sketch_of(const Statue& s) {
    Spot spot;
    spot.id = s.id;
    spot.name = s.name;
    spot.detail = s.sort;
    spot.kind = s.kind;
    spot.at = s.true_place;
    Sketch sketch;
    const Place p{sketch, s.x, s.y, s.z, s.out, s.seed};
    if (s.narrow) {
        stele(p);
    } else {
        plan_of(spot, s.seed).draw(p);
    }
    if (!s.name.empty()) {
        plaque(p, s.reach, s.name);
    }
    return sketch;
}

bool is_work(SpotKind kind) { return kind == SpotKind::statue || kind == SpotKind::fountain || kind == SpotKind::memorial || kind == SpotKind::artwork; }

bool on_foot(Cover c) { return c == Cover::footpath || c == Cover::path || c == Cover::kerb; }
bool can_carry(Cover c) { return on_foot(c) || c == Cover::green || c == Cover::strip || c == Cover::island; }

}  // namespace

std::string plain_name(std::string_view name) {
    std::string out;
    for (const char c : name) {  // the city's files double their quotes again and again
        if (c != '\'' || out.empty() || out.back() != '\'') {
            out += c;
        }
    }
    const auto first = out.find_first_not_of("' ");
    return first == std::string::npos ? std::string{} : out;
}

std::string_view word_for(Origin origin) {
    return origin == Origin::old_work ? "after the old work" : origin == Origin::own ? "own figure" : "plaque only";
}

std::vector<Statue> place_statues(const Ground& g) {
    const Survey& survey = *g.survey;
    std::vector<const Spot*> spots;
    for (const Spot& s : survey.tile->spots) {
        if (is_work(s.kind)) {
            spots.push_back(&s);
        }
    }
    // The first come takes the place, so both regions of a border must go through them in the same order.
    std::ranges::sort(spots, {}, [](const Spot* s) { return s->id; });
    const Field<std::uint8_t> houses = houses_of(survey);
    std::optional<StreetPlan> plan;  // slow to make, and few works need it
    // The floor of a bridge over the water here, or kNoRoom.
    constexpr float kBesideDeck = 6;  // figures along an old bridge stand on its girders, beside the way people walk
    const auto deck_at = [&](int x, int z) {
        if (!plan) {
            plan.emplace(*survey.tile);
        }
        for (const auto& [storey, sorts] : survey.storeys) {
            for (const Sort sort : {Sort::path, Sort::road}) {
                const Near* near = storey > 0 ? sorts.find(sort, x, z) : nullptr;
                if (near != nullptr && near->course >= 0 && near->out <= kBesideDeck) {
                    const auto way = static_cast<std::size_t>(survey.courses[static_cast<std::size_t>(near->course)].way - survey.tile->ways.data());
                    return static_cast<int>(std::ceil(plan->surface(way, near->s, near->side)));
                }
            }
        }
        return kNoRoom;
    };
    Field<std::uint8_t> taken(survey.x0, survey.z0, kPad, 0);
    std::vector<Statue> found;
    for (const Spot* s : spots) {
        Statue st;
        st.id = s->id;
        st.name = plain_name(s->name);
        st.true_place = s->at;
        st.sort = s->detail;
        st.kind = s->kind;
        st.seed = stream_seed(static_cast<std::uint64_t>(s->id), "monument") | 1U;
        Spot clean = *s;
        clean.name = st.name;
        const Plan drawn = plan_of(clean, st.seed);
        st.figure = drawn.figure;
        st.origin = drawn.origin;
        const int sx = column(s->at.x), sz = column(s->at.z);
        constexpr int kMoves = 3, kRing = 2, kFarthest = 12;
        // Both regions of a border must see all that could reach over it, so large works may not go as far as small ones.
        const int further = std::max(kMoves, kFarthest - kRing - drawn.reach);
        if (const int far = drawn.reach + further + kRing; !g.cover.has(sx - far, sz - far) || !g.cover.has(sx + far, sz + far)) {
            continue;  // too far outside to reach into this region
        }
        const bool in_water = g.cover.at(sx, sz) == Cover::water;
        // Works on a bridge stand on its deck, not in the river below.
        bool on_deck = false;
        for (int b = -kMoves; b <= kMoves && in_water; ++b) {
            for (int a = -kMoves; a <= kMoves; ++a) {
                on_deck |= deck_at(sx + a, sz + b) != kNoRoom;
            }
        }
        // What it costs to stand here; below 0: no room.
        const auto cost_at = [&](int x, int z, int reach) {
            int walked = 0, narrow = 0, low = 1 << 20, high = -(1 << 20);
            for (int b = -reach - 1; b <= reach + 1; ++b) {
                for (int a = -reach - 1; a <= reach + 1; ++a) {
                    const Cover c = houses.at(x + a, z + b) != 0 ? Cover::building : g.cover.at(x + a, z + b);
                    if (on_deck) {
                        const int deck = deck_at(x + a, z + b);
                        const bool ring = std::max(std::abs(a), std::abs(b)) > reach;
                        if (deck == kNoRoom && !ring) {
                            return -1.0;
                        }
                        if (!ring) {
                            low = std::min(low, deck);
                            high = std::max(high, deck);
                        }
                        continue;
                    }
                    if (std::max(std::abs(a), std::abs(b)) > reach) {
                        narrow += (can_carry(c) || (in_water && c == Cover::water)) && taken.at(x + a, z + b) == 0 ? 0 : 1;
                        continue;
                    }
                    if (taken.at(x + a, z + b) != 0 || !(can_carry(c) || (in_water && c == Cover::water)) || brushes_cars(survey, x + a, z + b)) {
                        return -1.0;
                    }
                    walked += on_foot(c) ? 1 : 0;
                    low = std::min(low, g.y_on(x + a, z + b));
                    high = std::max(high, g.y_on(x + a, z + b));
                }
            }
            // People must get past it, so it keeps off a path as wide as itself, and steep ground is the last choice.
            return std::hypot(x + 0.5 - s->at.x, z + 0.5 - s->at.z) + (walked > 0 ? 0.8 * std::min(narrow, 4) : 0.0) + 0.7 * std::max(0, high - low - 1);
        };
        double best = 1e9;
        const auto seek = [&](int reach, int moves) {
            for (int b = -moves; b <= moves; ++b) {
                for (int a = -moves; a <= moves; ++a) {
                    if (std::hypot(sx + a + 0.5 - s->at.x, sz + b + 0.5 - s->at.z) > moves) {
                        continue;
                    }
                    if (const double cost = cost_at(sx + a, sz + b, reach); cost >= 0 && cost < best) {
                        best = cost;
                        st.x = sx + a;
                        st.z = sz + b;
                        st.reach = reach;
                    }
                }
            }
            return best < 1e8;
        };
        // Where the city's own list puts a work into a house or on a carriageway, it stands on the nearest open ground.
        const bool astray = houses.at(sx, sz) != 0 || !(can_carry(g.cover.at(sx, sz)) || in_water);
        const bool on_roof = s->name.contains("Roof") || s->detail.contains("roof");
        if (!on_roof && !seek(drawn.reach, kMoves) && !(astray && seek(drawn.reach, further)) && seek(0, kMoves)) {
            st.narrow = true;  // there is only room for its plaque
            st.origin = Origin::marker;
            st.figure = "a plaque; there is no room for a figure";
        }
        if (best > 1e8) {
            st.x = sx;
            st.z = sz;
            st.y = kNoRoom;
            st.reach = drawn.reach;
            st.footing = Footing::roof;
            found.push_back(st);
            continue;
        }
        st.footing = on_deck ? Footing::bridge : in_water && g.cover.at(st.x, st.z) == Cover::water ? Footing::water : Footing::ground;
        st.y = -(1 << 20);
        for (int b = -st.reach; b <= st.reach; ++b) {
            for (int a = -st.reach; a <= st.reach; ++a) {
                st.y = std::max(st.y, on_deck ? deck_at(st.x + a, st.z + b) : g.y_on(st.x + a, st.z + b));
                taken.at(st.x + a, st.z + b) = 1;
            }
        }
        // It looks to the nearest street, and never at a wall.
        float street = 1e9f;
        for (const Dir d : all_dirs) {
            const int fx = st.x + (st.reach + 1) * dx(d), fz = st.z + (st.reach + 1) * dz(d);
            const float off = survey.beyond_road.at(st.x + (st.reach + kRing) * dx(d), st.z + (st.reach + kRing) * dz(d)) + ((can_carry(g.cover.at(fx, fz)) && houses.at(fx, fz) == 0) || in_water ? 0.f : 100.f);
            if (off < street) {
                street = off;
                st.out = d;
            }
        }
        found.push_back(st);
    }
    return found;
}

std::vector<std::pair<Vec3, std::string>> blocks_of(const Statue& s) {
    const Sketch sketch = sketch_of(s);
    return {sketch.blocks.begin(), sketch.blocks.end()};
}

void draw_statue(World& world, const Statue& s) {
    const Sketch sketch = sketch_of(s);
    for (const auto& [at, block] : sketch.blocks) {
        world.set(at.x, at.y, at.z, world.id(block));
    }
    for (const auto& [at, text] : sketch.words) {
        world.write_on(at.x, at.y, at.z, text);
    }
}

namespace {

// The flattest part of the roof near the true place.
bool onto_roof(const World& world, const Field<std::uint8_t>& houses, Statue& s) {
    constexpr int kMoves = 3, kSteepest = 3, kTallest = 10;  // the last: blocks that must be left over the roof
    int flattest = kSteepest + 1;
    const int sx = column(s.true_place.x), sz = column(s.true_place.z);
    for (int b = -kMoves; b <= kMoves; ++b) {
        for (int a = -kMoves; a <= kMoves; ++a) {
            int low = world.top(), high = world.bottom();
            bool roof = true;
            for (int j = -s.reach; j <= s.reach; ++j) {
                for (int i = -s.reach; i <= s.reach; ++i) {
                    const int x = sx + a + i, z = sz + b + j;
                    int y = world.top() - 1;
                    roof &= world.inside(x, y, z) && houses.at(x, z) != 0;
                    while (roof && y > world.bottom() && world.get(x, y, z) == air) {
                        --y;
                    }
                    low = std::min(low, y);
                    high = std::max(high, y);
                }
            }
            if (roof && high - low < flattest && high < world.top() - (s.reach == 0 ? 3 : kTallest)) {
                flattest = high - low;
                s.x = sx + a;
                s.z = sz + b;
                s.y = high + 1;
            }
        }
    }
    return s.y != kNoRoom;
}

}  // namespace

std::vector<Statue> raise_statues(World& world, Ground& g) {
    std::vector<Statue> all = place_statues(g);
    const Field<std::uint8_t> houses = houses_of(*g.survey);
    for (Statue& s : all) {
        if (s.y == kNoRoom) {
            // Only the region that holds all of it knows the roof. One without a flat part carries the plaque alone.
            if (!onto_roof(world, houses, s)) {
                s.reach = 0;
                s.narrow = true;
                onto_roof(world, houses, s);
            }
            if (s.y == kNoRoom) {
                continue;
            }
        }
        const BlockId stone = world.id("smooth_stone");
        for (int b = -s.reach; b <= s.reach; ++b) {
            for (int a = -s.reach; a <= s.reach; ++a) {
                const int x = s.x + a, z = s.z + b;
                if (s.footing != Footing::roof && s.footing != Footing::bridge) {
                    int y = 0;
                    stand_on(world, g, x, z, y);  // a whole block in place of a slab
                    g.cover.at(x, z) = Cover::building;
                }
                const int kDeepest = s.footing == Footing::bridge ? 20 : 8;  // beside a deck a pier carries it
                constexpr int kClear = 3;
                for (int h = 1; h <= kDeepest; ++h) {
                    const BlockId there = world.get(x, s.y - h, z);
                    if (there != air && !world.state(there).starts_with("minecraft:water")) {
                        break;
                    }
                    if (s.footing != Footing::water || std::max(std::abs(a), std::abs(b)) < std::max(1, s.reach)) {
                        world.set(x, s.y - h, z, stone);
                    }
                }
                for (int h = 0; h < kClear; ++h) {
                    world.set(x, s.y + h, z, air);
                }
            }
        }
        draw_statue(world, s);
    }
    return all;
}

Ground ground_for_trees(const Ground& g, const std::vector<Statue>& all) {
    Ground kept = g;
    constexpr int kRound = 2, kBefore = 4;
    for (const Statue& s : all) {
        if (s.y == kNoRoom || s.footing == Footing::roof) {
            continue;
        }
        const int far = s.reach + kRound;
        for (int b = -far - kBefore; b <= far + kBefore; ++b) {
            for (int a = -far - kBefore; a <= far + kBefore; ++a) {
                const int front = a * dx(s.out) + b * dz(s.out), side = a * dz(s.out) - b * dx(s.out);
                if (front >= -far && std::abs(side) <= far && kept.cover.has(s.x + a, s.z + b)) {
                    kept.cover.at(s.x + a, s.z + b) = Cover::building;
                }
            }
        }
    }
    return kept;
}

void free_from_trees(World& world, const std::vector<Statue>& all) {
    std::vector<std::uint8_t> crown;
    for (const std::string& state : world.palette().states()) {
        crown.push_back(state.contains("_leaves") || state.contains("vine") ? 1 : 0);
    }
    for (const Statue& s : all) {
        if (s.y == kNoRoom) {
            continue;
        }
        int top = s.y;
        for (const auto& [at, block] : blocks_of(s)) {
            top = std::max(top, at.y);
        }
        constexpr int kRound = 1, kBefore = 5, kAbove = 2;  // the last but one: from where people look at it
        const int far = s.reach + kRound;
        for (int b = -far - kBefore; b <= far + kBefore; ++b) {
            for (int a = -far - kBefore; a <= far + kBefore; ++a) {
                const int front = a * dx(s.out) + b * dz(s.out), side = a * dz(s.out) - b * dx(s.out);
                if (front < -far || std::abs(side) > far) {
                    continue;
                }
                for (int y = s.y; y <= top + kAbove; ++y) {
                    const BlockId there = world.get(s.x + a, y, s.z + b);
                    if (there != air && there < crown.size() && crown[there] != 0) {
                        world.set(s.x + a, y, s.z + b, air);
                    }
                }
            }
        }
        draw_statue(world, s);
    }
}

}  // namespace real::statues
