// How each kind of cell looks and what it is to a body, for all names known so far.
#include <exception>
#include <mutex>
#include <span>
#include <utility>

#include "engine/base/jobs.hpp"
#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

// Each works on one pattern and holds some 20 MB for it, for a moment and beside LoadRules::memory: with four the peak is 160 MB for the patterns
// of the city, of which 74 stay until the painter has them. With all sixteen of a processor it was 280, and hardly sooner.
constexpr unsigned kPatternThreads = 4;

}  // namespace

// Looks and all else for the names that have none yet, unless the first `needed` have theirs. Holds up whoever calls it; kinds_mutex must be held.
std::shared_ptr<const WorldLoader::Kinds> WorldLoader::make_kinds(Shared& shared, WorldSource& source, std::size_t needed) {
    std::shared_ptr<const Kinds> kinds;
    {
        const std::scoped_lock lock(shared.mutex);
        kinds = shared.kinds;
    }
    std::vector<std::string> names = shared.names->all();
    std::size_t known = kinds ? kinds->names : 0;
    if (kinds && (known >= needed || names.size() == known)) {
        return kinds;
    }
    while (known < names.size()) {
        for (const std::string& name : source.may_become(std::span(names).subspan(known))) {
            shared.names->number(name);
        }
        known = names.size();
        names = shared.names->all();
    }
    const Timed timed("how blocks look");
    const std::vector<Look> looks = source.looks_of(names);
    kinds = std::make_shared<const Kinds>(LookTable(looks), LookTable(far_looks(looks)), source.materials(), source.waters(), std::make_shared<const SolidTable>(looks, source.feels_of(names)),
                                          source.rules_of(names), std::make_shared<const HandTable>(source.hands_of(names)), names.size());
    const std::scoped_lock lock(shared.mutex);
    shared.kinds = kinds;
    return kinds;
}

// In an errand: kinds that know at least so many names. The frame never makes them, because looks can take seconds.
std::shared_ptr<const WorldLoader::Kinds> WorldLoader::kinds_for(Shared& shared, WorldSource& source, std::shared_ptr<const Kinds> known, std::size_t names) {
    if (known->names >= names) {
        return known;
    }
    try {
        const std::scoped_lock lock(shared.kinds_mutex);
        return make_kinds(shared, source, names);
    } catch (const std::exception& error) {
        const std::scoped_lock lock(shared.mutex);
        shared.problems.push_back(std::string("no looks for what was changed: ") + error.what());
        return known;  // a cell whose number it does not know looks like nothing
    }
}

// For a name that the game has asked for and nobody has used yet.
void WorldLoader::ask_kinds() {
    const std::size_t names = names_->size();
    if (!kinds_ || kinds_->names >= names || kinds_asked_for_ == names) {
        return;
    }
    kinds_asked_for_ = names;
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
    }
    errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names] {
        if (!shared->is_closing()) {
            kinds_for(*shared, *source, known, names);
        }
        const std::scoped_lock lock(shared->mutex);
        shared->one_done(shared->under_way);
    });
}

// They take a tenth of a second and more, so the first errand of all makes them once its region is on its way, and no region waits for them. Until the painter
// has them nothing is drawn, see choose().
void WorldLoader::make_patterns(Shared& shared, WorldSource& source) {
    if (shared.patterns_begun.exchange(true) || shared.is_closing()) {
        return;
    }
    const Timed timed("errand: patterns");
    auto patterns = std::make_shared<PatternLevels>();
    std::string problem;
    try {
        Jobs jobs(kPatternThreads);  // of its own: nobody else waits for anything as long as this
        *patterns = with_smaller_ones(source.patterns(jobs), jobs);
    } catch (const std::exception& error) {
        problem = std::string("no patterns on what is drawn: ") + error.what();
    }
    const std::scoped_lock lock(shared.mutex);
    shared.patterns = std::move(patterns);
    if (!problem.empty()) {
        shared.problems.push_back(std::move(problem));
    }
}

void WorldLoader::take_kinds() {
    std::shared_ptr<const Kinds> kinds;
    std::shared_ptr<const PatternLevels> patterns;
    {
        const std::scoped_lock lock(shared_->mutex);
        kinds = shared_->kinds;
        patterns = std::exchange(shared_->patterns, nullptr);
    }
    if (patterns) {
        painter_.use_ready_patterns(*patterns);
        has_patterns_ = true;
        rubbish_.push_back(std::move(patterns));
    }
    if (kinds != kinds_) {
        kinds_ = std::move(kinds);
        painter_.use_materials(kinds_->materials);
        painter_.use_waters(kinds_->waters);
    }
}

}  // namespace engine
