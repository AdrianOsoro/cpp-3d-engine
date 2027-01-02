#include "engine/tools/smooth_street/folk.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

#include "engine/animation/clip.hpp"
#include "engine/animation/pace.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/smooth_street/kept_model.hpp"
#include "engine/tools/smooth_street/one_piece.hpp"
#include "engine/tools/smooth_street/sight.hpp"

namespace street {

namespace {

// Clothes are dyed by multiplying their picture; most people here wear black, grey and blue. Above 1 a dark picture gets lighter.
constexpr std::array<std::array<float, 3>, 14> kDyes{{{1, 1, 1}, {0.10F, 0.10F, 0.11F}, {0.35F, 0.36F, 0.40F}, {0.14F, 0.18F, 0.32F}, {0.55F, 0.20F, 0.16F}, {0.62F, 0.58F, 0.48F}, {0.20F, 0.28F, 0.20F}, {0.75F, 0.77F, 0.80F}, {0.30F, 0.20F, 0.14F}, {0.28F, 0.42F, 0.60F}, {1.25F, 1.22F, 1.15F}, {0.62F, 0.44F, 0.16F}, {0.34F, 0.16F, 0.26F}, {0.16F, 0.34F, 0.34F}}};

bool has_any(const std::string& stuff, std::initializer_list<const char*> words) {
    return std::ranges::any_of(words, [&](const char* word) { return stuff.contains(word); });
}
bool is_cloth(const std::string& stuff) { return has_any(stuff, {"sweater", "pants", "suit", "shirt"}); }
bool is_hair(const std::string& stuff) { return has_any(stuff, {"ponytail", "short0", "bob", "long0", "afro", "braid"}); }
bool is_small(const std::string& stuff) { return has_any(stuff, {"eyebrow", "eyelash", "high-poly"}); }  // too small for a shadow of its own

std::vector<std::filesystem::path> files_in(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> shapes, others;
    for (const auto& one : std::filesystem::directory_iterator(folder)) {
        (one.path().extension() == ".shape" ? shapes : others).push_back(one.path());
    }
    std::vector<std::filesystem::path>& out = shapes.empty() ? others : shapes;
    std::erase_if(out, [](const std::filesystem::path& path) { return path.extension() != ".shape" && path.extension() != ".glb"; });
    std::ranges::sort(out);  // so that the same one goes the same way each time
    return std::move(out);
}
engine::ShapeModel read(const std::filesystem::path& file) { return file.extension() == ".shape" ? engine::load_shape_model(file) : convert::read_gltf(file).model; }

}  // namespace

struct Folk::Figure {
    Figure(engine::Renderer& to, const std::filesystem::path& file) : renderer(to), model(read(file)), kept(to, model), poser(model.skeleton), stance(model.skeleton.rest()), stood(stance) {
        for (const engine::ShapePart& part : model.parts) {
            triangles += part.shape.triangles.size() / 3;
        }
        const auto clip = [&](std::string_view name) {
            const auto found = std::ranges::find(model.clips, name, &engine::Clip::name);
            if (found == model.clips.end()) {
                throw std::runtime_error(file.string() + ": it cannot " + std::string(name));
            }
            return &*found;
        };
        walk = clip("walk"), idle = clip("idle"), wave = clip("wave");
        const std::array soles{model.skeleton.bone("left foot"), model.skeleton.bone("left toes"), model.skeleton.bone("right foot"), model.skeleton.bone("right toes")};
        pace = engine::pace_of(model.skeleton, *walk, soles);
        join();
        model.pictures.clear(), model.packed_pictures.clear(), model.packed_numbers.clear(), model.numbers.clear();  // the renderer has them
    }
    ~Figure() {
        renderer.forget(joined);
        std::ranges::for_each(things, [&](engine::MeshId id) {
            if (id != engine::MeshId{}) {
                renderer.forget(id);
            }
        });
    }
    Figure(const Figure&) = delete;
    Figure& operator=(const Figure&) = delete;

