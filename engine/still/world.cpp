#include "engine/still/world.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "engine/still/colours.hpp"

namespace engine::still {

namespace {

constexpr float kOfLamp = 0.3F;  // metres: what glows so near to the middle of a lamp is what one sees of that lamp
constexpr int kMostSheets = 256;  // of glass or leaves one behind the other

bool glows(const Made& made) {
    const auto some = [](const std::array<float, 3>& light) { return light[0] > 0 || light[1] > 0 || light[2] > 0; };
    return made.maps ? some(made.maps->glows) : some(made.surface.shines);
}
bool is_glass(const Made& made) { return made.surface.clear > 0 && !(made.surface.holes > 0 && !made.maps); }
bool has_holes(const Made& made) { return made.maps ? made.maps->alpha != SurfaceAlpha::solid : made.surface.holes > 0; }

Vec3 low_of(Vec3 a, Vec3 b) { return least(a, b); }
Vec3 high_of(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

float to_line(Vec3 point, Vec3 a, Vec3 b) {
    const Vec3 along = b - a;
    const float square = dot(along, along);
    return length(point - a - along * (square > 0 ? std::clamp(dot(point - a, along) / square, 0.0F, 1.0F) : 0));
}
float to_triangle(Vec3 point, const Vec3* c) {
    const Vec3 across = cross(c[1] - c[0], c[2] - c[0]);
    const auto within = [&](Vec3 a, Vec3 b) { return dot(cross(b - a, point - a), across) >= 0; };
    if (dot(across, across) > 0 && within(c[0], c[1]) && within(c[1], c[2]) && within(c[2], c[0])) {
        return std::abs(dot(point - c[0], unit(across)));
    }
    return std::min({to_line(point, c[0], c[1]), to_line(point, c[1], c[2]), to_line(point, c[2], c[0])});
}

std::vector<ShapeCorner> bent_by(const Shape& shape, std::span<const Placement> bones) {
    std::vector<ShapeCorner> out = shape.corners;
    for (std::size_t i = 0; i < out.size(); ++i) {
        ShapeCorner& corner = out[i];
        const ShapeCorner was = corner;
        Vec3 along{};
        corner.at = corner.normal = {};
        for (std::size_t k = 0; k < 4; ++k) {
            const float share = static_cast<float>(shape.skin[i].shares[k]) / 255;
            if (share > 0) {
                const Placement& bone = bones[shape.skin[i].bones[k]];
                corner.at = corner.at + bone.put(was.at) * share, corner.normal = corner.normal + bone.turned(was.normal) * share;
                along = along + bone.turned({was.along[0], was.along[1], was.along[2]}) * share;
            }
        }
        corner.normal = dot(corner.normal, corner.normal) > 1e-12F ? unit(corner.normal) : was.normal;
        corner.along = {along.x, along.y, along.z, was.along[3]};
    }
    return out;
}

}  // namespace

// Every edge has to be there once each way. Corners count as one if they lie in the same place, for a model has several where its pictures meet.
bool is_closed(const Shape& shape) {
    using At = std::tuple<float, float, float>;
    std::vector<std::pair<At, std::uint32_t>> places;
    places.reserve(shape.corners.size());
    for (std::uint32_t i = 0; i < shape.corners.size(); ++i) {
        const Vec3 at = shape.corners[i].at;
        places.push_back({{at.x + 0.0F, at.y + 0.0F, at.z + 0.0F}, i});  // -0 becomes 0
    }
    std::ranges::sort(places);
    std::vector<std::uint32_t> same(shape.corners.size());
    for (std::uint32_t i = 0, first = 0; i < places.size(); ++i) {
        first = places[i].first == places[first].first ? first : i;
        same[places[i].second] = first;
    }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> there, back;
    for (std::size_t i = 0; i + 2 < shape.triangles.size(); i += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t a = same[shape.triangles[i + k]], b = same[shape.triangles[i + (k + 1) % 3]];
            if (a != b) {
                there.emplace_back(a, b), back.emplace_back(b, a);
            }
        }
    }
    std::ranges::sort(there), std::ranges::sort(back);
    return !there.empty() && there == back;
}

KeptMesh kept_mesh(Shape shape, std::vector<std::uint16_t> looks) {
    must_fit(shape);
    if (!looks.empty() && looks.size() != shape.triangles.size() / 3) {
        throw std::invalid_argument("a mesh has not as many looks as triangles");
    }
    const bool closed = is_closed(shape);
    return {.shape = std::move(shape), .looks = std::move(looks), .closed = closed};
}

void World::note(const Made& made) {
    if (is_glass(made) && made.surface.varnish > 0) {
        left_out_.insert("varnish on glass: it is drawn as glass alone");
    }
    if (made.maps && made.maps->shade.picture && made.maps->shade_strength > 0) {
        left_out_.insert("pictures of shade that models bring along: here the shade is found, and would count twice");
    }
}

void World::add(const KeptMesh& mesh, const Placement& at, std::span<const Made> made, std::span<const Placement> bones) {
    Thing thing{.mesh = &mesh, .made = made, .at = at, .normals = {}, .bent = {}, .first = static_cast<std::uint32_t>(thing_of_.size())};
    const auto& m = at.m;
    thing.normals = flipped(inverse(Mat3{{Vec3{m[0], m[1], m[2]}, Vec3{m[4], m[5], m[6]}, Vec3{m[8], m[9], m[10]}}}));
    if (!bones.empty() && !mesh.shape.skin.empty()) {
        if (std::ranges::any_of(mesh.shape.skin, [&](const SkinCorner& corner) { return std::ranges::any_of(corner.bones, [&](std::uint8_t bone) { return bone >= bones.size(); }); })) {
            throw std::invalid_argument("a skin follows a bone that is not there");
        }
        thing.bent = bent_by(mesh.shape, bones);
    }
    const std::vector<ShapeCorner>& corners = thing.bent.empty() ? mesh.shape.corners : thing.bent;
    for (const std::uint32_t corner : mesh.shape.triangles) {
        corners_.push_back(at.put(corners[corner].at));
    }
    thing_of_.resize(thing_of_.size() + mesh.shape.triangles.size() / 3, static_cast<std::uint32_t>(things_.size()));
    std::ranges::for_each(made, [&](const Made& one) { note(one); });
    things_.push_back(std::move(thing));
}

void World::add(const Lamp& lamp, Place eye, bool ends) {
    constexpr float kSmallest = 0.005F;  // metres: a point would light with infinite strength what touches it
    const float radius = std::max(lamp.body, kSmallest);
    lamps_.push_back({.at = lamp.at - eye, .radius = radius, .light = lamp.light * (1 / (radius * radius)), .reach = ends ? lamp.reach : 0});
}

void World::find_lamps() {
    is_lamp_.assign(thing_of_.size(), kPlain);
    std::vector<const Ball*> near;
    for (const Thing& thing : things_) {
        if (lamps_.empty() || std::ranges::none_of(thing.made, glows)) {
            continue;
        }
        const std::size_t first = 3 * std::size_t{thing.first}, many = thing.mesh->shape.triangles.size();
        Vec3 low = corners_[first], high = low;
        for (std::size_t i = first; i < first + many; ++i) {
            low = low_of(low, corners_[i]), high = high_of(high, corners_[i]);
        }
        near.clear();
        for (const Ball& lamp : lamps_) {
            const Vec3 out = high_of(high_of(low - lamp.at, lamp.at - high), {});
            if (length(out) <= std::max(lamp.radius, kOfLamp)) {
                near.push_back(&lamp);
            }
        }
        for (std::size_t i = 0; i < many / 3; ++i) {
            const Made& made = thing.made[thing.mesh->looks.empty() ? 0 : thing.mesh->looks[i]];
            if (glows(made) && std::ranges::any_of(near, [&](const Ball* lamp) { return to_triangle(lamp->at, &corners_[first + 3 * i]) <= std::max(lamp->radius, kOfLamp); })) {
                is_lamp_[thing.first + i] = kIsLamp;
            }
        }
    }
}

void World::finish(float glowing) {
    glowing_ = glowing;
    tree_ = TriangleTree(corners_);
    find_lamps();
    std::uint32_t sources = 0;
    for (const Ball& lamp : lamps_) {
        if (!is_dark(lamp.light)) {
            sources_.add(lamp), ++sources;
        }
    }
    source_of_.assign(thing_of_.size(), Sources::kNone);
    for (const Thing& thing : things_) {
        for (std::uint32_t i = 0; i < thing.mesh->shape.triangles.size() / 3 && std::ranges::any_of(thing.made, glows); ++i) {
            const std::uint32_t which = thing.first + i;
            const Made& made = thing.made[thing.mesh->looks.empty() ? 0 : thing.mesh->looks[i]];
            const std::array<Vec3, 3> corner{corners_[3 * std::size_t{which}], corners_[3 * std::size_t{which} + 1], corners_[3 * std::size_t{which} + 2]};
            if (!glows(made) || is_lamp_[which] == kIsLamp || !(length(cross(corner[1] - corner[0], corner[2] - corner[0])) > 0)) {
                continue;
            }
            const std::array<float, 3>& own = made.maps ? made.maps->glows : made.surface.shines;
            const std::array<float, 3> picture = made.maps && made.maps->glow.picture ? made.maps->glow.picture->mean() : std::array<float, 3>{1, 1, 1};
            const Vec3 light = made.lights.value_or(times({own[0], own[1], own[2]}, {picture[0], picture[1], picture[2]}) * glowing);
            if (!is_dark(light)) {
                sources_.add(Glowing{.corner = corner, .light = light, .which = which, .both_sides = made.maps ? made.maps->both_sides : made.surface.holes > 0});
                source_of_[which] = sources++;
            }
        }
    }
    sources_.finish();
}

World::Meets World::first(Vec3 from, Vec3 way, float most, bool seen) const {
    float done = 0;
    while (true) {
        const TriangleTree::Hit hit = tree_.first(from + way * done, way, most - done);
        if (hit.which == TriangleTree::kNone) {
            return {};
        }
        if (seen || is_lamp_[hit.which] == kPlain) {
            return {done + hit.far, hit.which};
        }
        done += hit.far + std::max(1e-5F, (done + hit.far) * 1e-6F);
    }
}

Vec3 World::passes(Vec3 from, Vec3 way, float most) const {
    Vec3 left = kWhole;
    float done = 0;
    for (int i = 0; i < kMostSheets && done < most; ++i) {
        const TriangleTree::Hit hit = tree_.first(from + way * done, way, most - done);
        if (hit.which == TriangleTree::kNone) {
            return left;
        }
        const float far = done + hit.far;
        done = far + std::max(1e-5F, far * 1e-6F);
        const Thing& thing = things_[thing_of_[hit.which]];
        const Made& made = thing.made[thing.mesh->looks.empty() ? 0 : thing.mesh->looks[hit.which - thing.first]];
        if (is_lamp_[hit.which] == kIsLamp) {
            continue;
        }
        const bool glass = is_glass(made), holes = has_holes(made);
        if (!glass && !holes) {
            return {};
        }
        const Spot where = spot(hit.which, on_triangle(hit.which, from, way));
        const float is_there = there(where);
        float by = 0;
        if (glass && is_there > 0) {
            Stuff stuff;
            fill_stuff(where, stuff);
            const Vec3* const corner = &corners_[3 * std::size_t{hit.which}];
            by = let_pass(stuff, std::abs(dot(unit(cross(corner[1] - corner[0], corner[2] - corner[0])), way)));
        }
        left = left * (1 - is_there * (1 - by));
        if (is_dark(left)) {
            return {};
        }
    }
    return {};
}

bool World::is_open(Vec3 from, Vec3 way) const { return !tree_.any(from, way, 1e6F); }

}  // namespace engine::still
