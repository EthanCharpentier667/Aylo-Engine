/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** WindowFile
*/

#pragma once

#include <filesystem>
#include <optional>

#include "aylo/contract/platform/WindowPlacement.hpp"
#include "editor/Export.hpp"

/// @brief The editor's window from one run to the next: its size and its place are the user's, never the game's.
namespace aylo::editor::shell {

/// @brief The size of the editor's window the first time it runs: room for the panels around the game.
inline constexpr contract::platform::WindowPlacement kFirstWindow{.size = {1600, 900}};

/// @return What to keep of a window that is now at @p current and was kept at @p kept: a maximized window keeps the
/// size and the position it had before, which it goes back to; a minimized one (0x0) changes nothing.
[[nodiscard]] AYLO_EDITOR_API contract::platform::WindowPlacement keepPlacement(
    const contract::platform::WindowPlacement& kept, const contract::platform::WindowPlacement& current) noexcept;

/// @return The placement written in @p file by writeWindowFile(); nothing if there is none or it makes no sense.
[[nodiscard]] AYLO_EDITOR_API std::optional<contract::platform::WindowPlacement> readWindowFile(
    const std::filesystem::path& file);

/// @brief Writes @p placement to @p file, making its folder. A failure is ignored: the next run opens the window as the
/// first time.
AYLO_EDITOR_API void writeWindowFile(const std::filesystem::path& file,
                                     const contract::platform::WindowPlacement& placement);

}  // namespace aylo::editor::shell
