#include "app/explore.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <print>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "app/journal.hpp"
#include "app/region_build.hpp"
#include "net/bridge.hpp"

namespace {

using Region = Source::Region;

constexpr std::chrono::seconds kIdle{2};      // between looks at a player who has not moved on
constexpr std::chrono::seconds kTryAgain{5};  // after the connection was lost
constexpr std::uint16_t kPlayerOffline = 5;   // the plugin's error code

constexpr std::chrono::seconds kLookForTiles{60};
// Travelling is between these speeds, in blocks a second, measured over at least so many seconds.
constexpr double kWalking = 6, kFastest = 120, kShortest = 1;
constexpr double kLookAhead = 8;  // seconds: about what one region takes, so it is ready when they are there
constexpr double kGigabyte = 1e9;

double distance(Region r, double x, double z) { return std::hypot((r.first + 0.5) * region_size - x, (r.second + 0.5) * region_size - z); }

// What the files under the folder really take on disk, holes left out.
double gigabytes_in(const std::filesystem::path& folder) {
    double bytes = 0;
    std::error_code gone;  // the server may delete a file while we look
    for (std::filesystem::recursive_directory_iterator at(folder, gone), end; at != end; at.increment(gone)) {
        struct stat info{};
        if (::lstat(at->path().c_str(), &info) == 0) {
            bytes += static_cast<double>(info.st_blocks) * 512;
        }
    }
    return bytes / kGigabyte;
}

class Explorer {
public:
    Explorer(const Source& source, const ExploreOptions& options) : source_(source), options_(options) {}

    // Until there is nothing more to do, or the connection breaks.
    void run() {
        Bridge bridge;
        // The server may have come back with an older copy of the world.
        journal_ = Journal(options_.folder);
        checked_.clear();
        ahead_.clear();
        look_again_ = {};
        look_where(bridge);
        // Where players arrive comes before everything else: until it stands, they float in the air.
        const Region home{static_cast<int>(std::floor(source_.home_x / region_size)), static_cast<int>(std::floor(source_.home_z / region_size))};
        if (!options_.around && !journal_.find(home) && source_.missing(home).empty() && has_room()) {
            visit(bridge, home);
        }
        while (options_.most == 0 || made_ < options_.most) {
            look_where(bridge);
            const auto near = nearest();
            if (near && has_room()) {
                visit(bridge, *near);
                continue;
            }
            if (!near && has_room() && !is_full_) {
                if (const auto left_out = passed_by()) {
                    visit(bridge, *left_out);
                    continue;
                }
            }
            if (options_.around) {
                if (near) {
                    throw std::runtime_error("not built, because the disk is nearly full");
                }
                return;
            }
            if (!near && options_.outwards && !is_full_ && has_room()) {
                if (const auto next = outwards()) {
                    said_waiting_ = false;
                    visit(bridge, *next);
                    continue;
                }
            }
            if (options_.then_stop) {
                return;
            }
            if (!near && !said_waiting_) {
                std::println("everything near {} that can be built is built; waiting for them to travel (Ctrl+C stops)", options_.player);
                said_waiting_ = true;
            }
            std::this_thread::sleep_for(kIdle);
        }
    }

private:
    // Where to build round: the player, or the middle of the world while they are not in the game.
    void look_where(Bridge& bridge) {
        if (options_.around) {
            x_ = (options_.around->first + 0.5) * region_size;
            z_ = (options_.around->second + 0.5) * region_size;
            return;
        }
        try {
            const PlayerPosition at = bridge.player_position(options_.player);
            const auto now = std::chrono::steady_clock::now();
            const double seconds = std::chrono::duration<double>(now - seen_at_).count();
            if (seconds >= kShortest) {
                const double way = std::hypot(at.x - seen_x_, at.z - seen_z_);
                // Slower is walking about; faster is a teleport, or the first look.
                const bool travels = way > kWalking * seconds && way < kFastest * seconds;
                speed_x_ = travels ? (at.x - seen_x_) / seconds : 0;
                speed_z_ = travels ? (at.z - seen_z_) / seconds : 0;
                seen_x_ = at.x;
                seen_z_ = at.z;
                seen_at_ = now;
            }
            x_ = at.x;
            z_ = at.z;
        } catch (const RequestError& error) {
            if (error.code != kPlayerOffline) {
                throw;
            }
            x_ = source_.home_x;
            z_ = source_.home_z;
            speed_x_ = speed_z_ = 0;
        }
    }

