/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LuauTokens
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"

/// @brief Just enough of the grammar of Luau to find a value in a file and change it: no more is read, nothing is run.
namespace aylo::editor::project {

/// @brief What a token is.
enum class TokenKind : std::uint8_t {
    kName,          ///< A name or a keyword.
    kNumber,        ///< A number.
    kString,        ///< A string between quotes or long brackets.
    kInterpolated,  ///< A string between backquotes: what it holds is computed.
    kSymbol,        ///< An operator or a punctuation mark.
};

/// @brief A token of a text, by where it is.
struct Token {
    TokenKind kind{TokenKind::kSymbol};  ///< What it is.
    std::size_t start{0};                ///< Its first character.
    std::size_t end{0};                  ///< Past its last one.
};

/// @return The tokens of @p text, without the comments and the blanks. A string or a comment left open ends with the
/// text.
[[nodiscard]] AYLO_EDITOR_API std::vector<Token> readTokens(std::string_view text);

}  // namespace aylo::editor::project
