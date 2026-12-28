/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ProjectPanelState
*/

#pragma once

#include <array>
#include <string>
#include <vector>

#include "editor/project/ProjectDraft.hpp"
#include "editor/project/SettingsCatalog.hpp"

namespace aylo::editor::project {

/// @brief What the Project settings window remembers. It outlives the App: applying the settings rebuilds it.
struct ProjectPanelState {
    bool isOpen{false};                         ///< Whether the window is shown.
    SettingsPage page{SettingsPage::kPlugins};  ///< The page it shows.
    ProjectDraft draft;                         ///< The file, with what was changed in it.
    std::string message;                        ///< What the last Apply said; "": nothing went wrong.
    std::array<char, 64> pluginFilter{};        ///< What the list of plugins keeps: a part of a name or of its use.
    std::vector<std::string> scenes;            ///< The scenes of the assets, read when their list opens.
    std::vector<std::string> installedEditors;  ///< The text editors found, read when their list opens.
};

}  // namespace aylo::editor::project
