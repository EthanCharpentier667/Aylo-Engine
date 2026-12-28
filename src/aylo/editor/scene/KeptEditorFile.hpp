/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** KeptEditorFile
*/

#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "editor/Export.hpp"
#include "editor/scene/KeptEditor.hpp"

/// @brief What was open in the editor, from one run to the next: a file per game, in the user's cache.
namespace aylo::editor::scene {

/// @return Where what was open of the game @p game is kept, in the folder @p cache of the editor's cache: the name of
/// the game's folder, and what tells it from another one of that name.
[[nodiscard]] AYLO_EDITOR_API std::filesystem::path keptEditorFile(const std::filesystem::path& cache,
                                                                   const std::filesystem::path& game);

/// @return The text of the file of @p kept: a line per thing kept. The unsaved capsules are not in it.
/// @param start The scene the settings name (`editor.scene`): see readKeptEditor().
[[nodiscard]] AYLO_EDITOR_API std::string writeKeptEditor(const KeptEditor& kept, std::string_view start);

/// @return What writeKeptEditor() wrote in @p text, without the lines that make no sense.
/// @param start The scene the settings name now. Nothing is read if it was another one then: the user chose it since.
[[nodiscard]] AYLO_EDITOR_API std::optional<KeptEditor> readKeptEditor(std::string_view text, std::string_view start);

/// @brief Takes from @p kept what the folder @p assets no longer has.
/// @return Whether something is left to open: a scene or an actor.
[[nodiscard]] AYLO_EDITOR_API bool keepExisting(KeptEditor& kept, const std::filesystem::path& assets);

/// @brief Writes the file as what is open changes: not at each frame, and only what is new.
class AYLO_EDITOR_API KeptEditorWriter {
  public:
    using Clock = std::chrono::steady_clock;

    /// @brief Follows @p file, for a game whose settings name @p start.
    void follow(std::filesystem::path file, std::string start);

    /// @brief Writes @p kept if it changed, twice a second at most. A file that cannot be written is let go: the next
    /// run opens the editor as the first one.
    void update(const KeptEditor& kept, Clock::time_point now = Clock::now());

    /// @brief Writes @p kept if it changed, now.
    void flush(const KeptEditor& kept);

  private:
    std::filesystem::path _file;  ///< Empty: nothing is written.
    std::string _start;
    std::string _written;     ///< What the file holds, as far as is known.
    Clock::time_point _next;  ///< When to look again.
};

}  // namespace aylo::editor::scene