    // The next region to build round there, leaving out the one that is being built: the nearest that is not known to be
    // finished. For somebody who travels it is the nearest to where they will be soon, with a wider look ahead.
    std::optional<Region> nearest(const std::optional<Region>& but_not = {}) {
        const auto region_at = [](double x, double z) { return Region{static_cast<int>(std::floor(x / region_size)), static_cast<int>(std::floor(z / region_size))}; };
        std::set<Region> wanted;
        const auto look_round = [&](Region middle) {
            for (int rx = middle.first - options_.reach; rx <= middle.first + options_.reach; ++rx) {
                for (int rz = middle.second - options_.reach; rz <= middle.second + options_.reach; ++rz) {
                    wanted.insert({rx, rz});
                }
            }
        };
        const Region here = region_at(x_, z_);
        look_round(here);
        const double speed = std::hypot(speed_x_, speed_z_);
        double x = x_, z = z_;
        if (speed > 0) {
            look_round(region_at(x_ + speed_x_ / speed * region_size, z_ + speed_z_ / speed * region_size));
            x += speed_x_ * kLookAhead;
            z += speed_z_ * kLookAhead;
        }
        wanted_.insert(wanted.begin(), wanted.end());
        std::optional<Region> best;
        const auto rank = [&](Region r) { return std::tuple{r != here, distance(r, x, z), r}; };
        for (const Region& region : wanted) {
            if (checked_.contains(region) || region == but_not || (best && rank(*best) < rank(region))) {
                continue;
            }
            // Asked again every time: the data may arrive while this runs.
            if (const std::string missing = source_.missing(region); missing.empty()) {
                best = region;
            } else if (said_missing_.insert(region).second) {
                std::println(stderr, "region {},{} stays empty until there is {}", region.first, region.second, missing);
            }
        }
        return best;
    }

    // The nearest region that was wanted when somebody travelled by, but whose turn did not come before they were gone.
    std::optional<Region> passed_by(const std::optional<Region>& but_not = {}) {
        std::erase_if(wanted_, [&](Region r) { return checked_.contains(r) || !source_.missing(r).empty(); });
        const auto nearest = std::ranges::min_element(wanted_, {}, [&](Region r) { return std::tuple{r == but_not, distance(r, x_, z_), r}; });
        return nearest == wanted_.end() || *nearest == but_not ? std::nullopt : std::optional(*nearest);
    }

    // The nearest region to the middle of the world that was never built, then those whose data has changed since.
    std::optional<Region> outwards() {
        const auto now = std::chrono::steady_clock::now();
        if (ahead_.empty() && now >= look_again_) {
            look_again_ = now + kLookForTiles;
            std::vector<Region> changed;
            for (const Region region : source_.all()) {
                if (checked_.contains(region)) {
                    continue;
                }
                const auto entry = journal_.find(region);
                if (!entry || journal_.is_recent(region)) {
                    ahead_.push_back(region);
                } else if (!options_.keep && entry->source != source_.version(region)) {
                    changed.push_back(region);
                }
            }
            const auto farthest_first = [&](Region a, Region b) {
                return std::pair{distance(a, source_.home_x, source_.home_z), a} > std::pair{distance(b, source_.home_x, source_.home_z), b};
            };
            std::ranges::sort(ahead_, farthest_first);
            std::ranges::sort(changed, farthest_first);
            ahead_.insert(ahead_.begin(), changed.begin(), changed.end());
            if (!ahead_.empty()) {
                std::println("building outwards: {} regions have a map and are not up to date", ahead_.size());
            }
        }
        while (!ahead_.empty()) {
            const Region next = ahead_.back();
            ahead_.pop_back();
            if (!checked_.contains(next) && source_.missing(next).empty()) {
                return next;
            }
        }
        return std::nullopt;
    }

    // Built before, by this very program from this very data.
    bool is_known(Region region, const std::string& version) const {
        const auto entry = journal_.find(region);
        return entry && (options_.keep || (entry->source == version && entry->program == this_program()));
    }

