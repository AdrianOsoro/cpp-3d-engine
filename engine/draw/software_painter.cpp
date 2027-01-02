#include "engine/draw/software_painter.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "engine/base/must.hpp"
#include "engine/draw/directions.hpp"
#include "engine/view/surface.hpp"
#include "engine/view/tone.hpp"

namespace engine {

namespace {

constexpr int kStrip = 16;  // rows of the picture that one job paints

std::uint32_t mix_up(int x, int y, int z) {
    auto h = static_cast<std::uint32_t>(x) * 0x8da6b343U ^ static_cast<std::uint32_t>(y) * 0xd8163841U ^ static_cast<std::uint32_t>(z) * 0xcb1ab31fU;
    h ^= h >> 13;
    h *= 0x5bd1e995U;
    return h ^ h >> 15;
}

Vec3 normal_of(Side side) {
    const float direction = is_positive(side) ? 1.0F : -1.0F;
    return {axis_of(side) == 0 ? direction : 0, axis_of(side) == 1 ? direction : 0, axis_of(side) == 2 ? direction : 0};
}

}  // namespace

SoftwarePainter::SoftwarePainter(int width, int height, Jobs& jobs) : width_(width), height_(height), jobs_(jobs) {
    if (width <= 0 || height <= 0) {
        throw std::invalid_argument("a picture needs a size");
    }
    const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    points_.resize(pixels);
    colours_.resize(pixels);
    rgb_.resize(pixels * 3);
}

MeshHandle SoftwarePainter::keep(const Mesh& mesh) { return meshes_.add(mesh); }

void SoftwarePainter::forget(MeshHandle mesh) { ENGINE_SHOULD(meshes_.remove(mesh)); }

std::size_t SoftwarePainter::faces_in_picture() const {
    std::size_t sum = 0;
    for (const auto& list : faces_) {
        sum += list.size();
    }
    return sum;
}

void SoftwarePainter::draw(const Camera& camera, std::span<const DrawItem> items) {
    camera_ = camera;
    prepare_models();
    faces_.resize(items.size() + batches_.size());
    jobs_.for_each(faces_.size(), [&](std::size_t i) {
        faces_[i].clear();
        if (i < items.size()) {
            flatten(items[i], faces_[i]);
        } else {
            flatten_models(i - items.size(), faces_[i]);
        }
    });
    // Each strip belongs to one job, and within a strip the items come in their given order: the picture never depends on
    // which thread was quicker.
    jobs_.for_each(static_cast<std::size_t>((height_ + kStrip - 1) / kStrip), [&](std::size_t strip) { paint_strip(static_cast<int>(strip)); });
}

void SoftwarePainter::flatten(const DrawItem& item, std::vector<Face>& out) const {
    const Mesh* const found = meshes_.find(item.mesh);
    if (!ENGINE_SHOULD(found != nullptr)) {
        return;  // it was given back: nothing is better than another mesh
    }
    const Mesh& mesh = *found;
    const auto take = [&](std::span<const Vertex> part, Layer layer) {
        for (std::size_t i = 0; i < part.size(); i += 4) {
            if (Face face; flatten(part.data() + i, item, layer, face)) {
                face.cells = &mesh.shading;
                face.corner = item.corner - camera_.eye;
                face.cell = item.cell;
                out.push_back(face);
            }
        }
    };
    for (const Layer layer : {Layer::solid, Layer::cut_out, Layer::see_through}) {
        take(mesh.layer(layer), layer);
    }
    take(mesh.layer(Layer::water), Layer::solid);
    for (const Side side : kSides) {
        if ((item.skirts >> index_of(side) & 1) != 0) {
            take(mesh.skirt(side), Layer::solid);
        }
    }
}

bool SoftwarePainter::flatten(const Vertex* corners, const DrawItem& item, Layer layer, Face& face) const {
    const Vec3 shift = item.corner - camera_.eye;
    const float fine = item.cell / kFine;
    std::array<Vec3, 4> from_eye;
    for (std::size_t i = 0; i < 4; ++i) {
        const Vertex& v = corners[i];
        from_eye[i] = shift + Vec3{static_cast<float>(v.x()), static_cast<float>(v.y()), static_cast<float>(v.z())} * fine;
    }
    face.layer = layer;
    face.look = corners[0].look;
    return flatten(from_eye, normal_of(corners[0].side()), face);
}

bool SoftwarePainter::flatten(const std::array<Vec3, 4>& from_eye, Vec3 normal, Face& face) const {
    const float height = dot(from_eye[0], normal);  // of the face's plane over the eye, along its normal
    if (height >= 0) {
        return false;  // seen from behind
    }
    std::array<Vec3, 4> seen;
    for (std::size_t i = 0; i < 4; ++i) {
        const Vec3 p = from_eye[i];
        seen[i] = {dot(p, camera_.right), dot(p, camera_.up), dot(p, camera_.forward)};
    }
    float left = 1e30F, right = -1e30F, top = 1e30F, bottom = -1e30F;
    const auto put = [&](Vec3 p) {
        const float x = (p.x / (p.z * camera_.half_width) + 1) * 0.5F * static_cast<float>(width_);
        const float y = (1 - p.y / (p.z * camera_.half_height)) * 0.5F * static_cast<float>(height_);
        face.corners[face.count++] = {x, y};
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    };
    // Cut off what lies behind the eye, or it would appear upside down in front.
    for (std::size_t i = 0; i < 4; ++i) {
        const Vec3 a = seen[i], b = seen[(i + 1) % 4];
        if (a.z >= camera_.nearest) {
            put(a);
        }
        if ((a.z >= camera_.nearest) != (b.z >= camera_.nearest)) {
            // From the front point to the back one, whichever comes first, so that two faces cut a shared edge alike.
            const Vec3 front = a.z > b.z ? a : b, back = a.z > b.z ? b : a;
            const float part = (front.z - camera_.nearest) / (front.z - back.z);
            Vec3 cut = front + (back - front) * part;
            cut.z = camera_.nearest;
            put(cut);
        }
    }
    if (face.count < 3 || right <= 0 || left >= static_cast<float>(width_) || bottom <= 0 || top >= static_cast<float>(height_)) {
        return false;
    }
    face.top = std::max(0, static_cast<int>(std::floor(top)));
    face.bottom = std::min(height_, static_cast<int>(std::ceil(std::min(bottom, static_cast<float>(height_)))) + 1);
    // On the plane, depth * (ray along the normal) = height. So 1 / depth is the ray divided by the height.
    const float per_x = 2 * camera_.half_width / static_cast<float>(width_), per_y = -2 * camera_.half_height / static_cast<float>(height_);
    face.right = dot(camera_.right, normal) * per_x / height;
    face.down = dot(camera_.up, normal) * per_y / height;
    face.at = dot(ray(0, 0), normal) / height;
    face.distance = std::max({seen[0].z, seen[1].z, seen[2].z, seen[3].z});
    return true;
}

Vec3 SoftwarePainter::ray(float x, float y) const {
    return camera_.forward + camera_.right * ((2 * x / static_cast<float>(width_) - 1) * camera_.half_width) +
           camera_.up * ((1 - 2 * y / static_cast<float>(height_)) * camera_.half_height);
}

// Calls paint(first pixel, end, y) for each row. A pixel belongs to a face if its middle does; two faces with a common edge
// work out the same crossing, so they leave no gap and never paint the same pixel.
template <typename Paint>
void SoftwarePainter::each_row(const Face& face, int top, int bottom, Paint paint) const {
    for (int y = std::max(top, face.top); y < std::min(bottom, face.bottom); ++y) {
        const float middle = static_cast<float>(y) + 0.5F;
        float left = 1e30F, right = -1e30F;
        for (std::size_t i = 0; i < face.count; ++i) {
            auto a = face.corners[i], b = face.corners[(i + 1) % face.count];
            if ((a[1] <= middle) == (b[1] <= middle)) {
                continue;
            }
            if (b[1] < a[1]) {
                std::swap(a, b);
            }
            const float x = a[0] + (b[0] - a[0]) * ((middle - a[1]) / (b[1] - a[1]));
            left = std::min(left, x);
            right = std::max(right, x);
        }
        if (left < right) {
            const auto pixel = [&](float x) { return static_cast<int>(std::ceil(std::clamp(x, 0.0F, static_cast<float>(width_)) - 0.5F)); };
            paint(pixel(left), pixel(right), y);
        }
    }
}

void SoftwarePainter::paint_strip(int strip) {
    const int top = strip * kStrip, bottom = std::min(height_, top + kStrip);
    const auto row_start = [&](int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_); };
    std::fill(points_.begin() + static_cast<std::ptrdiff_t>(row_start(top)), points_.begin() + static_cast<std::ptrdiff_t>(row_start(bottom)), Point{});
    thread_local std::vector<const Face*> clear;
    clear.clear();
    const auto depth_at = [](const Face& face, int x, int y) { return face.at + face.right * (static_cast<float>(x) + 0.5F) + face.down * (static_cast<float>(y) + 0.5F); };
    for (const std::vector<Face>& list : faces_) {
        for (const Face& face : list) {
            if (face.bottom <= top || face.top >= bottom) {
                continue;
            }
            if (face.layer == Layer::see_through) {
                clear.push_back(&face);
                continue;
            }
            const Side side = static_cast<Side>(face.look >> 16 & 7);
            each_row(face, top, bottom, [&](int from, int to, int y) {
                Point* const points = points_.data() + row_start(y);
                for (int x = from; x < to; ++x) {
                    const float inverse = depth_at(face, x, y);
                    if (inverse > points[x].inverse_depth) {
                        if (face.layer == Layer::cut_out && is_hole(ray(static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F) * (1 / inverse), side)) {
                            continue;
                        }
                        points[x] = {inverse, &face};
                    }
                }
            });
        }
    }
    // Colours are worked out only now, once for each pixel, for what won.
    for (int y = top; y < bottom; ++y) {
        for (int x = 0; x < width_; ++x) {
            const std::size_t at = row_start(y) + static_cast<std::size_t>(x);
            const Vec3 direction = ray(static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F);
            const Point& point = points_[at];
            colours_[at] = point.inverse_depth > 0 ? colour_of(*point.face, direction * (1 / point.inverse_depth)) : sky_towards(day_, unit(direction));
        }
    }
    std::ranges::stable_sort(clear, std::ranges::greater{}, &Face::distance);
    for (const Face* face : clear) {
        each_row(*face, top, bottom, [&](int from, int to, int y) {
            for (int x = from; x < to; ++x) {
                const std::size_t at = row_start(y) + static_cast<std::size_t>(x);
                const float inverse = depth_at(*face, x, y);
                if (inverse > points_[at].inverse_depth) {
                    Vec3& under = colours_[at];
                    const Pane over = pane_of(*face, ray(static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F) * (1 / inverse));
                    under = under * (1 - over.hides) + over.colour * over.hides;
                }
            }
        });
    }
    for (std::size_t at = row_start(top); at < row_start(bottom); ++at) {
        const Vec3 shown = to_screen(colours_[at], day_.exposure);
        rgb_[3 * at] = static_cast<std::uint8_t>(std::lround(shown.x * 255));
        rgb_[3 * at + 1] = static_cast<std::uint8_t>(std::lround(shown.y * 255));
        rgb_[3 * at + 2] = static_cast<std::uint8_t>(std::lround(shown.z * 255));
    }
}

