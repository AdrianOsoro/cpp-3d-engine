#include "engine/rigid/breaking/breakable.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace engine::rigid {

namespace {

constexpr float kSameLoads = 0.05f;   // as long as they change by less, what was reckoned still holds
constexpr float kNothing = 0.1f;      // newtons a kilo: a hundredth of what they weigh
constexpr float kLeft = 0.02f;        // of the loads: so exact is the balance
constexpr float kGoodEnough = 0.1f;   // with more left over nobody can say what breaks; the next step goes on reckoning
constexpr int kRounds = 80;           // of reckoning for one clump in one step
constexpr int kTears = 2;             // times that others may tear in one step because some did
constexpr float kNextWorst = 0.7f;    // under a blow, what is strained nearly as much as the worst opens with it
constexpr float kBlow = 0.3f;         // metres a second: what comes faster strikes, and all that it pushes counts; else only what it settles to
constexpr float kSliver = 0.02f;      // metres: thinner than that no slice stays

Mat3 sum(const Mat3& a, const Mat3& b) { return {{a.row[0] + b.row[0], a.row[1] + b.row[1], a.row[2] + b.row[2]}}; }

}  // namespace

Breakable::Breakable(World& world, BreakPlan plan, const Transform& where) : plan_(std::move(plan)), body_(plan_.parts.size()), clump_(plan_.parts.size()), place_(plan_.parts.size()), is_open_(plan_.seams.size()), strained_(plan_.seams.size()) {
    std::vector<Vec3> middles;
    std::vector<Seam> seams;
    for (std::uint32_t i = 0; i < plan_.parts.size(); ++i) {
        plan_.parts[i].at.turn = evened(plan_.parts[i].at.turn);
        middles.push_back(plan_.parts[i].at.at);
        weigh(i);
        if (!(weight_[i].mass > 0)) {
            throw std::invalid_argument("a part that can break off must weigh something");
        }
    }
    for (const BreakSeam& s : plan_.seams) {
        seams.push_back(s.seam);
        if (!(s.strength.pull > 0) || !(s.strength.press > 0) || !(s.strength.shear > 0)) {
            throw std::invalid_argument("a seam must bear something");
        }
    }
    if (plan_.parts.empty() || !(plan_.blow > 0)) {
        throw std::invalid_argument("something that breaks has parts, and a blow takes time");
    }
    const Stress tried(std::move(middles), {}, seams);  // throws if one of them joins nothing
    Clump all;
    all.parts.resize(plan_.parts.size());
    std::iota(all.parts.begin(), all.parts.end(), 0u);
    all.seams.resize(plan_.seams.size());
    std::iota(all.seams.begin(), all.seams.end(), 0u);
    for (std::vector<std::uint32_t>& parts : pieces_of(all)) {
        add_clump(world, {where.at, evened(where.turn)}, std::move(parts), {});
    }
}

void Breakable::weigh(std::uint32_t part) {
    const BreakPart& p = plan_.parts[part];
    weight_.resize(plan_.parts.size()), heavy_.resize(plan_.parts.size());
    weight_[part] = weight_of(p.solid, p.density);
    const Mat3 r = matrix(p.at.turn);
    heavy_[part] = r * scaling(weight_[part].heavy) * flipped(r);
}

void Breakable::add_clump(World& world, const Transform& plan, std::vector<std::uint32_t> parts, const Moving& moving) {
    Clump& c = clumps_.emplace_back();
    c.parts = std::move(parts);
    c.held = std::ranges::any_of(c.parts, [&](std::uint32_t p) { return plan_.parts[p].held; });
    std::vector<Setup> setups;
    std::vector<Vec3> middles;
    std::vector<std::uint8_t> held;
    Vec3 middle;
    float mass = 0;
    for (std::uint32_t k = 0; k < c.parts.size(); ++k) {
        const BreakPart& p = plan_.parts[c.parts[k]];
        clump_[c.parts[k]] = static_cast<std::uint32_t>(clumps_.size() - 1), place_[c.parts[k]] = k;
        setups.push_back({.solid = p.solid, .where = plan * p.at, .density = c.held ? 0 : p.density, .friction = p.friction});
        middles.push_back(p.at.at), held.push_back(p.held ? 1 : 0);
        middle = middle + p.at.at * weight_[c.parts[k]].mass, mass += weight_[c.parts[k]].mass;
    }
    const Vec3 arm = plan.put(middle * (1 / mass)) - moving.middle;
    c.body = world.add_whole(setups, moving.velocity + cross(moving.spin, arm), moving.spin);
    const Quat in = back(world.where(c.body).turn);
    c.plan = {turned(in, plan.at - world.where(c.body).at), in * plan.turn};
    for (std::uint32_t k = 0; k < c.parts.size(); ++k) {
        const BodyId limb = world.limb(c.body, k);
        body_[c.parts[k]] = limb;
        of_slot_.resize(std::max<std::size_t>(of_slot_.size(), limb.slot + 1));
        of_slot_[limb.slot] = c.parts[k] + 1;
    }
    std::vector<Seam> seams;
    for (std::uint32_t s = 0; s < plan_.seams.size(); ++s) {
        Seam seam = plan_.seams[s].seam;
        const std::uint32_t mine = static_cast<std::uint32_t>(clumps_.size() - 1);
        if (is_open_[s] == 0 && clump_[seam.one] == mine && place_[seam.one] < c.parts.size() && c.parts[place_[seam.one]] == seam.one) {
            seam.one = place_[seam.one], seam.two = place_[seam.two];
            c.seams.push_back(s), seams.push_back(seam);
        }
    }
    c.stress = std::make_unique<Stress>(std::move(middles), std::move(held), seams);
    c.solved.resize(c.parts.size());
}

