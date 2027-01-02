#include "engine/still/trace.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "engine/still/chances.hpp"
#include "engine/still/colours.hpp"

namespace engine::still {

namespace {

constexpr float kFar = 1e6F;       // metres: then there is only what lies beyond
constexpr int kSureOf = 4;         // so many surfaces a path meets before it may end by chance
constexpr float kMostSure = 0.98F;
constexpr int kTile = 16;          // pixels each way, for one thread at a time
constexpr float kStillThere = 0.9999F;  // of the way to a lamp is asked, or the lamp itself would stand in it

// How much a way counts that another one could have found as well.
float counts(float own, float other) {
    const float a = own * own, b = other * other;
    return a + b > 0 ? a / (a + b) : 0;
}

class Path {
public:
    Path(const World& world, const Beyond& beyond, const Rules& rules, Chances chances) : world_(world), beyond_(beyond), rules_(rules), chances_(chances) {}

    Vec3 follow(Vec3 from, Vec3 way) {
        from_ = from, way_ = way;
        int met = 0;
        for (int i = 0; i < 4 * rules_.longest && met < rules_.longest; ++i) {
            const World::Meets meets = world_.first(from_, way_, kFar, by_eye_);
            const float in_air = beyond_.has_air() && meets ? -std::log(1 - chances_.one()) * beyond_.air_metres() : kFar;
            meet_lamps(std::min(meets ? meets.far : kFar, in_air));
            if (!meets) {
                leave();
                break;
            }
            if (in_air < meets.far) {
                end_in_air(from_ + way_ * in_air);
                break;
            }
            Point point = world_.point(meets, from_, way_);
            if (point.there < 1 && chances_.one() >= point.there) {
                start(point.at, point.flat, point.off, way_);
                continue;
            }
            take_glow(point, meets);
            ++met;
            if (!go_on(point) || !lives(met)) {
                break;
            }
        }
        return light_;
    }

private:
    // By which chance the way was found, if what it meets could also have been asked directly.
    struct Found {
        bool asked = false;      // no: then it counts fully
        bool done = false;       // it has been asked for all of that already, through glass
        float chance = 0;
        Vec3 from, normal;       // where that was
    };

    void start(Vec3 at, Vec3 flat, float off, Vec3 way) { from_ = at + flat * (dot(flat, way) > 0 ? off : -off), way_ = way; }

    float share_of(float other) const { return !found_.asked ? 1 : found_.done ? 0 : counts(found_.chance, other); }

    void meet_lamps(float most) {
        if (by_eye_ || (found_.asked && found_.done)) {  // lamps themselves are not drawn: what one sees of them is the thing that glows
            return;
        }
        world_.sources().balls_on(from_, way_, most, [&](std::uint32_t source, float) {
            const Vec3 at = found_.asked ? found_.from : from_;
            const float other = found_.asked ? world_.sources().chance_of(source, at, found_.normal) * world_.sources().chance_towards(source, at, way_, 0) : 0;
            light_ = light_ + times(left_, world_.sources().light_of_ball(source, at)) * share_of(other);
        });
    }

    void leave() {
        light_ = light_ + times(left_, by_eye_ ? beyond_.seen(way_) : beyond_.arrives(way_, wide_));
        if (beyond_.on_sun(way_)) {
            light_ = light_ + times(left_, beyond_.sun_disc()) * share_of(Beyond::sun_chance());
        }
    }

    // The air sends sky's light and the sun's to the eye, where these get to it. The sky is asked at one place above.
    void end_in_air(Vec3 at) {
        const Beyond::Air air = beyond_.air(way_);
        const auto [a, b] = chances_.two();
        const float flat = std::sqrt(1 - a * a), round = 2 * std::numbers::pi_v<float> * b;
        if (world_.is_open(at, {flat * std::cos(round), a, flat * std::sin(round)})) {
            light_ = light_ + times(left_, air.of_sky);
        }
        if (beyond_.has_sun()) {
            light_ = light_ + times(times(left_, air.of_sun), world_.passes(at, beyond_.to_sun(), kFar));
        }
    }

