/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CommandLine
*/

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"

/// @brief The text of a command and its words, without a shell.
namespace aylo::editor::process {

/// @return The words of @p command: separated by blanks, a word between quotes keeping its own
/// (`"C:\\Program Files\\x.exe" -n`).
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> splitCommand(std::string_view command);

/// @return @p argument as Windows programs read it from the one text a process is started with there: quoted when it
/// needs to be.
[[nodiscard]] AYLO_EDITOR_API std::string quoteForWindows(std::string_view argument);

}  // namespace aylo::editor::process
