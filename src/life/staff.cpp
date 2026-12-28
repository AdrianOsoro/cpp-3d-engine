#include "life/staff.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <queue>
#include <utility>

#include "core/world.hpp"
#include "life/looks.hpp"

namespace jobs {

namespace {

constexpr double kStep = 0.1;
constexpr double kNear = 62, kGone = 80;          // people come nearer than the first and go beyond the second
constexpr double kInView = 58, kNotOnTop = 5;     // nobody appears or vanishes in front of someone's eyes nearer than this
constexpr double kWaresNear = 34, kWaresGone = 46;
constexpr double kHeard = 26;                     // effects further away are not worth sending
constexpr int kAtOnce = 14;                       // arrivals in one step
constexpr int kWindow = 48;                       // how far a way out may lead, in blocks
constexpr double kLearnWithin = 90;               // regions this near to a player matter

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
float yaw_to(double x, double z) { return static_cast<float>(std::atan2(-x, z) * 180 / std::numbers::pi); }
int block(double v) { return static_cast<int>(std::floor(v)); }

// Straight lines between hours.
double curve(double hour, std::initializer_list<std::pair<double, double>> points) {
    std::pair<double, double> before = *points.begin();
    for (const auto& p : points) {
        if (hour < p.first) {
            return lerp(before.second, p.second, (hour - before.first) / (p.first - before.first));
        }
        before = p;
    }
    return before.second;
}

double hunger(double hour) { return curve(hour, {{0, 0.35}, {2, 0.1}, {6, 0.3}, {8, 0.6}, {11, 0.6}, {12.2, 1}, {13.7, 1}, {15, 0.55}, {17, 0.7}, {19, 1}, {21, 0.9}, {24, 0.35}}); }
double shopping(double hour) { return curve(hour, {{0, 0}, {7, 0.3}, {9, 0.6}, {12, 0.8}, {17, 0.95}, {19, 0.6}, {24, 0}}); }
double commuting(double hour) { return curve(hour, {{0, 0.05}, {5, 0.1}, {7, 1}, {9, 1}, {11, 0.35}, {15, 0.4}, {17, 1}, {19, 0.8}, {22, 0.2}, {24, 0.05}}); }

// Someone whom customers expect to find: nobody else comes before these.
bool serves(const Post& post) { return post.doing == Doing::serves || post.role == Role::grill_cook || post.role == Role::cook; }
// Those who come and go. The others stay for as long as they work.
bool passes_by(const Post& post) {
    switch (post.role) {
        case Role::visitor:
        case Role::chatter:
        case Role::reader:
        case Role::listener:
        case Role::commuter:
        case Role::tourist:
        case Role::noble:
        case Role::bird_feeder: return true;
        default: return false;
    }
}

}  // namespace

double day_rhythm(double hour) { return curve(hour, {{0, 0.3}, {1.5, 0.12}, {4.5, 0.1}, {6, 0.35}, {7.5, 0.9}, {12, 1}, {20, 1}, {22, 0.7}, {24, 0.3}}); }

void Staff::learn(RegionKey region, Setting setting, Climate climate, std::shared_ptr<const Posts> posts) {
    Place place;
    place.setting = setting;
    place.climate = climate;
    const std::size_t count = posts->all().size();
    place.trust.assign(count, Trust::unknown);
    place.again.assign(count, 0);
    place.taken_by.assign(count, 0);
    place.wares.assign(posts->wares().size(), 0);
    for (std::size_t i = 0; i < count; ++i) {
        const Post& post = posts->all()[i];
        if (post.doing == Doing::queues && post.scene != 0) {
            place.queues[post.scene].push_back(static_cast<int>(i));
        }
        if (post.doing != Doing::sits) {
            place.cells.insert(block(post.x) - region.first * region_size + (block(post.z) - region.second * region_size) * region_size);
        }
    }
    for (auto& [scene, line] : place.queues) {
        std::ranges::sort(line, {}, [&](int i) { return posts->all()[static_cast<std::size_t>(i)].place; });
    }
    place.posts = std::move(posts);
    constexpr double kSettlingIn = 7;
    if (std::ranges::any_of(now_.watchers, [&](const Watcher& w) { return region_of(w.eye.x, w.eye.z) == region; })) {
        settling_until_ = time_ + kSettlingIn;
    }
    places_.insert_or_assign(region, std::move(place));
}

std::vector<RegionKey> Staff::unknown() const {
    std::vector<std::pair<double, RegionKey>> found;
    for (const Watcher& w : now_.watchers) {
        const RegionKey middle = region_of(w.eye.x, w.eye.z);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const RegionKey r{middle.first + dx, middle.second + dz};
                const double x0 = r.first * region_size, z0 = r.second * region_size;
                const double away = std::hypot(w.eye.x - std::clamp(w.eye.x, x0, x0 + region_size), w.eye.z - std::clamp(w.eye.z, z0, z0 + region_size));
                if (away < kLearnWithin && !places_.contains(r)) {
                    found.emplace_back(away, r);
                }
            }
        }
    }
    std::ranges::sort(found);
    std::vector<RegionKey> regions;
    for (const auto& [away, region] : found) {
        if (std::ranges::find(regions, region) == regions.end()) {
            regions.push_back(region);
        }
    }
    return regions;
}

