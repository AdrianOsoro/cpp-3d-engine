#include "life/real_trains.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "life/level_crossings.hpp"
#include "life/real_roads.hpp"
#include "life/vehicles.hpp"

namespace {

constexpr double kStart = 0.9, kBrake = 0.9;  // blocks/s^2
constexpr double kMargin = 1;                 // of track before and behind a train that is its own as well
constexpr double kLookAhead = 60;             // it asks for the next stretch so far before it would have to brake
constexpr double kDoorsClose = 4;             // seconds before it leaves
constexpr double kEveryTry = 5;               // seconds between two attempts to send off a new train
constexpr double kHeadway = 45;               // seconds between two trains of one line, at least
constexpr double kWorthwhile = 250;           // a line that passes no player nearer than this gets no trains
constexpr double kTooLong = 240;              // whoever waits longer, unseen, goes home
constexpr double kKnown = 512;                // tracks this far from every player are known

constexpr int kMetro = 0, kRegional = 1;

// Under the street or up on a bridge a train is farther from the eye than on the map.
double from_eye(const Spot& p, const Spot& eye) { return std::hypot(p.x - eye.x, p.z - eye.z, 2.5 * std::max(0.0, std::abs(p.y - eye.y) - 6)); }

}  // namespace

const std::vector<TrainKind>& train_kinds() {
    static const std::vector<TrainKind> kinds{
        {"metro", 6, 23.4, 0.4, 3.05, 4.0, 7.9, 22},
        {"regional", 3, 25.0, 0.4, 2.95, 4.0, 8.4, 25},
    };
    return kinds;
}

// ---- Driving ----

Railway::Settled Railway::work_out(RailNet net, const std::vector<int>& numbers, std::vector<std::vector<Leg>> under_way, const std::vector<int>& kinds) {
    Settled out{std::move(net), {}, {}};
    out.net.settle(under_way);
    for (const std::vector<Leg>& legs : out.net.lines()) {
        Line& line = out.lines.emplace_back();
        line.legs = legs;
        for (const TrainKind& kind : train_kinds()) {
            line.routes.push_back(std::make_shared<const Route>(out.net.route(legs, kind.length())));
        }
    }
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        out.routes.emplace(numbers[i], std::make_shared<const Route>(out.net.route(under_way[i], train_kinds()[static_cast<std::size_t>(kinds[i])].length())));
    }
    return out;
}

void Railway::begin_settle() {
    std::vector<int> numbers, kinds;
    std::vector<std::vector<Leg>> under_way;
    for (const Train& t : trains_) {
        numbers.push_back(t.number);
        kinds.push_back(t.kind);
        under_way.push_back(t.route->legs);
    }
    // Nobody changes net_ until it is finished, so it is copied over there.
    coming_ = std::async(std::launch::async, [this, numbers = std::move(numbers), kinds = std::move(kinds), under_way = std::move(under_way)]() mutable { return work_out(net_, numbers, std::move(under_way), kinds); });
}

void Railway::finish_settle() {
    Settled now = coming_.get();
    ++version_;
    for (Line& line : now.lines) {
        for (const Line& old : lines_) {
            if (std::ranges::any_of(old.legs, [&](const Leg& l) { return l == line.legs.front(); })) {
                line.rested = std::min(line.rested, old.rested);
            }
        }
    }
    net_ = std::move(now.net);
    lines_ = std::move(now.lines);
    for (Train& t : trains_) {
        const double length = train_kinds()[static_cast<std::size_t>(t.kind)].length();
        t.route = now.routes.at(t.number);
        // What lies before the end of its own track stays as it was.
        std::erase_if(t.stops, [&](const RailStop& s) { return s.front > t.claimed + kMargin; });
        for (const RailStop& s : t.route->stops) {
            if (s.front > t.claimed + kMargin && (t.stops.empty() || s.front > t.stops.back().front + length)) {
                t.stops.push_back(s);
            }
        }
    }
}