// Leaves and bars let a quarter of the light through, in small squares that stay at their place in the world.
bool SoftwarePainter::is_hole(Vec3 from_eye, Side side) const {
    constexpr double kSquares = 8;  // to a metre
    const auto square = [&](double eye, float v, int axis) {
        const double inside = axis == axis_of(side) ? (is_positive(side) ? -0.01 : 0.01) : 0;  // not on the border of two
        return static_cast<int>(std::floor((eye + static_cast<double>(v) + inside) * kSquares));
    };
    return (mix_up(square(camera_.eye.x, from_eye.x, 0), square(camera_.eye.y, from_eye.y, 1), square(camera_.eye.z, from_eye.z, 2)) & 3) == 0;
}

const Material& SoftwarePainter::material_of(std::uint32_t look) const {
    return (look >> 16 & 7) == kModelSide ? model_materials_.at(look & 0xffff) : materials_.at(look & 0xffff);
}

Vec3 SoftwarePainter::colour_of(const Face& face, Vec3 from_eye) const {
    const std::uint32_t side = face.look >> 16 & 7;
    if (side == kModelSide) {
        return through_haze(day_, lit(material_of(face.look), unpack_direction(face.look >> 19), from_eye, false, 1), from_eye);
    }
    const auto way = static_cast<Side>(side);
    const float corners = face.layer == Layer::see_through || face.cells == nullptr ? 1 : open_to_sky(*face.cells, way, (from_eye - face.corner) * (1 / face.cell));
    return through_haze(day_, lit(material_of(face.look), normal_of(way), from_eye, true, corners), from_eye);
}

