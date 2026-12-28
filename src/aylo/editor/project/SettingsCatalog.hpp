/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SettingsCatalog
*/

#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "editor/Export.hpp"

/// @brief The settings of `project.luau` the Project settings window shows, and what the engine's plugins are for: what
/// the manual says of them (manual/pages/project-settings.md), in a sentence.
namespace aylo::editor::project {

/// @brief A page of the Project settings window.
enum class SettingsPage : std::uint8_t { kPlugins, kGame, kWindow, kNetwork, kPhysics, kAudio, kEditor };

/// @brief How a setting is edited.
enum class SettingKind : std::uint8_t {
    kText,        ///< A string.
    kSwitch,      ///< A boolean.
    kInteger,     ///< A whole number.
    kNumber,      ///< A number.
    kNumbers,     ///< A list of numbers, as many as its default has.
    kColor,       ///< A list of three numbers from 0 to 1.
    kScene,       ///< A scene of the assets.
    kTextEditor,  ///< A text editor (shell::getTextEditors()), or a command.
};

/// @brief A setting of `project.luau`.
struct SettingInfo {
    std::string_view path;      ///< Under `engine.settings`: `window.title`.
    SettingsPage page;          ///< The page it is on.
    std::string_view label;     ///< Its name there.
    SettingKind kind;           ///< How it is edited.
    std::string_view fallback;  ///< What the engine does with none, as written in Luau.
    std::string_view help;      ///< What it is for.
    double least{0.0};          ///< The smallest value of a number.
    double most{0.0};           ///< The largest one; the same as `least`: no bounds.
    std::string_view plugin;    ///< The plugin that reads it; "": the engine does.
    bool isRequired{false};     ///< Whether an empty text stops the game at start.
};

/// @return The name of @p page.
[[nodiscard]] AYLO_EDITOR_API std::string_view nameOf(SettingsPage page) noexcept;

/// @return The settings, in the order they are shown.
[[nodiscard]] AYLO_EDITOR_API std::span<const SettingInfo> getSettings() noexcept;

/// @return What the plugin @p name of the engine adds to a game; "" for one it does not know (a game's own).
[[nodiscard]] AYLO_EDITOR_API std::string_view describePlugin(std::string_view name) noexcept;

/// @return Whether @p name is a plugin nobody lists: each game has it, or the editor adds it.
[[nodiscard]] AYLO_EDITOR_API bool isImplicitPlugin(std::string_view name) noexcept;

}  // namespace aylo::editor::project