void Breakable::add_load(const World& world, std::uint32_t slot, Vec3 force, Vec3 turning) {
    if (slot >= of_slot_.size() || of_slot_[slot] == 0) {
        return;
    }
    const std::uint32_t part = of_slot_[slot] - 1;
    Clump& c = clumps_[clump_[part]];
    if (!c.loads.empty()) {
        const Quat in = plan_.parts[part].at.turn * back(world.where(body_[part]).turn);
        Load& load = c.loads[place_[part]];
        load.force = load.force + turned(in, force), load.turning = load.turning + turned(in, turning);
    }
}

// Weight, what touches it, and blows; all as the plan sees it.
void Breakable::find_loads(const World& world) {
    for (Clump& c : clumps_) {
        c.loads.clear();
        c.struck = false;
        if (c.seams.empty() || (world.asleep(c.body) && !c.changed)) {
            continue;
        }
        const Vec3 down = turned(back(plan_of(world, c).turn), world.rules().gravity);
        for (const std::uint32_t p : c.parts) {
            c.loads.push_back({down * weight_[p].mass, {}});
        }
    }
    for (const World::Contact& c : world.contacts()) {
        for (const bool first : {true, false}) {
            const std::uint32_t slot = first ? c.limb_a : c.limb_b;
            if (slot >= of_slot_.size() || of_slot_[slot] == 0 || !(c.part > 0)) {
                continue;
            }
            const Place limb = world.where(body_[of_slot_[slot] - 1]).at, lead = world.where(world.whole(body_[of_slot_[slot] - 1])).at;
            for (int i = 0; i < c.count; ++i) {
                const World::Contact::Point& p = c.point[static_cast<std::size_t>(i)];
                const bool blow = p.coming < -kBlow && p.most_push > 0;
                const Vec3 force = (blow ? p.given * (1 / plan_.blow) : (c.away * p.push + p.rub) * (1 / c.part)) * (first ? -1.0f : 1.0f), arm = (first ? p.on_a : p.on_b) + (lead - limb);
                add_load(world, slot, force, cross(arm, force));
                clumps_[clump_[of_slot_[slot] - 1]].struck |= blow;
            }
        }
    }
    for (const World::Hit& h : world.hits()) {
        if (world.alive(h.limb)) {
            add_load(world, h.limb.slot, h.push * (1 / plan_.blow), h.turning * (1 / plan_.blow));
            if (h.limb.slot < of_slot_.size() && of_slot_[h.limb.slot] > 0) {
                clumps_[clump_[of_slot_[h.limb.slot] - 1]].struck = true;
            }
        }
    }
}

