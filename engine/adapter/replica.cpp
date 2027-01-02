#include "engine/adapter/replica.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/base/log.hpp"
#include "engine/view/coverings.hpp"
#include "engine/view/grain.hpp"
#include "render/looks.hpp"

namespace replica {

using engine::ByteReader;
using engine::ByteWriter;
using engine::Int3;
using engine::Region;

static_assert(engine::kEmpty == air && engine::kUnknown == untouched, "the numbers are taken over as they are");

namespace {

// The land and the pictures of the row each have an Appearance, on threads of their own, and all meet the same trouble.
void tell_once(const std::string& sentence) {
    static std::mutex mutex;
    static std::set<std::string> told;
    const std::scoped_lock lock(mutex);
    if (told.insert(sentence).second) {
        engine::log_warning("colours", "{}", sentence);  // the terminal shows it too
    }
}

void write_side(ByteWriter& out, const SignSide& side) {
    for (const std::string& line : side.lines) {
        out.text(line);
    }
    out.number(static_cast<std::uint8_t>(side.ink));
    out.number(static_cast<std::uint8_t>(side.glowing ? 1 : 0));
}

Dye read_dye(ByteReader& in) {
    const auto dye = in.number<std::uint8_t>();
    if (dye >= kDyes) {
        throw std::runtime_error("there is no such dye");
    }
    return static_cast<Dye>(dye);
}

SignSide read_side(ByteReader& in) {
    SignSide side;
    for (std::string& line : side.lines) {
        line = in.text();
    }
    side.ink = read_dye(in);
    side.glowing = in.number<std::uint8_t>() != 0;
    return side;
}

// The first byte is the place of the kind in `Extra`: 0 a sign, 1 a banner, 2 a book.
engine::Bytes to_bytes(const Extra& extra) {
    ByteWriter out;
    out.number(static_cast<std::uint8_t>(extra.index()));
    if (const auto* sign = std::get_if<SignText>(&extra)) {
        write_side(out, sign->front);
        write_side(out, sign->back);
    } else if (const auto* cloth = std::get_if<BannerCloth>(&extra)) {
        out.number(static_cast<std::uint8_t>(cloth->patterns.size()));
        for (const BannerPattern& pattern : cloth->patterns) {
            out.text(pattern.shape);
            out.number(static_cast<std::uint8_t>(pattern.colour));
        }
    } else if (const auto* book = std::get_if<Book>(&extra)) {
        out.text(book->title);
        out.text(book->author);
        out.number(static_cast<std::uint8_t>(book->pages.size()));
        for (const std::string& page : book->pages) {
            out.text(page);
        }
    }
    return out.take();
}

Extra to_extra(engine::ByteView bytes) {
    ByteReader in(bytes);
    Extra extra;
    switch (in.number<std::uint8_t>()) {
        case 0: {
            SignText sign;
            sign.front = read_side(in);
            sign.back = read_side(in);
            extra = std::move(sign);
            break;
        }
        case 1: {
            BannerCloth cloth;
            for (auto left = in.number<std::uint8_t>(); left > 0; --left) {
                BannerPattern& pattern = cloth.patterns.emplace_back();
                pattern.shape = in.text();
                pattern.colour = read_dye(in);
            }
            extra = std::move(cloth);
            break;
        }
        case 2: {
            Book book;
            book.title = in.text();
            book.author = in.text();
            for (auto left = in.number<std::uint8_t>(); left > 0; --left) {
                book.pages.emplace_back(in.text());
            }
            extra = std::move(book);
            break;
        }
        default: throw std::runtime_error("a note is of no known kind");
    }
    if (in.left() != 0) {
        throw std::runtime_error("a note is too long");
    }
    return extra;
}

// Calls visit(cells of the grid's section, first place in the engine's section) for the up to eight sections of 16 blocks
// that make up one of 32.
template <typename AnyGrid, typename Visit>
void each_part(AnyGrid& grid, Int3 section, Visit visit) {
    const Vec3 origin = grid.origin_section(), count = grid.sections();
    for (int part = 0; part < 8; ++part) {
        const Int3 corner{part & 1, part >> 1 & 1, part >> 2};
        const Int3 from = section * 2 + corner - Int3{origin.x, origin.y, origin.z};
        if (from.x >= 0 && from.y >= 0 && from.z >= 0 && from.x < count.x && from.y < count.y && from.z < count.z) {
            visit(grid.section(from.x, from.y, from.z), corner * section_edge);
        }
    }
}

// Both sides keep rows along x together, so whole rows are copied. visit(place in the grid's section, in the engine's).
template <typename Copy>
void each_row(Int3 corner, Copy copy) {
    for (int y = 0; y < section_edge; ++y) {
        for (int z = 0; z < section_edge; ++z) {
            copy(static_cast<std::size_t>(y << 8 | z << 4), engine::cell_index(corner.x, corner.y + y, corner.z + z));
        }
    }
}

// Of what one sees through as holes rather than as a tint. Plants are only boxes so far, and holes make them look less so.
bool has_holes(std::string_view name) {
    constexpr std::string_view kEnds[]{"_leaves", "_bars", "grass", "fern", "bush", "sapling", "vine", "ladder", "scaffolding", "cobweb", "chain"};
    return std::ranges::any_of(kEnds, [&](std::string_view end) { return name.ends_with(end); });
}

// The renderer's boxes have odd sizes such as 0.44. In sixteenths they come out as the game's own, which are whole pixels
// of its 16 x 16 pictures. Nothing gets thinner than one.
engine::Box in_sixteenths(const Aabb& box) {
    engine::Box out;
    for (std::size_t i = 0; i < 3; ++i) {
        const int low = std::clamp(static_cast<int>(std::lround(box.low[i] * engine::kFine)), 0, engine::kFine - 1);
        const int high = std::clamp(static_cast<int>(std::lround(box.high[i] * engine::kFine)), low + 1, engine::kFine);
        out.low[i] = static_cast<std::uint8_t>(low);
        out.high[i] = static_cast<std::uint8_t>(high);
    }
    return out;
}

}  // namespace

Region region_of(const World& world, engine::Jobs& jobs) {
    Region region;
    region.low = {world.x0(), world.bottom(), world.z0()};
    region.high = {world.x0() + region_size, world.top(), world.z0() + region_size};
    region.names.assign(world.palette().states().begin(), world.palette().states().end());
    const engine::Box3 box = region.box();
    region.sections.resize(box.size());
    jobs.for_each(box.size(), [&](std::size_t i) {
        thread_local engine::Cells cells;
        cells.fill(engine::kEmpty);
        each_part(world.grid(), box.place(i), [&](ConstSection from, Int3 corner) {
            each_row(corner, [&](std::size_t a, std::size_t b) { std::copy_n(from.begin() + static_cast<std::ptrdiff_t>(a), section_edge, cells.begin() + static_cast<std::ptrdiff_t>(b)); });
        });
        region.sections[i] = engine::PackedSection::pack(cells);
    });
    for (const PlacedExtra& extra : extras_of(world)) {
        region.notes.push_back({{extra.at.x, extra.at.y, extra.at.z}, to_bytes(extra.what)});
    }
    return region;
}

Restored restore(const Region& region) {
    const Int3 size = region.high - region.low;
    for (const int value : {region.low.x, region.low.y, region.low.z, size.x, size.y, size.z}) {
        if (value % section_edge != 0) {
            throw std::runtime_error("the region is not made of whole Minecraft sections");
        }
    }
    const auto sections = [](Int3 v) { return Vec3{v.x / section_edge, v.y / section_edge, v.z / section_edge}; };
    Restored out{Palette(), Grid(sections(size), sections(region.low)), {}};
    for (std::size_t i = 0; i < region.names.size(); ++i) {
        if (out.palette.add(region.names[i]) != i) {
            throw std::runtime_error("the region names a block state twice, or does not begin with air");
        }
    }
    const engine::Box3 box = region.box();
    engine::Cells cells;
    for (std::size_t i = 0; i < box.size(); ++i) {
        region.sections[i].unpack(cells);
        each_part(out.grid, box.place(i), [&](Section to, Int3 corner) {
            each_row(corner, [&](std::size_t a, std::size_t b) { std::copy_n(cells.begin() + static_cast<std::ptrdiff_t>(b), section_edge, to.begin() + static_cast<std::ptrdiff_t>(a)); });
        });
    }
    for (const engine::Note& note : region.notes) {
        out.extras.push_back({{note.at.x, note.at.y, note.at.z}, to_extra(note.what)});
    }
    return out;
}

// What the map paves its roads with, and what it lays its tram tracks in. Half of a road lies half a block higher or lower.
constexpr std::array<std::string_view, 4> kRoad{"minecraft:gray_concrete", "minecraft:gray_concrete_slab", "minecraft:tuff", "minecraft:tuff_slab"};
constexpr std::array<std::string_view, 2> kPaint{"minecraft:white_concrete", "minecraft:white_concrete_slab"};  // the lines on them
enum Pattern : std::uint8_t { kPlain, kAsphalt, kWorn, kBricks, kStones, kPlanks, kConcrete, kPlaster };  // counted as RegionFolder::patterns() lists them
// The names say what a block is made of, whatever its shape and colour: "minecraft:red_sandstone_stairs".
Pattern pattern_of(std::string_view name) {
    const auto has = [&](std::string_view part) { return name.contains(part); };
    if (has("powder") || has("glazed") || has("ore") || has("button") || has("plate") || has("grindstone") || has("glowstone") || has("redstone") || has("dripstone") || has("lodestone")) {
        return kPlain;
    }
    if (has("concrete")) {
        return kConcrete;
    }
    if (has("terracotta")) {
        return kPlaster;
    }
    if (has("brick")) {
        return has("stone") || has("slate") || has("tuff") ? kStones : kBricks;
    }
    if (has("stone") || has("andesite") || has("diorite") || has("granite") || has("quartz") || has("polished_tuff") || has("polished_deepslate")) {
        return kStones;
    }
    return has("planks") || ((has("_slab") || has("_stairs")) && (has("oak") || has("spruce") || has("birch") || has("acacia") || has("jungle") || has("mangrove") || has("cherry"))) ? kPlanks : kPlain;
}
Pattern pattern_on_top(std::string_view name) {  // roads: walls are made of the same
    return std::ranges::contains(kRoad, name) ? kAsphalt : std::ranges::contains(kPaint, name) ? kWorn : pattern_of(name);
}

std::uint16_t Appearance::material(const engine::Material& wanted) {
    const auto found = std::ranges::find(materials_, wanted);  // a few hundred at most
    if (found == materials_.end()) {
        if (materials_.size() > 0xffff) {
            throw std::length_error("too many materials");
        }
        materials_.push_back(wanted);
        return static_cast<std::uint16_t>(materials_.size() - 1);
    }
    return static_cast<std::uint16_t>(found - materials_.begin());
}

std::vector<engine::Look> Appearance::looks_of(std::span<const std::string> names) {
    Palette palette;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (palette.add(names[i]) != i) {
            throw std::runtime_error("the names of the block states do not begin with air, or one is there twice");
        }
    }
    if (!colours_) {
        try {
            colours_ = std::make_shared<ColourTable>(path_);
            if (!colours_->trouble.empty()) {
                tell_once(colours_->trouble);
            }
        } catch (const std::runtime_error& error) {  // better one colour than no world
            tell_once(std::string(error.what()) + ". All blocks are drawn grey until the next start");
            colours_ = std::make_shared<ColourTable>();
            colours_->others = Colour{0.35F, 0.35F, 0.35F};
        }
    }
    std::vector<engine::Look> out;
    std::map<std::string, std::uint16_t, std::less<>> bodies;  // all states of one block are of one body
    for (const ::Look& from : ::looks_of(palette, *colours_)) {
        const std::string& state = names[out.size()];
        const std::string name = state.substr(0, state.find('['));
        const bool water = name == "minecraft:water";
        const auto same_but = [&](Colour colour) { return engine::Material{.red = colour.r, .green = colour.g, .blue = colour.b, .opacity = from.opacity, .glows = from.glows, .water = static_cast<std::uint8_t>(water ? 1 : 0)}; };
        engine::Look& to = out.emplace_back();
        to.empty = from.empty;
        to.light = from.glows ? 14 : 0;
        to.body = bodies.try_emplace(name, static_cast<std::uint16_t>(bodies.size())).first->second;
        engine::Material side = same_but(from.side);
        side.pattern = pattern_of(name);
        to.material.fill(material(side));
        engine::Material top = same_but(from.top);
        top.pattern = pattern_on_top(name);
        to.material[engine::index_of(engine::Side::up)] = material(top);
        to.layer = water ? engine::Layer::water : from.opacity < 1 ? engine::Layer::see_through : has_holes(name) ? engine::Layer::cut_out : engine::Layer::solid;
        to.fills_under_itself = water;
        if (!from.full) {
            std::ranges::transform(from.boxes, std::back_inserter(to.boxes), in_sixteenths);
        }
    }
    return out;
}

