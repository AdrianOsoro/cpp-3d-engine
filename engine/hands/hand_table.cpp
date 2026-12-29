#include "engine/hands/hand_table.hpp"

#include <algorithm>
#include <stdexcept>

namespace engine {

void HandTable::check() const {
    const auto need = [](bool good) {
        if (!good) {
            throw std::invalid_argument("the table of what hands can do names something that is not there");
        }
    };
    const auto known = [&](CellId id) { return id == kUnknown || id < kinds.size(); };
    for (const HandKind& kind : kinds) {
        need(known(kind.held) && known(kind.used) && known(kind.other_id) && known(kind.doubled) && known(kind.rehung) && kind.quarter < 4);
        need(kind.other == Int3{} || kind.other_id != kUnknown);
        need(kind.forms == HandKind::kNone || kind.forms < forms.size());
    }
    for (const auto& form : forms) {
        need(std::ranges::all_of(form, known));
    }
}

HandTable plain_hands(std::size_t names) {
    HandTable table;
    table.kinds.resize(names);
    for (std::size_t id = 0; id < names; ++id) {
        table.kinds[id].held = static_cast<CellId>(id);
    }
    if (names > 0) {
        table.kinds[kEmpty] = {.stays = true, .gives_way = true};
    }
    return table;
}

}  // namespace engine
