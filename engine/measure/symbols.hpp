// The names of the functions in the running program, by address. std::stacktrace has names too, but where debug information is
// there it calls a place by the innermost function that became part of another, such as "operator()", and says nothing of
// whose. The program's own list of symbols is the same in every build. Linux only.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine {

class Symbols {
public:
    Symbols();  // reads the program's own file. Without a list in it every name is empty
    // With the types of its arguments. In a library it is the library's name in brackets; empty if nothing is known.
    std::string name_at(std::uintptr_t address) const;

private:
    struct Symbol {
        std::uintptr_t begin = 0, size = 0;
        std::uint32_t name = 0;  // where it begins in `names_`
    };
    std::uintptr_t base_ = 0;  // where the program lies in memory
    std::vector<Symbol> all_;  // by rising address
    std::string names_;
};

}  // namespace engine
