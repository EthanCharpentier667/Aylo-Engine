/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeGraph
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <string>
#include <vector>

#include "editor/Export.hpp"

namespace aylo::editor::graph {

/// @brief A box of a node graph: a state, a blend tree. Placed in graph units, which the view turns into pixels.
struct GraphNode {
    std::uint32_t id = 0;           ///< What the caller knows it by; unique in a graph.
    glm::vec2 position{0.0F};       ///< Its top-left corner, in graph units.
    glm::vec2 size{160.0F, 40.0F};  ///< Its size, in graph units.
    std::string label;              ///< The text drawn in it.
};

/// @brief An arrow from one node to another: a transition.
struct GraphLink {
    std::uint32_t from = 0;  ///< The id of the node it leaves.
    std::uint32_t to = 0;    ///< The id of the node it enters.

    [[nodiscard]] bool operator==(const GraphLink& other) const noexcept = default;
};

/// @brief Where the graph is seen from: a point of the graph at the panel's corner and how big a graph unit is.
struct GraphView {
    glm::vec2 corner{0.0F};  ///< Where the panel's top-left corner is, in screen pixels.
    glm::vec2 offset{0.0F};  ///< The graph point at that corner.
    float zoom = 1.0F;       ///< Pixels per graph unit.

    /// @return @p point of the graph on the screen.
    [[nodiscard]] AYLO_EDITOR_API glm::vec2 toScreen(glm::vec2 point) const noexcept;
    /// @return The graph point under @p pixel of the screen.
    [[nodiscard]] AYLO_EDITOR_API glm::vec2 toGraph(glm::vec2 pixel) const noexcept;
    /// @brief Zooms by @p factor, keeping the graph point under @p pixel where it is; the zoom stays within 0.2 and 3.
    AYLO_EDITOR_API void zoomAt(glm::vec2 pixel, float factor) noexcept;
};

/// @brief A segment of an arrow, from the border of one node to the border of another, in graph units.
struct Arrow {
    glm::vec2 start{0.0F};  ///< On the border of the node it leaves.
    glm::vec2 end{0.0F};    ///< On the border of the node it enters, where the head is.
};

/// @return The arrow of @p link between @p from and @p to: along the line between their centers, cut by their borders;
/// moved aside by @p aside graph units (square to it, to the right of its direction), so two arrows between the same
/// nodes in opposite directions do not lie on each other. A link from a node to itself has none.
[[nodiscard]] AYLO_EDITOR_API std::optional<Arrow> arrowBetween(const GraphNode& from, const GraphNode& to,
                                                                float aside = 0.0F);

/// @return The three corners of the head of @p arrow, @p size long: its tip first.
[[nodiscard]] AYLO_EDITOR_API std::array<glm::vec2, 3> arrowHead(const Arrow& arrow, float size);

/// @return The distance from @p point to the segment of @p arrow.
[[nodiscard]] AYLO_EDITOR_API float distanceTo(const Arrow& arrow, glm::vec2 point) noexcept;

/// @return The index in @p nodes of the topmost node (the last drawn) under @p point, in graph units.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::size_t> nodeAt(const std::vector<GraphNode>& nodes, glm::vec2 point);

/// @return The ids of the nodes that touch the box between @p first and @p second, in graph units.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::uint32_t> nodesIn(const std::vector<GraphNode>& nodes, glm::vec2 first,
                                                                 glm::vec2 second);

/// @return The arrows of @p links, in their order, for the nodes of @p nodes: none for a link naming a missing node.
/// Opposite links between the same two nodes are moved aside, each to its own right.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::optional<Arrow>> arrowsOf(const std::vector<GraphNode>& nodes,
                                                                         const std::vector<GraphLink>& links);

/// @return The index in @p links of the arrow within @p tolerance graph units of @p point, the nearest.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::size_t> linkAt(const std::vector<std::optional<Arrow>>& arrows,
                                                                glm::vec2 point, float tolerance);

/// @brief What the mouse and the keys did over the graph this frame, in screen pixels: what the widget reads from
/// ImGui, so tests can give it too.
struct GraphInput {
    glm::vec2 mouse{0.0F};       ///< Where the mouse is.
    bool hovered = false;        ///< Whether the mouse is over the graph's area (and no other window).
    bool leftClicked = false;    ///< The left button went down.
    bool doubleClicked = false;  ///< It went down a second time at once, with leftClicked.
    bool leftDown = false;       ///< The left button is down.
    bool leftReleased = false;   ///< The left button went up.
    bool rightClicked = false;   ///< The right button went down.
    bool middleDown = false;     ///< The middle button is down.
    glm::vec2 drag{0.0F};        ///< How far the mouse moved since the last frame.
    float wheel = 0.0F;          ///< The wheel's notches.
    bool additive = false;       ///< Shift or Ctrl (Cmd): a click adds to or takes from the selection.
    bool deletePressed = false;  ///< Delete or Backspace, while the graph has the focus.
};

