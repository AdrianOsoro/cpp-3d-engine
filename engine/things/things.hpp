// The store for everything that is not a cell: people, vehicles, doors, whatever a game invents. A thing is nothing but a
// number; what it is follows from the data it has. A kind of data is any plain struct of the game's:
//   struct Hunger { float level; };
//   const Thing dog = things.make(Pose{...}, Hunger{0.5F});
//   things.each<Hunger>([](Hunger& hunger) { hunger.level += 0.01F; });
//
// Things with the same kinds of data share a table, and in it each kind lies in an array of its own, without gaps. So a loop
// reads only the bytes it asks for, one after another, which is what a processor does fastest.
//
// The same calls in the same order give the same store and the same order in every loop, on any number of threads.
#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/things/events.hpp"

namespace engine {

// Names a thing for as long as it lives. The place of a thing that is gone is used again, but with another `round`, so an old
// handle never means the new thing. The default one means nothing.
struct Thing {
    std::uint32_t slot = 0xffffffff, round = 0;
    friend bool operator==(const Thing&, const Thing&) = default;
};

// One number for it, never 0: see DrawItem::thing.
constexpr std::uint64_t number_of(Thing thing) { return (std::uint64_t{thing.round} << 32 | thing.slot) + 1; }

// Plain data only: it is moved about as bytes. A reference to another thing is a Thing, not a pointer.
template <typename T>
concept ThingData = std::is_trivially_copyable_v<T> && std::is_object_v<T> && alignof(T) <= 64;

inline constexpr unsigned kMostKinds = 64;  // one bit for each in a machine word

namespace things_detail {

struct Kind {
    std::uint32_t bytes = 0;
};
unsigned new_kind(std::size_t bytes);  // throws std::length_error beyond kMostKinds
Kind kind(unsigned number);

template <typename T>
unsigned kind_of() {
    if constexpr (std::is_const_v<T>) {
        return kind_of<std::remove_const_t<T>>();
    } else {
        static const unsigned number = new_kind(sizeof(T));  // in order of first use, so it may differ from run to run: never write it to a file
        return number;
    }
}
template <typename T>
std::uint64_t bit_of() { return std::uint64_t{1} << kind_of<T>(); }

struct alignas(64) Line {  // a cache line; no kind of data needs more
    std::byte bytes[64];
};

struct Column {
    unsigned kind = 0;
    std::uint32_t bytes = 0;  // of one entry
    std::vector<Line> lines, beside;  // beside: where arrange() lays the rows; then the two change places
    std::byte* at(std::size_t row) { return reinterpret_cast<std::byte*>(lines.data()) + row * bytes; }
};

struct Table {
    std::uint64_t kinds = 0;
    std::vector<Column> columns;       // by rising kind
    std::vector<Thing> owners;         // whose row it is

