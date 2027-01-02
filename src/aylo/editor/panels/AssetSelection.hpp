/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** AssetSelection
*/

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aylo::editor::panels {

/// @brief The files and folders selected in the Assets panel, as a file explorer does it: a click takes one, with Ctrl
/// it adds or removes one, with Shift it takes all from the last one clicked to this one. No ImGui: tests drive it.
class AssetSelection {
  public:
    /// @brief What a click does to what is selected.
    enum class Click : std::uint8_t {
        kAlone,   ///< Takes the one clicked, and only it.
        kToggle,  ///< Adds it, or removes it.
        kExtend,  ///< Takes those from the last one clicked alone or added to it.
    };

    /// @brief The button went down on @p path, one of @p shown, the paths in the order they are drawn.
    /// @return Whether it is done; false: @p path is one of several selected, which stay so in case they are dragged.
    /// Let go where it was, it is taken alone (selectOnly()).
    bool press(std::span<const std::string> shown, const std::string& path, Click click) {
        const auto from = std::ranges::find(shown, _anchor);
        const auto to = std::ranges::find(shown, path);
        if (click == Click::kExtend && from != shown.end() && to != shown.end()) {
            const auto [first, last] = std::ranges::minmax({from, to});
            _paths.assign(first, std::next(last));
            return true;  // the anchor stays: another Shift+click starts from it too
        }
        if (click == Click::kToggle) {
            _anchor = path;
            if (std::erase(_paths, path) == 0) {
                _paths.push_back(path);
            }
            return true;
        }
        if (_paths.size() > 1 && contains(path)) {
            return false;
        }
        selectOnly(path);
        return true;
    }

    /// @brief Selects @p path and nothing else.
    void selectOnly(std::string path) {
        _anchor = path;
        _paths = {std::move(path)};
    }

    /// @brief Selects every one of @p shown.
    void selectAll(std::span<const std::string> shown) { _paths.assign(shown.begin(), shown.end()); }

    /// @brief Selects nothing.
    void clear() {
        _paths.clear();
        _anchor.clear();
    }

    /// @brief Forgets what is not in @p shown any more: deleted, moved, or in another folder.
    void keepOnly(std::span<const std::string> shown) {
        std::erase_if(_paths,
                      [shown](const std::string& path) { return std::ranges::find(shown, path) == shown.end(); });
    }

    /// @brief Gives each path the one @p renamed says it has now.
    void rename(const std::function<std::string(const std::string&)>& renamed) {
        std::ranges::transform(_paths, _paths.begin(), renamed);
        _anchor = renamed(_anchor);
    }

    /// @return Whether @p path is selected.
    [[nodiscard]] bool contains(std::string_view path) const { return std::ranges::find(_paths, path) != _paths.end(); }

    /// @return The paths selected.
    [[nodiscard]] const std::vector<std::string>& getPaths() const noexcept { return _paths; }

  private:
    std::vector<std::string> _paths;  ///< What is selected.
    std::string _anchor;              ///< The last one clicked alone or with Ctrl, where a Shift+click starts.
};

}  // namespace aylo::editor::panels