const Post* Staff::post_of(const Person& person) const {
    const auto place = places_.find(person.region);
    return place == places_.end() || person.post < 0 ? nullptr : &place->second.posts->all()[static_cast<std::size_t>(person.post)];
}

bool Staff::is_post(double x, double z) const {
    const RegionKey region = region_of(x, z);
    const auto place = places_.find(region);
    return place != places_.end() && place->second.cells.contains(block(x) - region.first * region_size + (block(z) - region.second * region_size) * region_size);
}

int Staff::people_near(const Spot& at, double reach) const {
    return static_cast<int>(std::ranges::count_if(people_, [&](const Person& p) { return flat(p.at, at) < reach; }));
}

std::map<std::string, int> Staff::roles_near(const Spot& at, double reach) const {
    std::map<std::string, int> roles;
    for (const Person& p : people_) {
        if (const Post* post = post_of(p); post != nullptr && flat(p.at, at) < reach) {
            ++roles[post->role != Role::visitor           ? std::string(name_of(post->role))
                    : post->doing == Doing::sits          ? "guest"
                    : post->doing == Doing::queues        ? "customer in a queue"
                                                          : "customer"];
        }
    }
    return roles;
}

double Staff::nearest(const Spot& at) const {
    double best = 1e9;
    for (const Watcher& w : now_.watchers) {
        best = std::min(best, flat(w.eye, at));
    }
    return best;
}

bool Staff::may_appear(const Spot& at) const {
    return std::ranges::all_of(now_.watchers, [&](const Watcher& w) {
        const double away = flat(w.eye, at);
        if (away > kInView || w.settling || time_ < settling_until_) {
            return true;
        }
        if (away < kNotOnTop) {
            return false;
        }
        const double yaw = w.yaw * std::numbers::pi / 180;
        return (-std::sin(yaw) * (at.x - w.eye.x) + std::cos(yaw) * (at.z - w.eye.z)) / away < 0.3;
    });
}

// Would somebody be here at this time of day? The answer changes now and then for those who pass by, never for the rest.
bool Staff::is_wanted(const Place& place, int index) const {
    const Post& post = place.posts->all()[static_cast<std::size_t>(index)];
    const auto own = [&](int salt) { return unit_at(seed_ ^ static_cast<std::uint64_t>(salt), block(post.x), block(post.y), block(post.z)); };
    // Not everyone looks at the same clock.
    const double hour = std::fmod(now_.hour + (own(1) - 0.5) * 0.5 + 24, 24);
    if (!post.hours.open(hour) || (now_.raining && !post.sheltered && passes_by(post) && own(2) < 0.75)) {
        return false;
    }
    if (!passes_by(post)) {
        return post.role != Role::resident || own(3) < 0.6;
    }
    double share = 0.8 * day_rhythm(hour);
    if (post.role == Role::commuter) {
        share = commuting(hour);
    } else if (post.role == Role::visitor) {
        const bool eats = post.doing == Doing::sits || post.hours == hours::food || post.hours.to > 20 || post.hours.to <= 2;
        share = eats ? hunger(hour) : shopping(hour);
        if (post.doing == Doing::queues) {
            // A queue has a length of its own, which comes and goes.
            const int long_ago = static_cast<int>(time_ / 75);
            const double length = unit_at(seed_ ^ 5, post.scene, long_ago, block(post.x) / 16) * 1.5 * share * 4;
            return post.place < std::max(1.0, length);
        }
    }
    const double kChange = 150;
    return unit_at(seed_ ^ 7, index, static_cast<int>(time_ / kChange + own(4)), block(post.x)) < share;
}

