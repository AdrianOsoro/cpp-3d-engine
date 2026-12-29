#include "engine/things/things.hpp"

#include <algorithm>
#include <array>
#include <mutex>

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
            table->columns.push_back({kind, things_detail::kind(kind).bytes, {}});
        }
        tables_.push_back(std::move(table));
    }
    return entry->second;
}

Thing Things::new_thing(std::uint64_t kinds) {
    const std::uint32_t table = table_for(kinds);
    std::uint32_t slot = 0;
    if (free_.empty()) {
        slot = static_cast<std::uint32_t>(slots_.size());
        slots_.emplace_back();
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

void Things::lay(Table& table) {
    // Through a copy that is kept, for this comes again and again and should not ask the heap each time.
    for (Column& column : table.columns) {
        const std::size_t bytes = order_.size() * column.bytes;
        spare_.resize(std::max(spare_.size(), column.lines.size()));
        auto* const to = reinterpret_cast<std::byte*>(spare_.data());
        for (std::size_t row = 0; row < order_.size(); ++row) {
            std::memcpy(to + row * column.bytes, column.at(order_[row].second), column.bytes);
        }
        std::memcpy(column.lines.data(), to, bytes);
    }
    spare_owners_.assign(table.owners.begin(), table.owners.end());
    for (std::size_t row = 0; row < order_.size(); ++row) {
        table.owners[row] = spare_owners_[order_[row].second];
        slots_[table.owners[row].slot].row = static_cast<std::uint32_t>(row);
    }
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
