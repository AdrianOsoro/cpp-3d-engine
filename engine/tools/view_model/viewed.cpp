#include "engine/tools/view_model/viewed.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/things/family.hpp"
#include "engine/tools/view_model/kinds.hpp"

namespace viewer {

using namespace engine;

namespace {

constexpr double kRadians = std::numbers::pi / 180;
constexpr float kAcross = 45;  // degrees that one sees from left to right

Descriptions engine_kinds() {
    Descriptions out;
    out.add_engine_kinds();
    return out;
}

// A metre of ground: grey as concrete, with a darker line along two of its edges, so that one sees how large things are.
Image tile() {
    constexpr int kEdge = 128, kLine = 2;
    constexpr std::uint8_t kGrey = 150, kDarker = 115;
    Image out{kEdge, kEdge, {}};
    for (int i = 0; i < kEdge * kEdge; ++i) {
        const std::uint8_t grey = i % kEdge < kLine || i / kEdge < kLine ? kDarker : kGrey;
        out.rgba.insert(out.rgba.end(), {grey, grey, grey, 255});
    }
    return out;
}

// Lies flat; a picture on it is a metre wide.
Shape flat_ground(float half) {
    Shape out;
    for (const auto& [x, z] : {std::pair{-half, -half}, {half, -half}, {half, half}, {-half, half}}) {
        out.corners.push_back({.at = {x, 0, z}, .normal = {0, 1, 0}, .texture = {x, z}, .along = {1, 0, 0, -1}});
    }
    out.triangles = {0, 2, 1, 0, 3, 2};
    return out;
}

}  // namespace

Vec3 sun_at(double hour) {
    constexpr double kLatitude = 37.8 * kRadians;  // south
    const double turned = (hour - 12) * 15 * kRadians;
    return {static_cast<float>(-std::sin(turned)), static_cast<float>(std::cos(kLatitude) * std::cos(turned)), static_cast<float>(-std::sin(kLatitude) * std::cos(turned))};
}

std::string known_lines(std::string_view scene, const Descriptions& kinds, std::vector<std::string>& dropped) {
    std::string out;
    const auto next = [](std::string_view& line) {
        line.remove_prefix(std::min(line.find_first_not_of(" \t\r"), line.size()));
        const std::string_view word = line.substr(0, line.find_first_of(" \t\r#"));
        line.remove_prefix(word.size());
        return word;
    };
    bool begun = false;
    // Of the last thing: whether a line is left that tells of some data, and where in `out` one of those was that are not.
    bool has_data = true;
    std::optional<std::size_t> gap;
    const auto end_thing = [&] {
        if (!has_data && gap) {
            out.insert(*gap, "before");
        }
        has_data = false, gap.reset();
    };
    while (!scene.empty()) {
        const std::string_view line = scene.substr(0, scene.find('\n'));
        scene.remove_prefix(std::min(line.size() + 1, scene.size()));
        std::string_view words = line;
        std::string_view kind = next(words);
        const bool takes_away = kind == "without";
        if (takes_away) {
            kind = next(words);
        }
        constexpr std::array<std::string_view, 4> kOfTheText{"", "scene", "thing", "end"};
        begun = begun || kind == "scene";
        // Only what could be the name of a kind: anything else is a mistake, and Scene::read() says which.
        const bool is_name = std::ranges::all_of(kind, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
        if (kind == "thing" || kind == "end") {
            end_thing();
        }
        if (!begun || !is_name || std::ranges::contains(kOfTheText, kind) || kinds.find(kind) != nullptr) {
            has_data = has_data || (!takes_away && kinds.find(kind) != nullptr);
            out.append(line);
        } else {
            gap = takes_away ? gap : out.size();
            if (!std::ranges::contains(dropped, kind)) {
                dropped.emplace_back(kind);
            }
        }
        out += '\n';
    }
    return out;
}

Viewed::Viewed(Renderer& renderer, const std::filesystem::path& file, bool bare, const Tell& tell, Materials materials)
    : renderer_(renderer), kinds_(engine_kinds()), scene_(kinds_), models_(scene_, renderer, file.parent_path(), tell, materials) {
    if (kind_of(file) == FileKind::scene) {
        const InputFile from(file);
        const Bytes bytes = from.read(0, from.size());
        std::vector<std::string> dropped;
        const std::string text = known_lines({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, kinds_, dropped);
        scene_.read(text, file.string());
        for (const std::string& kind : dropped) {
            tell(file.string() + ": not shown: '" + kind + "', data that only its own game knows");
        }
    } else {
        if (kind_of(file) == FileKind::unknown) {
            throw std::runtime_error(file.string() + ": the viewer shows .glb, .gltf, .shape and .scene");
        }
        const std::string name = file.filename().string();
        models_.load(name);  // here, and not first in fill(): without it there is nothing to show
        const Thing thing = scene_.things().make(Pose{});
        scene_.add(thing);
        scene_.show(thing, {.path = name});
    }
    set_hour(14);
    Snapshot first;
    scene_.fill(first, 1, models_);
    if (first.size() > 0) {
        constexpr double kExact = 1024;  // metres: so far from near_ a float still tells tenths of a millimetre apart
        const Place at = first.places()[0];
        near_ = {std::round(at.x / kExact) * kExact, std::round(at.y / kExact) * kExact, std::round(at.z / kExact) * kExact};
    }
    for (std::size_t i = 0; i < first.size(); ++i) {
        const Box& own = models_.box_of(first.meshes()[i]);
        for (int corner = 0; corner < 8 && !own.empty(); ++corner) {
            const Vec3 at{(corner & 1) != 0 ? own.high.x : own.low.x, (corner & 2) != 0 ? own.high.y : own.low.y, (corner & 4) != 0 ? own.high.z : own.low.z};
            const Vec3 size = first.sizes()[i];
            box_.add((first.places()[i] + turned(first.turns()[i], {at.x * size.x, at.y * size.y, at.z * size.z})) - near_);
        }
    }
    if (box_.empty()) {
        tell(file.string() + ": there is nothing in it to be seen");
        box_.add({-1, 0, -1}), box_.add({1, 1, 1});
    }
    if (!bare) {
        lay_ground();
    }
}

Viewed::~Viewed() {
    if (ground_ != MeshId{}) {
        renderer_.forget(ground_);
        renderer_.forget(stone_);
        renderer_.forget(tiles_);
    }
}

void Viewed::lay_ground() {
    constexpr float kLeast = 30, kWide = 8;
    tiles_ = renderer_.keep(tile());
    stone_ = renderer_.keep(SurfaceMaterial{.surface = {.rough = 0.9F}, .colour = tiles_});
    ground_ = renderer_.keep(flat_ground(std::max(kLeast, static_cast<float>(fitting()) * kWide)));
}

void Viewed::set_hour(double hour) { day_ = std::make_shared<const Daylight>(daylight_at(sun_at(hour))); }

void Viewed::fill(Snapshot& into) {
    into.day = day_;
    scene_.fill(into, 1, models_);
    models_.forget_unused();
    if (ground_ != MeshId{}) {
        constexpr double kBelow = 0.002;  // or a floor that the scene has of its own would flicker through it
        const Place middle{near_.x + std::round((box_.low.x + box_.high.x) / 2), near_.y + (box_.low.y - kBelow), near_.z + std::round((box_.low.z + box_.high.z) / 2)};  // so that its lines lie at whole metres
        into.add({.at = middle, .mesh = ground_, .material = stone_, .surrounds = true, .stays = 1});
    }
}

double Viewed::fitting() const {
    constexpr double kLeast = 0.01;
    return std::max(static_cast<double>(length(box_.high - box_.low)) / 2, kLeast) / std::sin(kAcross / 2 * kRadians);
}

Camera Viewed::camera(const From& from, int width, int height) const {
    const Vec3 half = (box_.low + box_.high) * 0.5F;
    const Place middle = near_ + half;
    const double yaw = from.yaw * kRadians, pitch = std::clamp(from.pitch, -kSteepest, kSteepest) * kRadians;
    double away = from.distance;
    if (!(away > 0)) {  // a picture that is wider than high shows less from top to bottom, and the other way round all is as wide as the picture
        const double high = std::atan(std::tan(kAcross / 2 * kRadians) * height / std::max(width, 1));
        away = fitting() * std::max(1.0, std::sin(kAcross / 2 * kRadians) / std::sin(high));
    }
    const Place eye{middle.x + away * std::cos(pitch) * std::sin(yaw), middle.y + away * std::sin(pitch), middle.z - away * std::cos(pitch) * std::cos(yaw)};
    Camera out = Camera::looking(eye, middle, kAcross, width, height);
    out.nearest = static_cast<float>(std::clamp(away / 100, 0.001, 0.1));
    return out;
}

}  // namespace viewer
