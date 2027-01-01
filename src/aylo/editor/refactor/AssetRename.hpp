/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetRename
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"

namespace aylo::editor::refactor {

/// @brief Which folder of a game a renamed file is in.
enum class GameFolder : std::uint8_t {
    kAssets,   ///< `assets/`: named by its path in it, with its extension.
    kScripts,  ///< `scripts/`: named by its path in it, without its extension (`@scripts/<path>`).
};

/// @brief A file, or a folder with all it holds, whose path changed.
struct AssetRename {
    GameFolder where{GameFolder::kAssets};  ///< The folder the paths start from.
    std::string from;                       ///< Its path before, with forward slashes.
    std::string to;                         ///< Its path now.
    bool folder{false};                     ///< Whether it is a folder.
};

/// @return Where the file @p path of the same folder is after @p rename; nothing: where it was.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::string> movedPath(const AssetRename& rename, std::string_view path);

/// @brief A file of the game, as text that may name others.
struct GameFile {
    GameFolder where{GameFolder::kAssets};  ///< The folder it is in.
    std::string before;                     ///< Its path in it when it was written: before the rename.
    std::string after;                      ///< Its path now.
    bool project{false};                    ///< Whether it is `project.luau`, next to the two folders.
};

/// @brief The text of a file with a rename applied.
struct RenamedText {
    std::string text;      ///< The new text.
    std::size_t count{0};  ///< How many names changed in it; 0: the text is the one given.
};

/// @return @p text, the content of @p file, where each name of what @p rename moved is its new one.
/// @details A name is a string between quotes: a path from the assets, a path from the file's own folder (an
/// `#include`, an image of a tilemap), `@scripts/...` and `./...` in a script, an entry point in `project.luau`. What
/// follows a `#` in a path is kept. A name a script builds (`"textures/" .. name`) cannot be found.
[[nodiscard]] AYLO_EDITOR_API RenamedText applyRename(std::string_view text, const GameFile& file,
                                                      const AssetRename& rename);

/// @return @p text, the content of @p file, which went to another folder with @p rename, where each name relative to
/// its folder leads from the new one to the file it named, wherever that file is now.
/// @param exists Whether there is a file at a path of the folder of the game @p file is in, now that @p rename is done:
/// a string that names no file is left alone.
[[nodiscard]] AYLO_EDITOR_API RenamedText followMove(std::string_view text, const GameFile& file,
                                                     const AssetRename& rename,
                                                     const std::function<bool(const std::string&)>& exists);

/// @brief What updateReferences() did.
struct RenameReport {
    /// @brief A file whose text changed.
    struct Changed {
        std::string path;      ///< Its path in the game's folder ("assets/scenes/main.scene").
        std::size_t count{0};  ///< How many names changed in it.
    };
    std::vector<Changed> changed;       ///< The files written again.
    std::vector<std::string> mentions;  ///< The files that may still name it where it was, to look at.
    std::vector<std::string> failed;    ///< The files that name it and could not be written.
};

/// @brief Writes again each text file of the game folder @p game that names what @p rename moved, once it moved:
/// those of `assets/` and `scripts/`, and `project.luau`.
AYLO_EDITOR_API RenameReport updateReferences(const std::filesystem::path& game, const AssetRename& rename);

}  // namespace aylo::editor::refactor