// What flies is not held by anything: its loads speed it up and turn it, and each part resists by its own weight. With that they cancel each other out.
void Breakable::swing(const World& world, Clump& clump) const {
    Vec3 middle, force, turning;
    float mass = 0;
    for (const std::uint32_t p : clump.parts) {
        middle = middle + plan_.parts[p].at.at * weight_[p].mass, mass += weight_[p].mass;
    }
    middle = middle * (1 / mass);
    const Vec3 spin = turned(back(plan_of(world, clump).turn), world.spin(clump.body));
    Mat3 heavy = scaling({0, 0, 0});
    for (std::size_t k = 0; k < clump.parts.size(); ++k) {
        const std::uint32_t p = clump.parts[k];
        const Vec3 r = plan_.parts[p].at.at - middle;
        const float m = weight_[p].mass, rr = dot(r, r);
        Load& load = clump.loads[k];
        load.force = load.force - cross(spin, cross(spin, r)) * m;
        force = force + load.force, turning = turning + load.turning + cross(r, load.force);
        heavy = sum(heavy, sum(heavy_[p], {{(Vec3{rr, 0, 0} - r * r.x) * m, (Vec3{0, rr, 0} - r * r.y) * m, (Vec3{0, 0, rr} - r * r.z) * m}}));
    }
    const Vec3 faster = force * (1 / mass), turns = engine::inverse(heavy) * turning;
    for (std::size_t k = 0; k < clump.parts.size(); ++k) {
        const std::uint32_t p = clump.parts[k];
        clump.loads[k].force = clump.loads[k].force - (faster + cross(turns, plan_.parts[p].at.at - middle)) * weight_[p].mass;
        clump.loads[k].turning = clump.loads[k].turning - heavy_[p] * turns;
    }
}

void Breakable::open(std::size_t seam, Place at, bool cut) {
    if (is_open_[seam] != 0) {
        return;
    }
    is_open_[seam] = 1, strained_[seam] = 0;
    ++open_;
    (cut ? cuts_ : broke_).push_back({seam, at, cut});
    Clump& c = clumps_[clump_[plan_.seams[seam].seam.one]];
    c.stress->open(static_cast<std::size_t>(std::ranges::lower_bound(c.seams, seam) - c.seams.begin()));
    c.changed = true;
}

// Reckons what its seams bear and opens those that bear too much. False once it no longer hangs together.
bool Breakable::holds(const World& world, Clump& clump) {
    if (clump.changed && pieces_of(clump).size() > 1) {
        return false;
    }
    if (clump.loads.empty()) {
        return true;
    }
    if (!clump.held) {
        swing(world, clump);
    }
    float now = 0, other = 0, weighs = 0;
    for (std::size_t k = 0; k < clump.loads.size(); ++k) {
        const Vec3 by = clump.loads[k].force - clump.solved[k].force, turns = clump.loads[k].turning - clump.solved[k].turning;
        now += dot(clump.loads[k].force, clump.loads[k].force) + dot(clump.loads[k].turning, clump.loads[k].turning);
        other += dot(by, by) + dot(turns, turns);
        weighs += weight_[clump.parts[k]].mass * weight_[clump.parts[k]].mass;
    }
    if (now < kNothing * kNothing * weighs) {  // it falls freely, and what is left are only rounding errors
        for (const std::uint32_t s : clump.seams) {
            strained_[s] = 0;
        }
        clump.solved.assign(clump.parts.size(), {});
        clump.changed = false;
        return true;
    }
    if (!clump.changed && other <= kSameLoads * kSameLoads * now) {
        return true;
    }
    const Transform plan = plan_of(world, clump);
    for (int tears = 0;; ++tears) {
        rounds_ += clump.stress->balance(clump.loads, kLeft, kRounds);
        clump.changed = clump.stress->left_over() > kLeft;
        clump.solved = clump.loads;
        if (clump.stress->left_over() > kGoodEnough) {
            if (clump.stress->left_over() > unsure_) {
                unsure_ = clump.stress->left_over(), unsure_of_ = clump.body;
            }
            return true;
        }
        float worst = 0;
        std::size_t first = 0;
        for (std::size_t i = 0; i < clump.seams.size(); ++i) {
            const std::uint32_t s = clump.seams[i];
            const Strain strain = clump.stress->strain(i);
            const Strength& bears = plan_.seams[s].strength;
            strained_[s] = std::max({strain.pull / bears.pull, strain.press / bears.press, strain.shear / bears.shear, 0.0f});
            if (strained_[s] > worst) {
                worst = strained_[s], first = s;
            }
        }
        if (worst <= 1) {
            return true;
        }
        clump.kept = std::min(clump.kept, 1 / worst);
        // A beam that is bent too far snaps at one place, and that takes the load off all others. A blow is over before they notice.
        for (const std::uint32_t s : clump.seams) {
            if (s == first || (clump.struck && strained_[s] > std::max(1.0f, worst * kNextWorst))) {
                open(s, plan.put(plan_.seams[s].seam.at), false);
            }
        }
        if (pieces_of(clump).size() > 1) {
            return false;
        }
        if (tears == kTears) {
            return true;
        }
    }
}

