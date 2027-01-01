// The text of prefabs, line by line. Only for prefab.cpp and prefab_read.cpp.
#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

#include "engine/things/prefab.hpp"

namespace engine {

class Prefabs::Reader {
public:
    explicit Reader(const Descriptions& kinds) : kinds_(kinds) {}
    std::vector<Prefab> read(std::string_view text) &&;
    void change(Prefab& prefab, std::string_view text);  // of one that is there already

private:
    void line(std::string_view text);
    void begin_prefab(std::string_view words);
    void begin_part(std::string_view words);
    void without(std::string_view words);
    void data(const Description& what, std::string_view words);
    void field(Data& data, std::string_view word);
    void end_prefab();
    void must_hang_well() const;
    [[noreturn]] void wrong(std::string_view why) const;

    const Descriptions& kinds_;
    std::vector<Prefab> all_;
    Prefab* prefab_ = nullptr;
    std::size_t part_ = 0, line_ = 0, begins_ = 0;  // begins_: the line of the prefab
    bool changes_ = false;                          // of one thing: it cannot get other parts
};

}  // namespace engine
