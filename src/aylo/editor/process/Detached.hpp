/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Detached
*/

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "editor/Export.hpp"

namespace aylo::editor::process {

/// @brief A program and its arguments.
struct Command {
    std::filesystem::path program;  ///< Its file; a bare name is looked up in the PATH.
    std::vector<std::string> args;  ///< The arguments, without the program, in UTF-8.
};

/// @brief Starts @p command and forgets it: it outlives the editor, which neither waits for it nor reads what it says.
/// @return Whether it could start; elsewhere than on Windows, only whether the system could try.
AYLO_EDITOR_API bool launchDetached(const Command& command);

}  // namespace aylo::editor::process