// As shaders/glass.glsl. A pane mirrors 2 / (1 + R) times what one surface mirrors, and 1 / (1 + R) times as much as there gets in; and black glass shows what is mirrored alone.
// What is of metal has one surface, and nothing goes through it.
SoftwarePainter::Pane SoftwarePainter::pane_of(const Face& face, Vec3 from_eye) const {
    Material painted = material_of(face.look), black = painted;
    const float metal = painted.metal;
    if (painted.glows) {
        return {colour_of(face, from_eye), painted.opacity};
    }
    const std::uint32_t side = face.look >> 16 & 7;
    const Vec3 normal = side == kModelSide ? unpack_direction(face.look >> 19) : normal_of(static_cast<Side>(side));
    const Vec3 of_metal = metal > 0 && !painted.glows ? [&] {
        Material whole = painted;
        whole.metal = 1;
        return lit(whole, normal, from_eye, false, 1) * metal;
    }()
                                                      : Vec3{};
    painted.metal = 0;
    painted.red *= painted.opacity, painted.green *= painted.opacity, painted.blue *= painted.opacity;
    black.red = black.green = black.blue = 0;
    black.metal = 0;
    const float once = back_from_around(black, std::max(-dot(normal, unit(from_eye)), 1e-4F)).mirrored.x, hides = std::max(1 - (1 - metal) * (1 - painted.opacity) * (1 - once) / (1 + once), 1.0F / 64);
    return {through_haze(day_, ((lit(painted, normal, from_eye, false, 1) + lit(black, normal, from_eye, false, 1)) * ((1 - metal) / (1 + once)) + of_metal) * (1 / hides), from_eye), hides};
}

