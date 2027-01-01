// From the things of a scene to what a picture shows.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/base/must.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/scene/scene.hpp"
#include "engine/things/family.hpp"

namespace engine {

namespace {

bool same(const Pose& a, const Pose& b) { return a.at == b.at && a.turn == b.turn; }

Local between_locals(const Local& before, const Local& now, float part) { return {before.at + (now.at - before.at) * part, between(before.turn, now.turn, part)}; }

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

// How large a piece is along its own sides if it is turned so within a model that is made so many times as large. False if it would have to be skewed: then the size is
// not the same each way, and the piece is not turned by quarters.
bool turned_size(Vec3 size, Quat turn, Vec3& out) {
    if (turn == Quat{} || (size.x == size.y && size.y == size.z)) {
        out = size;
        return true;
    }
    constexpr float kAskew = 1e-3F;  // rounding of a quarter turn is far less, and so much cannot be seen
    const Mat3 m = matrix(turn);
    out = {};
    for (const auto& [row, by] : {std::pair{m.row[0], size.x}, {m.row[1], size.y}, {m.row[2], size.z}}) {
        for (const float number : {row.x, row.y, row.z}) {
            if (std::abs(number) > kAskew && std::abs(number) < 1 - kAskew) {
                return false;
            }
        }
        out = out + Vec3{std::abs(row.x) > 0.5F ? by : 0, std::abs(row.y) > 0.5F ? by : 0, std::abs(row.z) > 0.5F ? by : 0};
    }
    return true;
}

// Another number whenever any of it changes, and never 0. The same for the same place, so nobody has to remember anything.
std::uint64_t number_of_place(const Instance& one) {
    std::uint64_t sum = 0x9e3779b97f4a7c15U;
    const auto mix = [&](std::uint64_t word) {
        sum = (sum ^ word) * 0xff51afd7ed558ccdU;
        sum ^= sum >> 32;
    };
    const auto two = [&](float a, float b) { mix(std::uint64_t{std::bit_cast<std::uint32_t>(a)} << 32 | std::bit_cast<std::uint32_t>(b)); };
    mix(std::bit_cast<std::uint64_t>(one.at.x));
    mix(std::bit_cast<std::uint64_t>(one.at.y));
    mix(std::bit_cast<std::uint64_t>(one.at.z));
    two(one.turn.x, one.turn.y);
    two(one.turn.z, one.turn.w);
    two(one.size.x, one.size.y);
    two(one.size.z, 0);
    mix(std::uint64_t{static_cast<std::uint32_t>(one.mesh)} << 32 | static_cast<std::uint32_t>(one.material));
    mix((one.only_shadow ? 1U : 0U) | (one.no_shadow ? 2U : 0U) | (one.surrounds ? 4U : 0U));
    return sum | 1;
}

}  // namespace

// Where a thing with a Pose is in the picture, and before that all those on whom it hangs.
const Scene::Seen& Scene::see(Thing thing, float part) {
    way_.clear();
    for (Thing up = thing; seen_[up.slot].fill != fills_;) {
        way_.push_back(up);
        if (way_.size() > seen_.size()) {
            throw std::logic_error("things hang on each other in a ring: use hang(), which refuses that");
        }
        const Hangs* const hangs = things_->get<const Hangs>(up);
        if (hangs == nullptr || things_->get<const Pose>(hangs->on) == nullptr) {
            break;
        }
        up = hangs->on;
    }
    for (auto one = way_.rbegin(); one != way_.rend(); ++one) {
        const Pose& now = *things_->get<const Pose>(*one);
        const Before* const before = things_->get<const Before>(*one);
        const Sized* const own = things_->get<const Sized>(*one);
        const Hangs* const hangs = things_->get<const Hangs>(*one);
        const bool carried = hangs != nullptr && things_->get<const Pose>(hangs->on) != nullptr;
        const bool rests = before == nullptr || same(before->pose, now);
        Seen& seen = seen_[one->slot];
        seen = {.fill = fills_, .pose = now, .was = before != nullptr ? before->pose : now, .size = own != nullptr ? own->by : Vec3{1, 1, 1}, .still = rests};
        if (!carried) {
            if (!rests) {
                seen.pose = between(before->pose, now, part);
            }
            continue;
        }
        // Not simply between its own two places: on a parent that turns it would leave its place there, and a wheel the axle.
        const Seen& parent = seen_[hangs->on.slot];
        if (parent.size.x != parent.size.y || parent.size.y != parent.size.z) {
            throw std::logic_error(std::string("a thing carries others, but ") + kSkewed);
        }
        const float larger = parent.size.x;
        // What stood still while its parent moved has been hung there only now: at the step before it was where it is.
        if (before == nullptr || (rests && parent.still)) {
            seen.pose = carried_pose(parent.pose, hangs->where, larger);
            seen.was = before == nullptr ? carried_pose(parent.was, hangs->where, larger) : seen.was;
        } else {
            const Local was = seen_from(parent.was, before->pose);
            seen.pose = carried_pose(parent.pose, between_locals(was, {hangs->where.at * larger, hangs->where.turn}, part), 1);
        }
        seen.size = seen.size * larger;
        seen.still = rests && parent.still;
    }
    return seen_[thing.slot];
}

void Scene::fill(Snapshot& into, float part, SceneModels& models) {
    sort();
    ++fills_;
    seen_.resize(std::max(seen_.size(), things_->slots()));
    asked_.resize(std::max(asked_.size(), models_.size()));
    for (const std::uint32_t number : by_id_) {
        const Entry& entry = entries_[number];
        if (entry.model == 0 || things_->get<const Pose>(entry.thing) == nullptr) {
            continue;
        }
        Asked& asked = asked_[entry.model];
        if (asked.fill != fills_) {
            asked = {fills_, models.pieces(models_[entry.model])};
        }
        if (asked.pieces.empty()) {
            continue;
        }
        const Seen& seen = see(entry.thing, part);
        for (std::size_t i = 0; i < asked.pieces.size(); ++i) {
            const ModelPiece& piece = asked.pieces[i];
            Instance one{.at = seen.pose.put(times(piece.at.at, seen.size)), .turn = seen.pose.turn, .mesh = piece.mesh, .material = piece.material, .id = InstanceId{static_cast<std::uint64_t>(entry.id)},
                         .part = static_cast<std::uint32_t>(i), .only_shadow = piece.only_shadow, .no_shadow = piece.no_shadow, .surrounds = piece.surrounds, .bones = models.bones(entry.thing, i, part)};
            if (!ENGINE_SHOULD(turned_size(seen.size, piece.at.turn, one.size))) {
                continue;  // better not there than a wrong shape
            }
            one.size = times(one.size, piece.size);
            if (piece.at.turn != Quat{}) {
                one.turn = evened(one.turn * piece.at.turn);
            }
            if (seen.still && one.bones.empty()) {
                one.stays = number_of_place(one);
            }
            into.add(one);
        }
    }
}

}  // namespace engine
