// Everyone who belongs somewhere: keepers and their customers, people at work, on benches, in talk. Where they belong
// comes from the generator (core/posts.hpp). They cost the server next to nothing: puppets that stand still most of the
// time. Those who come and go walk along the street, to and from places that no player looks at.
#pragma once

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/posts.hpp"
#include "country/atlas.hpp"
#include "life/cast.hpp"
#include "life/limits.hpp"
#include "life/network.hpp"
#include "life/orders.hpp"

namespace jobs {

// 0 to 1: how many of the people of a town are out at this hour.
double day_rhythm(double hour);

class Staff {
public:
    // Ids from here on belong to the staff.
    static constexpr ThingId kFirstId = 1U << 30;

    // `seat` is a model without looks for people to sit on.
    Staff(std::uint64_t seed, std::uint16_t seat) : seed_(seed), seat_(seat), rng_(stream_seed(seed, "staff")) {}

    void learn(RegionKey region, Setting setting, Climate climate, std::shared_ptr<const Posts> posts);
    bool knows(RegionKey region) const { return places_.contains(region); }
    // Regions near a player that nobody has told it about yet, the nearest first.
    std::vector<RegionKey> unknown() const;

    struct Watcher {
        Spot eye;
        double yaw = 0;
        bool settling = false;  // came only just now, so things may appear before their eyes
        int people = 0;         // how many staff they may have round them
    };
    struct Moment {
        std::vector<Watcher> watchers;
        double hour = 12;
        bool raining = false;
        int people = 260;       // all together
        const std::set<ThingId>* lost = nullptr;  // things that are gone from the server
    };
    void step(const Moment& now, Orders& orders);

    // Questions about the ground at posts, for the caller to ask; each answer comes back with its number.
    struct Question {
        std::size_t number;
        GroundQuestion ground;
    };
    std::vector<Question> take_questions() { return std::exchange(questions_, {}); }
    void hear(std::size_t number, const Ground& ground);

    int people() const { return static_cast<int>(people_.size()); }
    int people_near(const Spot& at, double reach) const;
    // Does somebody stand here, or could they at any time?
    bool is_post(double x, double z) const;
    std::map<std::string, int> roles_near(const Spot& at, double reach) const;

    struct Person {
        ThingId id = 0;               // the seat of one who sits has the next number
        RegionKey region{};
        int post = -1;                // where they belong
        enum class State : std::uint8_t { coming, there, leaving } state = State::there;
        Being who;
        Spot at;
        float yaw = 0;
        double pace = 1.3;
        Path path;                    // while they walk
        double along = 0;
        double until = 0;             // when they have had enough
        double next_act = 0;
        int acts = 0;
        bool seated = false;
    };
    const std::vector<Person>& everyone() const { return people_; }
    const Post* post_of(const Person& person) const;

private:
    enum class Trust : std::uint8_t { unknown, asked, good, bad };
    struct Place {
        Setting setting = Setting::city;
        Climate climate = Climate::mild;
        std::shared_ptr<const Posts> posts;
        std::vector<Trust> trust;
        std::vector<double> again;          // when a post may be filled once more, or asked about
        std::vector<int> taken_by;          // index of a post -> 1 if someone has it
        std::map<int, std::vector<int>> queues;  // scene -> its posts from the front
        std::set<int> cells;                // of all who stand, as x + z * region_size
        std::vector<ThingId> wares;
    };

    struct Wanted {
        double rank;
        RegionKey region;
        int post;
    };
    bool may_appear(const Spot& at) const;
    double nearest(const Spot& at) const;
    bool is_wanted(const Place& place, int post) const;
    void choose();
    void fill(const Wanted& wanted, Orders& orders);
    void appear(Person& person, Orders& orders);
    void settle(Person& person, Orders& orders);
    void dismiss(Person& person, Orders& orders);
    void vanish(const Person& person, Orders& orders);
    void follow(Person& person, Orders& orders);
    void behave(Person& person, Orders& orders);
    void move_up(Orders& orders);
    void show_wares(Orders& orders);
    // A way along the street between a post and somewhere out of everyone's sight.
    std::optional<Path> way_out(const Place& place, RegionKey region, const Spot& from) const;
    Path line(const Spot& from, const Spot& to) const;
    double stay(const Post& post);
    void turn(Person& person, float yaw, Orders& orders) const;

    std::uint64_t seed_;
    std::uint16_t seat_;
    Rng rng_;
    double time_ = 0;
    double settling_until_ = 0;  // a region under a player's feet was learned only just now
    long steps_ = 0;
    Moment now_;
    std::map<RegionKey, Place> places_;
    std::vector<Person> people_;
    std::deque<Wanted> wanted_;
    std::vector<Question> questions_;
    std::vector<std::pair<RegionKey, int>> asked_;
    std::size_t first_asked_ = 0;
    ThingId next_id_ = kFirstId;
};

}  // namespace jobs