    // The column of a kind is as far along as there are lower kinds in the table.
    Column& column(unsigned kind) { return columns[static_cast<std::size_t>(std::popcount(kinds & ((std::uint64_t{1} << kind) - 1)))]; }
    std::size_t add_row(Thing owner);
};

inline constexpr std::size_t kRowsInAJob = 2048;  // that many are sorted before many more threads have woken up

// Calls work(from, to) for all of `count`, piece by piece, on all threads if there are Jobs.
template <typename Work>
void in_blocks(Jobs* jobs, std::size_t count, Work&& work) {
    const auto block = [&](std::size_t i) { work(i * kRowsInAJob, std::min(count, (i + 1) * kRowsInAJob)); };
    const std::size_t blocks = (count + kRowsInAJob - 1) / kRowsInAJob;
    if (jobs != nullptr) {
        jobs->for_each(blocks, block);
    } else {
        for (std::size_t i = 0; i < blocks; ++i) {
            block(i);
        }
    }
}

using Rows = std::vector<std::pair<std::uint64_t, std::uint32_t>>;  // key and row
// Sorts by key, and equal keys by row. No two entries are the same, so there is only one right order, whatever the threads do.
// `beside` is memory to work in.
void sort(Jobs* jobs, Rows& rows, Rows& beside);

}  // namespace things_detail

class Things;
class Later;

namespace things_detail {

// What the system that runs here has said it touches, see systems.hpp. Outside of systems there is none, and everything is allowed.
struct Access {
    std::uint64_t reads = 0, writes = 0;
    bool alone = false;      // nothing else runs meanwhile: it may do anything
    const char* name = "";
    Later* later = nullptr;  // for what is to be made and removed once all systems are done
};
inline const Access* access() { return static_cast<const Access*>(job_context); }
[[noreturn]] void not_declared(const Access& by, bool to_write);  // throws std::logic_error
template <typename... Data>
void must_be_declared() {
    const Access* const by = access();
    if (by == nullptr || by->alone) {
        return;
    }
    const std::uint64_t written = (std::uint64_t{0} | ... | (std::is_const_v<Data> ? 0 : bit_of<Data>())), read = (std::uint64_t{0} | ... | bit_of<Data>());
    if ((written & ~by->writes) != 0 || (read & ~(by->reads | by->writes)) != 0) {
        not_declared(*by, (read & ~(by->reads | by->writes)) == 0);
    }
}

}  // namespace things_detail

// Changes that wait until a loop is over, because making and removing would move the data under the loop's feet. They are
// carried out in the order in which the loop, on one thread, would have met them.
class Later {
public:
    template <ThingData... Data>
    void make(const Data&... data) {
        static_assert(sizeof...(Data) > 0);
        begin(What::make, {}, sizeof...(Data));
        (add(things_detail::kind_of<Data>(), &data, sizeof(Data)), ...);
    }
    void remove(Thing thing) { begin(What::remove, thing, 0); }
    // As in Things. Nothing happens if the thing is gone by then, but Things::came_too_late() counts it.
    template <ThingData Data>
    void set(Thing thing, const Data& data) {
        begin(What::set, thing, 1);
        add(things_detail::kind_of<Data>(), &data, sizeof(Data));
    }
    template <ThingData Data>
    void take_away(Thing thing) {
        begin(What::take_away, thing, 1);
        add(things_detail::kind_of<Data>(), nullptr, 0);
    }

    // See events.hpp.
    template <EventData Event>
    void tell(const Event& event) {
        begin(What::tell, {}, 1);
        add(things_detail::event_kind_of<Event>(), &event, sizeof(Event));
    }

    void add(const Later& after) { bytes_.insert(bytes_.end(), after.bytes_.begin(), after.bytes_.end()); }
    void clear() { bytes_.clear(); }

private:
    friend class Things;
    enum class What : std::uint32_t { make, remove, set, take_away, tell };
    struct Order {
        What what;
        Thing thing;
        std::uint32_t parts;
    };
    struct Part {
        std::uint32_t kind, bytes;
    };
    void begin(What what, Thing thing, std::size_t parts) {
        const Order order{what, thing, static_cast<std::uint32_t>(parts)};
        put(&order, sizeof order);
    }
    void add(unsigned kind, const void* data, std::size_t bytes) {
        const Part part{kind, static_cast<std::uint32_t>(bytes)};
        put(&part, sizeof part);
        put(data, bytes);
    }
    void put(const void* from, std::size_t bytes) {
        const std::size_t at = bytes_.size();
        bytes_.resize(at + bytes);
        if (bytes > 0) {
            std::memcpy(bytes_.data() + at, from, bytes);
        }
    }
    std::vector<std::byte> bytes_;
};

// Data of a kind that is known only while the program runs, such as from a file: see description.hpp.
struct AnyData {
    unsigned kind = 0;  // things_detail::kind_of
    const void* data = nullptr;
};

class Things {
public:
    // How many things one job handles. Enough to be worth a job, few enough that the threads finish together.
    static constexpr std::size_t kBlock = 2048;

    static constexpr std::size_t kMostThings = 0xffffffff;  // at a time; the last number for a slot is that of Thing{}, which means nothing

    Things() = default;
    explicit Things(std::size_t most) : most_(std::min(most, kMostThings)) {}  // at a time, for a game that wants to hear of it when they become too many
    // One that takes the place of another, as when a saved world is loaded: no handle of the old one means anything in it.
    static std::unique_ptr<Things> instead_of(const Things& old);
    Things(const Things&) = delete;
    Things& operator=(const Things&) = delete;