    // For when one does not see an eye any more: all parts as one, and the pictures of each small enough for its square on the one that each person has.
    void join() {
        constexpr int kLarge = 128, kSmall = 64;
        std::vector<Patch> patches;
        for (const engine::ShapePart& part : model.parts) {
            const engine::ShapeMaterial& stuff = model.materials[part.material];
            const engine::PictureUse<engine::ShapePicture> use = stuff.maps ? stuff.maps->colour : engine::PictureUse<engine::ShapePicture>{.picture = {stuff.picture}};
            if (is_small(stuff.name)) {
                continue;
            }
            const int edge = stuff.name.contains("body") || is_cloth(stuff.name) ? kLarge : kSmall;
            patches.push_back({.shape = &part.shape, .levels = &part.levels, .places = use, .edge = edge});
            pictures.push_back(small_picture(model, use.picture, edge));
            holed.push_back(stuff.holes > 0 || (stuff.maps && stuff.maps->alpha != engine::SurfaceAlpha::solid));
        }
        whole = in_one_piece(patches);
        joined = renderer.keep(whole.shape, whole.levels);
        whole.shape = {}, whole.levels = {};
    }

    engine::MeshId thing(Carried what) {  // made when somebody first has it
        engine::MeshId& out = things[static_cast<std::size_t>(what)];
        if (out == engine::MeshId{}) {
            out = renderer.keep(carried_by(model, what));
        }
        return out;
    }

