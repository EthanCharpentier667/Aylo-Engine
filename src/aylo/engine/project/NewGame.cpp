/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NewGame
*/

#include "NewGame.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "aylo/engine/Exceptions.hpp"
#include "core/layout/Layout.hpp"

namespace aylo::engine::project {
namespace {
constexpr std::string_view kTitleSetting = "engine.settings.window.title";
constexpr std::string_view kBlank = " \t";

/// @brief A part of a text: from where, and how long.
struct Part {
    std::size_t start{0};   ///< Its first character.
    std::size_t length{0};  ///< How many it has.
};

/// @return Where the string literal that starts @p text ends (past its quote), or nothing if it does not start with
/// one.
std::optional<std::size_t> literalEnd(std::string_view text) {
    if (text.empty() || (text.front() != '"' && text.front() != '\'')) {
        return std::nullopt;
    }
    for (std::size_t index = 1; index < text.size() && text.at(index) != '\n'; ++index) {
        if (text.at(index) == '\\') {
            ++index;
        } else if (text.at(index) == text.front()) {
            return index + 1;
        }
    }
    return std::nullopt;
}

/// @return Where @p project gives the window's title its string, or nothing.
std::optional<Part> findTitle(std::string_view project) {
    for (std::size_t line = 0; line < project.size();) {
        const std::size_t next = std::min(project.find('\n', line), project.size() - 1) + 1;
        std::size_t at = project.find_first_not_of(kBlank, line);
        if (at < next && project.substr(at).starts_with(kTitleSetting)) {
            at = project.find_first_not_of(kBlank, at + kTitleSetting.size());
            if (at < next && project.at(at) == '=') {
                at = project.find_first_not_of(kBlank, at + 1);
                if (const auto length = literalEnd(at < next ? project.substr(at) : std::string_view{})) {
                    return Part{.start = at, .length = *length};
                }
            }
        }
        line = next;
    }
    return std::nullopt;
}

/// @return @p path in UTF-8, for a message.
std::string toText(const std::filesystem::path& path) {
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
}

/// @return The text of the file @p path.
std::string readText(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) {
        throw exceptions::RuntimeError{std::format("Cannot read '{}'", toText(path))};
    }
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/// @brief Writes @p text in the file @p path, as it is.
void writeText(const std::filesystem::path& path, std::string_view text) {
    std::ofstream file{path, std::ios::binary};
    file << text;
    file.close();
    if (!file) {
        throw exceptions::RuntimeError{std::format("Cannot write '{}'", toText(path))};
    }
}

/// @return The template @p name of @p templates.
std::filesystem::path findTemplate(const std::filesystem::path& templates, const std::string& name) {
    const std::vector<std::string> known = listTemplates(templates);
    if (std::ranges::find(known, name) != known.end()) {
        return templates / name;
    }
    std::string names;
    for (const std::string& candidate : known) {
        names += std::format("{}{}", names.empty() ? "" : ", ", candidate);
    }
    throw exceptions::RuntimeError{names.empty() ? std::format("There is no template in '{}'", toText(templates))
                                                 : std::format("Unknown template '{}' (there are: {})", name, names)};
}

/// @brief The folders missing above a game being made, and its copy until it is complete: removed unless kept.
class Draft {
  public:
    explicit Draft(const std::filesystem::path& folder) : _copy{folder.parent_path() / "."} {
        _copy += folder.filename();
        _copy += ".part";
        for (std::filesystem::path above = folder.parent_path(); !std::filesystem::exists(above);
             above = above.parent_path()) {
            _made.push_back(above);
        }
        std::filesystem::create_directories(folder.parent_path());
        std::filesystem::remove_all(_copy);  // from a run that was stopped
    }
    ~Draft() {
        if (_kept) {
            return;
        }
        std::error_code error;
        std::filesystem::remove_all(_copy, error);
        for (const std::filesystem::path& above : _made) {
            std::filesystem::remove(above, error);  // only if it is empty
        }
    }
    Draft(const Draft& other) = delete;
    Draft& operator=(const Draft& other) = delete;
    Draft(Draft&& other) = delete;
    Draft& operator=(Draft&& other) = delete;

