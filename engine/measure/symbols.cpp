#include "engine/measure/symbols.hpp"

#include <cxxabi.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string_view>

namespace engine {

namespace {

// Things at a place in the file, or none if the file ends before.
template <typename T>
std::vector<T> read(std::ifstream& file, std::uint64_t at, std::size_t count) {
    std::vector<T> out(count);
    file.seekg(static_cast<std::streamoff>(at));
    if (!file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count * sizeof(T)))) {
        file.clear();
        out.clear();
    }
    return out;
}

std::string readable(const char* name) {
    int wrong = 0;
    const std::unique_ptr<char, decltype(&std::free)> text(abi::__cxa_demangle(name, nullptr, nullptr, &wrong), &std::free);
    return wrong == 0 && text ? text.get() : name;
}

}  // namespace

Symbols::Symbols() {
    dl_iterate_phdr(
        [](dl_phdr_info* program, std::size_t, void* to) {
            *static_cast<std::uintptr_t*>(to) = program->dlpi_addr;
            return 1;  // the program itself comes first
        },
        &base_);
    std::ifstream file("/proc/self/exe", std::ios::binary);
    const auto head = read<Elf64_Ehdr>(file, 0, 1);
    if (head.empty() || std::memcmp(head[0].e_ident, ELFMAG, SELFMAG) != 0 || head[0].e_ident[EI_CLASS] != ELFCLASS64) {
        return;
    }
    const auto sections = read<Elf64_Shdr>(file, head[0].e_shoff, head[0].e_shnum);
    const auto list = std::ranges::find(sections, Elf64_Word{SHT_SYMTAB}, &Elf64_Shdr::sh_type);
    if (list == sections.end() || list->sh_link >= sections.size()) {
        return;
    }
    const std::vector<char> names = read<char>(file, sections[list->sh_link].sh_offset, sections[list->sh_link].sh_size);
    names_.assign(names.begin(), names.end());
    for (const Elf64_Sym& symbol : read<Elf64_Sym>(file, list->sh_offset, list->sh_size / sizeof(Elf64_Sym))) {
        if (ELF64_ST_TYPE(symbol.st_info) == STT_FUNC && symbol.st_value != 0 && symbol.st_name < names_.size()) {
            all_.push_back({symbol.st_value, symbol.st_size, symbol.st_name});
        }
    }
    std::ranges::sort(all_, {}, &Symbol::begin);
}

std::string Symbols::name_at(std::uintptr_t address) const {
    const std::uintptr_t at = address - base_;
    if (const auto next = std::ranges::upper_bound(all_, at, {}, &Symbol::begin); next != all_.begin()) {
        if (const Symbol& symbol = *std::prev(next); at - symbol.begin < std::max<std::uintptr_t>(symbol.size, 1)) {
            return readable(names_.c_str() + symbol.name);
        }
    }
    Dl_info library{};
    // NOLINTNEXTLINE(performance-no-int-to-ptr): addresses come as numbers from the stack
    if (dladdr(reinterpret_cast<const void*>(address), &library) == 0 || library.dli_fname == nullptr) {
        return {};
    }
    const std::string_view path = library.dli_fname;
    return "[" + std::string(path.substr(path.rfind('/') + 1)) + "]";
}

}  // namespace engine