double Staff::stay(const Post& post) {
    if (!passes_by(post)) {
        return 1e18;
    }
    const double most = post.doing == Doing::queues ? 1e18 : post.doing == Doing::browses ? 45 : post.doing == Doing::sits ? 320 : 240;
    return most > 1e17 ? most : time_ + most * rng_.range(0.35, 1);
}

// Once a second: who should be round each player?
void Staff::choose() {
    wanted_.clear();
    std::set<std::pair<RegionKey, int>> chosen;
    for (const Watcher& w : now_.watchers) {
        std::vector<Wanted> near;
        for (auto& [region, place] : places_) {
            const double x0 = region.first * region_size, z0 = region.second * region_size;
            if (std::hypot(w.eye.x - std::clamp(w.eye.x, x0, x0 + region_size), w.eye.z - std::clamp(w.eye.z, z0, z0 + region_size)) > kNear) {
                continue;
            }
            const auto& posts = place.posts->all();
            for (std::size_t i = 0; i < posts.size(); ++i) {
                const Post& post = posts[i];
                const double away = std::hypot(post.x - w.eye.x, post.z - w.eye.z), up = std::abs(post.y - w.eye.y);
                if (away > kNear || up > 40 || place.trust[i] == Trust::bad || !is_wanted(place, static_cast<int>(i))) {
                    continue;
                }
                // Those out of sight behind walls and on other floors matter less.
                double rank = away + up * 1.5 + (post.sheltered && up > 4 ? 25 : 0) - (serves(post) ? 30 : 0) - (place.taken_by[i] != 0 ? 8 : 0);
                rank += post.doing == Doing::queues ? post.place * 6 - 8 : 0;
                near.push_back({rank, region, static_cast<int>(i)});
            }
        }
        std::ranges::sort(near, [](const Wanted& a, const Wanted& b) { return std::tie(a.rank, a.region, a.post) < std::tie(b.rank, b.region, b.post); });
        near.resize(std::min(near.size(), static_cast<std::size_t>(std::max(0, w.people))));
        for (const Wanted& one : near) {
            if (chosen.emplace(one.region, one.post).second) {
                wanted_.push_back(one);
            }
        }
    }
    // Whoever is not among them goes home.
    for (Person& p : people_) {
        if (p.state != Person::State::leaving && !chosen.contains({p.region, p.post})) {
            p.until = std::min(p.until, time_);
        }
    }
    std::erase_if(wanted_, [&](const Wanted& one) { return places_.at(one.region).taken_by[static_cast<std::size_t>(one.post)] != 0; });
}

void Staff::hear(std::size_t number, const Ground& ground) {
    if (number < first_asked_ || number - first_asked_ >= asked_.size()) {
        return;
    }
    const auto [region, index] = asked_[number - first_asked_];
    const auto found = places_.find(region);
    if (found == places_.end()) {
        return;
    }
    const auto i = static_cast<std::size_t>(index);
    const Post& post = found->second.posts->all()[i];
    // One who sits has the seat's back beside them, which is half a block higher.
    const double height = post.doing == Doing::sits ? std::ceil(post.y) : post.y;
    const bool right = ground.kind == GroundKind::ground && std::abs(ground.height - height) < 0.6;
    found->second.trust[i] = right ? Trust::good : ground.kind == GroundKind::not_loaded ? Trust::unknown : Trust::bad;
    found->second.again[i] = right ? 0 : time_ + 3;
}