// The sums of shaders/light.glsl, without the air before it.
Vec3 SoftwarePainter::lit(const Material& material, Vec3 normal, Vec3 from_eye, bool in_cells, float corners) const {
    Vec3 colour{material.red, material.green, material.blue};
    if (material.glows) {
        colour = colour * day_.glowing;
    } else {
        Material painted = material;
        const float distance = std::sqrt(dot(from_eye, from_eye));
        if (in_cells && material.pattern == 0 && distance < 200) {
            // Each block is painted a little lighter or darker, so that near ones can be told apart. Not where a pattern makes one surface of them.
            const auto cell = [&](double eye, float v, float outward) { return static_cast<int>(std::floor(eye + static_cast<double>(v) - 0.01 * static_cast<double>(outward))); };
            const std::uint32_t chance = mix_up(cell(camera_.eye.x, from_eye.x, normal.x), cell(camera_.eye.y, from_eye.y, normal.y), cell(camera_.eye.z, from_eye.z, normal.z)) & 0xff;
            const float by = 1 + (static_cast<float>(chance) / 255 - 0.5F) * 0.16F * (1 - distance / 200);
            painted.red = std::min(painted.red * by, 1.0F), painted.green = std::min(painted.green * by, 1.0F), painted.blue = std::min(painted.blue * by, 1.0F);
        }
        colour = thrown_back(day_, painted, normal, from_eye, corners, lit_cells_.at(camera_.eye + from_eye, normal));
        for (const Lamp& lamp : lamps_) {
            colour = colour + lit_by(lamp, lamp.at - camera_.eye, painted, normal, from_eye);
        }
    }
    return colour;
}

}  // namespace engine
