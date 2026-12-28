// Splits a state such as "minecraft:oak_stairs[facing=north,half=top]" into its name and properties, and back.
#pragma once

#include <map>
#include <string>
#include <string_view>

struct BlockState {
    std::string name;  // without "minecraft:"
    std::map<std::string, std::string, std::less<>> properties;

    explicit BlockState(std::string_view text) {
        if (const auto colon = text.find(':'); colon != text.npos && colon < text.find('[')) {
            text.remove_prefix(colon + 1);
        }
        const auto bracket = text.find('[');
        name = text.substr(0, bracket);
        if (bracket == text.npos) {
            return;
        }
        text = text.substr(bracket + 1, text.size() - bracket - 2);
        while (!text.empty()) {
            const auto comma = text.find(',');
            const auto pair = text.substr(0, comma);
            const auto equals = pair.find('=');
            properties.emplace(pair.substr(0, equals), pair.substr(equals + 1));
            text.remove_prefix(comma == text.npos ? text.size() : comma + 1);
        }
    }

    std::string_view get(std::string_view key, std::string_view otherwise = "") const {
        const auto found = properties.find(key);
        return found == properties.end() ? otherwise : std::string_view(found->second);
    }

    bool ends_with(std::string_view suffix) const { return name.ends_with(suffix); }

    std::string text() const {
        std::string out = name;
        char separator = '[';
        for (const auto& [key, value] : properties) {
            out += separator;
            out += key + "=" + value;
            separator = ',';
        }
        if (separator == ',') {
            out += ']';
        }
        return out;
    }
};