    // Builds the region unless the server has it already.
    void visit(Bridge& bridge, Region region) {
        const auto entry = journal_.find(region);
        const std::string version = source_.version(region);
        if (is_known(region, version) && (!journal_.is_recent(region) || has_marks(bridge, region.first, region.second, entry->bottom, entry->fingerprint))) {
            checked_.insert(region);
            return;
        }
        Made made;
        try {
            made = take_or_make(region, version);
        } catch (const std::exception& error) {
            if (options_.around) {
                throw;
            }
            // One bad tile must not end the building of all the others.
            std::println(stderr, "region {},{} cannot be made: {}", region.first, region.second, error.what());
            checked_.insert(region);
            return;
        }
        const auto& [world, contents] = made;
        const Journal::Entry fresh{version, this_program(), contents.fingerprint, world->bottom(), world->top(), std::time(nullptr)};
        const bool built = options_.keep ? is_finished(bridge, *world) : is_up_to_date(bridge, *world, contents);
        if (!built) {
            std::println("region {},{}: {}", region.first, region.second, source_.kind(region));
            prepare_after(region);
            const auto before = entry ? std::optional(Heights{entry->bottom, entry->top}) : std::nullopt;
            const BuildResult result = build_region(bridge, *world, contents, source_.arrival(*world), before);
            std::println("  {:.1f} million blocks in {:.1f} s, slowest tick {:.0f} ms", static_cast<double>(result.blocks_placed) / 1e6,
                         std::chrono::duration<double>(result.elapsed).count(), std::chrono::duration<double, std::milli>(result.slowest_tick).count());
            ++made_;
        }
        journal_.add(region, fresh);
        checked_.insert(region);
    }

    // While the server places one region, the next is worked out already.
    void prepare_after(Region region) {
        if (!source_.beside || options_.most == made_ + 1) {
            return;
        }
        auto next = nearest(region);
        if (!next && !is_full_) {
            next = passed_by(region);
        }
        if (!next && options_.outwards && !is_full_ && !ahead_.empty()) {
            next = ahead_.back();
        }
        if (!next || (prepared_ && prepared_->region == *next)) {
            return;
        }
        const std::string version = source_.version(*next);
        if (is_known(*next, version)) {
            return;  // it may only need a look at its marks
        }
        prepared_.reset();
        prepared_.emplace(*next, version, std::async(std::launch::async, [this, at = *next] { return make(at); }));
    }

    struct Made {
        std::unique_ptr<World> world;
        Contents contents;
    };
    Made make(Region region) const {
        auto world = source_.make(region);
        Contents contents = contents_of(*world);
        return {std::move(world), std::move(contents)};
    }

    Made take_or_make(Region region, const std::string& version) {
        if (!prepared_ || prepared_->region != region) {
            return make(region);
        }
        Prepared ready = std::move(*prepared_);
        prepared_.reset();
        return ready.version == version ? ready.made.get() : make(region);
    }

    // Says it once when the disk or the world's share of it is used up, and once when there is room again.
    bool has_room() {
        if (options_.folder.empty() || !std::filesystem::exists(options_.folder)) {
            return true;
        }
        const double free = static_cast<double>(std::filesystem::space(options_.folder).available) / kGigabyte;
        const bool room = free >= options_.least_free;
        if (room != had_room_) {
            had_room_ = room;
            std::println("{}: the disk has {:.0f} GB left, and {:.0f} GB must stay free", room ? "building again" : "nothing more is built", free, options_.least_free);
        }
        if (room && options_.outwards && !is_full_) {
            const double used = gigabytes_in(options_.folder);
            if (used >= options_.most_gigabytes) {
                is_full_ = true;
                std::println("building outwards has ended: the world takes {:.1f} GB of the {:.0f} GB it may have. From now on only what is near {} is built", used,
                             options_.most_gigabytes, options_.player);
            }
        }
        return room;
    }

    const Source& source_;
    const ExploreOptions& options_;
    Journal journal_;
    int made_ = 0;
    std::set<Region> checked_;       // finished, as far as is known since the connection was made
    std::set<Region> wanted_;        // was near somebody at some time
    std::set<Region> said_missing_;
    std::vector<Region> ahead_;      // the next one last
    std::chrono::steady_clock::time_point look_again_{};
    double x_ = 0, z_ = 0;           // where to build round
    double seen_x_ = 0, seen_z_ = 0, speed_x_ = 0, speed_z_ = 0;  // of the player, in blocks and blocks a second
    std::chrono::steady_clock::time_point seen_at_{};
    struct Prepared {
        Region region;
        std::string version;
        std::future<Made> made;
    };
    std::optional<Prepared> prepared_;
    bool said_waiting_ = false, had_room_ = true, is_full_ = false;
};

}  // namespace

void explore(const Source& source, const ExploreOptions& options) {
    if (options.outwards && !source.all) {
        throw std::invalid_argument("this world has no end, so it cannot be built outwards on its own");
    }
    Explorer explorer(source, options);
    while (true) {
        try {
            explorer.run();
            return;
        } catch (const ConnectionError& error) {
            if (options.around) {
                throw;  // a single job, whose failure somebody waits to hear of
            }
            std::println(stderr, "no connection: {}", error.what());
        }
        // The server may have been restarted, even with an older copy of the world, so look at every region afresh.
        std::println("trying again in {} seconds", kTryAgain.count());
        std::this_thread::sleep_for(kTryAgain);
    }
}