bool Railway::is_clear(const Route& route, double from, double to, int except) const {
    for (const Train& other : trains_) {
        if (other.number == except) {
            continue;
        }
        const double low = rear(other) - kMargin, high = other.claimed + kMargin;
        for (double s = from; s <= to + 0.5; s += 1) {
            const Spot p = route.path.at(s).at;
            for (double o = low; o <= high + 0.5;) {
                const Spot q = other.route->path.at(o).at;
                const double away = std::hypot(p.x - q.x, p.z - q.z);
                if (away < RailNet::kClear && std::abs(p.y - q.y) < RailNet::kAbove) {
                    return false;
                }
                o += std::max(1.0, away - RailNet::kClear);
            }
        }
    }
    return true;
}

bool Railway::passes(const Route& route, double from, double to, const Spot& eye, double reach) {
    for (double s = from; s <= to + 0.5;) {
        const Spot p = route.path.at(s).at;
        const double away = std::hypot(p.x - eye.x, p.z - eye.z);
        if (away < reach && from_eye(p, eye) < reach) {
            return true;
        }
        s += std::max(4.0, away - reach);
    }
    return false;
}

// No more trains near one player than can be shown whole.
bool Railway::has_room(const Route& route, double from, double to, int except) const {
    return std::ranges::all_of(viewers_, [&](const Viewer& v) {
        if (!passes(route, from, to, v.at, kSeen)) {
            return true;
        }
        const auto near = std::ranges::count_if(trains_, [&](const Train& t) { return t.number != except && passes(*t.route, rear(t), t.claimed, v.at, kSeen); });
        return near < kNearOne;
    });
}

bool Railway::stands_on_a_street(const Route& route, double front, double length) const {
    constexpr double kEvery = 4;
    for (double s = front - length; !places_.empty() && s <= front + kEvery; s += kEvery) {
        const Spot p = route.path.at(std::min(s, front)).at;
        if (std::ranges::any_of(places_, [&](const auto& place) { return std::abs(p.y - place.first.y) < 4 && std::hypot(p.x - place.first.x, p.z - place.first.z) < place.second + kEvery / 2; })) {
            return true;
        }
    }
    return false;
}

void Railway::drive(Train& t, double seconds) {
    const Route& route = *t.route;
    const double length = train_kinds()[static_cast<std::size_t>(t.kind)].length(), end = route.path.length();
    const bool stops_here = !t.stops.empty() && t.claimed > t.stops.front().front - 0.5;
    if (stops_here && t.speed == 0 && t.claimed - t.front < 0.01) {
        t.stood += seconds;
        t.waited = 0;
        t.doors_open = t.stood > 1 && t.stood < t.stays - kDoorsClose;
        if (t.stood >= t.stays) {
            t.stops.erase(t.stops.begin());
            t.stood = 0;
        }
        return;
    }
    if (!stops_here && t.claimed - t.front < t.speed * t.speed / (2 * kBrake) + kLookAhead && t.claimed < end) {
        const auto next = std::ranges::find_if(route.halts, [&](double h) { return h > t.claimed + 0.5 && !stands_on_a_street(route, h, length); });
        double to = next == route.halts.end() ? end + length + 5 : *next;
        if (!t.stops.empty()) {
            to = std::min(to, t.stops.front().front);
        }
        if (is_clear(route, t.claimed, to + kMargin, t.number) && has_room(route, t.claimed, to, t.number)) {
            t.claimed = to;
        }
    }
    const auto barred = barred_.find(t.number);
    const double to = barred != barred_.end() && barred->second >= t.front ? std::min(t.claimed, barred->second) : t.claimed;
    const double left = to - t.front, limit = std::min(route.limit[route.path.index_at(std::min(t.front, end))], train_kinds()[static_cast<std::size_t>(t.kind)].top_speed);
    t.speed = std::min({t.speed + kStart * seconds, limit, std::sqrt(2 * kBrake * std::max(0.0, left))});
    if (left < 0.02 || t.speed * seconds >= left) {
        t.front = to;
        t.speed = 0;
    } else {
        t.front += t.speed * seconds;
    }
    t.waited = t.speed == 0 ? t.waited + seconds : 0;
}

