// The best way through anything that has places and steps between them: cells of a world, rooms of a house, moves of a game. It is A*: of all places
// known so far it looks next at the one whose way up to there, plus a guess of what is left, is the shortest. As long as the guess is never more than
// what is really left, the way it finds is the best there is.
//
// It can stop after so many places and go on later, so that a long search is spread over many frames. The memory stays for the next search.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace engine {

enum class SearchEnd : std::uint8_t {
    searching,  // there is more to look at
    there,
    nowhere,    // it has seen all that can be reached
};

// Key: which place; two of them can be compared with ==, and Hash gives a number of 64 bits for each.
template <typename Key, typename Hash>
class Search {
public:
    struct Leg {
        Key to;
        float costs = 0;       // from the start up to here
        std::uint8_t how = 0;  // whatever the steps say
    };

    void begin(const Key& from, float guess) {
        places_.clear(), open_.clear();
        table_.assign(std::max<std::size_t>(table_.size(), 256), kNone);
        nearest_ = 0, looked_at_ = 0;
        reach(from, 0, kNone, 0, guess);
    }

    // Looks at up to `count` places more.
    //   steps(key, step)  calls step(to, costs, how) for each place that one gets to from there; costs is more than 0
    //   guess(key)        what is left at least; along any step it may not fall by more than the step costs
    //   is_there(key)     whether this is the end
    template <typename Steps, typename Guess, typename IsThere>
    SearchEnd go_on(std::size_t count, Steps&& steps, Guess&& guess, IsThere&& is_there) {
        while (!open_.empty()) {
            const Open next = open_.front();
            if (places_[next.place].done) {  // a shorter way was found since it was put there
                take_first();
                continue;
            }
            if (is_there(places_[next.place].key)) {
                nearest_ = next.place;
                return SearchEnd::there;
            }
            if (count-- == 0) {
                return SearchEnd::searching;
            }
            take_first();
            places_[next.place].done = true;
            ++looked_at_;
            const Key from = places_[next.place].key;
            const float so_far = places_[next.place].costs;
            steps(from, [&](const Key& to, float costs, std::uint8_t how) { reach(to, so_far + costs, next.place, how, guess(to)); });
        }
        return SearchEnd::nowhere;
    }

    // Which place it looks at next, for whoever has to get its steps ready first. Nothing if there is none.
    const Key* next() {
        while (!open_.empty() && places_[open_.front().place].done) {
            take_first();
        }
        return open_.empty() ? nullptr : &places_[open_.front().place].key;
    }

    // From the start to the end; or, if that is not found, to the place that came nearest to it by the guess.
    void way(std::vector<Leg>& out) const {
        out.clear();
        for (std::uint32_t at = nearest_; at != kNone; at = places_[at].from) {
            out.push_back({places_[at].key, places_[at].costs, places_[at].how});
        }
        std::ranges::reverse(out);
    }
    std::size_t looked_at() const { return looked_at_; }

private:
    static constexpr std::uint32_t kNone = UINT32_MAX;
    struct Known {
        Key key;
        float costs, left;
        std::uint32_t from;
        std::uint8_t how;
        bool done;
    };
    struct Open {
        float whole, costs;
        std::uint32_t place;
        // Of equal ones first the one that is further on: it is likely to end sooner. Then the older one, so that chance has no part in it.
        friend bool operator<(const Open& a, const Open& b) {
            if (a.whole != b.whole) {
                return a.whole > b.whole;
            }
            return a.costs != b.costs ? a.costs < b.costs : a.place > b.place;
        }
    };

    void take_first() {
        std::pop_heap(open_.begin(), open_.end());
        open_.pop_back();
    }
    std::uint32_t& entry_of(const Key& key) {
        std::size_t at = Hash{}(key) & (table_.size() - 1);
        while (table_[at] != kNone && !(places_[table_[at]].key == key)) {
            at = (at + 1) & (table_.size() - 1);
        }
        return table_[at];
    }
    void reach(const Key& to, float costs, std::uint32_t from, std::uint8_t how, float left) {
        if (2 * (places_.size() + 1) > table_.size()) {
            table_.assign(2 * table_.size(), kNone);
            for (std::uint32_t i = 0; i < places_.size(); ++i) {
                entry_of(places_[i].key) = i;
            }
        }
        std::uint32_t& entry = entry_of(to);
        if (entry == kNone) {
            entry = static_cast<std::uint32_t>(places_.size());
            places_.push_back({to, costs, left, from, how, false});
        } else {
            Known& known = places_[entry];
            if (known.done || known.costs <= costs) {
                return;
            }
            known.costs = costs, known.from = from, known.how = how;
        }
        const Known& best = places_[nearest_];
        if (left < best.left || (left == best.left && costs < best.costs)) {
            nearest_ = entry;
        }
        open_.push_back({costs + left, costs, entry});
        std::push_heap(open_.begin(), open_.end());
    }

    std::vector<Known> places_;         // in the order in which they were found
    std::vector<std::uint32_t> table_;  // which of them holds a key; its size is a power of two, and at least half is empty
    std::vector<Open> open_;            // a heap
    std::uint32_t nearest_ = 0;
    std::size_t looked_at_ = 0;
};

}  // namespace engine
