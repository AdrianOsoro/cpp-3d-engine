#include "engine/render/simpler.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

#include "engine/base/jobs.hpp"
#include "engine/render/collapse.hpp"
#include "engine/render/corner_lists.hpp"
#include "engine/render/joined.hpp"
#include "engine/render/nearest.hpp"

namespace engine {

namespace {

constexpr std::size_t kPortion = 2048;     // points that one job measures
constexpr double kBeyond = 2;              // what a step costs counts normals and pictures too, so it can be more than how far the surface is off: so many times the error is tried
constexpr double kPays = 0.75;             // a level with more than this part of the triangles of the one before is not worth its memory
constexpr std::size_t kFewest = 32;        // nor is one of a thing that has no more triangles than these
constexpr float kLargestError = 0.25F;     // nor one that is off by more than this part of its size
constexpr std::size_t kCloseEnough = 100;  // of the triangles one in so many may be too many when the error was given

class Simplifying {
public:
    Simplifying(std::span<const Shape* const> shapes, const SimplerRules& rules, Jobs* jobs) : shapes_(shapes), jobs_(jobs), all_(joined(shapes)) {
        if (!rules.shines.empty() && rules.shines.size() != shapes.size()) {
            throw std::invalid_argument("how much light counts is said of each shape of a thing, or of none");
        }
        std::vector<double> shines(shapes.size(), static_cast<double>(rules.shine));
        std::ranges::copy(rules.shines, shines.begin());
        if (!std::ranges::all_of(shines, [](double one) { return one >= 0 && std::isfinite(one); })) {
            throw std::invalid_argument("how much light counts for a simpler shape is a number, not less than 0");
        }
        if (!(rules.error >= 0)) {
            throw std::invalid_argument("how far a simpler shape may be off is a number of metres, not less than 0");
        }
        const double shine = shines.empty() ? 0 : std::ranges::max(shines), most = kBeyond * (1 + shine) * static_cast<double>(rules.error) / all_.size;
        if (shine == 0) {
            shines.clear();
        }
        done_ = collapse(shapes, all_, {.triangles = rules.triangles, .cost = most * most, .borders_stay = rules.borders_stay, .shines = std::move(shines)});
        is_used_.assign(all_.points.size(), 0);
        std::ranges::for_each(all_.triangles, [&](std::uint32_t corner) { is_used_[all_.point_of[corner]] = 1; });
    }

    std::size_t triangles() const { return all_.shape_of.size(); }
    std::size_t steps() const { return done_.steps.size(); }
    float size() const { return static_cast<float>(all_.size); }
    std::size_t triangles_after(std::size_t steps) const { return steps == 0 ? triangles() : done_.steps[steps - 1].triangles; }
    std::size_t steps_until(std::size_t triangles) const {  // the fewest that leave no more, or all there are
        return triangles >= this->triangles() ? 0 : std::min<std::size_t>(static_cast<std::size_t>(std::ranges::partition_point(done_.steps, [&](const Collapses::Step& one) { return one.triangles > triangles; }) - done_.steps.begin()) + 1, steps());
    }
    float error_after(std::size_t steps);
    float seen_after(std::size_t steps, float error) const {  // the costs only grow from step to step
        return steps == 0 ? error : std::max(error, static_cast<float>(std::min(std::sqrt(done_.steps[steps - 1].cost) * all_.size, static_cast<double>(std::numeric_limits<float>::max()))));
    }
    SimplerThing thing_after(std::size_t steps, float error);

private:
    template <typename Place>
    double largest(const NearestTriangle& surface, std::size_t count, double known, const Place& place);

