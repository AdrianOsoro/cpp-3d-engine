#include "real/streets.hpp"

namespace real {

namespace {

float phase(float v, float period) {
    const float rest = std::fmod(v, period);
    return rest < 0 ? rest + period : rest;
}
bool on_line(float side, float line) { return side >= line - 0.5f && side < line + 0.5f; }

// An arrow on the road, five long. `ahead` counts from its back, `across` to the driver's right.
bool arrow(std::string_view turns, float ahead, float across) {
    if (ahead < 0 || ahead >= 5) {
        return false;
    }
    const int row = 4 - static_cast<int>(ahead);  // 0 is the tip
    const bool through = turns.contains("through"), left = turns.contains("left"), right = turns.contains("right");
    const float off = std::abs(across);
    if (through && (off < 0.5f || (row == 1 && off < 1.5f))) {
        return true;
    }
    const int bar = through ? 3 : 1;
    if ((left || right) && row >= bar && off < 0.5f) {
        return true;
    }
    const auto head = [&](float out) { return out >= 0 && ((row == bar && out < 2.5f) || (std::abs(row - bar) == 1 && out >= 0.5f && out < 1.5f)); };
    return (left && head(-across)) || (right && head(across));
}

}  // namespace

Surfaces::Surfaces(World& world, const Survey& survey) : s_(survey) {
    for (const Course& c : survey.courses) {
        sections_.push_back(cross_section(*c.way));
    }
    asphalt_ = paver(world, "gray_concrete");
    white_ = paver(world, "white_concrete");
    kerb_ = paver(world, "smooth_stone");
    bluestone_kerb_ = paver(world, "polished_andesite");
    rail_ = paver(world, "polished_deepslate");
    between_ = path_ = paver(world, "light_gray_concrete");
    sand_ = paver(world, "packed_mud", "none");
    dirt_ = paver(world, "coarse_dirt", "none");
    ballast_ = paver(world, "andesite");
    sleeper_ = paver(world, "dark_oak_planks", "dark_oak_slab");
    bluestone_ = {paver(world, "polished_tuff"), paver(world, "polished_tuff"), paver(world, "polished_tuff"), paver(world, "tuff_bricks", "tuff_brick_slab")};
    cobbles_ = {paver(world, "cobbled_deepslate"), paver(world, "deepslate_bricks", "deepslate_brick_slab"), paver(world, "deepslate_tiles", "deepslate_tile_slab")};
    paving_ = {path_, path_, path_, kerb_};
}

Paver Surfaces::road(const Course& course, const CrossSection& section, const Near& near) const {
    const Way& way = *course.way;
    const float s = near.s, half = course.half_at(s), scale = half / course.half, side = near.side;
    float middle = half;  // between those who drive forwards and those who come back
    for (const TrafficLane& lane : section.lanes) {
        if (!lane.forward) {
            middle = std::min(middle, (lane.middle - lane.width / 2) * scale);
        }
    }
    const auto arrives = [&](int outward) { return outward > 0 ? side >= middle : side < middle; };
    const bool inside = std::abs(side) < half - 0.3f;
    for (const Mouth& m : course.mouths) {
        if (s < m.from - 1 || s > m.to + 1) {
            continue;
        }
        const float line = m.outward > 0 ? m.to : m.from, in = (line - s) * static_cast<float>(m.outward);  // towards the node
        if (inside && m.stop >= 0 && in >= -0.5f && in < 0.6f && arrives(m.outward)) {
            return m.hold != Hold::give_way || phase(side, 2) < 1 ? white_ : asphalt_;
        }
        if (inside && m.walk && ((in >= 1.7f && in < 2.7f) || (in >= 5 && in < 6))) {
            return white_;
        }
        if (s >= m.from && s <= m.to) {
            return asphalt_;
        }
    }
    for (const Walk& walk : course.walks) {
        const float off = std::abs(s - walk.s);
        if (off < 4.5f) {
            const bool stop = off >= 3.5f && arrives(s > walk.s ? 1 : -1), line = walk.lights ? off >= 1.5f && off < 2.5f : off < 1.6f && phase(side, 2) < 1;
            return inside && (stop || line) ? white_ : asphalt_;
        }
    }
    const bool dash = phase(s, 9) < 3;
    if (is_motorway(way) && on_line(std::abs(side), half - 0.8f)) {
        return white_;
    }
    // To the next stop line, for whoever drives here.
    float to_stop = 1e6f;
    const bool forward = side < middle;
    for (const Mouth& m : course.mouths) {
        if (m.stop >= 0 && (m.outward < 0) == forward) {
            const float gap = forward ? m.stop - s : s - m.stop;
            to_stop = gap > 0 ? std::min(to_stop, gap) : to_stop;
        }
    }
    constexpr float kSolid = 18, kArrows[]{9, 27};  // blocks before the stop line
    for (std::size_t i = 0; i < section.lanes.size(); ++i) {
        const TrafficLane& lane = section.lanes[i];
        const float edge = (lane.middle + lane.width / 2) * scale;
        if (i + 1 < section.lanes.size() && on_line(side, edge)) {
            if (lane.forward != section.lanes[i + 1].forward) {
                const bool large = way.kind <= WayKind::secondary, small = quiet_street(way);
                return large || (!small && (dash || to_stop < kSolid)) ? white_ : asphalt_;
            }
            return dash || to_stop < kSolid ? white_ : asphalt_;
        }
        if (!lane.turns.empty() && lane.forward == forward && std::abs(side - lane.middle * scale) < lane.width / 2) {
            const float across = (side - lane.middle * scale) * (forward ? 1.f : -1.f);
            for (const float at : kArrows) {
                if (arrow(lane.turns, at - to_stop, across)) {
                    return white_;
                }
            }
        }
    }
    for (const Strip& bay : {section.parked_left, section.parked_right}) {
        constexpr float kBay = 6.5f, kKeepClear = 10;
        if (bay.exists() && side >= bay.from * scale && side < bay.to * scale && phase(s, kBay) < 1 && to_stop > kKeepClear) {
            return white_;
        }
    }
    return asphalt_;
}

Paver Surfaces::at(const Storey& storey, Cover cover, int x, int z) const {
    const auto pick = [&](const std::vector<Paver>& from) { return from[hash_at(0x9a7e, x, 0, z) % from.size()]; };
    const Near *tram = storey.find(Sort::tram, x, z), *train = storey.find(Sort::train, x, z);
    const bool city = in_city(x, z);
    if (tram != nullptr && cover != Cover::kerb && cover != Cover::footpath && std::abs(tram->side) < 1.5f) {
        return std::abs(tram->side) < 0.5f ? between_ : rail_;  // set into the road, with concrete between the rails
    }
    if (train != nullptr && train->out <= 0) {
        const float off = std::abs(train->side);
        if (off >= 0.5f && off < 1.5f) {
            return rail_;
        }
        if (cover == Cover::train) {
            return off < 2.2f && phase(train->s, 2) < 1 ? sleeper_ : ballast_;
        }
    }
    const auto way_of = [&](const Near& near) -> const Way& { return *s_.courses[static_cast<std::size_t>(near.course)].way; };
    switch (cover) {
        case Cover::road: {
            const Near* near = storey.find(Sort::road, x, z);
            return road(s_.courses[static_cast<std::size_t>(near->course)], sections_[static_cast<std::size_t>(near->course)], *near);
        }
        case Cover::lane: {
            const Way& way = way_of(*storey.find(Sort::lane, x, z));
            return way.kind == WayKind::laneway ? pick(cobbles_) : way.kind == WayKind::track || !way.paved ? dirt_ : asphalt_;
        }
        case Cover::kerb: return city ? bluestone_kerb_ : kerb_;
        case Cover::footpath: return pick(city ? bluestone_ : paving_);
        case Cover::path: {
            const Near* near = storey.find(Sort::path, x, z);
            if (near == nullptr) {
                return path_;
            }
            const Way& way = way_of(*near);
            if (way.kind == WayKind::cycleway) {
                return near->out < -1.2f && std::abs(near->side) < 0.5f && phase(near->s, 6) < 2 ? white_ : asphalt_;
            }
            return !way.paved ? sand_ : way.kind == WayKind::pier ? sleeper_ : way.kind == WayKind::pedestrian ? pick(city ? bluestone_ : paving_) : path_;
        }
        case Cover::tram: return between_;
        default: return path_;
    }
}

void lay_streets(World& world, const Ground& g) {
    const Surfaces surfaces(world, *g.survey);
    const Storey& ground = g.survey->storeys.at(0);
    const BlockId grass = world.id("grass_block[snowy=false]");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            switch (const Cover cover = g.cover.at(x, z)) {
                case Cover::strip:
                case Cover::island: world.set(x, kSea + Ground::floor_half(g.top.at(x, z)), z, grass); break;
                case Cover::green:
                case Cover::water:
                case Cover::building: break;
                default: pave(world, x, z, g.top.at(x, z), surfaces.at(ground, cover, x, z));
            }
        }
    }
}

}  // namespace real