bool Railway::put(Line& line, int kind, double front, const std::function<bool(const Spot&)>& unseen) {
    const Route& route = route_of(line, kind);
    const double length = train_kinds()[static_cast<std::size_t>(kind)].length();
    if (front - length < 0 || stands_on_a_street(route, front, length) || !is_clear(route, front - length - kMargin, front + kMargin, 0) || !has_room(route, front - length, front, 0)) {
        return false;
    }
    for (double s = front - length; s <= front; s += length / 8) {
        if (!unseen(route.path.at(s).at)) {
            return false;
        }
    }
    Train t;
    t.number = next_number_++;
    t.kind = kind;
    t.route = line.routes[static_cast<std::size_t>(kind)];
    t.front = t.claimed = front;
    t.stays = rng_.range(24, 40);
    for (const RailStop& s : route.stops) {
        if (s.front > front - 0.5) {
            t.stops.push_back(s);
        }
    }
    trains_.push_back(std::move(t));
    line.rested = 0;
    return true;
}

void Railway::add_trains(const std::function<bool(const Spot&)>& unseen) {
    std::vector<Line*> wanted;
    for (Line& line : lines_) {
        const Route& route = route_of(line, kMetro);
        if (std::ranges::any_of(viewers_, [&](const Viewer& v) { return passes(route, 0, route.path.length(), v.at, kWorthwhile); })) {
            wanted.push_back(&line);
        }
    }
    const auto kind_for = [&](const Line& line) {
        // Trains to the country share the tracks that the map calls special with ordinary ones.
        const bool shared = std::ranges::any_of(line.legs, [&](const Leg& l) { return net_.track(l.track).name.contains("Special") || net_.track(l.track).name.contains("Regional"); });
        return shared && rng_.chance(0.6) ? kRegional : kMetro;
    };
    if (!filled_ && !wanted.empty()) {
        // When a player comes, trains are under way already.
        for (Line* line : wanted) {
            const int kind = kind_for(*line);
            const std::vector<double>& halts = route_of(*line, kind).halts;
            if (!halts.empty() && trains_.size() < kMost) {
                put(*line, kind, rng_.of(halts), unseen);
            }
        }
        filled_ = true;
    }
    if (time_ < next_try_ || trains_.size() >= kMost || wanted.empty()) {
        return;
    }
    next_try_ = time_ + kEveryTry;
    // The one that has waited longest, and by chance now and then another.
    Line& line = rng_.chance(0.3) ? *rng_.of(wanted) : **std::ranges::max_element(wanted, {}, &Line::rested);
    const int kind = kind_for(line);
    const std::vector<double>& halts = route_of(line, kind).halts;
    if (line.rested > kHeadway && !halts.empty()) {
        put(line, kind, halts.front(), unseen);
    }
}

void Railway::step(double seconds, const std::vector<Viewer>& viewers, const std::function<bool(const Spot&)>& unseen) {
    viewers_ = viewers;
    time_ += seconds;
    for (Line& line : lines_) {
        line.rested += seconds;
    }
    for (Train& t : trains_) {
        drive(t, seconds);
    }
    std::erase_if(trains_, [&](const Train& t) {
        const auto near = [&](double reach) { return std::ranges::any_of(viewers_, [&](const Viewer& v) { return passes(*t.route, rear(t), t.front, v.at, reach); }); };
        const bool gone = t.front >= t.route->path.length() || t.waited > kTooLong;
        return (gone && !near(kSeen)) || !near(4 * kKnown);
    });
    if (trains_.empty()) {
        filled_ = false;
    }
    if (!settling()) {
        add_trains(unseen);
    }
}