// Which of its parts still hang together, in the order of their first part.
std::vector<std::vector<std::uint32_t>> Breakable::pieces_of(const Clump& clump) const {
    std::vector<std::uint32_t> root(plan_.parts.size());
    std::iota(root.begin(), root.end(), 0u);
    const auto find = [&](std::uint32_t i) {
        while (root[i] != i) {
            i = root[i] = root[root[i]];
        }
        return i;
    };
    for (const std::uint32_t s : clump.seams) {
        if (is_open_[s] == 0) {
            const std::uint32_t a = find(plan_.seams[s].seam.one), b = find(plan_.seams[s].seam.two);
            root[std::max(a, b)] = std::min(a, b);
        }
    }
    std::vector<std::vector<std::uint32_t>> out;
    std::vector<std::uint32_t> name(plan_.parts.size(), UINT32_MAX);
    for (const std::uint32_t p : clump.parts) {
        std::uint32_t& mine = name[find(p)];
        if (mine == UINT32_MAX) {
            mine = static_cast<std::uint32_t>(out.size());
            out.emplace_back();
        }
        out[mine].push_back(p);
    }
    return out;
}

// The world stopped it as one body, or let it stop what flew against it. It was not one: a seam that bears a third of a blow passes on a third, and then it is
// open. So only that part of the step counts, for it and for all that lean on each other there; in the next step each piece meets the others by its own weight.
void Breakable::take_back(World& world, std::span<const BodyId> falls) const {
    std::vector<World::Undo> undo;
    for (const BodyId body : falls) {
        const Clump& clump = *std::ranges::find(clumps_, body, &Clump::body);
        if (!clump.held) {
            undo.push_back({body, clump.kept});
            continue;
        }
        // It never moved itself. What it stopped goes on, unless that was the part which still stands.
        const std::vector<std::vector<std::uint32_t>> pieces = pieces_of(clump);
        const auto stands = [&](std::uint32_t part) {
            const auto mine = std::ranges::find_if(pieces, [&](const std::vector<std::uint32_t>& p) { return std::ranges::contains(p, part); });
            return std::ranges::any_of(*mine, [&](std::uint32_t p) { return plan_.parts[p].held; });
        };
        for (const World::Contact& c : world.contacts()) {
            for (const auto& [slot, other] : {std::pair{c.limb_a, c.limb_b}, std::pair{c.limb_b, c.limb_a}}) {
                const std::uint32_t part = slot < of_slot_.size() ? of_slot_[slot] : 0;
                if (part > 0 && clump_[part - 1] == static_cast<std::size_t>(&clump - clumps_.data()) && !stands(part - 1)) {
                    undo.push_back({world.body_of(other), clump.kept});
                }
            }
        }
    }
    world.undo(undo);
}

void Breakable::fall_apart(World& world, std::size_t which) {
    Clump old = std::move(clumps_[which]);
    std::vector<std::vector<std::uint32_t>> pieces = pieces_of(old);
    const Transform plan = plan_of(world, old);
    const Moving moving{world.where(old.body).at, world.velocity(old.body), world.spin(old.body)};
    std::vector<World::Hit> hits;
    for (const World::Hit& h : world.hits()) {
        if (old.held && h.limb.slot < of_slot_.size() && of_slot_[h.limb.slot] > 0 && clump_[of_slot_[h.limb.slot] - 1] == which) {
            hits.push_back({{of_slot_[h.limb.slot] - 1, 0}, h.push * (1 - old.kept), h.turning * (1 - old.kept)});  // the rest went into the earth
        }
    }
    for (const std::uint32_t p : old.parts) {
        if (body_[p].slot < of_slot_.size()) {
            of_slot_[body_[p].slot] = 0;
        }
    }
    world.remove(old.body);
    if (which + 1 != clumps_.size()) {
        clumps_[which] = std::move(clumps_.back());
        for (const std::uint32_t p : clumps_[which].parts) {
            clump_[p] = static_cast<std::uint32_t>(which);
        }
    }
    clumps_.pop_back();
    for (std::vector<std::uint32_t>& parts : pieces) {
        std::ranges::sort(parts);
        add_clump(world, plan, std::move(parts), moving);
    }
    for (const World::Hit& h : hits) {
        const BodyId limb = body_[h.limb.slot], whole = world.whole(limb);
        world.push_and_turn(whole, h.push, h.turning + cross(world.where(limb).at - world.where(whole).at, h.push));
    }
}

void Breakable::act(World& world) {
    broke_ = std::exchange(cuts_, {});
    rounds_ = 0, unsure_ = 0;
    find_loads(world);
    std::vector<BodyId> falls;
    for (Clump& c : clumps_) {
        c.kept = 1;
        if (!holds(world, c)) {
            falls.push_back(c.body);
        }
    }
    if (!falls.empty()) {
        take_back(world, falls);
    }
    for (const BodyId body : falls) {
        const auto found = std::ranges::find(clumps_, body, &Clump::body);
        fall_apart(world, static_cast<std::size_t>(found - clumps_.begin()));
    }
    if (unsure_ > 0) {
        world.tell(Limit::breaking, static_cast<double>(unsure_), unsure_of_);
    }
}

