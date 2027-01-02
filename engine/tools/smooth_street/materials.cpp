// Puts the materials of the street into a renderer: see looks.hpp.
#include <algorithm>
#include <array>
#include <atomic>
#include <optional>
#include <thread>
#include <vector>

#include "engine/tools/smooth_street/looks.hpp"
#include "engine/tools/smooth_street/palette.hpp"

namespace street {

namespace {

// Which scan goes with which cover. `whole`: it takes the place of what the program paints; else it only gives that its grain.
struct Scanned {
    Cover cover;
    std::string_view scan;
    bool whole;
    int times = 1;            // it fits so many times into the cover, if not whole
    float strength = 0.8F;    // of its bumps
};
constexpr std::array<Scanned, 12> kScanned{{{Cover::grainy, "beige_wall_002", false}, {Cover::courses, "beige_wall_002", false}, {Cover::bricks, "factory_brick", true}, {Cover::blocks, "sandstone_blocks_08", true}, {Cover::slabs, "concrete_floor_worn_001", false, 1, 1},
                                             {Cover::flags, "concrete_wall_008", false, 1, 1}, {Cover::asphalt, "tarred_gravel", true}, {Cover::bed, "concrete_floor_worn_001", true}, {Cover::gravel, "gravel_floor", true}, {Cover::grass, "leafy_grass", true}, {Cover::bark, "bark_platanus", false, 1, 0.5F},
                                             {Cover::iron, "metal_plate", true}}};

const Scanned* scanned_for(Cover cover) {
    const auto found = std::ranges::find(kScanned, cover, &Scanned::cover);
    return found == kScanned.end() ? nullptr : &*found;
}

std::uint8_t byte_of(float part) {
    const float up = std::clamp(part, 0.0F, 1.0F) * 255 + 0.5F;
    return static_cast<std::uint8_t>(up);
}

// A scan's colours as parts of their mean, so that the material's own colour stays what it was chosen to be.
engine::Image evened(const Scan& scan) {
    constexpr float kMean = 0.9F;
    engine::Image out{scan.edge, scan.edge, scan.colour};
    for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
        for (std::size_t k = 0; k < 3; ++k) {
            out.rgba[i + k] = byte_of(static_cast<float>(out.rgba[i + k]) / 255 / scan.mean[k] * kMean);
        }
    }
    return out;
}
engine::Image grained(const engine::Image& image, const Scan& scan, int times) {
    engine::Image out = image;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const auto by = scan.detail((static_cast<float>(x) + 0.5F) / static_cast<float>(image.width) * static_cast<float>(times), (static_cast<float>(y) + 0.5F) / static_cast<float>(image.height) * static_cast<float>(times));
            for (std::size_t k = 0; k < 3; ++k) {
                std::uint8_t& c = out.rgba[static_cast<std::size_t>(y * image.width + x) * 4 + k];
                c = byte_of(static_cast<float>(c) / 255 * by[k]);
            }
        }
    }
    return out;
}
engine::NumberImage arm_of(const Scan& scan) { return {.width = scan.edge, .height = scan.edge, .rgba = scan.arm}; }
engine::NumberImage arm_of(const engine::Relief& relief) {
    engine::NumberImage out{.width = relief.width, .height = relief.height, .rgba = {}};
    out.rgba.reserve(relief.points.size());
    for (std::size_t i = 0; i + 3 < relief.points.size(); i += 4) {
        out.rgba.insert(out.rgba.end(), {255, relief.points[i + 3], 0, 255});
    }
    return out;
}

}  // namespace

void Looks::keep_scanned(Papers& to, Cover cover, const engine::Covering* made, const Scans& scans) {
    const Scanned* const how = scanned_for(cover);
    const Scan* const scan = how == nullptr ? nullptr : scans.find(how->scan);
    if (scan == nullptr) {
        to.colour = renderer_.keep(made->image), to.relief = renderer_.keep(made->relief);
        return;
    }
    if (how->whole) {
        to.colour = renderer_.keep(evened(*scan)), to.normals = renderer_.keep(normals_of(*scan)), to.arm = renderer_.keep(arm_of(*scan));
        to.times = metres_of(cover) / scan->metres;
        return;
    }
    const Scan fine = smaller(*scan, made->image.width / how->times);
    to.colour = renderer_.keep(grained(made->image, fine, how->times)), to.normals = renderer_.keep(normals_of(made->relief, &fine, how->times, how->strength)), to.arm = renderer_.keep(arm_of(made->relief));
}