Path Staff::line(const Spot& from, const Spot& to) const {
    Path path;
    path.add(from);
    const int pieces = std::max(1, static_cast<int>(flat(from, to) * 2));
    for (int n = 1; n <= pieces; ++n) {
        const double t = static_cast<double>(n) / pieces;
        path.add({lerp(from.x, to.x, t), lerp(from.y, to.y, t), lerp(from.z, to.z, t)});
    }
    return path;
}

std::optional<Path> Staff::way_out(const Place& place, RegionKey region, const Spot& from) const {
    const auto& street = place.posts->street;
    if (street.empty()) {
        return std::nullopt;
    }
    const int ox = region.first * region_size, oz = region.second * region_size;
    const int sx = block(from.x) - ox, sz = block(from.z) - oz;
    constexpr int kSide = 2 * kWindow + 1;
    const auto level = [&](int x, int z) { return x < 0 || z < 0 || x >= region_size || z >= region_size ? 0 : static_cast<int>(street[static_cast<std::size_t>(z * region_size + x)]); };
    const int feet = static_cast<int>((from.y - bottom_y) * 2 + 0.5);
    // The seat itself is no place to stand, so begin beside it.
    const bool seated = std::abs(level(sx, sz) - feet) > 1;
    for (const bool careful : {true, false}) {
        std::vector<int> came(static_cast<std::size_t>(kSide * kSide), -2);
        const auto cell = [&](int x, int z) { return (z - sz + kWindow) * kSide + x - sx + kWindow; };
        std::queue<std::pair<int, int>> open;
        open.emplace(sx, sz);
        came[static_cast<std::size_t>(cell(sx, sz))] = -1;
        int goal = -1;
        while (!open.empty() && goal < 0) {
            const auto [x, z] = open.front();
            open.pop();
            const bool start = x == sx && z == sz;
            const int here = start && seated ? feet : level(x, z);
            const Spot at{ox + x + 0.5, bottom_y + here / 2.0, oz + z + 0.5};
            if (std::abs(x - sx) + std::abs(z - sz) >= 10 && may_appear(at)) {
                goal = cell(x, z);
                break;
            }
            static constexpr std::array<std::pair<int, int>, 8> kAround{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};
            const auto passable = [&](int nx, int nz) {
                const int there = level(nx, nz);
                return there != 0 && std::abs(there - here) <= (start && seated ? 3 : 2) && !(careful && place.cells.contains(nx + nz * region_size));
            };
            for (const auto& [dx, dz] : kAround) {
                const int nx = x + dx, nz = z + dz;
                if (std::abs(nx - sx) > kWindow || std::abs(nz - sz) > kWindow || came[static_cast<std::size_t>(cell(nx, nz))] != -2 || !passable(nx, nz) ||
                    (dx != 0 && dz != 0 && (!passable(nx, z) || !passable(x, nz)))) {
                    continue;
                }
                came[static_cast<std::size_t>(cell(nx, nz))] = cell(x, z);
                open.emplace(nx, nz);
            }
        }
        if (goal < 0) {
            continue;
        }
        std::vector<Spot> cells;
        for (int c = goal; c >= 0; c = came[static_cast<std::size_t>(c)]) {
            const int x = c % kSide - kWindow + sx, z = c / kSide - kWindow + sz;
            cells.push_back({ox + x + 0.5, bottom_y + level(x, z) / 2.0, oz + z + 0.5});
        }
        std::ranges::reverse(cells);
        cells.front() = from;
        // Straight on to the furthest place in sight, as people walk.
        const auto clear = [&](const Spot& a, const Spot& b) {
            const double length = flat(a, b);
            constexpr double kShoulder = 0.35;
            for (double t = 0; t <= length; t += 0.3) {
                const double x = lerp(a.x, b.x, t / length), z = lerp(a.z, b.z, t / length), y = lerp(a.y, b.y, t / length);
                for (const auto& [ex, ez] : {std::pair{-kShoulder, -kShoulder}, {kShoulder, -kShoulder}, {-kShoulder, kShoulder}, {kShoulder, kShoulder}}) {
                    const int cx = block(x + ex) - ox, cz = block(z + ez) - oz, there = level(cx, cz);
                    if ((there == 0 || std::abs(bottom_y + there / 2.0 - y) > 0.3 || (careful && place.cells.contains(cx + cz * region_size))) && (cx != sx || cz != sz)) {
                        return false;
                    }
                }
            }
            return true;
        };
        Path path;
        path.add(cells.front());
        for (std::size_t i = 0; i + 1 < cells.size();) {
            constexpr std::size_t kFarthest = 20;
            std::size_t next = std::min(cells.size() - 1, i + kFarthest);
            while (next > i + 1 && !clear(cells[i], cells[next])) {
                --next;
            }
            const Path piece = line(cells[i], cells[next]);
            for (std::size_t n = 1; n < piece.points.size(); ++n) {
                path.add(piece.points[n]);
            }
            i = next;
        }
        return path;
    }
    return std::nullopt;
}

