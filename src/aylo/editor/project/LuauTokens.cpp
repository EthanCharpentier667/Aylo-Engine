/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LuauTokens
*/

#include "LuauTokens.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aylo::editor::project {
namespace {
constexpr std::string_view kDigits = "0123456789";
constexpr std::string_view kLetters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_";
/// The marks of several characters, the longest first.
constexpr std::array<std::string_view, 15> kMarks{
    "...", "..=", "//=", "..", "==", "~=", "<=", ">=", "//", "::", "->", "+=", "-=", "*=", "/="};

/// @return Where the long bracket that starts at @p start ends (`[[...]]`, `[==[...]==]`), or nothing if none starts
/// there.
std::optional<std::size_t> longBracketEnd(std::string_view text, std::size_t start) {
    if (start >= text.size() || text.at(start) != '[') {
        return std::nullopt;
    }
    const std::size_t second = text.find_first_not_of('=', start + 1);
    if (second == std::string_view::npos || text.at(second) != '[') {
        return std::nullopt;
    }
    const std::string close = "]" + std::string(second - start - 1, '=') + "]";
    const std::size_t end = text.find(close, second + 1);
    return end == std::string_view::npos ? text.size() : end + close.size();
}

/// @return Where the string that starts at @p start ends: past its quote, or at the end of its line if it is left open.
std::size_t quotedEnd(std::string_view text, std::size_t start) {
    const char quote = text.at(start);
    for (std::size_t at = start + 1; at < text.size(); ++at) {
        const char character = text.at(at);
        if (character == '\\') {
            ++at;
        } else if (character == quote) {
            return at + 1;
        } else if (character == '\n' && quote != '`') {
            return at;
        }
    }
    return text.size();
}

/// @return Where the number that starts at @p start ends: an exponent may have a sign.
std::size_t numberEnd(std::string_view text, std::size_t start) {
    const bool isHexadecimal = text.substr(start).starts_with("0x") || text.substr(start).starts_with("0X");
    std::size_t at = start;
    while (at < text.size()) {
        const char character = text.at(at);
        const bool isSign = !isHexadecimal && (character == '+' || character == '-') && at > start &&
                            (text.at(at - 1) == 'e' || text.at(at - 1) == 'E');
        const bool isDot = character == '.' && !text.substr(at).starts_with("..");
        if (!isSign && !isDot && !kDigits.contains(character) && !kLetters.contains(character)) {
            break;
        }
        ++at;
    }
    return at;
}

/// @return Where the comment that starts at @p start ends.
std::size_t commentEnd(std::string_view text, std::size_t start) {
    return longBracketEnd(text, start + 2).value_or(std::min(text.find('\n', start), text.size()));
}

/// @return The token of @p text that starts at @p start, which is neither a blank nor a comment.
Token readToken(std::string_view text, std::size_t start) {
    const char first = text.at(start);
    const bool isNumber =
        kDigits.contains(first) || (first == '.' && start + 1 < text.size() && kDigits.contains(text.at(start + 1)));
    if (isNumber) {
        return {.kind = TokenKind::kNumber, .start = start, .end = numberEnd(text, start)};
    }
    if (kLetters.contains(first)) {
        std::size_t end = start;
        while (end < text.size() && (kLetters.contains(text.at(end)) || kDigits.contains(text.at(end)))) {
            ++end;
        }
        return {.kind = TokenKind::kName, .start = start, .end = end};
    }
    if (first == '"' || first == '\'') {
        return {.kind = TokenKind::kString, .start = start, .end = quotedEnd(text, start)};
    }
    if (first == '`') {
        return {.kind = TokenKind::kInterpolated, .start = start, .end = quotedEnd(text, start)};
    }
    if (const std::optional<std::size_t> end = longBracketEnd(text, start)) {
        return {.kind = TokenKind::kString, .start = start, .end = *end};
    }
    for (const std::string_view mark : kMarks) {
        if (text.substr(start).starts_with(mark)) {
            return {.kind = TokenKind::kSymbol, .start = start, .end = start + mark.size()};
        }
    }
    return {.kind = TokenKind::kSymbol, .start = start, .end = start + 1};
}
}  // namespace

std::vector<Token> readTokens(std::string_view text) {
    std::vector<Token> tokens;
    std::size_t at = 0;
    while ((at = text.find_first_not_of(" \t\r\n", at)) != std::string_view::npos) {
        if (text.substr(at).starts_with("--")) {
            at = commentEnd(text, at);
            continue;
        }
        tokens.push_back(readToken(text, at));
        at = tokens.back().end;
    }
    return tokens;
}

}  // namespace aylo::editor::project
