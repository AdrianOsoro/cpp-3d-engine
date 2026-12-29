#include "real/streets.hpp"

namespace real {

namespace {

float phase(float v, float period) {
    const float rest = std::fmod(v, period);
    return rest < 0 ? rest + period : rest;
}
// `reach` is slant() of the way.
bool on_line(float side, float line, float reach) { return side >= line - reach && side < line + reach; }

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
    const auto head = [&](float out) { return out >= 0 && ((row == bar && out < 1.8f) || (std::abs(row - bar) == 1 && out >= 0.5f && out < 1.5f)); };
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
    path_ = paver(world, "light_gray_concrete");
    sand_ = paver(world, "packed_mud", "none");
    dirt_ = paver(world, "coarse_dirt", "none");
    bed_ = paver(world, "tuff");
    ballast_ = paver(world, "andesite");
    sleeper_ = paver(world, "dark_oak_planks", "dark_oak_slab");
    bluestone_ = {paver(world, "polished_tuff"), paver(world, "polished_tuff"), paver(world, "polished_tuff"), paver(world, "tuff_bricks", "tuff_brick_slab")};
    cobbles_ = {paver(world, "cobbled_deepslate"), paver(world, "deepslate_bricks", "deepslate_brick_slab"), paver(world, "deepslate_tiles", "deepslate_tile_slab")};
    paving_ = {path_, path_, path_, kerb_};
}

Paver Surfaces::road(const Course& course, const CrossSection& section, const Near& near) const {
    const Way& way = *course.way;
    const float s = near.s, half = course.half_at(s), scale = half / course.half, side = near.side, reach = slant(course.ahead(s));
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
        if (inside && m.stop >= 0 && on_line(in, 0, reach) && arrives(m.outward)) {
            return m.hold != Hold::give_way || phase(side, 2) < 1 ? white_ : asphalt_;
        }
        if (inside && m.walk && (on_line(in, 2.2f, reach) || on_line(in, 5.5f, reach))) {
            return white_;
        }
        if (s >= m.from && s <= m.to) {
            return asphalt_;
        }
    }
    for (const Walk& walk : course.walks) {
        const float off = std::abs(s - walk.s);
        if (off < 4.5f) {
            const bool stop = on_line(off, 4, reach) && arrives(s > walk.s ? 1 : -1), line = walk.lights ? on_line(off, 2, reach) : off < 1.6f && phase(side, 2) < 1;
            return inside && (stop || line) ? white_ : asphalt_;
        }
    }
    const bool dash = phase(s, 10) < 4;
    if (is_motorway(way) && on_line(std::abs(side), half - 0.8f, reach)) {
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
    constexpr float kSolid = 18, kArrows[]{12, 30};  // blocks before the stop line
    for (std::size_t i = 0; i < section.lanes.size(); ++i) {
        const TrafficLane& lane = section.lanes[i];
        const float edge = (lane.middle + lane.width / 2) * scale;
        if (i + 1 < section.lanes.size() && on_line(side, edge, reach)) {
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
    // Two rails with one column between them; both follow the same staircase as the middle line.
    const auto rail_of = [&](const Near& near) {
        const float step = slant(s_.courses[static_cast<std::size_t>(near.course)].ahead(near.s)), off = std::abs(near.side);
        return off < step ? 0 : off < 3 * step ? 1 : 2;  // between, on a rail, outside
    };
    if (tram != nullptr && cover != Cover::kerb && cover != Cover::footpath && rail_of(*tram) < 2) {
        return rail_of(*tram) == 1 ? rail_ : cover == Cover::road ? asphalt_ : bed_;
    }
    if (train != nullptr && train->out <= 0) {
        if (rail_of(*train) == 1) {
            return rail_;
        }
        if (cover == Cover::train) {
            return std::abs(train->side) < 2.2f && phase(train->s, 3) < 1 ? sleeper_ : ballast_;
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
        case Cover::kerb: {
            const Near* near = storey.find(Sort::road, x, z);
            return city ? bluestone_kerb_ : near != nullptr && is_country_road(way_of(*near)) ? dirt_ : kerb_;
        }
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
        case Cover::tram: return bed_;
        default: return path_;
    }
}

void lay_streets(World& world, const Ground& g) {
    const Surfaces surfaces(world, *g.survey);
    const Storey& ground = g.survey->storeys.at(0);
    const BlockId grass = world.id("grass_block[snowy=false]"), floor = world.id("smooth_stone");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            switch (const Cover cover = g.cover.at(x, z)) {
                case Cover::strip:
                case Cover::island: world.set(x, kSea + Ground::floor_half(g.top.at(x, z)), z, grass); break;
                case Cover::green:
                case Cover::water: break;
                // A floor for whatever is built here; platforms and yards that are no houses keep it.
                case Cover::building: world.set(x, kSea + Ground::floor_half(g.top.at(x, z)), z, floor); break;
                default: pave(world, x, z, g.top.at(x, z), surfaces.at(ground, cover, x, z));
            }
        }
    }
}

}  // namespace real