Looks::Looks(engine::Renderer& renderer, const Weather& weather, const Scans& scans, const std::vector<GroundPicture>& ground) : renderer_(renderer) {
    // Each is worked out by itself, so they are shared out among a few threads.
    constexpr std::size_t kThreads = 4;
    std::array<engine::Covering, kCovers> made;
    std::array<Lived, kCovers> lived;
    {
        std::atomic<std::size_t> next = 0;
        std::vector<std::jthread> threads;
        threads.reserve(kThreads);
        for (std::size_t t = 0; t < kThreads; ++t) {
            threads.emplace_back([&] {
                for (std::size_t i = next++; i < kCovers; i = next++) {
                    const auto cover = static_cast<Cover>(i);
                    if (has_rooms(cover)) {
                        lived[i] = make_rooms(cover);
                    } else if (const Scanned* const how = scanned_for(cover); how == nullptr || !how->whole || scans.find(how->scan) == nullptr) {
                        made[i] = make(cover);
                    }
                }
            });
        }
    }
    for (std::size_t i = 0; i < kCovers; ++i) {
        if (has_rooms(static_cast<Cover>(i))) {
            papers_[i].colour = renderer_.keep(lived[i].seen), papers_[i].glow = renderer_.keep(lived[i].glows);
        } else {
            keep_scanned(papers_[i], static_cast<Cover>(i), &made[i], scans);
        }
    }
    puddles_ = renderer_.keep(make_puddles());
    paint_palette(weather);
    for (std::size_t i = 0; i < kStuffs; ++i) {
        materials_[i] = renderer_.keep(whole(static_cast<Stuff>(i), weather));
    }
    for (const GroundPicture& one : ground) {
        Tile& tile = tiles_[one.tile];
        tile.colour = renderer_.keep(one.colour), tile.arm = renderer_.keep(one.arm);
        for (const Stuff stuff : {Stuff::asphalt, Stuff::tram_bed, Stuff::bluestone, Stuff::kerb, Stuff::paving}) {
            tile.materials[stuff] = renderer_.keep(whole(stuff, weather, one.tile, tile));
        }
    }
}
Looks::~Looks() {
    std::ranges::for_each(materials_, [&](engine::MaterialId id) { renderer_.forget(id); });
    const auto forget = [&](engine::TextureId id) {
        if (id != engine::TextureId{}) {
            renderer_.forget(id);
        }
    };
    for (const Papers& one : papers_) {
        forget(one.colour), forget(one.relief), forget(one.glow), forget(one.normals), forget(one.arm);
    }
    for (const auto& [number, tile] : tiles_) {
        std::ranges::for_each(tile.materials, [&](const auto& one) { renderer_.forget(one.second); });
        forget(tile.colour), forget(tile.arm);
    }
    forget(puddles_), forget(palette_.colour), forget(palette_.glow), forget(palette_.arm);
}

engine::MaterialId Looks::material(Stuff stuff, int tile) const {
    if (const auto found = tiles_.find(tile); found != tiles_.end()) {
        if (const auto own = found->second.materials.find(stuff); own != found->second.materials.end()) {
            return own->second;
        }
    }
    return material(stuff);
}

void Looks::paint_palette(const Weather& weather) {
    const PalettePictures made = palette_for(weather);
    palette_.colour = renderer_.keep(made.colours), palette_.glow = renderer_.keep(made.glow), palette_.arm = renderer_.keep(made.rough_metal), palette_glows_ = made.glows;
}