// Stones of a centimetre and a half, as in the roads of Melbourne; and the same ones under a coat of paint.
engine::Patterns RegionFolder::patterns() {
    constexpr std::array<engine::Grain, 2> kGrains{{{.stones = 270, .uneven = 0.35F, .gaps = 0.4F, .spots = 0.12F}, {.stones = 270, .uneven = 0.12F, .gaps = 0.3F, .spots = 0.15F}}};
    constexpr std::array kCoverings{engine::make_bricks, engine::make_stones, engine::make_planks, engine::make_concrete, engine::make_plaster};
    std::array<engine::Patterns, kGrains.size() + kCoverings.size()> each;
    engine::Jobs jobs;  // of its own, for this once: the first picture waits for it
    jobs.for_each(each.size(), [&](std::size_t i) {
        if (i < kGrains.size()) {
            engine::add_level(each[i], engine::make_grain(kGrains[i]));
        } else {
            engine::add_as_pattern(each[i], kCoverings[i - kGrains.size()]());
        }
    });
    engine::Patterns out;
    for (engine::Patterns& one : each) {
        out.images.push_back(std::move(one.images[0]));
        out.reliefs.push_back(std::move(one.reliefs[0]));
    }
    return out;
}

// The Yarra: brown with clay, so that one sees no further than about a metre into it, and calm. The map knows only one sort of water.
std::vector<engine::Water> RegionFolder::waters() { return {{.red = 0.055F, .green = 0.075F, .blue = 0.06F, .sees = 1.2F, .rough = 0.09F, .wind_east = 2.5F, .wind_south = 1.2F}}; }

