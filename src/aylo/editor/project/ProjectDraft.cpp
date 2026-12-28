/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ProjectDraft
*/

#include "ProjectDraft.hpp"

#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "editor/project/ProjectText.hpp"

namespace aylo::editor::project {
namespace {
/// @return The text of @p file, as it is; "" if it cannot be read.
std::string readText(const std::filesystem::path& file) {
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}
}  // namespace

void ProjectDraft::follow(const std::filesystem::path& file) {
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(file, error);
    if (file == _file && (error || written == _at)) {
        return;
    }
    const bool isOther = file != _file;
    _file = file;
    _at = written;
    if (isOther || !isChanged()) {
        revert();
    } else {
        _isStale = readText(file) != _read;
    }
}

ProjectText& ProjectDraft::text() noexcept { return _text; }

const ProjectText& ProjectDraft::text() const noexcept { return _text; }

bool ProjectDraft::isChanged() const noexcept { return _text.getText() != _read; }

bool ProjectDraft::isStale() const noexcept { return _isStale; }

std::vector<std::string> ProjectDraft::getRemovedPlugins() const {
    std::vector<std::string> removed = ProjectText{_read}.getPlugins();
    std::erase_if(removed, [&](const std::string& plugin) { return _text.isListed(plugin) != PluginListed::kNo; });
    return removed;
}

std::expected<void, std::string> ProjectDraft::apply() {
    const std::string name = _file.filename().string();
    if (readText(_file) != _read) {
        _isStale = true;
        return std::unexpected{std::format("{} changed outside of the editor: revert to read it again", name)};
    }
    std::ofstream stream{_file, std::ios::binary | std::ios::trunc};
    stream << _text.getText();
    stream.close();
    if (!stream) {
        return std::unexpected{std::format("Could not write {}", name)};
    }
    _read = _text.getText();
    std::error_code error;
    _at = std::filesystem::last_write_time(_file, error);
    return {};
}

void ProjectDraft::revert() {
    _read = readText(_file);
    _text = ProjectText{_read};
    _isStale = false;
}

}  // namespace aylo::editor::project