std::vector<Body> Railway::cars(const Train& t) const {
    const TrainKind& kind = train_kinds()[static_cast<std::size_t>(t.kind)];
    std::vector<Body> out;
    for (int i = 0; i < kind.cars; ++i) {
        const double middle = t.front - kind.car_length / 2 - i * (kind.car_length + kind.gap);
        const Spot a = t.route->path.at(middle + kind.bogies).at, b = t.route->path.at(middle - kind.bogies).at;
        const double dx = a.x - b.x, dz = a.z - b.z, flat = std::max(1e-6, std::hypot(dx, dz));
        Body body;
        body.middle = {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
        body.along_x = dx / flat;
        body.along_z = dz / flat;
        body.pitch = -std::atan2(a.y - b.y, flat) * 180 / std::numbers::pi;
        body.length = kind.car_length;
        body.width = kind.width;
        out.push_back(body);
    }
    return out;
}

// ---- Looks ----

namespace {

enum LookIndex : int { kMetroEnd, kMetroMiddle, kMetroFar, kRegionalEnd, kRegionalMiddle, kRegionalFar, kDoors, kLooks };
constexpr std::array<std::string_view, kLooks> kLookNames{"metro train end", "metro train middle", "metro train far", "regional train end", "regional train middle", "regional train far", "train doors"};
constexpr std::array kDoorsAt{-7.6, 0.0, 7.6};  // the same in every car, from its middle
constexpr double kDoorHalf = 0.75, kFloor = 1.05;
constexpr double kInside = 0.1, kOutside = 0.045;  // of open doors, from the side of the car
constexpr double kShut = 0.06;                     // so far further in they are out of sight, within the car

class Shape {
public:
    explicit Shape(std::string_view name) { model_.name = name; }
    Shape& box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x0), f(y0), f(z0), f(x1 - x0), f(y1 - y0), f(z1 - z0)});
        return *this;
    }
    Shape& wide(std::string_view block, double width, double y0, double y1, double z0, double z1) { return box(block, -width / 2, width / 2, y0, y1, z0, z1); }
    Model done() { return std::move(model_); }

private:
    Model model_;
};

// Blue below, a dark band of windows, silver above, yellow doors and a yellow front. z points forward; the last car of a
// train is an end car turned round.
Model metro(std::string_view name, bool end, bool near) {
    const double half = train_kinds()[kMetro].car_length / 2, width = train_kinds()[kMetro].width, nose = end ? half - 1.1 : half;
    Shape s(name);
    s.wide("gray_concrete", 2.3, 0.15, 0.9, -half + 1.5, half - 1.5);
    s.wide("blue_concrete", width, 0.9, 1.75, -half, nose);
    s.wide("black_concrete", width - 0.06, 1.75, 2.85, -half, nose);
    s.wide("light_gray_concrete", width, 2.85, 3.95, -half, nose);
    if (near) {
        for (const double z : kDoorsAt) {
            s.wide("yellow_concrete", width + 0.04, kFloor, 3.0, z - kDoorHalf, z + kDoorHalf);
        }
        if (end) {
            s.wide("yellow_concrete", width - 0.2, 0.6, 2.0, nose, half);
            s.wide("black_stained_glass", width - 0.3, 2.0, 3.2, nose, half - 0.35);
            s.wide("sea_lantern", width - 0.7, 1.25, 1.45, half - 0.05, half + 0.03);
        }
    } else if (end) {
        s.wide("yellow_concrete", width - 0.2, 0.6, 3.2, nose, half);
    }
    return s.done();
}

// Purple, with a yellow band and a pointed front.
Model regional(std::string_view name, bool end, bool near) {
    const double half = train_kinds()[kRegional].car_length / 2, width = train_kinds()[kRegional].width, nose = end ? half - 1.6 : half;
    Shape s(name);
    s.wide("gray_concrete", 2.3, 0.15, 0.9, -half + 1.5, half - 1.5);
    s.wide("purple_concrete", width, 0.9, 3.9, -half, nose);
    s.wide("black_concrete", width + 0.03, 1.85, 2.75, -half + 0.6, nose - 0.8);
    if (near) {
        s.wide("yellow_concrete", width + 0.04, 1.3, 1.45, -half, nose);
        for (const double z : {kDoorsAt.front(), kDoorsAt.back()}) {
            s.wide("light_gray_concrete", width + 0.05, kFloor, 3.0, z - kDoorHalf, z + kDoorHalf);
        }
    }
    if (end) {
        s.wide("yellow_concrete", width - 0.3, 0.6, 1.9, nose, half);
        s.wide("black_concrete", width - 0.4, 1.9, 3.3, nose, half - 0.7);
        if (near) {
            s.wide("sea_lantern", width - 0.8, 1.2, 1.4, half - 0.05, half + 0.03);
        }
    }
    return s.done();
}

}  // namespace

std::vector<Model> train_models() {
    std::vector<Model> models{
        metro(kLookNames[kMetroEnd], true, true),         metro(kLookNames[kMetroMiddle], false, true),       metro(kLookNames[kMetroFar], false, false),
        regional(kLookNames[kRegionalEnd], true, true),   regional(kLookNames[kRegionalMiddle], false, true), regional(kLookNames[kRegionalFar], false, false),
    };
    // Open doors: a bright inside, laid over the closed ones on the left.
    Shape open(kLookNames[kDoors]);
    const double side = train_kinds()[kMetro].width / 2;
    for (const double z : kDoorsAt) {
        open.box("ochre_froglight[axis=y]", side - kInside, side + kOutside, kFloor + 0.05, 2.95, z - kDoorHalf + 0.12, z + kDoorHalf - 0.12);
    }
    models.push_back(open.done());
    return models;
}

