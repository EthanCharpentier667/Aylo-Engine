/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TextEditor
*/

#include "TextEditor.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "editor/process/CommandLine.hpp"
#include "editor/process/Detached.hpp"

namespace aylo::editor::shell {
namespace {
constexpr std::string_view kSystem = "system";  ///< The program the system opens a text with.

/// @brief Where a text editor is on each system.
struct Places {
    std::string_view command;  ///< Its command, on the PATH.
    std::string_view mac;      ///< Its application, for `open -a`.
    std::string_view windows;  ///< Its program, in a folder of programs (kProgramFolders).
};

/// @brief A text editor and where it is.
struct KnownEditor {
    TextEditorInfo info;
    Places places;
};

constexpr std::array kEditors{
    KnownEditor{.info = {.name = "vscode", .label = "Visual Studio Code"},
                .places = {.command = "code", .mac = "Visual Studio Code", .windows = "Microsoft VS Code/Code.exe"}},
    KnownEditor{.info = {.name = "vscodium", .label = "VSCodium"},
                .places = {.command = "codium", .mac = "VSCodium", .windows = "VSCodium/VSCodium.exe"}},
    KnownEditor{.info = {.name = "cursor", .label = "Cursor"},
                .places = {.command = "cursor", .mac = "Cursor", .windows = "cursor/Cursor.exe"}},
    KnownEditor{.info = {.name = "zed", .label = "Zed"},
                .places = {.command = "zed", .mac = "Zed", .windows = "Zed/Zed.exe"}},
    KnownEditor{.info = {.name = "sublime", .label = "Sublime Text"},
                .places = {.command = "subl", .mac = "Sublime Text", .windows = "Sublime Text/sublime_text.exe"}},
    KnownEditor{.info = {.name = "notepad++", .label = "Notepad++"},
                .places = {.command = "notepad++", .mac = "", .windows = "Notepad++/notepad++.exe"}},
    KnownEditor{.info = {.name = kSystem, .label = "The system's own"}, .places = {}},
};

constexpr auto kInfos = [] {
    std::array<TextEditorInfo, kEditors.size()> infos{};
    std::ranges::transform(kEditors, infos.begin(), &KnownEditor::info);
    return infos;
}();

/// @return The value of the environment variable @p name; "" if there is none.
std::string environment(const char* name) {
    // NOLINTNEXTLINE(concurrency-mt-unsafe): read on the main thread
    const char* value = std::getenv(name);
    return value != nullptr ? value : "";
}

/// @return @p text, in UTF-8, as a path.
std::filesystem::path toPath(std::string_view text) {
    return std::filesystem::path{std::u8string{text.begin(), text.end()}};
}

/// @return @p path in UTF-8.
std::string toText(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

#ifdef _WIN32
constexpr char kPathSeparator = ';';
/// The environment variables of the folders programs are installed in, and where in them.
constexpr std::array<std::pair<const char*, std::string_view>, 4> kProgramFolders{{
    {"LOCALAPPDATA", "Programs"},
    {"ProgramW6432", ""},
    {"ProgramFiles", ""},
    {"ProgramFiles(x86)", ""},
}};
constexpr std::array<std::string_view, 4> kProgramEndings{"", ".exe", ".cmd", ".bat"};
#else
constexpr char kPathSeparator = ':';
constexpr std::array<std::string_view, 1> kProgramEndings{""};
#endif

/// @return The file of @p program: itself if it is a path that exists, else the one the PATH has.
std::optional<std::filesystem::path> findProgram(std::string_view program) {
    std::error_code error;
    if (program.empty()) {
        return std::nullopt;
    }
    const auto complete = [&](const std::filesystem::path& start) -> std::optional<std::filesystem::path> {
        for (const std::string_view ending : kProgramEndings) {
            std::filesystem::path file = start;
            file += ending;
            // Windows has no permission to run: the `code` without an ending there is a script of another system.
            const bool isScript = kProgramEndings.size() > 1 && !file.has_extension();
            if (!isScript && std::filesystem::is_regular_file(file, error)) {
                return file;
            }
        }
        return std::nullopt;
    };
    if (toPath(program).has_parent_path()) {
        return complete(toPath(program));
    }
    const std::string path = environment("PATH");
    std::string_view rest = path;
    while (!rest.empty()) {
        const std::size_t cut = std::min(rest.find(kPathSeparator), rest.size());
        if (cut > 0) {
            if (auto found = complete(std::filesystem::path{rest.substr(0, cut)} / toPath(program))) {
                return found;
            }
        }
        rest.remove_prefix(std::min(cut + 1, rest.size()));
    }
    return std::nullopt;
}

/// @return The program of @p places on this system, and what goes before the file; nothing if it is not installed.
std::optional<process::Command> findInstalled(const Places& places) {
#ifdef __APPLE__
    std::error_code error;
    for (const std::filesystem::path& folder :
         {std::filesystem::path{"/Applications"}, toPath(environment("HOME")) / "Applications"}) {
        const std::string application{places.mac};
        if (!application.empty() && std::filesystem::is_directory(folder / (application + ".app"), error)) {
            return process::Command{.program = "/usr/bin/open", .args = {"-a", application}};
        }
    }
#elifdef _WIN32
    // The program itself: its command is a script that starts others, which takes seconds.
    std::error_code error;
    for (const auto& [variable, inside] : kProgramFolders) {
        const std::string folder = environment(variable);
        const std::filesystem::path file = std::filesystem::path{folder} / toPath(inside) / toPath(places.windows);
        if (!folder.empty() && std::filesystem::is_regular_file(file, error)) {
            return process::Command{.program = file};
        }
    }
#endif
    std::optional<std::filesystem::path> program = findProgram(places.command);
    if (!program) {
        return std::nullopt;
    }
#ifdef _WIN32
    // Installed elsewhere: the command is in the `bin` of the program's folder.
    const std::filesystem::path behind = program->parent_path().parent_path() / toPath(places.windows).filename();
    if (std::filesystem::is_regular_file(behind, error)) {
        return process::Command{.program = behind};
    }
#endif
    return process::Command{.program = *std::move(program)};
}

/// @return What the system opens a text with.
std::optional<process::Command> findSystemEditor() {
#ifdef __APPLE__
    return process::Command{.program = "/usr/bin/open", .args = {"-t"}};
#elifdef _WIN32
    return process::Command{.program = "notepad.exe"};
#else
    auto program = findProgram("xdg-open");
    return program ? std::optional{process::Command{.program = *std::move(program)}} : std::nullopt;
#endif
}

/// @return What runs @p editor; nothing if it is not installed.
std::optional<process::Command> findEditor(std::string_view editor) {
    if (editor == kSystem) {
        return findSystemEditor();
    }
    // By its name, or its command alone, which is found where the program is.
    const std::span<const KnownEditor> known{kEditors};
    const auto found = std::ranges::find_if(known, [&](const KnownEditor& candidate) {
        return candidate.info.name == editor || (!editor.empty() && candidate.places.command == editor);
    });
    if (found != known.end()) {
        return findInstalled(found->places);
    }
    std::vector<std::string> words = process::splitCommand(editor);
    auto program = words.empty() ? std::nullopt : findProgram(words.front());
    if (!program) {
        return std::nullopt;
    }
    words.erase(words.begin());
    return process::Command{.program = *std::move(program), .args = std::move(words)};
}
}  // namespace

std::span<const TextEditorInfo> getTextEditors() noexcept { return kInfos; }

std::optional<process::Command> findTextEditor(std::string_view editor, const std::filesystem::path& file) {
    std::optional<process::Command> command = findEditor(editor);
    if (command) {
        command->args.push_back(toText(file));
    }
    return command;
}

std::string defaultTextEditor() {
    for (const TextEditorInfo& editor : getTextEditors()) {
        if (findEditor(editor.name)) {
            return std::string{editor.name};
        }
    }
    return std::string{kSystem};
}

bool openInTextEditor(std::string_view editor, const std::filesystem::path& file) {
    const std::optional<process::Command> command = findTextEditor(editor, file);
    return command && process::launchDetached(*command);
}

}  // namespace aylo::editor::shell
