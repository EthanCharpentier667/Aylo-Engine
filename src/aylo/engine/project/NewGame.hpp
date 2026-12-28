/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NewGame
*/

#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/engine/Export.hpp"

/// @file A new game made from one of the engine's templates: what `aylo-init` does.
namespace aylo::engine::project {

/// @brief The game to make.
struct NewGameRequest {
    std::string title;                ///< Its name, any text: the title of its window.
    std::string templateName;         ///< The template it starts as: a folder of templates.
    std::filesystem::path templates;  ///< Where the templates are, a game folder each.
    std::filesystem::path output;     ///< The folder to make; empty: folderNameOf(title), in the working directory.
};

/// @return @p text as a Luau string literal, quotes included: quotes, backslashes and control characters escaped.
[[nodiscard]] AYLO_ENGINE_API std::string toLuauString(std::string_view text);

/// @return @p project, the text of a `project.luau`, with @p title in place of the string given to
/// `engine.settings.window.title`; everything else is left as it is, comments included.
/// @throws exceptions::RuntimeError If no line gives it a string.
[[nodiscard]] AYLO_ENGINE_API std::string withWindowTitle(std::string_view project, std::string_view title);

/// @return @p title without the characters a folder's name cannot have on every system; empty if none is left.
[[nodiscard]] AYLO_ENGINE_API std::string folderNameOf(std::string_view title);

/// @return The names of the templates in @p templates, sorted: its folders that hold a `project.luau`.
[[nodiscard]] AYLO_ENGINE_API std::vector<std::string> listTemplates(const std::filesystem::path& templates);

/// @brief Makes the game: a copy of its template that carries its name.
/// @details The copy is made next to the folder asked for and renamed once it is complete, so a failure leaves nothing.
/// @return The folder made, absolute.
/// @throws exceptions::RuntimeError If the title is empty, the template is unknown, the folder exists or a file cannot
/// be written; the message names it.
AYLO_ENGINE_API std::filesystem::path makeNewGame(const NewGameRequest& request);
}  // namespace aylo::engine::project
