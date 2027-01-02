// What a surface is made of at the point where a path meets it.
#include <algorithm>
#include <cmath>

#include "engine/still/colours.hpp"
#include "engine/still/world.hpp"

namespace engine::still {

namespace {

Vec3 colour_of(const std::array<float, 4>& picture) { return {picture[0], picture[1], picture[2]}; }
Vec3 colour_of(const std::array<float, 3>& light) { return {light[0], light[1], light[2]}; }

std::array<float, 4> read(const PictureUse<PictureOf>& use, const std::array<float, 2>& at) {
    if (!use.picture) {
        return {1, 1, 1, 1};
    }
    const auto& m = use.moved;
    return use.picture->at(m[0] * at[0] + m[1] * at[1] + m[2], m[3] * at[0] + m[4] * at[1] + m[5], use.across, use.down);
}

}  // namespace

// Of its second and third corner, how much.
std::array<float, 2> World::on_triangle(std::uint32_t which, Vec3 from, Vec3 way) const {
    const Vec3* const c = &corners_[3 * std::size_t{which}];
    const Vec3 b = c[1] - c[0], d = c[2] - c[0], p = cross(way, d), s = from - c[0];
    const float scale = 1 / dot(b, p), u = std::clamp(dot(s, p) * scale, 0.0F, 1.0F), v = std::clamp(dot(way, cross(s, b)) * scale, 0.0F, 1 - u);
    return {u, v};
}

World::Spot World::spot(std::uint32_t which, std::array<float, 2> on) const {
    const Thing& thing = things_[thing_of_[which]];
    const std::uint32_t number = which - thing.first;
    const Shape& shape = thing.mesh->shape;
    const std::vector<ShapeCorner>& corners = thing.bent.empty() ? shape.corners : thing.bent;
    Spot out{.thing = &thing, .corner = {}, .extra = {}, .share = {1 - on[0] - on[1], on[0], on[1]}, .made = &thing.made[thing.mesh->looks.empty() ? 0 : thing.mesh->looks[number]]};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::uint32_t corner = shape.triangles[3 * std::size_t{number} + i];
        out.corner[i] = &corners[corner], out.extra[i] = shape.extra.empty() ? nullptr : &shape.extra[corner];
    }
    return out;
}

std::array<float, 2> World::place_on(const Spot& spot, int set) {
    std::array<float, 2> out{};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::array<float, 2> one = set == 0 ? spot.corner[i]->texture : spot.extra[i] != nullptr ? spot.extra[i]->texture : std::array<float, 2>{};
        out[0] += one[0] * spot.share[i], out[1] += one[1] * spot.share[i];
    }
    return out;
}

// The picture's colour there, and its fourth number.
std::array<float, 4> World::colour_at(const Spot& spot) {
    if (!spot.made->maps) {
        const std::array<float, 2> at = place_on(spot, 0);
        return spot.made->colour ? spot.made->colour->at(at[0], at[1]) : std::array<float, 4>{1, 1, 1, 1};
    }
    std::array<float, 4> out = read(spot.made->maps->colour, place_on(spot, spot.made->maps->colour.set));
    if (spot.extra[0] != nullptr) {
        for (std::size_t k = 0; k < 4; ++k) {
            float own = 0;
            for (std::size_t i = 0; i < 3; ++i) {
                own += static_cast<float>(spot.extra[i]->colour[k]) / 255 * spot.share[i];
            }
            out[k] *= own;
        }
    }
    return out;
}

float World::there(const Spot& spot) {
    const Made& made = *spot.made;
    if (!made.maps) {
        return made.surface.holes > 0 && colour_at(spot)[3] < made.surface.holes ? 0 : 1;
    }
    if (made.maps->alpha == SurfaceAlpha::solid) {
        return 1;
    }
    const float all = std::clamp(colour_at(spot)[3] * made.maps->opacity, 0.0F, 1.0F);
    return made.maps->alpha == SurfaceAlpha::mixed ? all : all < made.maps->cut_at ? 0 : 1;
}

Vec3 World::glow_at(const Spot& spot, bool for_others) const {
    const Made& made = *spot.made;
    if (for_others && made.lights) {
        return *made.lights;
    }
    return made.maps ? times(colour_of(made.maps->glows), colour_of(read(made.maps->glow, place_on(spot, made.maps->glow.set)))) * glowing_ : colour_of(made.surface.shines) * glowing_;
}
Vec3 World::light_of(const Glowing& glowing, std::array<float, 2> on) const {
    const Spot where = spot(glowing.which, on);
    return glow_at(where, true) * there(where);
}