RealTrains::RealTrains(std::uint64_t seed) : railway_(seed), crossings_(std::make_unique<LevelCrossings>()) {}
RealTrains::~RealTrains() = default;

void RealTrains::learn_looks(const Fleet& fleet) {
    for (const std::string_view name : kLookNames) {
        const auto found = std::ranges::find(fleet.models, name, &Model::name);
        if (found == fleet.models.end()) {
            looks_.clear();
            return;
        }
        looks_.push_back({static_cast<std::uint16_t>(found - fleet.models.begin()), static_cast<int>(found->parts.size())});
    }
}

void RealTrains::hide(Scene& scene, Shown& what) {
    if (what.id != 0) {
        scene.orders.remove.push_back(what.id);
    }
    what = {};
}

void RealTrains::show(Scene& scene, Shown& what, int look, const Spot& at, float yaw, float pitch) {
    if (what.id != 0 && (what.look != look || scene.lost(what.id))) {
        hide(scene, what);
    }
    if (what.id == 0) {
        what = {scene.take_ids(1), look, at, yaw};
        scene.orders.models.push_back({what.id, looks_[static_cast<std::size_t>(look)].model, at, yaw, pitch});
    } else if (std::hypot(at.x - what.at.x, at.z - what.at.z) > 0.004) {
        what.at = at;
        scene.orders.steps.push_back({what.id, at, yaw, pitch});
    }
}

