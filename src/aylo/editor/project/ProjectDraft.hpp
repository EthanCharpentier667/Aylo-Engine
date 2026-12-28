/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ProjectDraft
*/

#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "editor/Export.hpp"
#include "editor/project/ProjectText.hpp"

namespace aylo::editor::project {

/// @brief A `project.luau` being changed: nothing is written until apply(), so the game reloads once for all.
class AYLO_EDITOR_API ProjectDraft {
  public:
    /// @brief Follows the file @p file: reads it the first time, then each time it changed outside while nothing is
    /// changed here.
    void follow(const std::filesystem::path& file);

    /// @return The text, to read and to change; what follow() last read before any change.
    [[nodiscard]] ProjectText& text() noexcept;
    [[nodiscard]] const ProjectText& text() const noexcept;

    /// @return Whether something changed here and is not written.
    [[nodiscard]] bool isChanged() const noexcept;

    /// @return Whether the file changed outside since the changes here started: apply() would write over it.
    [[nodiscard]] bool isStale() const noexcept;

    /// @return The plugins of the file that the changes take away.
    [[nodiscard]] std::vector<std::string> getRemovedPlugins() const;

    /// @brief Writes the changes to the file.
    /// @return Nothing, or why it could not be done: the file changed outside, or cannot be written.
    std::expected<void, std::string> apply();

    /// @brief Drops the changes and reads the file again.
    void revert();

  private:
    std::filesystem::path _file;          ///< The file followed; empty: none yet.
    std::filesystem::file_time_type _at;  ///< When it was last written, as of the last look at it.
    std::string _read;                    ///< What it held when the text was read.
    ProjectText _text{std::string{}};     ///< The text, with the changes.
    bool _isStale{false};                 ///< Whether it holds something else now.
};

}  // namespace aylo::editor::project