    void take_glow(const Point& point, const World::Meets& meets) {
        const Vec3 glow = by_eye_ ? point.shown : point.lights;
        if (is_dark(glow)) {
            return;
        }
        float share = 1;
        if (const std::uint32_t source = world_.source_of(meets.which); source != Sources::kNone) {
            if (!world_.sources().glowing(source)->both_sides && dot(point.flat, way_) > 0) {
                return;
            }
            if (found_.asked) {
                const float far = length(point.at - found_.from);  // not meets.far: it may have gone through a hole on the way
                share = share_of(world_.sources().chance_of(source, found_.from, found_.normal) * world_.sources().chance_towards(source, found_.from, way_, far));
            }
        } else if (dot(point.flat, way_) > 0) {
            return;
        }
        light_ = light_ + times(left_, glow) * share;
    }

    bool lives(int met) {
        if (met < kSureOf) {
            return true;
        }
        const float sure = std::min(most(left_), kMostSure);
        if (!(chances_.one() < sure)) {
            return false;
        }
        left_ = left_ * (1 / sure);
        return true;
    }

    // Asks sun and lamps, and chooses where it goes from here. False: nowhere.
    bool go_on(Point& point) {
        const Vec3 to_eye = way_ * -1;
        const bool behind = dot(point.flat, to_eye) < 0;
        const Vec3 flat = behind ? point.flat * -1 : point.flat;
        Vec3 normal = behind ? point.normal * -1 : point.normal;
        constexpr float kLeast = 1e-3F;
        if (const float leans = dot(normal, to_eye); leans < kLeast) {  // smooth or uneven, it still has to be seen from here
            normal = unit(normal + to_eye * (kLeast - leans));
        }
        if (dulled_ && rules_.soft_spots > 0) {
            point.stuff.rough = std::max(point.stuff.rough, point.stuff.glass == Stuff::Glass::none ? rules_.soft_spots : 0.0F);
            point.stuff.varnish_rough = std::max(point.stuff.varnish_rough, rules_.soft_spots);
        }
        const bool body = point.stuff.glass == Stuff::Glass::body;
        const Scatter scatter(point.stuff, normal, to_eye, body && behind);
        const Vec3 above = (behind ? point.at : point.lifted) + flat * point.off, below = point.at - flat * point.off;
        const auto begins = [&](Vec3 way) { return dot(way, flat) > 0 ? above : below; };
        const auto stays = [&](Vec3 way) { return (dot(way, flat) > 0) == (dot(way, normal) > 0); };  // on the side on which the smooth surface has it
        const Vec3 towards = scatter.lit_from_behind() ? Vec3{} : flat;
        ask_sun(scatter, begins, stays);
        ask_lamp(scatter, towards, begins, stays);

        const float which = chances_.one();
        const Scatter::Goes goes = scatter.on(which, chances_.two());
        if (is_dark(goes.weight)) {
            return false;
        }
        left_ = times(left_, goes.weight);
        if (goes.through) {
            if (dot(goes.way, flat) >= 0) {
                return false;
            }
            from_ = below, way_ = goes.way;
            found_.done = found_.done || goes.bent;  // and what lies behind has been asked from before the glass, straight through it
            return true;
        }
        if (!stays(goes.way)) {
            return false;
        }
        from_ = begins(goes.way), way_ = goes.way;
        wide_ = goes.wide, by_eye_ = false;
        dulled_ = dulled_ || mean(goes.wide) > 0.5F;
        found_ = {.asked = true, .done = false, .chance = goes.chance, .from = from_, .normal = towards};
        return true;
    }

    template <typename Begins, typename Stays>
    void ask_sun(const Scatter& scatter, const Begins& begins, const Stays& stays) {
        if (!beyond_.has_sun()) {
            return;
        }
        const auto [a, b] = chances_.two();
        const Vec3 way = beyond_.to_sun(a, b);
        const Scatter::Sent sent = scatter.from(way);
        if (is_dark(sent.light) || !stays(way)) {
            return;
        }
        const Vec3 arrives = times(beyond_.sun_disc(), world_.passes(begins(way), way, kFar));
        light_ = light_ + times(times(left_, sent.light), arrives) * (counts(Beyond::sun_chance(), sent.chance) / Beyond::sun_chance());
    }