// If the saw goes right through a box it becomes two that nothing joins, or one that is shorter. Everything here is as the plan sees it.
bool Breakable::saw_box(std::uint32_t part, Vec3 middle, Vec3 across, float radius, float thick) {
    const BreakPart was = plan_.parts[part];
    if (was.solid.shape != Shape::box) {
        return false;
    }
    const std::array<Vec3, 3> axes{turned(was.at.turn, {1, 0, 0}), turned(was.at.turn, {0, 1, 0}), turned(was.at.turn, {0, 0, 1})};
    const auto most = std::ranges::max_element(axes, {}, [&](Vec3 a) { return std::abs(dot(a, across)); });
    const auto k = static_cast<std::size_t>(most - axes.begin());
    const Vec3 axis = *most;
    std::array<float, 3> half{was.solid.half.x, was.solid.half.y, was.solid.half.z};
    const float at = dot(middle - was.at.at, across) / dot(axis, across), end = half[k], low = at - thick / 2, high = at + thick / 2;
    if (low > end - kSliver || high < kSliver - end || length(was.at.at + axis * at - middle) > radius) {
        return false;
    }
    const auto piece = [&](float from, float to) {
        BreakPart p = was;
        half[k] = (to - from) / 2;
        p.solid.half = {half[0], half[1], half[2]};
        p.at.at = was.at.at + axis * ((from + to) / 2);
        return p;
    };
    const bool below = low + end > kSliver, above = end - high > kSliver;
    if (!below && !above) {
        lose(part);
        return true;
    }
    plan_.parts[part] = below ? piece(-end, low) : piece(high, end);
    weigh(part);
    if (below && above) {
        const auto other = static_cast<std::uint32_t>(plan_.parts.size());
        plan_.parts.push_back(piece(high, end));
        body_.push_back(body_[part]), clump_.push_back(clump_[part]), place_.push_back(0);
        clumps_[clump_[part]].parts.push_back(other);
        weigh(other);
        for (BreakSeam& s : plan_.seams) {
            if ((s.seam.one == part || s.seam.two == part) && dot(s.seam.at - was.at.at, axis) > at) {
                (s.seam.one == part ? s.seam.one : s.seam.two) = other;
            }
        }
    }
    return true;
}

void Breakable::lose(std::uint32_t part) {
    for (std::uint32_t s = 0; s < plan_.seams.size(); ++s) {
        if (plan_.seams[s].seam.one == part || plan_.seams[s].seam.two == part) {
            open(s, {}, true);
        }
    }
    std::erase(clumps_[clump_[part]].parts, part);
    of_slot_[body_[part].slot] = 0;
    body_[part] = {};
}

void Breakable::take_out(World& world, std::size_t part) {
    if (world.alive(body_[part])) {
        const std::uint32_t clump = clump_[part];
        lose(static_cast<std::uint32_t>(part));
        fall_apart(world, clump);
    }
}

int Breakable::cut(World& world, Place middle, Vec3 across, float radius, float thick) {
    int many = 0;
    std::vector<BodyId> changed;
    for (std::size_t i = 0; i < clumps_.size(); ++i) {
        const Transform plan = plan_of(world, clumps_[i]);
        const Quat in = back(plan.turn);
        const Vec3 at = turned(in, middle - plan.at), way = turned(in, unit(across));
        for (const std::uint32_t s : std::vector(clumps_[i].seams)) {
            const Seam& seam = plan_.seams[s].seam;
            const float before = dot(plan_.parts[seam.one].at.at - at, way), behind = dot(plan_.parts[seam.two].at.at - at, way);
            if (is_open_[s] == 0 && (before < 0) != (behind < 0) && length(seam.at - at) < radius) {
                open(s, plan.put(seam.at), true);
                ++many;
            }
        }
        bool sawn = false;
        for (const std::uint32_t p : std::vector(clumps_[i].parts)) {
            const bool now = saw_box(p, at, way, radius, thick);
            sawn = sawn || now, many += now ? 1 : 0;
        }
        if (sawn) {
            changed.push_back(clumps_[i].body);
        }
    }
    for (const BodyId body : changed) {
        fall_apart(world, static_cast<std::size_t>(std::ranges::find(clumps_, body, &Clump::body) - clumps_.begin()));
    }
    return many;
}

}  // namespace engine::rigid