    // Throws std::length_error, and changes nothing, when there are as many things as there may be. The kinds must all differ. make, remove, set (of a new kind), take_away and clear throw std::logic_error inside a loop:
    // there, use Later.
    template <ThingData... Data>
    Thing make(Data... data) {  // by value: what is given may lie in an array that has to grow
        static_assert(sizeof...(Data) > 0, "a thing without data could never be found again");
        const std::uint64_t kinds = (things_detail::bit_of<Data>() | ...);
        if (std::popcount(kinds) != static_cast<int>(sizeof...(Data))) {
            throw std::logic_error("a thing cannot have the same kind of data twice");
        }
        must_not_loop();
        const Thing thing = new_thing(kinds);
        (write(thing, things_detail::kind_of<Data>(), &data, sizeof(Data)), ...);
        return thing;
    }
    bool remove(Thing thing);  // false if it was gone already
    void clear();              // all handles become old ones, and what was told is forgotten

    bool alive(Thing thing) const { return thing.slot < slots_.size() && slots_[thing.slot].round == thing.round && slots_[thing.slot].table != kNoTable; }
    std::size_t size() const { return slots_.size() - free_.size(); }
    std::size_t slots() const { return slots_.size(); }  // Thing::slot is below this, for lists that are asked by it

    // The data of one thing, or nullptr if it is gone or has none of that kind. The pointer holds until things are made,
    // removed or given other kinds of data. In a system write get<const Pose> for what it only reads.
    template <ThingData Data>
    Data* get(Thing thing) {
        things_detail::must_be_declared<Data>();
        if (!alive(thing)) {
            return nullptr;
        }
        const Slot& slot = slots_[thing.slot];
        things_detail::Table& table = *tables_[slot.table];
        if ((table.kinds & things_detail::bit_of<Data>()) == 0) {
            return nullptr;
        }
        return reinterpret_cast<Data*>(table.column(things_detail::kind_of<Data>()).at(slot.row));
    }
    // Changes the data, or gives the thing a kind that it did not have. False if the thing is gone.
    template <ThingData Data>
    bool set(Thing thing, const Data& data) {
        things_detail::must_be_declared<Data>();
        return set(thing, things_detail::kind_of<Data>(), &data, sizeof(Data));
    }
    template <ThingData Data>
    bool take_away(Thing thing) { return take_away(thing, things_detail::kind_of<Data>()); }  // false if it had none

    template <typename... Data>
    std::size_t count() const {
        const std::uint64_t wanted = (std::uint64_t{0} | ... | things_detail::bit_of<Data>());
        std::size_t sum = 0;
        for (const auto& table : tables_) {
            sum += (table->kinds & wanted) == wanted ? table->owners.size() : 0;
        }
        return sum;
    }

    // Calls work once for each thing that has all these kinds. It takes the data by reference, before that the Thing if it
    // wants to, and before that a Later& if it wants to change the store:
    //   work(Data&...)   work(Thing, Data&...)   work(Later&, Thing, Data&...)
    // Write `const Pose` for what is only read. With Jobs the calls run on all threads; work may then write only to the
    // data it was given, and read of other things only what no call writes.
    template <typename... Data, typename Work>
    void each(Work&& work) { run_each<Data...>(nullptr, work); }
    template <typename... Data, typename Work>
    void each(Jobs& jobs, Work&& work) { run_each<Data...>(&jobs, work); }

    // The same in blocks, for work that is quicker with arrays: work(first, std::span<const Thing>, std::span<Data>...).
    // `first` counts all things of this loop that come before the block. All things of a block have the same kinds of data,
    // so what get() gives for the first one is the start of an array for all of them. Where each thing is much work, fewer
    // than kBlock belong in a block, or most threads would have none.
    template <typename... Data, typename Work>
    void each_block(Jobs& jobs, Work&& work, std::size_t most = kBlock) {
        run_blocks<Data...>(&jobs, most, [&](std::size_t, const Block& block) { call_block<Data...>(block, work); });
    }