std::optional<engine::Region> RegionFolder::load(int x, int z) {
    const std::filesystem::path file = folder_ / (std::to_string(x) + "_" + std::to_string(z) + ".vox");
    if (!std::filesystem::exists(file)) {
        return std::nullopt;
    }
    engine::Region region = engine::load_region(file);
    check_names(region.names);
    return region;
}

// One table holds the looks of all regions. So names that cannot be in it are refused here, together with their region, or
// every region that comes later would be refused because of them.
void RegionFolder::check_names(std::span<const std::string> names) {
    constexpr std::size_t kMostNames = 50'000;  // Minecraft has about 30,000 states of blocks
    if (names.empty() || names[0] != Palette().states()[0]) {
        throw std::runtime_error("its names do not begin with air");
    }
    for (const std::string& name : names) {
        const auto plain = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || std::string_view("_-./:=,[]").contains(c); };
        if (name.empty() || name.size() > 500 || !std::ranges::all_of(name, plain)) {
            throw std::runtime_error("a name in it is not the name of a block");
        }
    }
    const std::scoped_lock lock(mutex_);
    std::vector<std::string_view> fresh;
    for (const std::string& name : names) {
        if (!names_.contains(name)) {
            fresh.push_back(name);
        }
    }
    if (names_.size() + fresh.size() > kMostNames) {
        throw std::runtime_error("it brings too many names of blocks");
    }
    names_.insert(fresh.begin(), fresh.end());
}

}  // namespace replica
