/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetRename
*/

#include "editor/refactor/AssetRename.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace aylo::editor::refactor {

namespace {
constexpr std::string_view kScriptAlias = "@scripts/";  ///< What starts a script's path in a require().
constexpr std::string_view kScriptExtension = ".luau";  ///< Left out of a script's path there.
constexpr std::uintmax_t kBiggestText =
    std::uintmax_t{32} * 1024 * 1024;  ///< A bigger file is not read: it is no text.

/// @return @p path without `.luau`.
std::string_view withoutLuau(std::string_view path) {
    return path.ends_with(kScriptExtension) ? path.substr(0, path.size() - kScriptExtension.size()) : path;
}

/// @return Whether @p path starts as one relative to the file it is in.
bool isRelative(std::string_view path) { return path.starts_with("./") || path.starts_with("../"); }

/// @return The folder of @p path.
std::filesystem::path folderOf(const std::string& path) { return std::filesystem::path{path}.parent_path(); }

/// @return The path @p name, relative to the folder of @p before, now relative to that of @p after, once @p moved gave
/// its new place; nothing: it did not move.
template <typename Moved>
std::optional<std::string> renameRelative(std::string_view name, const std::string& before, const std::string& after,
                                          const Moved& moved) {
    const std::string whole = (folderOf(before) / name).lexically_normal().generic_string();
    const std::optional<std::string> now = moved(whole);
    if (!now) {
        return std::nullopt;
    }
    std::filesystem::path from = folderOf(after);
    if (from.empty()) {
        from = ".";
    }
    std::string relative = std::filesystem::path{*now}.lexically_relative(from).generic_string();
    if (name.starts_with("./") && !isRelative(relative)) {
        relative.insert(0, "./");
    }
    return relative == name ? std::nullopt : std::optional{std::move(relative)};
}

/// @return What the string @p name of @p file, up to its `#`, is after @p rename; nothing: it names something else.
std::optional<std::string> renameName(std::string_view name, const GameFile& file, const AssetRename& rename) {
    if (rename.where == GameFolder::kScripts) {
        const AssetRename modules{.where = rename.where,
                                  .from = std::string{withoutLuau(rename.from)},
                                  .to = std::string{withoutLuau(rename.to)},
                                  .folder = rename.folder};
        const auto moved = [&](std::string_view path) -> std::optional<std::string> {
            // A folder is a module too, by its init.luau.
            return modules.folder && path == modules.from ? std::optional{modules.to} : movedPath(modules, path);
        };
        if (name.starts_with(kScriptAlias)) {
            const auto now = moved(name.substr(kScriptAlias.size()));
            return now ? std::optional{std::string{kScriptAlias} + *now} : std::nullopt;
        }
        if (file.project) {
            return movedPath(modules, name);  // an entry: scripts.server = "server/main"
        }
        return file.where == GameFolder::kScripts && isRelative(name)
                   ? renameRelative(name, file.before, file.after, moved)
                   : std::nullopt;
    }
    const auto moved = [&](std::string_view path) { return movedPath(rename, path); };
    if (auto now = moved(name)) {
        return now;
    }
    if (file.project || file.where != GameFolder::kAssets || name.empty() || name.starts_with('/')) {
        return std::nullopt;
    }
    return renameRelative(name, file.before, file.after, moved);
}

/// @return Whether @p letter opens and closes a string in one of the files of a game.
bool isQuote(char letter) { return letter == '"' || letter == '\'' || letter == '`'; }

/// @brief A string between quotes: where its inside starts and ends in the text.
struct Quoted {
    std::size_t begin{0};
    std::size_t end{0};
};

/// @return The string around @p at of @p text, on one line; nothing: it is not in one.
std::optional<Quoted> quotedAround(std::string_view text, std::size_t at) {
    std::size_t begin = at;
    while (begin > 0 && !isQuote(text.at(begin - 1)) && text.at(begin - 1) != '\n') {
        --begin;
    }
    if (begin == 0 || !isQuote(text.at(begin - 1))) {
        return std::nullopt;
    }
    const char quote = text.at(begin - 1);
    std::size_t end = at;
    while (end < text.size() && text.at(end) != quote && text.at(end) != '\n') {
        ++end;
    }
    return end < text.size() && text.at(end) == quote ? std::optional{Quoted{.begin = begin, .end = end}}
                                                      : std::nullopt;
}

/// @return The content of the text file @p path; nothing: it cannot be read, or is no text.
std::optional<std::string> readText(const std::filesystem::path& path) {
    std::error_code error;
    if (std::filesystem::file_size(path, error) > kBiggestText || error) {
        return std::nullopt;
    }
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    if (in.bad() || text.contains('\0')) {
        return std::nullopt;
    }
    return text;
}

/// @return Where @p path was before @p rename moved it.
std::string pathBefore(const AssetRename& rename, GameFolder where, const std::string& path) {
    const AssetRename back{.where = rename.where, .from = rename.to, .to = rename.from, .folder = rename.folder};
    return where == rename.where ? movedPath(back, path).value_or(path) : path;
}
}  // namespace