/// @brief What the user asked the graph for this frame: the caller changes its data, the widget only remembers the
/// view and the selection.
struct GraphEvents {
    std::vector<std::uint32_t> moved;          ///< Nodes dragged: their new positions are in the nodes given.
    bool moveEnded = false;                    ///< A drag that moved nodes ended (an undo step).
    std::optional<GraphLink> connected;        ///< A new link asked for, from the node connecting to the one clicked.
    std::optional<std::uint32_t> opened;       ///< A double click on this node: show what it holds.
    std::vector<std::uint32_t> deletedNodes;   ///< Nodes to delete (Delete on the selection).
    std::vector<std::size_t> deletedLinks;     ///< Links to delete, by index.
    std::optional<std::uint32_t> contextNode;  ///< A right click on this node: open its menu.
    std::optional<std::size_t> contextLink;    ///< A right click on this link.
    std::optional<glm::vec2> contextCanvas;    ///< A right click on nothing, at this graph point.
    bool selectionChanged = false;             ///< The selection is not what it was.
};

/// @brief The state of a node graph widget between frames: its view, its selection, the gesture under way.
/// @details The caller owns the nodes and the links; update() reads them, moves dragged nodes in them, and says what
/// else was asked in GraphEvents. Every operation is linear in the nodes and links, so a graph of hundreds stays fluid.
class AYLO_EDITOR_API NodeGraph {
  public:
    /// @brief What the mouse is doing.
    enum class Gesture : std::uint8_t {
        kNone,
        kMoving,      ///< Dragging the selected nodes.
        kBoxing,      ///< Drawing a box to select the nodes it touches.
        kPanning,     ///< Moving the view (middle button, or left on nothing with Alt... the caller decides).
        kConnecting,  ///< A link follows the mouse from a node, until a click on another.
    };

    /// @return Where the graph is seen from, to change.
    [[nodiscard]] GraphView& view() noexcept { return _view; }
    /// @return Where the graph is seen from.
    [[nodiscard]] const GraphView& view() const noexcept { return _view; }

    /// @brief Reads @p input over @p nodes and @p links; moves the dragged nodes in @p nodes.
    GraphEvents update(std::vector<GraphNode>& nodes, const std::vector<GraphLink>& links, const GraphInput& input);

    /// @brief Starts a link from the node @p from (a menu's "Make transition"): the next click on a node ends it there,
    /// a click on nothing or a right click drops it.
    void beginConnect(std::uint32_t from);

    /// @return The node selected (the one an inspector shows), if one is.
    [[nodiscard]] std::optional<std::uint32_t> focusedNode() const noexcept;
    /// @return The link selected, by index, if one is.
    [[nodiscard]] std::optional<std::size_t> focusedLink() const noexcept { return _link; }
    /// @return Whether the node @p id is selected.
    [[nodiscard]] bool isSelected(std::uint32_t id) const noexcept;
    /// @return The selected nodes, the focused one first.
    [[nodiscard]] const std::vector<std::uint32_t>& selection() const noexcept { return _nodes; }
    /// @brief Selects the node @p id alone (none: nothing).
    void select(std::optional<std::uint32_t> id);
    /// @brief Selects the link @p index alone.
    void selectLink(std::size_t index);
    /// @return The gesture under way.
    [[nodiscard]] Gesture gesture() const noexcept { return _gesture; }
    /// @return The box being drawn, in graph units (its two corners), while boxing.
    [[nodiscard]] std::optional<std::array<glm::vec2, 2>> box() const;
    /// @return The node a link is being made from, while connecting.
    [[nodiscard]] std::optional<std::uint32_t> connectingFrom() const noexcept;
    /// @brief Frames @p nodes in a panel @p size pixels big.
    void frame(const std::vector<GraphNode>& nodes, glm::vec2 size);

  private:
    /// @return Whether the middle button pans the view (then nothing else happens this frame).
    bool pan(const GraphInput& input);
    /// @brief Drags the selected nodes, or ends the drag.
    void moveSelection(std::vector<GraphNode>& nodes, const GraphInput& input, GraphEvents& events);
    /// @brief Follows the box, and selects what it touches once let go.
    void endBox(const std::vector<GraphNode>& nodes, const GraphInput& input, GraphEvents& events);
    /// @brief Reports the selection deleted, and clears it.
    void deleteSelection(GraphEvents& events);
    /// @brief A button went down over the graph.
    void press(std::vector<GraphNode>& nodes, const std::vector<GraphLink>& links, const GraphInput& input,
               GraphEvents& events);
    /// @brief A right click on @p node, else @p link, else the canvas at @p at.
    void pressRight(std::optional<std::uint32_t> node, std::optional<std::size_t> link, glm::vec2 at,
                    GraphEvents& events);
    /// @brief A left click on the node @p id.
    void pressNode(std::uint32_t id, bool additive, GraphEvents& events);

    GraphView _view;  ///< Where the graph is seen from.

    std::vector<std::uint32_t> _nodes;  ///< The selected nodes, the focused one first.
    std::optional<std::size_t> _link;   ///< The selected link.
    Gesture _gesture{Gesture::kNone};   ///< What the mouse is doing.
    glm::vec2 _boxStart{0.0F};          ///< Where the box started, in graph units.
    glm::vec2 _boxEnd{0.0F};            ///< Where it ends now.
    std::uint32_t _connectFrom = 0;     ///< The node a link is made from.
    bool _dragged = false;              ///< Whether the nodes being moved have moved yet.
};

}  // namespace aylo::editor::graph
