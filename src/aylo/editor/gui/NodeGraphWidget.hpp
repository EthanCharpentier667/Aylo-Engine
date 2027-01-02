/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeGraphWidget
*/

#pragma once

#include <span>
#include <vector>

#include "editor/Export.hpp"
#include "editor/graph/NodeGraph.hpp"
#include "editor/gui/Theme.hpp"

namespace aylo::editor::gui {

/// @brief How one node looks, beyond its label.
struct NodeLook {
    Tone tone{Tone::kInfo};   ///< Its color: an entry state, the state playing, a blend tree...
    bool highlighted{false};  ///< Drawn brighter, with a thick border: the state playing now.
    float progress{-1.0F};    ///< 0 to 1: a bar along its bottom (how far its clip is); below 0: none.
};

/// @brief How one link looks.
struct LinkLook {
    Tone tone{Tone::kMuted};  ///< Its color.
    bool highlighted{false};  ///< Drawn thick: the transition under way.
};

/// @brief Draws the node graph @p graph over the rest of the current window's content and reads the mouse and keys
/// over it: pan with the middle button, zoom with the wheel, click to select (Shift or Ctrl to add), drag a box, drag
/// the selected nodes, Delete; a double click opens a node; a right click reports a menu to open; a link being made
/// follows the mouse.
/// @param looks One per node, in the order of @p nodes; missing ones look plain.
/// @param linkLooks One per link, in the order of @p links.
/// @return What the user asked: the caller changes its data and opens the menus.
AYLO_EDITOR_API graph::GraphEvents drawNodeGraph(const char* id, graph::NodeGraph& graph,
                                                 std::vector<graph::GraphNode>& nodes,
                                                 const std::vector<graph::GraphLink>& links,
                                                 std::span<const NodeLook> looks = {},
                                                 std::span<const LinkLook> linkLooks = {});

}  // namespace aylo::editor::gui