void Looks::set(const Weather& weather) {
    const Papers old = palette_;
    paint_palette(weather);
    for (std::size_t i = 0; i < kStuffs; ++i) {
        renderer_.change(materials_[i], whole(static_cast<Stuff>(i), weather));
    }
    for (const auto& [number, tile] : tiles_) {
        for (const auto& [stuff, material] : tile.materials) {
            renderer_.change(material, whole(stuff, weather, number, tile));
        }
    }
    for (const engine::TextureId id : {old.colour, old.glow, old.arm}) {
        renderer_.forget(id);
    }
}

engine::SurfaceMaterial Looks::whole(Stuff stuff, const Weather& weather) const {
    if (stuff == Stuff::palette) {
        engine::SurfaceMaterial all;
        engine::SurfaceMaps<engine::TextureId>& maps = all.maps.emplace();
        maps.colour.picture = palette_.colour, maps.rough_metal.picture = palette_.arm, maps.glow.picture = palette_.glow, maps.glows = {palette_glows_, palette_glows_, palette_glows_};
        return all;
    }
    const StuffLook& look = look_of(stuff);
    const Papers& papers = papers_[static_cast<std::size_t>(look.cover)];
    engine::SurfaceMaterial out{.surface = surface_of(stuff, weather), .colour = papers.colour, .relief = papers.relief};
    const bool wet = weather.wet && look.lies_open && look.metal == 0;
    if (papers.normals == engine::TextureId{} && !has_rooms(look.cover) && !wet && !look.veil && look.holes == 0) {
        return out;
    }
    engine::SurfaceMaps<engine::TextureId>& maps = out.maps.emplace();
    const std::array<float, 6> scaled{papers.times, 0, 0, 0, papers.times, 0};
    maps.colour = {.picture = papers.colour, .moved = scaled}, maps.glow.picture = papers.glow;
    maps.normals = {.picture = papers.normals, .moved = scaled}, maps.rough_metal = {.picture = papers.arm, .moved = scaled}, maps.shade = maps.rough_metal;
    maps.rough = out.surface.rough, maps.metal = look.metal, maps.glows = out.surface.shines;
    if (look.holes > 0) {
        maps.alpha = engine::SurfaceAlpha::cut, maps.cut_at = look.holes, maps.both_sides = true;
    }
    if (look.veil) {
        maps.alpha = engine::SurfaceAlpha::mixed;
    }
    if (wet) {
        // Where the puddles are says a picture of their own, which is far wider. Water stands in the pores and makes it smooth, so the bumps are left out.
        const float by = metres_of(look.cover) / kPuddlesWide;
        maps.rough_metal = {.picture = puddles_, .moved = {by, 0, 0, 0, by, 0}}, maps.normals = {}, maps.shade = {};
        maps.rough = 1, maps.metal = 0;
    }
    return out;
}

engine::SurfaceMaterial Looks::whole(Stuff stuff, const Weather& weather, int number, const Tile& tile) const {
    engine::SurfaceMaterial out = whole(stuff, weather);
    const float darker = weather.wet ? 0.45F : 1.0F;
    out.surface.red = out.surface.green = out.surface.blue = darker;
    if (!out.maps) {
        out.maps.emplace();
    }
    // From the places on the cover's picture to those on the tile's own.
    const Point corner = corner_of_tile(number);
    const double metres = static_cast<double>(metres_of(stuff));
    const auto by = static_cast<float>(metres / kTileWide);
    const std::array<float, 6> moved{by, 0, static_cast<float>(-corner.x / kTileWide), 0, by, static_cast<float>(-corner.z / kTileWide)};
    out.colour = tile.colour;
    out.maps->colour = {.picture = tile.colour, .moved = moved, .across = engine::PictureEdge::ends, .down = engine::PictureEdge::ends};
    if (!weather.wet) {
        out.maps->rough_metal = {.picture = tile.arm, .moved = moved, .across = engine::PictureEdge::ends, .down = engine::PictureEdge::ends};
        out.maps->shade = {};
        out.maps->rough = 1, out.maps->metal = 0;
        out.maps->normal_scale = stuff == Stuff::asphalt ? 2.0F : 1.0F;
    }
    return out;
}

}  // namespace street
