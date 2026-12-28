/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CommandLine
*/

#include "CommandLine.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aylo::editor::process {

std::vector<std::string> splitCommand(std::string_view command) {
    std::vector<std::string> words;
    std::string word;
    bool started = false;       // a word may be empty: `""`
    std::optional<char> quote;  // the one that is open
    for (const char character : command) {
        if (quote) {
            if (character == *quote) {
                quote.reset();
            } else {
                word += character;
            }
        } else if (character == '"' || character == '\'') {
            quote = character;
            started = true;
        } else if (character == ' ' || character == '\t') {
            if (started) {
                words.push_back(std::exchange(word, {}));
            }
            started = false;
        } else {
            word += character;
            started = true;
        }
    }
    if (started) {
        words.push_back(std::move(word));
    }
    return words;
}

std::string quoteForWindows(std::string_view argument) {
    if (!argument.empty() && argument.find_first_of(" \t\n\v\"") == std::string_view::npos) {
        return std::string{argument};
    }
    std::string quoted = "\"";
    std::size_t backslashes = 0;
    for (const char character : argument) {
        if (character == '\\') {
            ++backslashes;
            continue;
        }
        // Backslashes count only before a quote: they are doubled there.
        quoted.append(character == '"' ? (backslashes * 2) + 1 : backslashes, '\\');
        backslashes = 0;
        quoted += character;
    }
    quoted.append(backslashes * 2, '\\');
    return quoted + "\"";
}

}  // namespace aylo::editor::process