void Staff::fill(const Wanted& wanted, Orders& orders) {
    Place& place = places_.at(wanted.region);
    const auto i = static_cast<std::size_t>(wanted.post);
    const Post& post = place.posts->all()[i];
    if (place.taken_by[i] != 0 || time_ < place.again[i]) {
        return;
    }
    if (place.trust[i] != Trust::good) {
        if (place.trust[i] == Trust::unknown) {
            place.trust[i] = Trust::asked;
            const double height = post.doing == Doing::sits ? std::ceil(post.y) : post.y;
            questions_.push_back({first_asked_ + asked_.size(), {block(post.x), static_cast<int>(std::floor(height + 0.01)), block(post.z), 1}});
            asked_.emplace_back(wanted.region, wanted.post);
        }
        return;
    }
    Person p;
    p.region = wanted.region;
    p.post = wanted.post;
    p.at = {post.x, post.y, post.z};
    p.yaw = post.yaw;
    p.pace = rng_.range(1.1, 1.6);
    const bool like_a_player = post.doing == Doing::sits || post.doing == Doing::lies || post.doing == Doing::works;
    p.who = look_of(post.role, post.trade, place.setting, place.climate, like_a_player, rng_);
    if (!may_appear(p.at)) {
        // On foot, from where nobody looks. If there is no such way, they come once the player looks elsewhere.
        const auto way = way_out(place, wanted.region, p.at);
        if (!way) {
            place.again[i] = time_ + 4;
            return;
        }
        for (std::size_t n = way->points.size(); n-- > 0;) {
            p.path.add(way->points[n]);
        }
        p.state = Person::State::coming;
        p.at = p.path.points.front();
    }
    p.id = next_id_;
    next_id_ += 2;
    p.until = stay(post);
    p.next_act = time_ + rng_.range(0.5, 6);
    place.taken_by[i] = 1;
    appear(p, orders);
    people_.push_back(std::move(p));
}

void Staff::appear(Person& p, Orders& orders) {
    const Post& post = *post_of(p);
    std::string options = p.who.options;
    p.seated = post.doing == Doing::sits && p.state == Person::State::there;
    if (p.seated) {
        orders.models.push_back({p.id + 1, seat_, p.at, p.yaw, 0});
        options += std::format(";ride={}", p.id + 1);
    }
    orders.mobs.push_back({p.id, p.who.type, Mind::none, options, p.at, p.yaw});
    if (post.doing == Doing::lies && p.state == Person::State::there) {
        orders.acts.push_back({p.id, Gesture::lie});
    }
}

void Staff::vanish(const Person& p, Orders& orders) {
    orders.remove.push_back(p.id);
    if (p.seated) {
        orders.remove.push_back(p.id + 1);
    }
}

