// What a module adds to a snapshot besides things, lamps, smoke and water: land of cells, say (cells/cells_shown.hpp). The snapshot does not know what it is.
#pragma once

#include <algorithm>
#include <any>
#include <concepts>
#include <span>
#include <typeindex>
#include <utility>
#include <vector>

namespace engine {

// Data of a module. It owns all that it holds, or shares what nobody writes to any more: no spans and no plain pointers, for what filled it may be gone
// before it is drawn. clear() keeps the memory, so the next picture asks for none; empty() says whether there is anything to draw.
template <typename T>
concept SnapshotPart = std::default_initializable<T> && std::copyable<T> && requires(T& part, const T& seen) {
    part.clear();
    { seen.empty() } -> std::same_as<bool>;
};

using PartKind = std::type_index;
template <SnapshotPart T>
PartKind kind_of() { return typeid(T); }

// A few of them, at most one of each kind, found by their type. They stay from picture to picture, for their memory; an empty one is as if it were not there.
class SnapshotParts {
public:
    // To be filled. The first time it is made. Valid until another kind is asked for the first time.
    template <SnapshotPart T>
    T& get() {
        for (Held& one : held_) {
            if (T* const found = std::any_cast<T>(&one.data)) {
                return *found;
            }
        }
        Held made{.data = std::make_any<T>(), .clear = [](std::any& data) { std::any_cast<T>(&data)->clear(); }, .empty = [](const std::any& data) { return std::any_cast<T>(&data)->empty(); }};
        return *std::any_cast<T>(&held_.emplace_back(std::move(made)).data);
    }
    // To be drawn: nothing if it is not there or empty.
    template <SnapshotPart T>
    const T* find() const {
        for (const Held& one : held_) {
            if (const T* const found = std::any_cast<T>(&one.data)) {
                return found->empty() ? nullptr : found;
            }
        }
        return nullptr;
    }
    void clear() {
        for (Held& one : held_) {
            one.clear(one.data);
        }
    }
    // Throws std::invalid_argument, with its name, if one that is not empty is of none of these kinds.
    void must_be_among(std::span<const PartKind> kinds) const;

private:
    struct Held {
        std::any data;
        void (*clear)(std::any&) = nullptr;
        bool (*empty)(const std::any&) = nullptr;
    };
    std::vector<Held> held_;
};

}  // namespace engine
