#include "engine/things/things.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

namespace engine {

namespace things_detail {

namespace {
std::mutex kinds_mutex;
std::array<Kind, kMostKinds> kinds;
unsigned kinds_used = 0;
}  // namespace

unsigned new_kind(std::size_t bytes) {
    const std::scoped_lock lock(kinds_mutex);
    if (kinds_used == kMostKinds) {
        throw std::length_error("the program has more than 64 kinds of data for things");
    }
    kinds[kinds_used] = {static_cast<std::uint32_t>(bytes)};
    return kinds_used++;
}

Kind kind(unsigned number) {
    const std::scoped_lock lock(kinds_mutex);
    return kinds.at(number);
}

std::size_t Table::add_row(Thing owner) {
    const std::size_t row = owners.size();
    owners.push_back(owner);
    for (Column& column : columns) {
        const std::size_t lines = ((row + 1) * column.bytes + sizeof(Line) - 1) / sizeof(Line);
        if (lines > column.lines.size()) {
            column.lines.resize(std::max(lines, column.lines.size() * 3 / 2));
        }
    }
    return row;
}

namespace {

// How many of the first `count` entries of two sorted lists together come from `a`. This is the way to share out one merge among
// many threads: each finds for itself where its part begins ("merge path", Green, McColl and Bader 2012).
std::size_t taken_from_first(std::span<const Rows::value_type> a, std::span<const Rows::value_type> b, std::size_t count) {
    std::size_t low = count > b.size() ? count - b.size() : 0, high = std::min(count, a.size());
    while (low < high) {
        const std::size_t middle = (low + high) / 2;
        if (a[middle] < b[count - middle - 1]) {
            low = middle + 1;  // that one still belongs to them
        } else {
            high = middle;
        }
    }
    return low;
}

}  // namespace

// Each block by itself, and then always two sorted runs into one that is twice as long, until there is only one.
void sort(Jobs* jobs, Rows& rows, Rows& beside) {
    in_blocks(jobs, rows.size(), [&](std::size_t from, std::size_t to) { std::sort(rows.data() + from, rows.data() + to); });
    beside.resize(rows.size());
    for (std::size_t run = kRowsInAJob; run < rows.size(); run *= 2) {
        in_blocks(jobs, rows.size(), [&](std::size_t from, std::size_t to) {
            const std::size_t start = from / (2 * run) * (2 * run);  // of the two runs that this block lies in
            const std::span<const Rows::value_type> both = std::span<const Rows::value_type>(rows).subspan(start, std::min(2 * run, rows.size() - start));
            const auto a = both.first(std::min(run, both.size())), b = both.subspan(a.size());
            const std::size_t a_from = taken_from_first(a, b, from - start), a_to = taken_from_first(a, b, to - start);
            std::ranges::merge(a.subspan(a_from, a_to - a_from), b.subspan(from - start - a_from, to - from - (a_to - a_from)), beside.begin() + static_cast<std::ptrdiff_t>(from));
        });
        std::swap(rows, beside);
    }
}

void not_declared(const Access& by, bool to_write) {
    throw std::logic_error(std::string("the system \"") + by.name + (to_write ? "\" writes a kind of data that it has only said it reads; get<const ...> and each<const ...> only read" : "\" touches a kind of data that it has not named in Systems::add()"));
}

}  // namespace things_detail

using things_detail::Column;
using things_detail::Table;

std::uint32_t Things::table_for(std::uint64_t kinds) {
    const auto [entry, added] = table_of_.try_emplace(kinds, static_cast<std::uint32_t>(tables_.size()));
    if (added) {
        auto table = std::make_unique<Table>();
        table->kinds = kinds;
        for (std::uint64_t left = kinds; left != 0; left &= left - 1) {
            const auto kind = static_cast<unsigned>(std::countr_zero(left));
            table->columns.push_back({kind, things_detail::kind(kind).bytes, {}, {}});
        }
        tables_.push_back(std::move(table));
    }
    return entry->second;
}

std::unique_ptr<Things> Things::instead_of(const Things& old) {
    auto fresh = std::make_unique<Things>(old.most_);
    fresh->first_round_ = old.first_round_ + 1;  // also above those of slots that the old one had not used yet
    for (const Slot& slot : old.slots_) {
        fresh->first_round_ = std::max(fresh->first_round_, slot.round + 1);
    }
    return fresh;
}

Thing Things::new_thing(std::uint64_t kinds) {
    if (free_.empty() && slots_.size() >= most_) {
        throw std::length_error("there are as many things as there may be: " + std::to_string(most_));
    }
    const std::uint32_t table = table_for(kinds);
    std::uint32_t slot = 0;
    if (free_.empty()) {
        slot = static_cast<std::uint32_t>(slots_.size());
        slots_.push_back({.round = first_round_});
    } else {
        slot = free_.back();
        free_.pop_back();
    }
    const Thing thing{slot, slots_[slot].round};
    slots_[slot].table = table;
    slots_[slot].row = static_cast<std::uint32_t>(tables_[table]->add_row(thing));
    return thing;
}

void Things::write(Thing thing, unsigned kind, const void* data, std::size_t bytes) {
    const Slot& slot = slots_[thing.slot];
    std::memcpy(tables_[slot.table]->column(kind).at(slot.row), data, bytes);
}

// The last row moves into the gap, so the arrays stay without holes.
void Things::leave_row(std::uint32_t number, std::uint32_t row) {
    Table& table = *tables_[number];
    const std::size_t last = table.owners.size() - 1;
    if (row != last) {
        for (Column& column : table.columns) {
            std::memcpy(column.at(row), column.at(last), column.bytes);
        }
        table.owners[row] = table.owners[last];
        slots_[table.owners[row].slot].row = row;
    }
    table.owners.pop_back();
}

void Things::lay(Jobs* jobs, Table& table) {
    // All memory first: if there is none, everything is still as it was.
    for (Column& column : table.columns) {
        column.beside.resize(column.lines.size());
    }
    owners_beside_.resize(order_.size());
    things_detail::in_blocks(jobs, order_.size(), [&](std::size_t from, std::size_t to) {
        for (Column& column : table.columns) {
            auto* const beside = reinterpret_cast<std::byte*>(column.beside.data());
            for (std::size_t row = from; row < to; ++row) {
                std::memcpy(beside + row * column.bytes, column.at(order_[row].second), column.bytes);
            }
        }
        for (std::size_t row = from; row < to; ++row) {
            const Thing owner = table.owners[order_[row].second];
            owners_beside_[row] = owner;
            slots_[owner.slot].row = static_cast<std::uint32_t>(row);
        }
    });
    for (Column& column : table.columns) {
        std::swap(column.lines, column.beside);
    }
    std::swap(table.owners, owners_beside_);
}

bool Things::remove(Thing thing) {
    must_not_loop();
    if (!alive(thing)) {
        return false;
    }
    Slot& slot = slots_[thing.slot];
    leave_row(slot.table, slot.row);
    slot.table = kNoTable;
    ++slot.round;
    free_.push_back(thing.slot);
    return true;
}

void Things::clear() {
    must_not_loop();
    free_.clear();
    for (std::size_t i = slots_.size(); i-- > 0;) {
        slots_[i].round += slots_[i].table != kNoTable ? 1 : 0;
        slots_[i].table = kNoTable;
        free_.push_back(static_cast<std::uint32_t>(i));
    }
    for (const auto& table : tables_) {
        table->owners.clear();
    }
    events_.clear();
}

void Things::move_to(Thing thing, std::uint64_t kinds) {
    const Slot old = slots_[thing.slot];
    const std::uint32_t number = table_for(kinds);
    Table& to = *tables_[number];
    Table& from = *tables_[old.table];
    const std::size_t row = to.add_row(thing);
    for (Column& column : to.columns) {
        if ((from.kinds >> column.kind & 1) != 0) {
            std::memcpy(column.at(row), from.column(column.kind).at(old.row), column.bytes);
        }
    }
    leave_row(old.table, old.row);
    slots_[thing.slot].table = number;
    slots_[thing.slot].row = static_cast<std::uint32_t>(row);
}

bool Things::set(Thing thing, unsigned kind, const void* data, std::size_t bytes) {
    if (!alive(thing)) {
        return false;
    }
    const std::uint64_t kinds = tables_[slots_[thing.slot].table]->kinds, bit = std::uint64_t{1} << kind;
    if ((kinds & bit) == 0) {
        must_not_loop();
        // `data` may lie in the row that is about to move.
        std::vector<std::byte> copy(bytes);
        std::memcpy(copy.data(), data, bytes);
        move_to(thing, kinds | bit);
        write(thing, kind, copy.data(), bytes);
        return true;
    }
    std::memmove(tables_[slots_[thing.slot].table]->column(kind).at(slots_[thing.slot].row), data, bytes);
    return true;
}

bool Things::take_away(Thing thing, unsigned kind) {
    must_not_loop();
    if (!alive(thing)) {
        return false;
    }
    const std::uint64_t kinds = tables_[slots_[thing.slot].table]->kinds, bit = std::uint64_t{1} << kind;
    if ((kinds & bit) == 0) {
        return false;
    }
    if (kinds == bit) {
        throw std::logic_error("a thing cannot lose its last data: remove it instead");
    }
    move_to(thing, kinds & ~bit);
    return true;
}

Thing Things::make_any(std::span<const AnyData> data) {
    std::uint64_t kinds = 0;
    for (const AnyData& one : data) {
        kinds |= std::uint64_t{1} << one.kind;
    }
    if (data.empty() || std::popcount(kinds) != static_cast<int>(data.size())) {
        throw std::logic_error(data.empty() ? "a thing without data could never be found again" : "a thing cannot have the same kind of data twice");
    }
    must_not_loop();
    const Thing thing = new_thing(kinds);
    for (const AnyData& one : data) {
        write(thing, one.kind, one.data, things_detail::kind(one.kind).bytes);
    }
    return thing;
}

const void* Things::get_any(Thing thing, unsigned kind) const {
    must_not_run_beside();
    if (!alive(thing)) {
        return nullptr;
    }
    Table& table = *tables_[slots_[thing.slot].table];
    return (table.kinds >> kind & 1) != 0 ? table.column(kind).at(slots_[thing.slot].row) : nullptr;
}

bool Things::set_any(Thing thing, AnyData data) {
    must_not_run_beside();
    return set(thing, data.kind, data.data, things_detail::kind(data.kind).bytes);
}

void Things::carry_out(const Later& later) {
    must_not_loop();
    const std::vector<std::byte>& bytes = later.bytes_;
    std::size_t at = 0;
    const auto read = [&](auto& value) {
        std::memcpy(&value, bytes.data() + at, sizeof value);
        at += sizeof value;
    };
    while (at < bytes.size()) {
        Later::Order order{};
        read(order);
        if (order.what == Later::What::tell) {
            Later::Part part{};
            read(part);
            events_.tell(part.kind, bytes.data() + at, part.bytes);
            at += part.bytes;
            continue;
        }
        const std::size_t parts_from = at;
        std::uint64_t kinds = 0;
        for (std::uint32_t i = 0; i < order.parts; ++i) {
            Later::Part part{};
            read(part);
            at += part.bytes;
            if ((kinds >> part.kind & 1) != 0) {
                throw std::logic_error("a thing cannot have the same kind of data twice");
            }
            kinds |= std::uint64_t{1} << part.kind;
        }
        too_late_ += order.what != Later::What::make && !alive(order.thing) ? 1 : 0;
        if (order.what == Later::What::remove) {
            remove(order.thing);
            continue;
        }
        const Thing thing = order.what == Later::What::make ? new_thing(kinds) : order.thing;
        const std::size_t end = std::exchange(at, parts_from);
        while (at < end) {
            Later::Part part{};
            read(part);
            if (order.what == Later::What::take_away) {
                take_away(thing, part.kind);
            } else {
                set(thing, part.kind, bytes.data() + at, part.bytes);
            }
            at += part.bytes;
        }
    }
}

}  // namespace engine