void RealTrains::step(Scene& scene) {
    const RealRoads* map = scene.network.real_roads();
    if (map == nullptr) {
        return;
    }
    if (looks_.empty()) {
        learn_looks(scene.fleet);
        if (looks_.empty()) {
            return;
        }
    }
    // One region at a time, the nearest first.
    std::optional<RegionKey> wanted;
    double nearest = 1e9;
    for (const Viewer& v : scene.viewers) {
        for (const double ox : {0.0, -kKnown, kKnown}) {
            for (const double oz : {0.0, -kKnown, kKnown}) {
                const RegionKey region = region_of(v.at.x + ox, v.at.z + oz);
                if (std::hypot(ox, oz) < nearest && !asked_.contains(region)) {
                    nearest = std::hypot(ox, oz);
                    wanted = region;
                }
            }
        }
    }
    // Reading a region and finding the lines go on beside the game; no step ever waits for them.
    if (railway_.settling()) {
        if (railway_.settle_is_ready()) {
            railway_.finish_settle();
        }
    } else if (loading_) {
        if (plan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            railway_.add_region(*loading_, plan_.get());
            loading_.reset();
            settled_ = false;
        }
    } else if (wanted) {
        asked_.insert(*wanted);
        if (map->has(*wanted)) {
            loading_ = wanted;
            plan_ = std::async(std::launch::async, [map, region = *wanted] { return map->rails(region); });
        }
    } else if (!settled_) {
        railway_.begin_settle();
        settled_ = true;
    }
    crossings_->step(scene, railway_);
    railway_.step(scene.seconds, scene.viewers, [&](const Spot& p) { return scene.nearest_viewer(p.x, p.z) > Railway::kSeen || scene.may_appear(p); });

    // The nearest trains first, until this player has enough.
    struct Seen {
        double away;
        const Train* train;
        std::vector<Body> cars;
    };
    std::vector<Seen> seen;
    for (const Train& t : railway_.trains()) {
        Seen s{1e9, &t, railway_.cars(t)};
        for (const Body& b : s.cars) {
            for (const Viewer& v : scene.viewers) {
                s.away = std::min(s.away, from_eye(b.middle, v.at));
            }
        }
        seen.push_back(std::move(s));
    }
    std::ranges::stable_sort(seen, {}, &Seen::away);
    constexpr double kShow = 118, kKeep = 140, kNear = 66, kStayNear = 74;
    std::vector<int> spent(scene.viewers.size(), 0);
    displays_ = 0;
    std::set<int> there;
    const auto fits = [&](const Body& b, int more) {
        for (std::size_t v = 0; v < spent.size(); ++v) {
            if (from_eye(b.middle, scene.viewers[v].at) < kKeep && spent[v] + more > kMostDisplays) {
                return false;
            }
        }
        return true;
    };
    const auto spend = [&](const Body& b, int more) {
        displays_ += more;
        for (std::size_t v = 0; v < spent.size(); ++v) {
            spent[v] += from_eye(b.middle, scene.viewers[v].at) < kKeep ? more : 0;
        }
    };
    const auto parts = [&](int l) { return looks_[static_cast<std::size_t>(l)].parts; };
    for (const Seen& s : seen) {
        const Train& t = *s.train;
        there.insert(t.number);
        std::vector<Car>& cars = cars_[t.number];
        cars.resize(s.cars.size());
        for (std::size_t i = 0; i < cars.size(); ++i) {
            const Body& b = s.cars[i];
            Car& car = cars[i];
            double away = 1e9;
            for (const Viewer& v : scene.viewers) {
                away = std::min(away, from_eye(b.middle, v.at));
            }
            const bool metro = t.kind == kMetro, end = i == 0 || i + 1 == cars.size(), was_near = car.body.id != 0 && car.body.look != kMetroFar && car.body.look != kRegionalFar;
            int look = metro ? (end ? kMetroEnd : kMetroMiddle) : end ? kRegionalEnd : kRegionalMiddle;
            if (away > (was_near ? kStayNear : kNear)) {
                look = metro ? kMetroFar : kRegionalFar;
            }
            // Nobody sees it change, as they would if it comes nearer deep under the street: that counts as far from the eye.
            if (car.body.id != 0 && !scene.may_appear(b.middle)) {
                look = car.body.look;
            }
            if (!fits(b, parts(look))) {
                look = metro ? kMetroFar : kRegionalFar;
            }
            if (away > (car.body.id != 0 ? kKeep : kShow) || !fits(b, parts(look))) {
                hide(scene, car.body);
                hide(scene, car.doors);
                continue;
            }
            spend(b, parts(look));
            const bool turned = i > 0 && i + 1 == cars.size();
            const float yaw = yaw_of(b.along_x, b.along_z);
            show(scene, car.body, look, b.middle, turned ? yaw + 180 : yaw, static_cast<float>(turned ? -b.pitch : b.pitch));
        }
    }
    // Then the doors, as far as there is room. They come with the car and wait within it, so that none appears out of nothing when they open.
    for (const Seen& s : seen) {
        const Train& t = *s.train;
        std::vector<Car>& cars = cars_[t.number];
        for (std::size_t i = 0; i < cars.size(); ++i) {
            const Body& b = s.cars[i];
            Car& car = cars[i];
            const bool near = car.body.id != 0 && (car.body.look == kMetroEnd || car.body.look == kMetroMiddle);
            // The model is made for the left side; to the other it is moved across, and not turned, which would be seen.
            const bool right = !t.stops.empty() && t.stops.front().side > 0;
            const double to_left = (right ? -(b.width + kOutside - kInside) : 0) + (t.doors_open ? 0 : right ? kShut : -kShut);
            const Spot at{b.middle.x + b.along_z * to_left, b.middle.y, b.middle.z - b.along_x * to_left};
            if (!near || !fits(b, parts(kDoors)) || (car.doors.id == 0 && !scene.may_appear(at))) {
                hide(scene, car.doors);
                continue;
            }
            show(scene, car.doors, kDoors, at, yaw_of(b.along_x, b.along_z), static_cast<float>(b.pitch));
            spend(b, parts(kDoors));
        }
    }
    std::erase_if(cars_, [&](auto& entry) {
        if (there.contains(entry.first)) {
            return false;
        }
        for (Car& car : entry.second) {
            hide(scene, car.body);
            hide(scene, car.doors);
        }
        return true;
    });
}

std::string RealTrains::summary() const {
    const std::string gates = crossings_->summary();
    return railway_.trains().empty() ? gates : std::format("{} trains ({} displays){}{}", railway_.trains().size(), displays_, gates.empty() ? "" : ", ", gates);
}