// They have reached their post.
void Staff::settle(Person& p, Orders& orders) {
    const Post& post = *post_of(p);
    p.state = Person::State::there;
    p.path = {};
    p.along = 0;
    p.at = {post.x, post.y, post.z};
    p.yaw = post.yaw;
    if (post.doing == Doing::sits) {
        // Sitting down means coming back upon a seat, which only a new figure can do.
        orders.remove.push_back(p.id);
        appear(p, orders);
    } else {
        orders.steps.push_back({p.id, p.at, p.yaw, 0});
        if (post.doing == Doing::lies) {
            orders.acts.push_back({p.id, Gesture::lie});
        }
    }
}

void Staff::dismiss(Person& p, Orders& orders) {
    Place& place = places_.at(p.region);
    const auto i = static_cast<std::size_t>(p.post);
    const auto way = way_out(place, p.region, p.at);
    if (!way) {
        p.until = time_ + 3;  // they stay until nobody looks
        return;
    }
    place.taken_by[i] = 0;
    place.again[i] = time_ + rng_.range(3, 12);
    p.along = 0;
    if (p.seated) {
        vanish(p, orders);
        p.seated = false;
        p.along = 0.6;  // beside the chair
        p.state = Person::State::leaving;
        p.at = way->at(p.along).at;
        orders.mobs.push_back({p.id, p.who.type, Mind::none, p.who.options, p.at, p.yaw});
    } else if (post_of(p)->doing == Doing::lies) {
        orders.acts.push_back({p.id, Gesture::stand});
    }
    p.state = Person::State::leaving;
    p.path = *way;
}

void Staff::follow(Person& p, Orders& orders) {
    p.along += p.pace * kStep;
    if (p.along >= p.path.length()) {
        if (p.state == Person::State::coming) {
            settle(p, orders);
        }
        return;
    }
    const Pose pose = p.path.at(p.along);
    p.at = pose.at;
    const float wanted = yaw_to(pose.along_x, pose.along_z);
    // Round a corner in a few steps, not at once.
    const float by = std::remainder(wanted - p.yaw, 360.0F);
    p.yaw += std::clamp(by, -40.0F, 40.0F);
    orders.steps.push_back({p.id, p.at, p.yaw, 0});
}

void Staff::turn(Person& p, float yaw, Orders& orders) const {
    p.yaw = yaw;
    orders.steps.push_back({p.seated ? p.id + 1 : p.id, p.at, yaw, 0});
}