    engine::Renderer& renderer;
    engine::ShapeModel model;
    KeptModel kept;
    Poser poser;
    OnePiece whole;  // its squares alone
    engine::MeshId joined{};
    std::vector<engine::Image> pictures;  // for each square
    std::vector<bool> holed;
    std::array<engine::MeshId, kCarriedKinds> things{};
    std::vector<engine::BonePose> stance, stood;
    const engine::Clip* walk = nullptr;
    const engine::Clip* idle = nullptr;
    const engine::Clip* wave = nullptr;
    float pace = 1.3F;
    std::size_t triangles = 0;
};

Folk::Folk(engine::Renderer& renderer, const std::filesystem::path& folder, std::span<const Passer> people) : renderer_(renderer) {
    for (const std::filesystem::path& file : files_in(folder)) {
        figures_.push_back(std::make_unique<Figure>(renderer, file));
    }
    if (figures_.empty()) {
        throw std::runtime_error(folder.string() + ": nobody is there");
    }
    // Whoever looks like this one should be as far away as can be: so each gets the figure whose nearest twin is the farthest.
    std::vector<std::vector<Vec3>> where(figures_.size());
    people_.reserve(people.size());
    for (const Passer& passer : people) {
        const Vec3 at = stance_of(passer, 0).at;
        std::size_t best = 0;
        float farthest = -1;
        for (std::size_t i = 0; i < figures_.size(); ++i) {
            float nearest = 1000.0F + 100 * chance(passer.seed, 930 + static_cast<std::uint32_t>(i));  // where nobody is yet, by lot
            for (const Vec3 other : where[i]) {
                nearest = std::min(nearest, length(other - at));
            }
            if (nearest > farthest) {
                farthest = nearest, best = i;
            }
        }
        where[best].push_back(at);
        Person one;
        one.passer = &passer, one.figure = figures_[best].get();
        dress(one);
        triangles_ += one.figure->triangles;
        people_.push_back(std::move(one));
    }
}
Folk::~Folk() {
    for (const Person& one : people_) {
        std::ranges::for_each(one.wears, [&](engine::MaterialId id) { renderer_.forget(id); });
        renderer_.forget(one.from_afar), renderer_.forget(one.picture);
    }
}

void Folk::dress(Person& one) {
    const auto lot = [&](std::uint32_t kind) { return chance(one.passer->seed, 940 + kind); };
    const float wide = 0.95F + 0.11F * lot(2), high = 0.955F + 0.085F * lot(3);
    one.size = {wide, high, wide}, one.begins = 20 * lot(4), one.swing = 0.55F + 0.6F * lot(5), one.lean = 0.07F * (lot(6) - 0.3F), one.own = lot(7);
    one.bones.resize(one.figure->stance.size());
    const Doing doing = one.passer->doing;
    const auto has = [&](Carried what) -> bool& { return one.has[static_cast<std::size_t>(what)]; };
    has(Carried::phone) = doing == Doing::reads || doing == Doing::calls, has(Carried::cup) = doing == Doing::drinks, has(Carried::tote) = doing == Doing::carries;
    has(Carried::backpack) = lot(8) < 0.24F;
    std::uint32_t piece = 0;
    std::vector<std::array<float, 3>> tones;  // of what is seen from afar
    bool big_hair = false;
    const auto keep = [&](engine::SurfaceMaterial look, const std::array<float, 3>& by) {
        look.surface.red *= by[0], look.surface.green *= by[1], look.surface.blue *= by[2];
        one.wears.push_back(renderer_.keep(look)), tones.push_back({look.surface.red, look.surface.green, look.surface.blue});
    };
    const auto shade = [&](const std::array<float, 3>& of, float by) { return std::array{of[0] * by, of[1] * by, of[2] * by}; };
    for (const KeptModel::Part& part : one.figure->kept.parts()) {
        const float little = 0.85F + 0.3F * lot(20 + ++piece);
        if (is_cloth(part.stuff)) {
            engine::SurfaceMaterial look = part.look;
            constexpr float kDull = 0.82F;  // in their files some suits are as smooth as leather
            look.surface.rough = std::max(look.surface.rough, kDull), look.surface.metal = 0;
            if (look.maps) {
                look.maps->rough = std::max(look.maps->rough, kDull), look.maps->metal = 0;
            }
            keep(look, shade(kDyes[static_cast<std::size_t>(lot(40 + piece) * (static_cast<float>(kDyes.size()) - 0.01F))], little));
        } else if (is_hair(part.stuff)) {
            big_hair = has_any(part.stuff, {"afro", "bob", "long0", "braid"});
            const float dark = 0.45F + 0.85F * lot(10);
            keep(part.look, {dark, dark * (0.90F + 0.1F * lot(11)), dark * (0.82F + 0.16F * lot(11))});
        } else if (part.stuff.contains("body")) {
            const float light = 0.86F + 0.2F * lot(12);
            keep(part.look, {light, light * (0.95F + 0.06F * lot(13)), light * (0.92F + 0.09F * lot(13))});
        } else {
            keep(part.look, is_small(part.stuff) ? std::array{1.0F, 1.0F, 1.0F} : shade({1, 1, 1}, 0.5F + 0.7F * lot(14)));
        }
        if (is_small(part.stuff)) {
            tones.pop_back();
        }
    }
    dye_from_afar(one, tones);
    has(Carried::cap) = !big_hair && lot(15) < 0.20F, has(Carried::beanie) = !big_hair && lot(15) > 0.90F;
    for (std::size_t i = 0; i < kCarriedKinds; ++i) {
        if (!one.has[i]) {
            continue;
        }
        static_cast<void>(one.figure->thing(static_cast<Carried>(i)));
        engine::SurfaceMaterial look;
        look.surface.rough = 0.85F;
        const auto number = static_cast<std::uint32_t>(i);
        constexpr std::array<std::size_t, 9> kSober{1, 1, 1, 2, 3, 6, 8, 12, 4};  // most bags and caps are black
        std::array<float, 3> colour = shade(kDyes[kSober[static_cast<std::size_t>(lot(60 + number) * 8.99F)]], 0.28F);
        if (static_cast<Carried>(i) == Carried::phone) {
            colour = {0.012F, 0.012F, 0.014F}, look.surface.rough = 0.12F;
        } else if (static_cast<Carried>(i) == Carried::cup) {
            colour = lot(70) < 0.6F ? std::array{0.78F, 0.76F, 0.72F} : std::array{0.16F, 0.09F, 0.05F}, look.surface.rough = 0.6F;
        } else if (static_cast<Carried>(i) == Carried::tote && lot(70) < 0.5F) {
            colour = {0.56F, 0.50F, 0.39F};  // unbleached cotton
        }
        keep(look, colour);
    }
}

void Folk::dye_from_afar(Person& one, std::span<const std::array<float, 3>> tones) {
    const Figure& figure = *one.figure;
    const int edge = figure.whole.edge;
    engine::Image all{edge, edge, std::vector<std::uint8_t>(static_cast<std::size_t>(edge) * static_cast<std::size_t>(edge) * 4, 255)};
    for (std::size_t i = 0; i < figure.whole.squares.size(); ++i) {
        paint(all, figure.whole.squares[i], figure.pictures[i], tones[i], figure.holed[i]);
    }
    one.picture = renderer_.keep(all);
    engine::SurfaceMaterial look{.surface = {.rough = 0.75F}, .colour = one.picture};
    if (std::ranges::contains(figure.holed, true)) {  // hair
        engine::SurfaceMaps<engine::TextureId>& maps = look.maps.emplace();
        maps.colour.picture = one.picture, maps.rough = look.surface.rough, maps.metal = 0, maps.alpha = engine::SurfaceAlpha::cut, maps.both_sides = true;
    }
    one.from_afar = renderer_.keep(look);
}

void Folk::fill(engine::Snapshot& into, double seconds, std::uint64_t first_id, engine::Place eye) {
    constexpr float kSeesEyes = 14, kSeesPhones = 50;  // metres: an eye is as large as a point of the picture there
    for (std::size_t i = 0; i < people_.size(); ++i) {
        Person& one = people_[i];
        Figure& figure = *one.figure;
        const Stance where = stance_of(*one.passer, seconds);
        const bool walks = one.passer->walks();
        const engine::Clip& clip = walks ? *figure.walk : one.passer->seed % 23 == 5 && one.passer->doing == Doing::looks ? *figure.wave : *figure.idle;  // some have seen whom they wait for
        // Feet do not slide if the steps come as fast as the legs are long.
        const float faster = walks ? one.passer->pace / (figure.pace * one.size.y) : 0.85F + 0.3F * one.own;
        clip.sample(static_cast<float>(std::fmod(static_cast<double>(one.begins) + seconds * static_cast<double>(faster), static_cast<double>(clip.seconds()))), figure.stance);
        if (walks) {
            figure.poser.walk_as(one.passer->doing == Doing::carries ? 0.35F : one.swing, one.lean, figure.stance);
        }
        stand(figure.model.skeleton, figure.stance, figure.stood);
        if (&clip != figure.wave) {
            figure.poser.lay(one.passer->doing, seconds, one.own, figure.stance, figure.stood);
        }
        skin(figure.model.skeleton, figure.stood, one.bones);
        const float away = length(engine::Place{} + where.at - eye);
        engine::Instance part{.at = engine::Place{} + where.at, .turn = engine::turn_about({0, 1, 0}, where.turn), .size = one.size, .id = engine::InstanceId{first_id + i}, .bones = one.bones};
        if (away >= kSeesEyes) {
            constexpr std::uint32_t kAll = 99;  // no part has this number
            part.part = kAll, part.mesh = figure.joined, part.material = one.from_afar;
            into.add(part);
            part.part = static_cast<std::uint32_t>(figure.kept.parts().size());
        }
        for (const KeptModel::Part& piece : away < kSeesEyes ? std::span(figure.kept.parts()) : std::span<const KeptModel::Part>{}) {
            part.mesh = piece.mesh, part.material = one.wears[part.part], part.no_shadow = is_small(piece.stuff);
            into.add(part);
            ++part.part;
        }
        part.no_shadow = false;
        constexpr auto is_tiny = [](Carried what) { return what == Carried::phone || what == Carried::cup; };
        for (std::size_t k = 0; k < kCarriedKinds; ++k) {
            if (one.has[k]) {
                part.mesh = figure.things[k], part.material = one.wears[part.part];
                if (away < kSeesPhones || !is_tiny(static_cast<Carried>(k))) {
                    into.add(part);
                }
                ++part.part;
            }
        }
    }
}

}  // namespace street