    template <typename Begins, typename Stays>
    void ask_lamp(const Scatter& scatter, Vec3 normal, const Begins& begins, const Stays& stays) {
        const Sources& sources = world_.sources();
        if (sources.empty()) {
            return;
        }
        const float which = chances_.one();
        const auto where = chances_.two();
        const Vec3 from = begins(normal == Vec3{} ? way_ * -1 : normal);
        const Sources::Picked picked = sources.pick(from, normal, which);
        if (picked.source == Sources::kNone) {
            return;
        }
        const Sources::Towards towards = sources.towards(picked.source, from, where);
        if (!(towards.chance > 0)) {
            return;
        }
        const Scatter::Sent sent = scatter.from(towards.way);
        if (is_dark(sent.light) || !stays(towards.way)) {
            return;
        }
        const Glowing* const glowing = sources.glowing(picked.source);
        const float chance = picked.chance * towards.chance, air = beyond_.has_air() ? std::exp(-towards.far / beyond_.air_metres()) : 1;
        const Vec3 light = times(glowing != nullptr ? world_.light_of(*glowing, towards.on) : towards.light, sent.light);
        if (!is_dark(light)) {
            light_ = light_ + times(times(left_, light), world_.passes(begins(towards.way), towards.way, towards.far * kStillThere)) * (air * counts(chance, sent.chance) / chance);
        }
    }

    const World& world_;
    const Beyond& beyond_;
    const Rules& rules_;
    Chances chances_;
    Vec3 from_, way_;
    Vec3 left_{1, 1, 1}, light_{};
    Vec3 wide_{};         // how widely the last surface looks round
    bool by_eye_ = true;  // so far it went only through glass and holes
    bool dulled_ = false;
    Found found_;
};

// How far from the middle of a pixel a path may begin: most near it, none beyond the next pixel's middle. So edges are smooth and nothing looks soft.
float off_middle(float chance) { return chance < 0.5F ? std::sqrt(2 * chance) - 1 : 1 - std::sqrt(2 - 2 * chance); }

}  // namespace

std::vector<std::string_view> always_left_out() {
    return {"clouds: none are seen, but what they add to the light of the sky is in it",
            "haze takes light from what is far and sends that of the sky and the sun, in shadow less; the glow of lamps in it is missing",
            "light that a body of glass bundles: behind it lies a plain shadow in its tint instead",
            "surfaces are seen from both sides, where the card leaves out the backs of what has no holes"};
}

Light trace(const World& world, const Beyond& beyond, const Camera& camera, int width, int height, const Rules& rules, Jobs& jobs) {
    if (width < 1 || height < 1 || rules.paths < 1 || rules.longest < 1) {
        throw std::invalid_argument("a slow picture needs a pixel, and a path for each");
    }
    Light out{width, height, std::vector<Vec3>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height))};
    const int across = (width + kTile - 1) / kTile, down = (height + kTile - 1) / kTile;
    jobs.for_each(static_cast<std::size_t>(across) * static_cast<std::size_t>(down), [&](std::size_t tile) {
        const int left = static_cast<int>(tile % static_cast<std::size_t>(across)) * kTile, top = static_cast<int>(tile / static_cast<std::size_t>(across)) * kTile;
        for (int y = top; y < std::min(top + kTile, height); ++y) {
            for (int x = left; x < std::min(left + kTile, width); ++x) {
                std::array<double, 3> sum{};
                for (int i = 0; i < rules.paths; ++i) {
                    Chances chances(x, y, static_cast<std::uint32_t>(i), rules.seed);
                    const auto [a, b] = chances.two();
                    const float right = (static_cast<float>(x) + 0.5F + off_middle(a)) / static_cast<float>(width) * 2 - 1, up = 1 - (static_cast<float>(y) + 0.5F + off_middle(b)) / static_cast<float>(height) * 2;
                    const Vec3 to = camera.forward + camera.right * (right * camera.half_width) + camera.up * (up * camera.half_height), way = unit(to);
                    const Vec3 light = Path(world, beyond, rules, chances).follow(to * camera.nearest, way);
                    if (std::isfinite(light.x + light.y + light.z)) {
                        sum[0] += static_cast<double>(light.x), sum[1] += static_cast<double>(light.y), sum[2] += static_cast<double>(light.z);
                    }
                }
                const double by = 1.0 / rules.paths;
                out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = {static_cast<float>(sum[0] * by), static_cast<float>(sum[1] * by), static_cast<float>(sum[2] * by)};
            }
        }
    });
    return out;
}

}  // namespace engine::still
