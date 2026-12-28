/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ProjectText
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"

namespace aylo::editor::project {

/// @brief How `project.luau` gives a setting its value.
enum class ValueSource : std::uint8_t {
    kAbsent,    ///< It does not: the engine has its own.
    kWritten,   ///< It is written there: `= 4242`.
    kFallback,  ///< It is written there for when something else gives none: `= engine.args.port or 4242`.
    kComputed,  ///< It is computed when the file runs: `= WIDTH * 2`.
    kSeveral,   ///< Several values are written, one per branch of an `if`.
};

/// @brief The value of a setting, as `project.luau` has it.
struct ValueText {
    ValueSource source{ValueSource::kAbsent};  ///< How it is given.
    std::string text;                          ///< The value as written; kComputed: the expression.

    /// @return Whether the value can be changed without losing what the file does.
    [[nodiscard]] bool isEditable() const noexcept {
        return source != ValueSource::kComputed && source != ValueSource::kSeveral;
    }
};

/// @brief Where a plugin is among the lists of `project.luau`.
enum class PluginListed : std::uint8_t {
    kNo,    ///< In none.
    kSome,  ///< In some of them, one per branch of an `if`.
    kAll,   ///< In each of them.
};

/// @brief The text of a `project.luau`, read and changed where its values are written: the comments, the `if` and the
/// layout stay. The file is Luau, so not every value can be found in it; nothing here runs it.
class AYLO_EDITOR_API ProjectText {
  public:
    /// @param text The text of the file.
    explicit ProjectText(std::string text);

    /// @return The text, with the changes.
    [[nodiscard]] const std::string& getText() const noexcept;

    /// @return The value of @p setting, a path under `engine.settings`: `window.title`.
    [[nodiscard]] ValueText find(std::string_view setting) const;

    /// @brief Writes @p literal as the value of @p setting: where it is written, else on a line of its own after the
    /// settings of the same section.
    /// @return Whether it was; not when it is computed, or written differently in several places.
    bool set(std::string_view setting, std::string_view literal);

    /// @return How many lists of plugins are written.
    [[nodiscard]] std::size_t getPluginListCount() const;

    /// @return The plugins named in the lists, in the order first named.
    [[nodiscard]] std::vector<std::string> getPlugins() const;

    /// @return Which lists name @p plugin.
    [[nodiscard]] PluginListed isListed(std::string_view plugin) const;

    /// @brief Names @p plugin at the end of each list that does not. With no list at all, one is added.
    /// @return Whether each list names it now; not when the lists are not written in the file (a variable, a function).
    bool addPlugin(std::string_view plugin);

    /// @brief Takes @p plugin off every list.
    void removePlugin(std::string_view plugin);

  private:
    std::string _text;  ///< The text of the file.
};

/// @return @p text as a string of Luau, between quotes.
[[nodiscard]] AYLO_EDITOR_API std::string toLiteral(std::string_view text);

/// @return What the string of Luau @p literal holds; nothing if it is no string.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::string> readString(std::string_view literal);

/// @return The number @p literal is; nothing if it is none.
[[nodiscard]] AYLO_EDITOR_API std::optional<double> readNumber(std::string_view literal);

/// @return The numbers of the list @p literal (`{ 1280, 720 }`); nothing if it holds anything else.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::vector<double>> readNumbers(std::string_view literal);

/// @return @p number as a number of Luau, as short as it can be.
[[nodiscard]] AYLO_EDITOR_API std::string toLiteral(double number);

}  // namespace aylo::editor::project