// What people do at their posts. Most of the time: nothing.
void Staff::behave(Person& p, Orders& orders) {
    const Post& post = *post_of(p);
    if (!p.path.points.empty()) {
        p.along += p.pace * kStep;
        const bool arrived = p.along >= p.path.length();
        const Pose pose = p.path.at(std::min(p.along, p.path.length()));
        p.at = pose.at;
        p.yaw = yaw_to(pose.along_x, pose.along_z);
        orders.steps.push_back({p.id, p.at, p.yaw, 0});
        if (arrived) {
            p.path = {};
            p.next_act = time_ + (post.doing == Doing::plays ? rng_.range(0.1, 2.5) : rng_.range(1.5, 6));
        }
        return;
    }
    if (time_ < p.next_act) {
        return;
    }
    ++p.acts;
    const auto swing = [&] { orders.acts.push_back({p.id, Gesture::swing}); };
    const bool heard = nearest(p.at) < kHeard;
    const auto effect = [&](EffectKind kind, double ahead, double up, float pitch) {
        if (heard) {
            const double yaw = post.yaw * std::numbers::pi / 180;
            orders.effects.push_back({kind, {p.at.x - std::sin(yaw) * ahead, p.at.y + up, p.at.z + std::cos(yaw) * ahead}, pitch});
        }
    };
    const auto glance = [&](double most) { turn(p, post.yaw + static_cast<float>(rng_.range(-most, most)), orders); };
    switch (post.doing) {
        case Doing::serves:
            if (rng_.chance(0.6)) {
                swing();
            } else {
                glance(35);
            }
            p.next_act = time_ + rng_.range(2.5, 9);
            break;
        case Doing::works: {
            swing();
            const float pitch = static_cast<float>(rng_.range(0.85, 1.2));
            if (p.acts % 3 == 0) {
                switch (post.role) {
                    case Role::smith:
                    case Role::mechanic: effect(EffectKind::sparks, 1, 1.1, pitch); break;
                    case Role::grill_cook:
                    case Role::cook: effect(p.acts % 2 == 0 ? EffectKind::sizzle : EffectKind::steam, 1, 1.4, pitch); break;
                    case Role::builder:
                    case Role::artisan: effect(EffectKind::knock, 1, 1, pitch); break;
                    default: break;
                }
            }
            // A few strokes, then a rest.
            p.next_act = time_ + (p.acts % 5 == 0 ? rng_.range(3, 9) : rng_.range(0.7, 1.4));
            break;
        }
        case Doing::walks: {
            const bool at_home = std::hypot(p.at.x - post.x, p.at.z - post.z) < 0.6;
            if (p.acts % 3 != 0) {
                swing();
                if (post.role == Role::sweeper) {
                    effect(EffectKind::sweep, 0.8, 0.2, 1);
                }
                p.next_act = time_ + rng_.range(0.6, 1.8);
                break;
            }
            p.path = line(p.at, at_home ? Spot{post.to_x, post.y, post.to_z} : Spot{post.x, post.y, post.z});
            p.along = 0;
            break;
        }
        case Doing::talks:
            if (rng_.chance(0.45)) {
                swing();
            } else {
                glance(22);
            }
            p.next_act = time_ + rng_.range(2, 9);
            break;
        case Doing::performs: {
            // Up and down a scale without wrong notes.
            static constexpr std::array<float, 6> kNotes{0.75F, 0.84F, 1.0F, 1.12F, 1.26F, 1.5F};
            effect(EffectKind::music, 0.4, 2.1, rng_.of(kNotes));
            if (p.acts % 4 == 0) {
                swing();
            }
            p.next_act = time_ + (p.acts % 8 == 0 ? 1.2 : rng_.chance(0.3) ? 0.2 : 0.4);
            break;
        }
        case Doing::plays: {
            const bool bird = post.role == Role::pigeon;
            const double reach = bird ? 0.45 : 1.2, angle = rng_.range(0, 2 * std::numbers::pi);
            const Spot goal{post.x + std::cos(angle) * reach, post.y, post.z + std::sin(angle) * reach};
            p.pace = bird ? 0.9 : rng_.range(1.8, 3.2);
            p.path = line(p.at, goal);
            p.along = 0;
            break;
        }
        case Doing::sits:
            if (post.role == Role::office_worker || rng_.chance(0.5)) {
                swing();
            } else {
                glance(18);
            }
            p.next_act = time_ + rng_.range(4, 18);
            break;
        case Doing::lies: p.next_act = 1e18; break;
        case Doing::queues:
            glance(15);
            p.next_act = time_ + rng_.range(4, 14);
            break;
        case Doing::stands:
        case Doing::reads:
        case Doing::browses:
            if (post.doing == Doing::browses && rng_.chance(0.35)) {
                swing();
            } else {
                glance(post.doing == Doing::reads ? 8 : 40);
            }
            p.next_act = time_ + rng_.range(4, 16);
            break;
    }
}

// Whoever is served goes, and everybody behind takes a step forward.
void Staff::move_up(Orders& orders) {
    std::map<std::pair<RegionKey, int>, std::size_t> holder;
    for (std::size_t i = 0; i < people_.size(); ++i) {
        const Person& p = people_[i];
        if (p.state == Person::State::there && p.path.points.empty() && post_of(p)->doing == Doing::queues) {
            holder[{p.region, p.post}] = i;
        }
    }
    for (const auto& [key, who] : holder) {
        Person& p = people_[who];
        const Post& post = *post_of(p);
        if (post.scene == 0) {
            continue;
        }
        Place& place = places_.at(p.region);
        const std::vector<int>& queue = place.queues.at(post.scene);
        const auto mine = std::ranges::find(queue, p.post);
        if (mine == queue.begin()) {
            if (p.until > 1e17) {
                p.until = time_ + rng_.range(7, 22);  // it is their turn
            }
            continue;
        }
        const int ahead = *std::prev(mine);
        if (place.taken_by[static_cast<std::size_t>(ahead)] == 0) {
            place.taken_by[static_cast<std::size_t>(p.post)] = 0;
            place.taken_by[static_cast<std::size_t>(ahead)] = 1;
            const Post& next = place.posts->all()[static_cast<std::size_t>(ahead)];
            p.post = ahead;
            p.path = line(p.at, {next.x, next.y, next.z});
            p.along = 0;
        }
    }
    static_cast<void>(orders);
}

