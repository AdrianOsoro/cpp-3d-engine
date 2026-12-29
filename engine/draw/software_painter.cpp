#include "engine/draw/software_painter.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "engine/draw/directions.hpp"

namespace engine {

namespace {

constexpr int kStrip = 16;  // rows of the picture that one job paints
const Vec3 kSun = unit({-0.55F, 0.85F, 0.62F});  // south-west, afternoon
constexpr float kHazeDistance = 6000;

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

std::uint8_t to_screen(float light) {
    light = light / (1 + light * 0.35F) * 1.12F;  // bright places keep some difference
    return static_cast<std::uint8_t>(std::clamp(std::pow(light, 1 / 2.2F), 0.0F, 1.0F) * 255);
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

MeshHandle SoftwarePainter::keep(const Mesh& mesh) {
    if (free_.empty()) {
        meshes_.push_back(mesh);
        return static_cast<MeshHandle>(meshes_.size() - 1);
    }
    const std::uint32_t place = free_.back();
    free_.pop_back();
    meshes_[place] = mesh;
    return static_cast<MeshHandle>(place);
}

void SoftwarePainter::forget(MeshHandle mesh) {
    const auto place = static_cast<std::uint32_t>(mesh);
    meshes_.at(place) = {};
    free_.push_back(place);
}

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
    const Mesh& mesh = meshes_.at(static_cast<std::uint32_t>(item.mesh));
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
            colours_[at] = point.inverse_depth > 0 ? colour_of(*point.face, direction * (1 / point.inverse_depth))
                                                   : sky(unit(direction));
        }
    }
    std::ranges::stable_sort(clear, std::ranges::greater{}, &Face::distance);
    for (const Face* face : clear) {
        const float a = material_of(face->look).opacity;
        each_row(*face, top, bottom, [&](int from, int to, int y) {
            for (int x = from; x < to; ++x) {
                const std::size_t at = row_start(y) + static_cast<std::size_t>(x);
                const float inverse = depth_at(*face, x, y);
                if (inverse > points_[at].inverse_depth) {
                    const Colour over = colour_of(*face, ray(static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F) * (1 / inverse));
                    Colour& under = colours_[at];
                    under = {under.r * (1 - a) + over.r * a, under.g * (1 - a) + over.g * a, under.b * (1 - a) + over.b * a};
                }
            }
        });
    }
    for (std::size_t at = row_start(top); at < row_start(bottom); ++at) {
        rgb_[3 * at] = to_screen(colours_[at].r);
        rgb_[3 * at + 1] = to_screen(colours_[at].g);
        rgb_[3 * at + 2] = to_screen(colours_[at].b);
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

SoftwarePainter::Colour SoftwarePainter::colour_of(const Face& face, Vec3 from_eye) const {
    const std::uint32_t side = face.look >> 16 & 7;
    if (side == kModelSide) {
        return lit(material_of(face.look), unpack_direction(face.look >> 19), from_eye, false, 1);
    }
    const auto way = static_cast<Side>(side);
    const float corners = face.layer == Layer::see_through || face.cells == nullptr ? 1 : open_to_sky(*face.cells, way, (from_eye - face.corner) * (1 / face.cell));
    return lit(material_of(face.look), normal_of(way), from_eye, true, corners);
}

SoftwarePainter::Colour SoftwarePainter::lit(const Material& material, Vec3 normal, Vec3 from_eye, bool in_cells, float corners) const {
    const float distance = std::sqrt(dot(from_eye, from_eye));
    float light_r = 1, light_g = 1, light_b = 1;
    if (!material.glows) {
        const float sun = std::max(0.0F, dot(kSun, normal));
        const float open = 0.62F + 0.38F * normal.y;
        light_r = 2.1F * sun + (0.52F * open + 0.10F) * corners;
        light_g = 1.9F * sun + (0.62F * open + 0.09F) * corners;
        light_b = 1.55F * sun + (0.80F * open + 0.08F) * corners;
        if (in_cells && distance < 200) {
            // Each block a little lighter or darker, so that near ones can be told apart.
            const auto cell = [&](double eye, float v, float outward) { return static_cast<int>(std::floor(eye + static_cast<double>(v) - 0.01 * static_cast<double>(outward))); };
            const std::uint32_t chance = mix_up(cell(camera_.eye.x, from_eye.x, normal.x), cell(camera_.eye.y, from_eye.y, normal.y), cell(camera_.eye.z, from_eye.z, normal.z)) & 0xff;
            const float shade = 1 + (static_cast<float>(chance) / 255 - 0.5F) * 0.16F * (1 - distance / 200);
            light_r *= shade;
            light_g *= shade;
            light_b *= shade;
        }
    }
    const float haze = 0.75F * (1 - std::exp(-distance / kHazeDistance));
    const Colour air = sky(Vec3{0, 0, 0});
    return {material.red * light_r * (1 - haze) + air.r * haze, material.green * light_g * (1 - haze) + air.g * haze, material.blue * light_b * (1 - haze) + air.b * haze};
}

SoftwarePainter::Colour SoftwarePainter::sky(Vec3 direction) const {
    const float high = std::clamp(direction.y * 1.6F, 0.0F, 1.0F);
    return {0.72F - 0.48F * high, 0.82F - 0.37F * high, 0.93F - 0.11F * high};
}

}  // namespace engine