void World::fill_stuff(const Spot& spot, Stuff& out) {
    const Made& made = *spot.made;
    const Surface& s = made.surface;
    const std::array<float, 4> picture = colour_at(spot);
    out.colour = least(times({s.red, s.green, s.blue}, colour_of(picture)), kWhole);  // nothing sends back more than it gets
    out.varnish = s.varnish, out.varnish_rough = s.varnish_rough;
    float metal = s.metal;
    Vec3 straight = kWhole * 0.04F, at_edge = kWhole;
    out.rough = s.rough;
    if (made.maps) {
        const SurfaceMaps<PictureOf>& maps = *made.maps;
        const std::array<float, 4> shares = read(maps.rough_metal, place_on(spot, maps.rough_metal.set));
        out.rough = maps.rough * shares[1], metal = maps.metal * shares[2], out.ior = maps.ior;
        const float by = (maps.ior - 1) / (maps.ior + 1);
        straight = least(colour_of(maps.specular_colour) * (by * by), kWhole) * maps.specular, at_edge = kWhole * maps.specular;
    }
    out.inside = 1 - metal;
    out.straight = mixed(straight, out.colour, metal), out.at_edge = mixed(at_edge, kWhole, metal);
    const bool leaf = !made.maps && s.holes > 0;
    if (s.clear > 0 && !leaf) {
        out.glass = spot.thing->mesh->closed ? Stuff::Glass::body : Stuff::Glass::pane;
        out.clear = made.maps ? s.clear : 1 - (1 - s.clear) * picture[3];
    }
    out.leaf = leaf ? s.clear / 2 : 0;
    if (!made.maps && is_dark({s.red, s.green, s.blue}) && !is_dark(colour_of(s.shines))) {  // a lamp, which mirrors nothing
        out.straight = out.at_edge = {}, out.varnish = 0, out.inside = 0;
    }
}

// Which way the surface leans at that point, as its picture says: a relief, or directions.
void World::lean(const Spot& spot, Point& point) const {
    const Made& made = *spot.made;
    const PictureOf& relief = made.relief;
    if (made.maps ? !made.maps->normals.picture : !relief) {
        return;
    }
    Vec3 along{};
    for (std::size_t i = 0; i < 3; ++i) {
        along = along + Vec3{spot.corner[i]->along[0], spot.corner[i]->along[1], spot.corner[i]->along[2]} * spot.share[i];
    }
    along = spot.thing->at.turned(along);
    const Vec3 up = point.even;
    Vec3 right = along - up * dot(up, along);
    if (dot(right, right) < 1e-6F * std::max(dot(along, along), 1e-12F)) {  // it says nothing: then any way along the surface will do
        right = cross(up, std::abs(up.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    }
    right = unit(right);
    const Vec3 down = cross(up, right) * spot.corner[0]->along[3];
    if (made.maps) {
        const PictureUse<PictureOf>& use = made.maps->normals;
        const std::array<float, 4> found = read(use, place_on(spot, use.set));
        const float x = (found[0] * 2 - 1) * made.maps->normal_scale, y = (found[1] * 2 - 1) * made.maps->normal_scale, z = std::max(found[2] * 2 - 1, 1e-3F);
        point.normal = unit(right * x - down * y + up * z);
        return;
    }
    const std::array<float, 2> at = place_on(spot, 0);
    const std::array<float, 4> found = relief->at(at[0], at[1]);
    const auto slope = [](float part) { return (part * 255 - 128) / 127; };
    point.normal = unit(up - right * slope(found[0]) - down * slope(found[1]));
    const float even = point.stuff.rough * found[3], spread = even * even;  // slopes too small for the picture spread the light as roughness does
    point.stuff.rough = found[2] > 0 ? std::min(std::sqrt(std::sqrt(spread * spread + found[2] * found[2])), 1.0F) : even;
}

Point World::point(const Meets& meets, Vec3 from, Vec3 way) const {
    const Spot where = spot(meets.which, on_triangle(meets.which, from, way));
    Point out;
    const Vec3* const c = &corners_[3 * std::size_t{meets.which}];
    out.at = c[0] * where.share[0] + c[1] * where.share[1] + c[2] * where.share[2];
    out.flat = unit(cross(c[1] - c[0], c[2] - c[0]));
    Vec3 even{}, lifted{};
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 normal = where.thing->normals * where.corner[i]->normal;
        const Vec3 one = dot(normal, normal) > 0 && std::isfinite(dot(normal, normal)) ? unit(normal) : out.flat;
        even = even + one * where.share[i];
        lifted = lifted + (out.at - one * std::min(dot(out.at - c[i], one), 0.0F)) * where.share[i];  // J. Hanika, "Hacking the Shadow Terminator" (2021)
    }
    out.even = dot(even, even) > 1e-6F ? unit(even) : out.flat;
    out.normal = out.even;
    out.lifted = dot(lifted - out.at, out.flat) > 0 ? lifted : out.at;
    const auto largest = [](Vec3 v) { return std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)}); };
    out.off = 1e-5F + 1e-6F * (largest(out.at) + largest(c[1] - c[0]) + largest(c[2] - c[0]));
    out.there = there(where);
    fill_stuff(where, out.stuff);
    lean(where, out);
    out.shown = glow_at(where, false);
    out.lights = is_lamp_[meets.which] == kIsLamp ? Vec3{} : glow_at(where, true);
    return out;
}

}  // namespace engine::still