void Staff::show_wares(Orders& orders) {
    for (auto& [region, place] : places_) {
        const auto& wares = place.posts->wares();
        for (std::size_t i = 0; i < wares.size(); ++i) {
            const Ware& ware = wares[i];
            const Spot at{ware.x, ware.y, ware.z};
            const double away = nearest(at);
            ThingId& id = place.wares[i];
            const bool lost = id != 0 && now_.lost != nullptr && now_.lost->contains(id);
            if (id != 0 && (lost || away > kWaresGone || (!ware.hours.open(now_.hour) && may_appear(at)))) {
                orders.remove.push_back(id);
                id = 0;
            } else if (id == 0 && away < kWaresNear && ware.hours.open(now_.hour)) {
                id = next_id_++;
                constexpr float kFlat = 90;
                orders.items.push_back({id, ware.item, at, ware.yaw, kFlat, ware.scale});
            }
        }
    }
}

void Staff::step(const Moment& now, Orders& orders) {
    now_ = now;
    time_ += kStep;
    ++steps_;
    constexpr long kEverySecond = 10;
    if (steps_ % kEverySecond == 1) {
        choose();
        show_wares(orders);
        // Regions left far behind are forgotten once nobody of theirs is about.
        std::erase_if(places_, [&](const auto& entry) {
            const Spot middle{(entry.first.first + 0.5) * region_size, 0, (entry.first.second + 0.5) * region_size};
            constexpr double kForget = 1100;
            return !now_.watchers.empty() && nearest(middle) > kForget && std::ranges::none_of(entry.second.wares, [](ThingId id) { return id != 0; }) &&
                   std::ranges::none_of(people_, [&](const Person& p) { return p.region == entry.first; });
        });
        if (questions_.empty() && asked_.size() > 4096) {
            first_asked_ += asked_.size() - 2048;
            asked_.erase(asked_.begin(), asked_.end() - 2048);
        }
    }
    move_up(orders);
    for (std::size_t n = people_.size(); n-- > 0;) {
        Person& p = people_[n];
        const bool lost = now_.lost != nullptr && (now_.lost->contains(p.id) || (p.seated && now_.lost->contains(p.id + 1)));
        const bool gone = p.state == Person::State::leaving && (p.along >= p.path.length() || (may_appear(p.at) && nearest(p.at) > 12));
        const bool out_of_sight = p.state != Person::State::leaving && time_ >= p.until && may_appear(p.at) && nearest(p.at) > 12;
        if (lost || gone || out_of_sight || nearest(p.at) > kGone) {
            vanish(p, orders);
            if (p.state != Person::State::leaving) {
                Place& place = places_.at(p.region);
                place.taken_by[static_cast<std::size_t>(p.post)] = 0;
                place.again[static_cast<std::size_t>(p.post)] = time_ + (lost ? 5 : 1);
            }
            people_.erase(people_.begin() + static_cast<std::ptrdiff_t>(n));
            continue;
        }
        if (p.state == Person::State::there && time_ >= p.until && p.path.points.empty()) {
            dismiss(p, orders);
        }
        if (p.state == Person::State::there) {
            behave(p, orders);
        } else {
            follow(p, orders);
        }
    }
    int coming = 0;
    while (!wanted_.empty() && coming < kAtOnce && people() < now_.people && orders.mobs.size() < 40) {
        const Wanted next = wanted_.front();
        wanted_.pop_front();
        const std::size_t before = people_.size();
        fill(next, orders);
        coming += people_.size() > before ? 1 : 0;
    }
}

}  // namespace jobs
