// What a building probably looks like, from what the map says: its sort, height, size, neighbours and shops. What the map
// does not say is drawn by lot from the building's own number, so it never changes.
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "real/site.hpp"

namespace real::built {

namespace {

bool any_of(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}

using Mixed = std::vector<std::pair<std::string, double>>;

const std::array<Mixed, 7> kBricks{{{{"bricks", 5}, {"granite", 1}},
                                    {{"terracotta", 4}, {"bricks", 1}},
                                    {{"brown_terracotta", 4}, {"mud_bricks", 1}},
                                    {{"mud_bricks", 4}, {"packed_mud", 1}},
                                    {{"red_terracotta", 3}, {"bricks", 2}},
                                    {{"orange_terracotta", 4}, {"terracotta", 1}},
                                    {{"cut_sandstone", 4}, {"smooth_sandstone", 1}}}};
const std::array<Mixed, 7> kRender{{{{"white_terracotta", 4}, {"calcite", 1}},
                                    {{"smooth_sandstone", 5}, {"sandstone", 1}},
                                    {{"light_gray_concrete", 1}},
                                    {{"white_concrete", 1}},
                                    {{"yellow_terracotta", 1}},
                                    {{"polished_diorite", 3}, {"diorite", 1}},
                                    {{"light_gray_terracotta", 1}}}};
const Mixed kBluestone{{"deepslate_bricks", 3}, {"polished_deepslate", 1}, {"cobbled_deepslate", 1}};

void glass_tower(Look& l, Rng& rng) {
    struct Skin {
        const char *glass, *spandrel, *mullion;
    };
    static constexpr std::array<Skin, 9> kSkins{{{"light_blue_stained_glass", "light_blue_terracotta", "light_gray_concrete"},
                                                 {"blue_stained_glass", "blue_terracotta", "gray_concrete"},
                                                 {"cyan_stained_glass", "cyan_terracotta", "white_concrete"},
                                                 {"gray_stained_glass", "black_concrete", "gray_concrete"},
                                                 {"light_gray_stained_glass", "light_gray_concrete", "white_concrete"},
                                                 {"tinted_glass", "polished_blackstone", "polished_deepslate"},
                                                 {"light_blue_stained_glass", "white_concrete", "white_concrete"},
                                                 {"green_stained_glass", "warped_planks", "light_gray_concrete"},
                                                 {"brown_stained_glass", "brown_concrete", "brown_terracotta"}}};
    const Skin& skin = rng.of(kSkins);
    l.style = Style::glass_tower;
    l.windows = Windows::curtain;
    l.glass = skin.glass, l.spandrel = skin.spandrel, l.mullion = skin.mullion;
    l.wall = {{skin.mullion, 1}};
    l.trim = skin.mullion;
    l.bay = rng.pick(3, 6), l.wide = l.bay - 1;
    l.fins = rng.chance(0.35);
    l.storey = 3.9, l.ground = 6;
    l.plinth = "polished_andesite";
}

void concrete_tower(Look& l, Rng& rng) {
    static const std::array<Mixed, 6> kSkins{{{{"light_gray_concrete", 1}}, {{"white_concrete", 1}}, {{"smooth_stone", 1}}, {{"polished_andesite", 1}}, {{"gray_concrete", 1}}, {{"white_terracotta", 1}}}};
    static constexpr std::array<const char*, 5> kGlass{"light_blue_stained_glass", "gray_stained_glass", "blue_stained_glass", "light_gray_stained_glass", "cyan_stained_glass"};
    l.style = Style::concrete_tower;
    l.wall = rng.of(kSkins);
    l.glass = rng.of(kGlass);
    l.trim = rng.chance(0.5) ? "white_concrete" : "gray_concrete";
    l.spandrel = l.trim;
    l.windows = rng.chance(0.5) ? Windows::grid : Windows::bands;
    l.bands = rng.chance(0.5);
    l.bay = rng.pick(4, 7), l.wide = l.bay - rng.pick(1, 2);
    l.storey = 3.6, l.ground = 6;
    l.plinth = "polished_andesite";
}

void victorian(Look& l, Rng& rng) {
    l.style = Style::victorian;
    l.wall = rng.chance(0.55) ? rng.of(kRender) : rng.of(kBricks);
    static constexpr std::array<std::pair<const char*, const char*>, 4> kTrims{{{"smooth_sandstone", "smooth_sandstone"}, {"smooth_quartz", "smooth_quartz"}, {"white_terracotta", "smooth_quartz"}, {"polished_andesite", "polished_andesite"}}};
    const auto& trim = rng.of(kTrims);
    l.trim = trim.first, l.trim_family = trim.second;
    l.windows = rng.chance(0.4) ? Windows::arched : Windows::sash;
    l.glass = rng.chance(0.5) ? "gray_stained_glass" : "light_gray_stained_glass";
    l.bay = rng.pick(4, 5), l.wide = 2;
    l.storey = 4.3, l.ground = 5;
    l.cornice = true, l.bands = rng.chance(0.4), l.pilasters = rng.chance(0.5), l.pediment = rng.chance(0.7);
    l.shops = true, l.veranda = rng.chance(0.7), l.lace = l.veranda && rng.chance(0.45);
    l.use_ground = Use::shops, l.use_upper = rng.chance(0.5) ? Use::office : Use::flats;
    l.partition = "white_terracotta", l.wood = "spruce", l.floor = "spruce_planks";
}

// The shops of the suburbs' own streets: plain brick or tiles, one awning on rods, a flat front over it.
void strip_shop(Look& l, Rng& rng) {
    static const std::array<Mixed, 6> kFronts{{{{"bricks", 1}}, {{"white_terracotta", 1}}, {{"smooth_sandstone", 1}}, {{"light_gray_concrete", 1}}, {{"brown_terracotta", 1}}, {{"white_concrete", 1}}}};
    l.style = Style::victorian;
    l.wall = rng.of(kFronts);
    l.trim = rng.chance(0.5) ? "polished_andesite" : "smooth_sandstone", l.trim_family = l.trim;
    l.windows = Windows::wide, l.bay = 5, l.wide = 3, l.glass = "light_gray_stained_glass";
    l.storey = 4, l.ground = 5;
    l.shops = l.veranda = true;
    l.use_ground = Use::shops, l.use_upper = rng.chance(0.4) ? Use::office : Use::flats;
    l.partition = "white_terracotta", l.wood = "spruce", l.floor = "polished_andesite";
}

void house(Look& l, Rng& rng, bool brick) {
    static const std::array<Mixed, 7> kBoards{{{{"white_concrete", 1}}, {{"birch_planks", 1}}, {{"light_gray_concrete", 1}}, {{"smooth_sandstone", 1}}, {{"light_blue_terracotta", 1}}, {{"pale_oak_planks", 1}}, {{"green_terracotta", 1}}}};
    l.style = brick ? Style::brick_house : Style::weatherboard;
    l.wall = brick ? rng.of(kBricks) : rng.of(kBoards);
    l.trim = brick && rng.chance(0.4) ? "smooth_sandstone" : "white_concrete";
    l.trim_family = "smooth_quartz";
    l.plinth = brick ? "bricks" : "stone_bricks";
    l.windows = Windows::wide, l.glass = "glass";
    l.bay = 5, l.wide = 3;
    l.storey = 4, l.ground = 4;
    static constexpr std::array<std::pair<const char*, const char*>, 6> kTiles{{{"terracotta", "brick_slab"}, {"red_terracotta", "granite_slab"}, {"brown_concrete", "brown_concrete_slab"}, {"gray_concrete", "gray_concrete_slab"}, {"granite", "granite_slab"}, {"mud_bricks", "mud_brick_slab"}}};
    static constexpr std::array<std::pair<const char*, const char*>, 4> kSheets{{{"light_gray_concrete", "light_gray_concrete_slab"}, {"gray_concrete", "gray_concrete_slab"}, {"white_concrete", "light_gray_concrete_slab"}, {"red_terracotta", "granite_slab"}}};
    const auto& roof = rng.chance(brick ? 0.85 : 0.35) ? kTiles[static_cast<std::size_t>(rng.pick(0, 5))] : kSheets[static_cast<std::size_t>(rng.pick(0, 3))];
    l.roof = roof.first, l.roof_slab = roof.second;
    l.parapet = false;
    l.roof_kind = rng.chance(0.7) ? RoofKind::hipped : RoofKind::gabled;
    l.use_ground = Use::home_ground, l.use_upper = Use::home_upper;
    l.partition = "white_terracotta", l.floor = "oak_planks", l.step = "oak";
}

}  // namespace

std::string slab(const std::string& name, bool top) { return name + "_slab[type=" + (top ? "top" : "bottom") + ",waterlogged=false]"; }

Look look_of(const Tile& tile, const Building& b, const Shape& shape, double shared_walls, const std::vector<Unit>& units, std::uint64_t seed) {
    Look l;
    Rng rng(seed);
    const std::string_view sort = b.sort;
    const double high = b.height - b.from;
    const int area = shape.area;
    AreaKind ground = AreaKind::grass;
    const double mx = shape.x0 + shape.w / 2.0, mz = shape.z0 + shape.d / 2.0;
    for (const Area& a : tile.areas) {
        if ((a.kind == AreaKind::residential || a.kind == AreaKind::commercial || a.kind == AreaKind::industrial || a.kind == AreaKind::school || a.kind == AreaKind::hospital || a.kind == AreaKind::railway_land) && holds(a.outline, mx, mz)) {
            ground = a.kind;
        }
    }
    const bool lives = any_of(sort, {"apartments", "residential", "dormitory", "flats"}), stays = any_of(sort, {"hotel", "hostel"});
    const bool trades = !units.empty() || any_of(sort, {"retail", "shop", "supermarket", "commercial", "kiosk", "restaurant", "pub"});

    if (sort == "roof" && high < 12) {
        l.style = Style::shed;  // a canopy: a roof on posts, open all round
        l.wall = {{"white_concrete", 1}}, l.trim = brand_colour(tile, mx, mz), l.roof = "light_gray_concrete", l.floor = "smooth_stone";
        l.windows = Windows::none, l.open_sides = true, l.parapet = false;
        l.storey = l.ground = 100;
        l.use_ground = l.use_upper = Use::empty;
        return l;
    }
    if (is_mall(b, area)) {
        l.style = Style::big_box;
        l.wall = {{rng.chance(0.5) ? "white_concrete" : "light_gray_concrete", 1}}, l.trim = "smooth_sandstone";
        l.windows = Windows::none, l.bay = 8, l.pilasters = true;
        l.storey = l.ground = 100;
        l.use_ground = l.use_upper = Use::mall, l.shops = true, l.floor = "polished_diorite";
    } else if (any_of(sort, {"church", "cathedral", "chapel"})) {
        l.style = Style::church;
        l.wall = rng.chance(0.5) ? kBluestone : rng.of(kBricks);
        l.trim = "smooth_sandstone", l.trim_family = "smooth_sandstone";
        l.windows = Windows::lancet, l.bay = 5, l.wide = 2, l.glass = "yellow_stained_glass";
        l.storey = 100, l.ground = 100;
        l.parapet = false, l.roof_kind = RoofKind::gabled, l.roof = "deepslate_tiles", l.roof_slab = "deepslate_tile_slab";
        l.use_ground = Use::church, l.pilasters = true;
        if (!is_christian(tile, b) && !b.name.empty()) {
            // Other faiths' halls: plain light walls, no pointed windows, no pews.
            l.style = Style::civic, l.wall = kRender[0], l.trim_family = l.trim = "smooth_quartz", l.windows = Windows::arched, l.glass = "light_blue_stained_glass";
            l.roof_kind = RoofKind::hipped, l.use_ground = Use::lobby, l.pilasters = false;
        }
    } else if (any_of(sort, {"parking", "carport"}) && high > 5) {
        l.style = Style::car_park;
        l.windows = Windows::loft, l.glass = "air", l.wall = {{"light_gray_concrete", 1}}, l.bay = 6, l.wide = 5;
        l.storey = 3.2, l.ground = 4;
        l.use_ground = l.use_upper = Use::parking;
    } else if (any_of(sort, {"school", "university", "college", "kindergarten", "hospital"}) || ((ground == AreaKind::school || ground == AreaKind::hospital) && high < 40 && area > 60)) {
        l.style = Style::school;
        l.wall = rng.of(kBricks);
        l.bands = rng.chance(0.4), l.windows = Windows::bands, l.bay = 6, l.wide = 5, l.glass = "light_blue_stained_glass";
        l.storey = 4, l.ground = 4;
        l.use_ground = l.use_upper = Use::school;
        if (high < 9 && area < 900) {
            l.parapet = false, l.roof_kind = RoofKind::hipped;
        }
    } else if (any_of(sort, {"train_station", "station", "transportation"})) {
        l.style = Style::station;
        l.wall = rng.of(kBricks);
        l.windows = Windows::arched, l.bay = 5, l.wide = 3, l.cornice = true;
        l.ground = 5, l.use_ground = Use::station;
        l.parapet = high > 6, l.roof_kind = high > 6 ? RoofKind::flat : RoofKind::hipped;
    } else if (any_of(sort, {"civic", "public", "government", "town_hall", "museum", "library", "courthouse", "stadium", "grandstand", "theatre"})) {
        l.style = Style::civic;
        l.wall = kRender[static_cast<std::size_t>(rng.pick(0, 1))];
        l.trim = "smooth_quartz";
        l.windows = Windows::arched, l.bay = 5, l.wide = 2, l.cornice = true, l.pilasters = true;
        l.storey = 5.5, l.ground = 6;
        l.use_ground = Use::lobby, l.use_upper = Use::office;
    } else if (high >= 42) {
        if (lives || stays || (!any_of(sort, {"office", "commercial"}) && rng.chance(0.4))) {
            concrete_tower(l, rng);
            l.balconies = stays ? Balconies::none : rng.chance(0.6) ? Balconies::some : Balconies::all;
            l.use_upper = stays ? Use::hotel : Use::flats;
        } else {
            rng.chance(0.62) ? glass_tower(l, rng) : concrete_tower(l, rng);
        }
        l.use_ground = trades && units.size() > 1 ? Use::shops : Use::lobby;
        l.shops = l.use_ground == Use::shops;
        l.plant = high > 70 ? 6 : 4;
    } else if (any_of(sort, {"warehouse", "industrial", "hangar", "manufacture", "factory", "supermarket"}) || (ground == AreaKind::industrial && high < 20) || (area > 1500 && high < 13)) {
        l.style = area < 900 && high > 7 && rng.chance(0.6) ? Style::warehouse_brick : Style::big_box;
        if (l.style == Style::warehouse_brick) {
            l.wall = rng.chance(0.3) ? kBluestone : rng.of(kBricks);
            l.windows = Windows::arched, l.bay = 5, l.wide = 3, l.storey = 4.5, l.ground = 5, l.pilasters = true;
            l.use_ground = Use::warehouse, l.use_upper = Use::office;
        } else {
            static const std::array<Mixed, 5> kSheet{{{{"light_gray_concrete", 1}}, {{"white_concrete", 1}}, {{"smooth_stone", 1}}, {{"light_blue_terracotta", 1}}, {{"sandstone", 1}}}};
            l.wall = rng.of(kSheet);
            l.windows = Windows::none, l.storey = 100, l.ground = 100;
            l.bay = 6, l.pilasters = true, l.trim = "gray_concrete";
            l.use_ground = trades ? Use::hall_shop : Use::warehouse;
            l.shops = trades;
        }
    } else if (area < 45 && high < 5) {
        l.style = Style::shed;
        l.wall = {{rng.chance(0.5) ? "light_gray_concrete" : rng.chance(0.5) ? "spruce_planks" : "green_terracotta", 1}};
        l.windows = Windows::none;
        l.parapet = false, l.roof_kind = RoofKind::gabled;
        l.storey = l.ground = 100;
        l.use_ground = area > 12 ? Use::warehouse : Use::empty;
    } else if (high >= 14) {
        const bool narrow = std::min(shape.w, shape.d) < 26;
        if (lives || stays) {
            concrete_tower(l, rng);
            l.style = Style::flats, l.ground = 5;
            if (rng.chance(0.4)) {
                l.wall = rng.of(kBricks);
            }
            l.balconies = stays ? Balconies::none : Balconies::all;
            l.use_ground = trades ? Use::shops : Use::lobby, l.use_upper = stays ? Use::hotel : Use::flats;
            l.shops = trades;
        } else if (rng.chance(narrow ? 0.6 : 0.35)) {
            victorian(l, rng);
        } else {
            rng.chance(0.35) ? glass_tower(l, rng) : concrete_tower(l, rng);
            l.style = Style::office, l.ground = 5;
            l.shops = trades || rng.chance(0.5);
            l.use_ground = l.shops ? Use::shops : Use::lobby;
        }
        l.plant = l.style == Style::victorian || high < 20 ? 0 : 3;
    } else if (trades || ground == AreaKind::commercial) {
        // The old shopping streets lie within some kilometres of the city; further out the shops are younger.
        const double out = std::hypot(mx, mz);
        rng.chance(out < 5000 ? 0.75 : out < 9000 ? 0.5 : 0.2) ? victorian(l, rng) : strip_shop(l, rng);
    } else if (sort == "terrace" || (shared_walls > 0.22 && area < 260)) {
        l.style = Style::terrace;
        // Bare brick, painted render or bluestone; the mouldings seldom in white.
        static constexpr std::array<const char*, 6> kMouldings{"smooth_sandstone", "polished_diorite", "smooth_quartz", "polished_andesite", "stone_brick", "polished_granite"};
        l.wall = rng.chance(0.3) ? rng.of(kRender) : rng.chance(0.15) ? kBluestone : rng.of(kBricks);
        l.trim_family = rng.of(kMouldings);
        l.trim = l.trim_family == "stone_brick" ? "stone_bricks" : l.trim_family;
        l.windows = Windows::sash, l.glass = "light_gray_stained_glass", l.bay = 4, l.wide = 2;
        l.storey = 4, l.ground = 4;
        l.lace = true, l.veranda = true, l.pediment = true, l.cornice = true;
        l.use_ground = Use::home_ground, l.use_upper = Use::home_upper;
        l.wood = "dark_oak", l.floor = "spruce_planks", l.step = "spruce", l.partition = "white_terracotta";
    } else if (high > 8.5 && area > 260) {
        l.style = Style::flats;  // the brick walk-ups of the sixties
        l.wall = rng.of(kBricks);
        l.windows = Windows::wide, l.bay = 5, l.wide = 3, l.glass = "glass", l.storey = 3.6, l.ground = 4;
        l.roof_kind = RoofKind::hipped, l.parapet = false, l.roof = "terracotta", l.roof_slab = "brick_slab";
        l.balconies = Balconies::some;
        l.use_ground = l.use_upper = Use::flats;
    } else {
        house(l, rng, rng.chance(0.6));
    }
    if (b.roof != RoofKind::unknown && !any_of(sort, {"church"}) && high < 25) {
        l.roof_kind = b.roof;
        l.parapet = b.roof == RoofKind::flat;
    }
    if (l.style == Style::victorian || l.style == Style::terrace) {
        l.roof_kind = RoofKind::flat, l.parapet = true;  // the street sees the parapet whatever lies behind it
    }
    if (l.roof == Look{}.roof) {
        // Membrane, gravel, concrete: seen from above no two neighbours have the same.
        static constexpr std::array<std::string_view, 5> kRoofs{"light_gray_concrete", "gray_concrete", "stone", "andesite", "smooth_stone"};
        l.roof = kRoofs[static_cast<std::size_t>(hash_at(seed, 3, 5, 7) % kRoofs.size())];
    }
    return l;
}

}  // namespace real::built