    /// @return Where the copy goes until it is complete.
    [[nodiscard]] const std::filesystem::path& copy() const noexcept { return _copy; }

    /// @brief Gives the copy its name, @p folder.
    void keepAs(const std::filesystem::path& folder) {
        std::filesystem::rename(_copy, folder);
        _kept = true;
    }

  private:
    std::filesystem::path _copy;               ///< The copy being made.
    std::vector<std::filesystem::path> _made;  ///< The folders that did not exist, the deepest first.
    bool _kept{false};                         ///< Whether the copy got its name.
};
}  // namespace

std::string toLuauString(std::string_view text) {
    constexpr unsigned char kSpace = 0x20;
    constexpr unsigned char kDelete = 0x7F;
    std::string literal{'"'};
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (character == '"' || character == '\\') {
            literal += '\\';
            literal += character;
        } else if (byte < kSpace || byte == kDelete) {
            literal += std::format("\\{:03d}", byte);
        } else {
            literal += character;  // UTF-8 as it is
        }
    }
    return literal + '"';
}

std::string withWindowTitle(std::string_view project, std::string_view title) {
    const std::optional<Part> part = findTitle(project);
    if (!part) {
        throw exceptions::RuntimeError{
            std::format("The template's {} does not set {}", core::layout::kProjectFile, kTitleSetting)};
    }
    std::string named{project};
    named.replace(part->start, part->length, toLuauString(title));
    return named;
}

std::string folderNameOf(std::string_view title) {
    constexpr std::string_view kRefused = "<>:\"/\\|?*";
    constexpr unsigned char kSpace = 0x20;
    std::string name;
    for (const char character : title) {
        if (static_cast<unsigned char>(character) >= kSpace && !kRefused.contains(character)) {
            name += character;
        }
    }
    // Hidden with a dot in front, and Windows drops the dots and spaces at the end.
    const std::size_t first = name.find_first_not_of(" .");
    if (first == std::string::npos) {
        return {};
    }
    return name.substr(first, name.find_last_not_of(" .") - first + 1);
}

std::vector<std::string> listTemplates(const std::filesystem::path& templates) {
    std::vector<std::string> names;
    std::error_code error;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{templates, error}) {
        if (std::filesystem::is_regular_file(entry.path() / core::layout::kProjectFile, error)) {
            names.push_back(toText(entry.path().filename()));
        }
    }
    std::ranges::sort(names);
    return names;
}

std::filesystem::path makeNewGame(const NewGameRequest& request) {
    if (request.title.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw exceptions::RuntimeError{"The name of the game is empty"};
    }
    const std::filesystem::path from = findTemplate(request.templates, request.templateName);
    std::filesystem::path output = request.output;
    if (output.empty()) {
        const std::string folder = folderNameOf(request.title);
        if (folder.empty()) {
            throw exceptions::RuntimeError{
                std::format("No folder can be named after '{}': say which one to make", request.title)};
        }
        output = std::filesystem::path{std::u8string{folder.begin(), folder.end()}};
    }
    output = std::filesystem::absolute(output).lexically_normal();
    if (!output.has_filename()) {
        output = output.parent_path();  // given with a slash at the end
    }
    if (std::filesystem::exists(std::filesystem::symlink_status(output))) {
        throw exceptions::RuntimeError{std::format("'{}' exists already", toText(output))};
    }
    try {
        const std::string project = withWindowTitle(readText(from / core::layout::kProjectFile), request.title);
        Draft draft{output};
        std::filesystem::copy(from, draft.copy(), std::filesystem::copy_options::recursive);
        writeText(draft.copy() / core::layout::kProjectFile, project);
        draft.keepAs(output);
    } catch (const std::filesystem::filesystem_error& error) {
        throw exceptions::RuntimeError{std::format("Cannot make '{}': {}", toText(output), error.what())};
    }
    return output;
}
}  // namespace aylo::engine::project