    void carry_out(const Later& later);
    // How many changes in a Later, since the start, were for a thing that was gone when their turn came. Nothing happens then, and in a loop where two
    // can remove the same thing that is right; a number that grows where nobody expects it tells of an old handle that somebody kept.
    std::uint64_t came_too_late() const { return too_late_; }

    // See events.hpp. Not inside a loop, nor in a system that runs beside others: there, use Later.
    template <EventData Event>
    void tell(const Event& event) {
        must_not_loop();
        events_.tell(event);
    }
    template <EventData Event>
    std::span<const Event> told() const { return events_.told<Event>(); }
    void next_step() {
        must_not_loop();
        events_.next_step();
    }

    // The same as make, get and set, for kinds that are not known where the code is written. Not in a system that runs beside others.
    Thing make_any(std::span<const AnyData> data);
    const void* get_any(Thing thing, unsigned kind) const;  // nullptr if it has none
    bool set_any(Thing thing, AnyData data);
    std::uint64_t kinds_any(Thing thing) const { return alive(thing) ? tables_[slots_[thing.slot].table]->kinds : 0; }  // a bit for each kind that it has
    bool take_away_any(Thing thing, unsigned kind) { return take_away(thing, kind); }

    // Lays the things that have this kind of data in order of key(const Data&), a whole number; equals stay as they are. Loops go
    // in that order from then on. If the key says where in the world they are, a loop that looks at the world round each of
    // them is much quicker, because neighbours find it in the processor's memory. Worth doing once in a while, not in each step.
    // With Jobs it is done on all threads, and the order is the same on any number of them.
    template <ThingData Data, typename Key>
    void arrange(Key&& key) { run_arrange<Data>(nullptr, key); }
    template <ThingData Data, typename Key>
    void arrange(Jobs& jobs, Key&& key) { run_arrange<Data>(&jobs, key); }

private:
    template <typename Data, typename Key>
    void run_arrange(Jobs* jobs, Key& key) {
        must_not_loop();
        for (const auto& table : tables_) {
            if ((table->kinds & things_detail::bit_of<Data>()) == 0) {
                continue;
            }
            const Data* const data = reinterpret_cast<const Data*>(table->column(things_detail::kind_of<Data>()).at(0));
            order_.resize(table->owners.size());
            things_detail::in_blocks(jobs, order_.size(), [&](std::size_t from, std::size_t to) {
                for (std::size_t row = from; row < to; ++row) {
                    order_[row] = {static_cast<std::uint64_t>(key(data[row])), static_cast<std::uint32_t>(row)};
                }
            });
            if (!std::ranges::is_sorted(order_)) {
                things_detail::sort(jobs, order_, order_beside_);
                lay(jobs, *table);
            }
        }
    }

    static constexpr std::uint32_t kNoTable = 0xffffffff;
    struct Slot {
        std::uint32_t table = kNoTable, row = 0, round = 0;
    };
    struct Block {
        things_detail::Table* table;
        std::size_t from, count, first;
    };
    struct Looping {  // also when work throws
        std::atomic<int>& depth;
        explicit Looping(std::atomic<int>& d) : depth(d) { ++depth; }
        ~Looping() { --depth; }
        Looping(const Looping&) = delete;
        Looping& operator=(const Looping&) = delete;
    };

    template <typename... Data, typename Work>
    static void call_block(const Block& block, Work& work) {
        work(block.first, std::span<const Thing>(block.table->owners).subspan(block.from, block.count), std::span<Data>(rows<Data>(block), block.count)...);
    }
    template <typename Data>
    static Data* rows(const Block& block) {
        return reinterpret_cast<Data*>(block.table->column(things_detail::kind_of<Data>()).at(block.from));
    }