    std::span<const Shape* const> shapes_;
    Jobs* jobs_;
    JoinedShapes all_;
    Collapses done_;
    std::vector<std::uint8_t> is_used_;  // of each point: whether the old shape has a triangle there
    std::optional<NearestTriangle> old_surface_;  // made when it is first asked for
    std::vector<std::uint32_t> corners_, which_;
};

// The square of how far the worst of these points is from the surface, or `known` if none is farther than that. place(i, at) gives point i, or says false if it does not count.
// Only the worst matters, and points that follow each other lie near each other: so most of them need not be looked for at all.
template <typename Place>
double Simplifying::largest(const NearestTriangle& surface, std::size_t count, double known, const Place& place) {
    constexpr double kAnywhere = 4, kMore = 1 + 1e-9;  // nothing is farther apart than 1; and more than rounding may take away
    std::vector<double> of((count + kPortion - 1) / kPortion, known);
    const auto portion = [&](std::size_t i) {
        double most = known, before = kAnywhere;
        Exact3 last, at;
        for (std::size_t one = i * kPortion; one < std::min(count, (i + 1) * kPortion); ++one) {
            if (!place(one, at)) {
                continue;
            }
            const double no_more = before < kAnywhere ? (std::sqrt(before) + length(at - last)) * kMore : 2;
            if (no_more * no_more > most) {
                before = surface.squared(at, std::min(no_more * no_more, kAnywhere), most), last = at;
                most = std::max(most, before);
            }
        }
        of[i] = most;
    };
    if (jobs_ != nullptr) {
        jobs_->for_each(of.size(), portion);
    } else {
        for (std::size_t i = 0; i < of.size(); ++i) {
            portion(i);
        }
    }
    return of.empty() ? known : *std::ranges::max_element(of);
}

float Simplifying::error_after(std::size_t steps) {
    if (steps == 0) {
        return 0;
    }
    done_.after(all_, steps, corners_, which_);
    std::vector<Exact3> now;
    now.reserve(corners_.size());
    std::vector<std::uint8_t> stays(all_.points.size(), 0);
    for (const std::uint32_t corner : corners_) {
        now.push_back(all_.points[all_.point_of[corner]]);
        stays[all_.point_of[corner]] = 1;
    }
    double worst = 0;  // squared, in parts of its size
    for (std::size_t piece = 0; piece < all_.piece_size.size(); ++piece) {
        worst = done_.piece_since[piece] < steps ? std::max(worst, all_.piece_size[piece] * all_.piece_size[piece]) : worst;
    }
    worst = largest(NearestTriangle(now), all_.points.size(), worst, [&](std::size_t point, Exact3& at) {
        at = all_.points[point];
        return is_used_[point] != 0 && stays[point] == 0 && done_.piece_since[all_.piece_of[point]] >= steps;
    });
    if (!old_surface_) {
        std::vector<Exact3> old;
        old.reserve(all_.triangles.size());
        std::ranges::for_each(all_.triangles, [&](std::uint32_t corner) { old.push_back(all_.points[all_.point_of[corner]]); });
        old_surface_.emplace(old);
    }
    worst = largest(*old_surface_, 4 * which_.size(), worst, [&](std::size_t i, Exact3& at) {
        const std::size_t first = i / 4 * 3, old = 3 * std::size_t{which_[i / 4]};
        const Exact3 a = now[first], b = now[first + 1], c = now[first + 2];
        at = i % 4 == 0 ? (a + b + c) * (1.0 / 3) : i % 4 == 1 ? (a + b) * 0.5 : i % 4 == 2 ? (b + c) * 0.5 : (c + a) * 0.5;
        return corners_[first] != all_.triangles[old] || corners_[first + 1] != all_.triangles[old + 1] || corners_[first + 2] != all_.triangles[old + 2];  // or it is one of the old ones
    });
    constexpr float kMost = std::numeric_limits<float>::max();
    const double metres = std::sqrt(worst) * all_.size;
    return metres >= static_cast<double>(kMost) ? kMost : worst > Collapses::kRounding ? std::nextafter(static_cast<float>(metres), kMost) : 0;
}

SimplerThing Simplifying::thing_after(std::size_t steps, float error) {
    done_.after(all_, steps, corners_, which_);
    SimplerThing out{.shapes = std::vector<SimplerShape>(shapes_.size()), .triangles = which_.size(), .error = error, .seen = seen_after(steps, error)};
    std::vector<std::vector<std::uint32_t>> triangles(shapes_.size());
    for (std::size_t i = 0; i < which_.size(); ++i) {
        const std::uint32_t shape = all_.shape_of[which_[i]];
        for (std::size_t k = 0; k < 3; ++k) {
            triangles[shape].push_back(corners_[3 * i + k] - all_.first_corner[shape]);
        }
    }
    for (std::size_t i = 0; i < shapes_.size(); ++i) {
        SimplerShape& one = out.shapes[i];
        one.from = in_order_of_use(triangles[i], shapes_[i]->corners.size());
        one.shape = with_corners(*shapes_[i], one.from);
        one.shape.triangles = std::move(triangles[i]);
        one.error = error, one.seen = out.seen;
    }
    return out;
}

SimplerShape alone(SimplerThing&& thing) { return std::move(thing.shapes.front()); }

}  // namespace

SimplerThing simpler(std::span<const Shape* const> shapes, const SimplerRules& rules, Jobs* jobs) {
    Simplifying all(shapes, rules, jobs);
    std::size_t good = 0, bad = all.steps() + 1, next = all.steps();
    float error = 0;
    // The steps are chosen by what each costs, which is a mean and not the worst place. So the last that will do is looked for by measuring.
    while (good + 1 < bad) {
        const float there = all.error_after(next);
        if (there <= rules.error) {
            good = next, error = there;
        } else {
            bad = next;
        }
        if (bad > all.steps() || (all.triangles_after(good) - all.triangles_after(bad)) * kCloseEnough <= all.triangles_after(bad)) {
            break;
        }
        next = good + (bad - good) / 2;
    }
    return all.thing_after(good, error);
}

std::vector<SimplerThing> simpler_levels(std::span<const Shape* const> shapes, const SimplerRules& rules, Jobs* jobs) {
    Simplifying all(shapes, rules, jobs);
    std::vector<SimplerThing> out;
    std::size_t before = all.triangles();
    float error = 0;
    while (before > std::max(kFewest, rules.triangles)) {
        const std::size_t steps = all.steps_until(std::max(before / 2, rules.triangles));
        const std::size_t triangles = all.triangles_after(steps);
        if (static_cast<double>(triangles) > kPays * static_cast<double>(before)) {
            break;
        }
        error = std::max(error, all.error_after(steps));
        if (error > std::min(rules.error, kLargestError * all.size())) {
            break;
        }
        out.push_back(all.thing_after(steps, error));
        before = triangles;
    }
    return out;
}

SimplerShape simpler(const Shape& shape, const SimplerRules& rules, Jobs* jobs) {
    const Shape* const one = &shape;
    return alone(simpler(std::span(&one, 1), rules, jobs));
}

std::vector<SimplerShape> simpler_levels(const Shape& shape, const SimplerRules& rules, Jobs* jobs) {
    const Shape* const one = &shape;
    std::vector<SimplerThing> levels = simpler_levels(std::span(&one, 1), rules, jobs);
    std::vector<SimplerShape> out;
    out.reserve(levels.size());
    std::ranges::for_each(levels, [&](SimplerThing& level) { out.push_back(alone(std::move(level))); });
    return out;
}

}  // namespace engine
