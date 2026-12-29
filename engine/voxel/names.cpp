#include "engine/voxel/names.hpp"

#include <stdexcept>

namespace engine {

CellId Names::number(std::string_view name) {
    const std::scoped_lock lock(mutex_);
    if (const auto known = numbers_.find(name); known != numbers_.end()) {
        return known->second;
    }
    if (names_.size() >= kUnknown) {
        throw std::length_error("the world has too many names");
    }
    const auto number = static_cast<CellId>(names_.size());
    names_.emplace_back(name);
    numbers_.emplace(name, number);
    return number;
}

std::string Names::name(CellId number) const {
    const std::scoped_lock lock(mutex_);
    return number < names_.size() ? names_[number] : std::string();
}

std::size_t Names::size() const {
    const std::scoped_lock lock(mutex_);
    return names_.size();
}

std::vector<std::string> Names::all() const {
    const std::scoped_lock lock(mutex_);
    return names_;
}

}  // namespace engine