    template <typename... Data, typename Run>
    std::size_t run_blocks(Jobs* jobs, std::size_t most, Run&& run) {
        static_assert(sizeof...(Data) > 0);
        things_detail::must_be_declared<Data...>();
        const std::uint64_t wanted = (things_detail::bit_of<Data>() | ...);
        const auto blocks_of = [&](const things_detail::Table& table) { return (table.kinds & wanted) == wanted ? (table.owners.size() + most - 1) / most : 0; };
        std::size_t blocks = 0;
        for (const auto& table : tables_) {
            blocks += blocks_of(*table);
        }
        // Each block is found from its number: there are few tables, and a list of blocks would ask the heap in every loop.
        const auto run_one = [&](std::size_t number) {
            std::size_t before = 0, first = 0;  // blocks and things in the tables that come earlier
            for (const auto& table : tables_) {
                const std::size_t here = blocks_of(*table);
                if (number - before < here) {
                    const std::size_t from = (number - before) * most;
                    run(number, Block{table.get(), from, std::min(most, table->owners.size() - from), first + from});
                    return;
                }
                before += here;
                first += here > 0 ? table->owners.size() : 0;
            }
        };
        const Looping looping(looping_);
        if (jobs == nullptr || blocks < 2) {
            for (std::size_t i = 0; i < blocks; ++i) {
                run_one(i);
            }
        } else {
            jobs->for_each(blocks, run_one);
        }
        return blocks;
    }

    template <typename... Data, typename Work>
    void run_each(Jobs* jobs, Work& work) {
        constexpr bool changes = std::is_invocable_v<Work&, Later&, Thing, Data&...>;
        constexpr bool names = std::is_invocable_v<Work&, Thing, Data&...>;
        static_assert(changes || names || std::is_invocable_v<Work&, Data&...>, "work must take (Data&...), (Thing, Data&...) or (Later&, Thing, Data&...)");
        std::vector<Later> later;
        if constexpr (changes) {
            later.resize(count<Data...>() / kBlock + tables_.size());  // at least one for each block
        }
        run_blocks<Data...>(jobs, kBlock, [&](std::size_t number, const Block& block) {
            const std::tuple<Data*...> data{rows<Data>(block)...};
            const Thing* const owners = block.table->owners.data() + block.from;
            std::apply([&](Data* const... column) {
                for (std::size_t i = 0; i < block.count; ++i) {
                    if constexpr (changes) {
                        work(later[number], owners[i], column[i]...);
                    } else if constexpr (names) {
                        work(owners[i], column[i]...);
                    } else {
                        work(column[i]...);
                    }
                }
            }, data);
        });
        const things_detail::Access* const system = things_detail::access();
        for (const Later& changes_of_block : later) {
            if (system != nullptr && !system->alone) {
                system->later->add(changes_of_block);  // others are reading now
            } else {
                carry_out(changes_of_block);
            }
        }
    }

    void must_not_loop() const {
        if (looping_ != 0) {
            throw std::logic_error("things cannot be made, removed or given other data inside a loop, and nothing can be told: use Later");
        }
        must_not_run_beside();
    }
    void must_not_run_beside() const {
        if (const things_detail::Access* const system = things_detail::access(); system != nullptr && !system->alone) {
            throw std::logic_error(std::string("the system \"") + system->name + "\" runs beside others, so it cannot make, remove or arrange things, or tell anything: use Later, or add_alone()");
        }
    }
    void lay(Jobs* jobs, things_detail::Table& table);  // the rows as order_ has them
    std::uint32_t table_for(std::uint64_t kinds);
    Thing new_thing(std::uint64_t kinds);
    void write(Thing thing, unsigned kind, const void* data, std::size_t bytes);
    void leave_row(std::uint32_t table, std::uint32_t row);
    void move_to(Thing thing, std::uint64_t kinds);
    bool set(Thing thing, unsigned kind, const void* data, std::size_t bytes);
    bool take_away(Thing thing, unsigned kind);

    Events events_;
    std::vector<std::unique_ptr<things_detail::Table>> tables_;  // in order of first use
    std::unordered_map<std::uint64_t, std::uint32_t> table_of_;  // only looked up, never looped over
    std::vector<Slot> slots_;
    std::size_t most_ = kMostThings;
    std::uint32_t first_round_ = 0;  // of a slot that has never been used
    std::uint64_t too_late_ = 0;
    std::vector<std::uint32_t> free_;
    // Only for arrange(), and kept, so that it asks for memory only when there are more things than ever before.
    things_detail::Rows order_, order_beside_;
    std::vector<Thing> owners_beside_;
    std::atomic<int> looping_ = 0;
};

}  // namespace engine
