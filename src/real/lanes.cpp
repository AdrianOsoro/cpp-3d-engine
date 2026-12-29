#include "real/lanes.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "real/survey.hpp"

namespace real {

namespace {

constexpr float kParked = 2.3f;      // a parked car with its door shut
constexpr float kNarrowLane = 2.4f;  // below this parked cars take part of the lane

std::vector<std::string> split(std::string_view text, char at) {
    std::vector<std::string> parts;
    while (!text.empty()) {
        const auto end = std::min(text.find(at), text.size());
        parts.emplace_back(text.substr(0, end));
        text.remove_prefix(std::min(text.size(), end + 1));
    }
    return parts;
}

}  // namespace

int half_blocks(float metres) { return static_cast<int>(std::lround(metres * 2)); }
double feet_at(int halves) { return kSea + 1 + halves / 2.0; }
bool has_kerb(const Way& way) { return sort_of(way) == Sort::road && !is_motorway(way); }

CrossSection cross_section(const Way& way) {
    CrossSection c;
    const float half = std::max(way.width, 1.5f) / 2;
    c.kerb_left = -half;
    c.kerb_right = half;
    int forward = std::max<int>(1, way.lanes), back = way.one_way ? 0 : std::max<int>(way.lanes_back, 0);
    if (!way.one_way && back == 0) {
        back = 1;  // nobody said it was one way, so there is somebody coming
    }
    float left = -half, right = half;
    const auto park = [&](bool wanted, bool on_left) {
        if (wanted && (right - left - kParked) / static_cast<float>(forward + back) >= kNarrowLane) {
            (on_left ? c.parked_left : c.parked_right) = on_left ? Strip{left, left + kParked} : Strip{right - kParked, right};
            (on_left ? left : right) += on_left ? kParked : -kParked;
        }
    };
    park(way.parking_left, true);
    park(way.parking_right, false);
    const float wide = (right - left) / static_cast<float>(forward + back);
    const auto turns = split(way.turn_lanes, '|');
    auto turns_back = split(way.turn_lanes_back, '|');
    std::ranges::reverse(turns_back);  // the map counts from the left of those who drive there
    for (int i = 0; i < forward + back; ++i) {
        const bool ahead = i < forward;
        const auto& words = ahead ? turns : turns_back;
        const std::size_t n = static_cast<std::size_t>(ahead ? i : i - forward);
        c.lanes.push_back({left + wide * (static_cast<float>(i) + 0.5f), wide, ahead, words.size() == static_cast<std::size_t>(ahead ? forward : back) ? words[n] : ""});
    }
    if (has_kerb(way)) {
        const bool city = way.width >= 9 || way.kind < WayKind::residential;
        const float from = city ? 1 : 3, to = 5;  // a quiet street has grass behind its kerb
        if (way.footpath_left) {
            c.footpath_left = {-half - to, -half - from};
        }
        if (way.footpath_right) {
            c.footpath_right = {half + from, half + to};
        }
    }
    return c;
}

StreetPlan::StreetPlan(const Tile& tile) : StreetPlan(std::make_shared<const Survey>(survey_streets(tile))) {}

StreetPlan::StreetPlan(std::shared_ptr<const Survey> survey) : survey_(std::move(survey)) {
    course_of_.assign(survey_->tile->ways.size(), -1);
    for (std::size_t c = 0; c < survey_->courses.size(); ++c) {
        course_of_[static_cast<std::size_t>(survey_->courses[c].way - survey_->tile->ways.data())] = static_cast<int>(c);
    }
    find_junctions();
}

Metres StreetPlan::place(std::size_t index, float along, float side) const {
    const int c = course_of_[index];
    if (c < 0) {
        return {};
    }
    const Course& course = survey_->courses[static_cast<std::size_t>(c)];
    const Metres at = course.at(along).at, ahead = course.ahead(along);
    return {at.x - ahead.z * side, at.z + ahead.x * side};
}

double StreetPlan::surface(std::size_t index, float along, float side) const {
    const int c = course_of_[index];
    if (c < 0) {
        return 0;
    }
    const Course& course = survey_->courses[static_cast<std::size_t>(c)];
    // A block has one height, that of its middle.
    const Metres at = place(index, along, side), ahead = course.ahead(along);
    const double dx = column(at.x) + 0.5 - at.x, dz = column(at.z) + 0.5 - at.z;
    along = std::clamp(along + static_cast<float>(dx * ahead.x + dz * ahead.z), 0.f, course.length());
    side += static_cast<float>(dz * ahead.x - dx * ahead.z);
    const Sample middle = course.at(along);
    float level = middle.base + middle.raise;
    if (course.storey == 0) {
        // Where roads lie on top of each other at a junction on a slope, the block belongs to the nearest of them and has its height.
        // Roads that part to different levels keep their own.
        constexpr float kSameRoad = 0.75f;  // so that nobody drives over a step of more than a block
        const Near* owner = sort_of(*course.way) == Sort::road ? survey_->storeys.at(0).find(Sort::road, column(at.x), column(at.z)) : nullptr;
        const float raise = owner != nullptr && owner->course >= 0 && owner->out <= 0 ? survey_->courses[static_cast<std::size_t>(owner->course)].at(owner->s).raise : middle.raise;
        level = survey_->land.near(column(at.x), column(at.z)) + (std::abs(raise - middle.raise) <= kSameRoad ? raise : middle.raise);
    }
    // Every carriageway lies half a block down, also a freeway without kerbs: there is no step where it joins a street.
    const bool sunk = middle.in_road || (sort_of(*course.way) == Sort::road && std::abs(side) <= course.half_at(along));
    return feet_at(half_blocks(level) - (sunk ? kKerbHalves : 0));
}

float StreetPlan::half_width(std::size_t index, float along) const {
    const int c = course_of_[index];
    return c < 0 ? 0 : survey_->courses[static_cast<std::size_t>(c)].half_at(along);
}

float StreetPlan::length(std::size_t index) const {
    const int c = course_of_[index];
    return c < 0 ? 0 : survey_->courses[static_cast<std::size_t>(c)].length();
}

void StreetPlan::find_junctions() {
    for (const Junction& j : survey_->junctions) {
        JunctionShape shape{j.node, j.cluster, j.at, {}, {}, j.lights, j.roundabout};
        std::vector<std::pair<double, Metres>> round;
        for (const Arm& arm : j.arms) {
            const Course& c = survey_->courses[static_cast<std::size_t>(arm.course)];
            const auto along = [&](float gap) { return std::clamp(arm.s + static_cast<float>(arm.outward) * gap, 0.f, c.length()); };
            ArmEnd end{j.node, c.way->id, arm.s, -1, along(arm.mouth), arm.outward, Wait::none, false};
            for (const Mouth& m : c.mouths) {
                if (m.node == j.node && m.outward == arm.outward) {
                    end.stop_at = m.stop;
                    end.walk = m.walk;
                    end.wait = m.stop < 0 ? Wait::none : m.hold == Hold::lights ? Wait::lights : m.hold == Hold::stop ? Wait::stop_sign : Wait::give_way;
                }
            }
            shape.arms.push_back(end);
            const Metres at = c.at(end.clear_at).at, ahead = c.ahead(end.clear_at);
            for (const float side : {-c.half_at(end.clear_at), c.half_at(end.clear_at)}) {
                const Metres p{at.x - ahead.z * side, at.z + ahead.x * side};
                round.emplace_back(std::atan2(p.z - j.at.z, p.x - j.at.x), p);
            }
        }
        std::ranges::sort(round, {}, &std::pair<double, Metres>::first);
        for (const auto& [angle, p] : round) {
            shape.outline.push_back(p);
        }
        junctions_.push_back(std::move(shape));
    }
}

}  // namespace real
