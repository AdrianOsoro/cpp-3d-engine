#include "engine/adapter/replica_rules.hpp"

#include <functional>
#include <unordered_set>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"

namespace replica {

namespace {

using engine::CellId;
using engine::CellsNow;
using engine::Change;
using engine::Int3;
using engine::kEmpty;
using engine::Side;

class Rules : public engine::CellRules {
public:
    explicit Rules(std::span<const std::string> names) : joins_(names) {
        const engine::HandTable hands = hands_of(names);
        const std::vector<engine::Feel> feels = feels_of(names);
        kinds_.reserve(names.size());
        for (std::size_t id = 0; id < names.size(); ++id) {
            const engine::HandKind& hand = hands.kinds[id];
            kinds_.push_back({hand.other, hand.other_id, hand.rests, hand.rests_on, id != kEmpty && feels[id] == engine::Feel::solid});
        }
    }

    void follow(const Change& change, CellsNow& cells, std::vector<Change>& more) const override {
        const Kind before = kind(change.before), after = kind(change.after);
        // A door that is opened opens as a whole, and one that is taken goes as a whole.
        const Int3 old_half = change.cell + before.other, new_half = change.cell + after.other;
        const bool follows = before.other != Int3{} && cells.at(old_half) == before.other_id;
        const bool turns = follows && after.other == before.other;
        if (follows && !turns && after.rests && engine::step_of(after.rests_on) == before.other) {
            more.push_back({change.cell, engine::kUnknown});  // impossible, so nothing is done: it would stand on what goes away
            return;
        }
        if (follows) {
            more.push_back({old_half, turns ? after.other_id : CellId{kEmpty}, before.other_id});
        }
        if (after.other != Int3{} && !turns && cells.at(new_half) != after.other_id) {
            more.push_back({new_half, after.other_id, kEmpty});  // refuses everything if there is no room for it
        }
        // What stood on it or hung from it falls. Only if it did hold something: what the map has put into the air stays there.
        if (before.holds && !after.holds) {
            for (const Side side : engine::kSides) {
                const Int3 beside = change.cell + engine::step_of(side);
                const CellId there = cells.at(beside);
                if (const Kind other = kind(there); other.rests && other.rests_on == opposite(side)) {
                    more.push_back({beside, kEmpty, there});
                }
            }
        }
        joins_.join(change.cell, [&](Int3 cell) { return cells.at(cell); }, more);
    }

private:
    struct Kind {
        Int3 other;  // where the other half is; (0, 0, 0) if there is none
        CellId other_id = engine::kUnknown;
        bool rests = false;
        Side rests_on = Side::down;
        bool holds = false;  // things can stand on it
    };
    Kind kind(CellId id) const { return id < kinds_.size() ? kinds_[id] : Kind{}; }

    std::vector<Kind> kinds_;
    Joins joins_;
};

}  // namespace

std::shared_ptr<const engine::CellRules> rules_of(std::span<const std::string> names) { return std::make_shared<const Rules>(names); }

std::vector<std::string> forms_of_all(std::span<const std::string> names) {
    std::vector<std::string> all;
    std::unordered_set<std::string> known(names.begin(), names.end());
    for (const std::string& name : names) {
        for (std::string& form : forms_of(name)) {
            if (known.insert(form).second) {
                all.push_back(std::move(form));
            }
        }
    }
    return all;
}

}  // namespace replica
