/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TextEditor
*/

#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "editor/Export.hpp"
#include "editor/process/Detached.hpp"

/// @brief The program that opens the scripts and the other texts of a game: the user's own, started without a shell.
namespace aylo::editor::shell {

/// @brief A text editor known by a name, the same on every system: `editor.textEditor = "vscode"` opens it on the
/// computer of each member of a team.
struct TextEditorInfo {
    std::string_view name;   ///< Its name in the settings.
    std::string_view label;  ///< Its name in the interface.
};

/// @return The text editors known by a name, the one tried first by default first. The last one, `system`, is the
/// program the system opens a text with.
[[nodiscard]] AYLO_EDITOR_API std::span<const TextEditorInfo> getTextEditors() noexcept;

/// @return What opens @p file in @p editor: a name of getTextEditors(), or a command, its arguments included
/// (`subl -n`); nothing if it is not installed.
[[nodiscard]] AYLO_EDITOR_API std::optional<process::Command> findTextEditor(std::string_view editor,
                                                                             const std::filesystem::path& file);

/// @return The name of the first text editor installed.
[[nodiscard]] AYLO_EDITOR_API std::string defaultTextEditor();

/// @brief Opens @p file in @p editor (findTextEditor()), without waiting for it.
/// @return Whether it is installed and could start.
AYLO_EDITOR_API bool openInTextEditor(std::string_view editor, const std::filesystem::path& file);

}  // namespace aylo::editor::shell