std::optional<std::string> movedPath(const AssetRename& rename, std::string_view path) {
    if (!rename.folder) {
        return path == rename.from ? std::optional{rename.to} : std::nullopt;
    }
    if (path.size() <= rename.from.size() + 1 || !path.starts_with(rename.from) || path.at(rename.from.size()) != '/') {
        return std::nullopt;
    }
    return rename.to + std::string{path.substr(rename.from.size())};
}

RenamedText applyRename(std::string_view text, const GameFile& file, const AssetRename& rename) {
    const std::string shown = std::filesystem::path{rename.from}.filename().string();
    const std::string needle{rename.where == GameFolder::kScripts ? withoutLuau(shown) : std::string_view{shown}};
    RenamedText result;
    if (needle.empty()) {
        result.text = text;
        return result;
    }
    std::size_t copied = 0;
    for (std::size_t at = text.find(needle); at != std::string_view::npos; at = text.find(needle, at)) {
        const std::optional<Quoted> quoted = quotedAround(text, at);
        if (!quoted) {
            at += needle.size();
            continue;
        }
        const std::string_view whole = text.substr(quoted->begin, quoted->end - quoted->begin);
        const std::string_view name = whole.substr(0, whole.find('#'));
        if (const std::optional<std::string> renamed = renameName(name, file, rename)) {
            result.text.append(text.substr(copied, quoted->begin - copied)).append(*renamed);
            result.text.append(whole.substr(name.size()));
            copied = quoted->end;
            ++result.count;
        }
        at = quoted->end;
    }
    result.text.append(text.substr(copied));
    return result;
}

RenameReport updateReferences(const std::filesystem::path& game, const AssetRename& rename) {
    RenameReport report;
    const std::string oldName = std::filesystem::path{rename.from}.filename().string();
    const auto update = [&](const std::filesystem::path& path, const GameFile& file, const std::string& shown) {
        const std::optional<std::string> text = readText(path);
        if (!text) {
            return;
        }
        const RenamedText renamed = applyRename(*text, file, rename);
        if (renamed.count > 0) {
            std::ofstream out{path, std::ios::binary | std::ios::trunc};
            out << renamed.text;
            out.close();
            if (!out) {
                report.failed.push_back(shown);
                return;
            }
            report.changed.push_back({.path = shown, .count = renamed.count});
        }
        if (!rename.folder && renamed.text.contains(oldName)) {
            report.mentions.push_back(shown);
        }
    };
    constexpr std::array<std::pair<GameFolder, std::string_view>, 2> kFolders{
        {{GameFolder::kAssets, "assets"}, {GameFolder::kScripts, "scripts"}}};
    for (const auto& [where, name] : kFolders) {
        const std::filesystem::path root = game / name;
        std::error_code error;
        std::vector<std::filesystem::path> files;
        for (std::filesystem::recursive_directory_iterator entry{root, error}, end; !error && entry != end;
             entry.increment(error)) {
            if (entry->path().filename().string().starts_with('.')) {
                if (entry->is_directory()) {
                    entry.disable_recursion_pending();
                }
            } else if (entry->is_regular_file()) {
                files.push_back(entry->path());
            }
        }
        std::ranges::sort(files);
        for (const std::filesystem::path& path : files) {
            const std::string after = path.lexically_relative(root).generic_string();
            update(path, GameFile{.where = where, .before = pathBefore(rename, where, after), .after = after},
                   std::format("{}/{}", name, after));
        }
    }
    update(game / "project.luau", GameFile{.project = true}, "project.luau");
    return report;
}

}  // namespace aylo::editor::refactor
