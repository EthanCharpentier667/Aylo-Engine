/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeGraph
*/

#include "NodeGraph.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace aylo::editor::graph {

namespace {
constexpr float kMinZoom = 0.2F;        ///< The farthest the view goes.
constexpr float kMaxZoom = 3.0F;        ///< The closest.
constexpr float kZoomStep = 1.15F;      ///< One notch of the wheel.
constexpr float kLinkTolerance = 6.0F;  ///< How near a click picks an arrow, in pixels.
constexpr float kOppositeAside = 8.0F;  ///< How far apart two opposite arrows are, in graph units.
constexpr float kFrameMargin = 40.0F;   ///< Pixels around the nodes a frame keeps.
constexpr float kEpsilon = 1e-5F;       ///< Below this, a length is none.

/// @return The center of @p node.
glm::vec2 centerOf(const GraphNode& node) { return node.position + (node.size * 0.5F); }

/// @return Where the ray from the center of @p node along the unit @p direction leaves its box.
glm::vec2 borderOf(const GraphNode& node, glm::vec2 center, glm::vec2 direction) {
    const glm::vec2 half = node.size * 0.5F;
    const float alongX =
        std::abs(direction.x) > kEpsilon ? half.x / std::abs(direction.x) : std::numeric_limits<float>::max();
    const float alongY =
        std::abs(direction.y) > kEpsilon ? half.y / std::abs(direction.y) : std::numeric_limits<float>::max();
    return center + (direction * std::min(alongX, alongY));
}

/// @return The index of the node @p id in @p nodes.
std::optional<std::size_t> indexOf(const std::vector<GraphNode>& nodes, std::uint32_t id) {
    const auto found = std::ranges::find(nodes, id, &GraphNode::id);
    return found != nodes.end() ? std::optional{static_cast<std::size_t>(found - nodes.begin())} : std::nullopt;
}
}  // namespace

glm::vec2 GraphView::toScreen(glm::vec2 point) const noexcept { return corner + ((point - offset) * zoom); }

glm::vec2 GraphView::toGraph(glm::vec2 pixel) const noexcept { return offset + ((pixel - corner) / zoom); }

void GraphView::zoomAt(glm::vec2 pixel, float factor) noexcept {
    const glm::vec2 under = toGraph(pixel);
    zoom = std::clamp(zoom * factor, kMinZoom, kMaxZoom);
    offset = under - ((pixel - corner) / zoom);
}

std::optional<Arrow> arrowBetween(const GraphNode& from, const GraphNode& to, float aside) {
    const glm::vec2 start = centerOf(from);
    const glm::vec2 end = centerOf(to);
    const glm::vec2 line = end - start;
    if (from.id == to.id || glm::length(line) < kEpsilon) {
        return std::nullopt;
    }
    const glm::vec2 direction = glm::normalize(line);
    const glm::vec2 right{-direction.y, direction.x};
    const glm::vec2 shift = right * aside;
    return Arrow{.start = borderOf(from, start, direction) + shift, .end = borderOf(to, end, -direction) + shift};
}

std::array<glm::vec2, 3> arrowHead(const Arrow& arrow, float size) {
    const glm::vec2 line = arrow.end - arrow.start;
    const glm::vec2 direction = glm::length(line) > kEpsilon ? glm::normalize(line) : glm::vec2{1.0F, 0.0F};
    const glm::vec2 right{-direction.y, direction.x};
    const glm::vec2 base = arrow.end - (direction * size);
    return {arrow.end, base + (right * (size * 0.5F)), base - (right * (size * 0.5F))};
}

float distanceTo(const Arrow& arrow, glm::vec2 point) noexcept {
    const glm::vec2 line = arrow.end - arrow.start;
    const float length = glm::dot(line, line);
    const float along = length > kEpsilon ? std::clamp(glm::dot(point - arrow.start, line) / length, 0.0F, 1.0F) : 0.0F;
    return glm::distance(point, arrow.start + (line * along));
}

std::optional<std::size_t> nodeAt(const std::vector<GraphNode>& nodes, glm::vec2 point) {
    for (std::size_t index = nodes.size(); index-- > 0;) {
        const GraphNode& node = nodes.at(index);
        const glm::vec2 far = node.position + node.size;
        if (point.x >= node.position.x && point.y >= node.position.y && point.x <= far.x && point.y <= far.y) {
            return index;
        }
    }
    return std::nullopt;
}

std::vector<std::uint32_t> nodesIn(const std::vector<GraphNode>& nodes, glm::vec2 first, glm::vec2 second) {
    const glm::vec2 low = glm::min(first, second);
    const glm::vec2 high = glm::max(first, second);
    std::vector<std::uint32_t> inside;
    for (const GraphNode& node : nodes) {
        const glm::vec2 far = node.position + node.size;
        if (node.position.x <= high.x && far.x >= low.x && node.position.y <= high.y && far.y >= low.y) {
            inside.push_back(node.id);
        }
    }
    return inside;
}

std::vector<std::optional<Arrow>> arrowsOf(const std::vector<GraphNode>& nodes, const std::vector<GraphLink>& links) {
    std::vector<std::optional<Arrow>> arrows;
    arrows.reserve(links.size());
    for (const GraphLink& link : links) {
        const std::optional<std::size_t> from = indexOf(nodes, link.from);
        const std::optional<std::size_t> to = indexOf(nodes, link.to);
        if (!from || !to) {
            arrows.emplace_back();
            continue;
        }
        const bool opposite = std::ranges::contains(links, GraphLink{.from = link.to, .to = link.from});
        arrows.push_back(arrowBetween(nodes.at(*from), nodes.at(*to), opposite ? kOppositeAside : 0.0F));
    }
    return arrows;
}

std::optional<std::size_t> linkAt(const std::vector<std::optional<Arrow>>& arrows, glm::vec2 point, float tolerance) {
    std::optional<std::size_t> nearest;
    float best = tolerance;
    for (std::size_t index = 0; index < arrows.size(); ++index) {
        if (const std::optional<Arrow>& arrow = arrows.at(index)) {
            const float distance = distanceTo(*arrow, point);
            if (distance <= best) {
                best = distance;
                nearest = index;
            }
        }
    }
    return nearest;
}

GraphEvents NodeGraph::update(std::vector<GraphNode>& nodes, const std::vector<GraphLink>& links,
                              const GraphInput& input) {
    GraphEvents events;
    if (input.hovered && input.wheel != 0.0F) {
        _view.zoomAt(input.mouse, std::pow(kZoomStep, input.wheel));
    }
    if (pan(input)) {
        return events;
    }
    if (_gesture == Gesture::kMoving) {
        moveSelection(nodes, input, events);
        return events;
    }
    if (_gesture == Gesture::kBoxing) {
        endBox(nodes, input, events);
        return events;
    }
    if (input.hovered && (input.leftClicked || input.rightClicked)) {
        press(nodes, links, input, events);
    }
    if (input.deletePressed && _gesture == Gesture::kNone) {
        deleteSelection(events);
    }
    return events;
}

bool NodeGraph::pan(const GraphInput& input) {
    if (input.middleDown && (input.hovered || _gesture == Gesture::kPanning)) {
        _gesture = Gesture::kPanning;
        _view.offset -= input.drag / _view.zoom;
        return true;
    }
    if (_gesture == Gesture::kPanning) {
        _gesture = Gesture::kNone;
    }
    return false;
}

void NodeGraph::moveSelection(std::vector<GraphNode>& nodes, const GraphInput& input, GraphEvents& events) {
    if (!input.leftDown) {
        _gesture = Gesture::kNone;
        events.moveEnded = std::exchange(_dragged, false);
        return;
    }
    const glm::vec2 step = input.drag / _view.zoom;
    if (step == glm::vec2{0.0F}) {
        return;
    }
    _dragged = true;
    for (GraphNode& node : nodes) {
        if (isSelected(node.id)) {
            node.position += step;
            events.moved.push_back(node.id);
        }
    }
}

void NodeGraph::endBox(const std::vector<GraphNode>& nodes, const GraphInput& input, GraphEvents& events) {
    _boxEnd = _view.toGraph(input.mouse);
    if (input.leftDown) {
        return;
    }
    std::vector<std::uint32_t> boxed = nodesIn(nodes, _boxStart, _boxEnd);
    if (input.additive) {
        for (const std::uint32_t id : boxed) {
            if (!isSelected(id)) {
                _nodes.push_back(id);
            }
        }
    } else {
        _nodes = std::move(boxed);
        _link.reset();
    }
    _gesture = Gesture::kNone;
    events.selectionChanged = true;
}

void NodeGraph::deleteSelection(GraphEvents& events) {
    events.deletedNodes = _nodes;
    if (_link) {
        events.deletedLinks.push_back(*_link);
    }
    if (!_nodes.empty() || _link) {
        _nodes.clear();
        _link.reset();
        events.selectionChanged = true;
    }
}

void NodeGraph::pressRight(std::optional<std::uint32_t> node, std::optional<std::size_t> link, glm::vec2 at,
                           GraphEvents& events) {
    if (node) {
        if (!isSelected(*node)) {
            select(node);
            events.selectionChanged = true;
        }
        events.contextNode = node;
    } else if (link) {
        selectLink(*link);
        events.selectionChanged = true;
        events.contextLink = link;
    } else {
        events.contextCanvas = at;
    }
}

void NodeGraph::pressNode(std::uint32_t id, bool additive, GraphEvents& events) {
    if (additive) {
        if (isSelected(id)) {
            std::erase(_nodes, id);
        } else {
            _nodes.insert(_nodes.begin(), id);
        }
    } else {
        // A click on a selected node focuses it, keeping the others for a drag; on another, selects it alone.
        if (!isSelected(id)) {
            _nodes.clear();
        }
        std::erase(_nodes, id);
        _nodes.insert(_nodes.begin(), id);
    }
    _link.reset();
    events.selectionChanged = true;
    _gesture = isSelected(id) ? Gesture::kMoving : Gesture::kNone;
}

void NodeGraph::press(std::vector<GraphNode>& nodes, const std::vector<GraphLink>& links, const GraphInput& input,
                      GraphEvents& events) {
    const glm::vec2 at = _view.toGraph(input.mouse);
    const std::optional<std::size_t> index = nodeAt(nodes, at);
    const std::optional<std::uint32_t> node = index ? std::optional{nodes.at(*index).id} : std::nullopt;
    if (_gesture == Gesture::kConnecting) {
        _gesture = Gesture::kNone;
        if (input.leftClicked && node && *node != _connectFrom) {
            events.connected = GraphLink{.from = _connectFrom, .to = *node};
        }
        return;
    }
    const std::optional<std::size_t> link =
        node ? std::nullopt : linkAt(arrowsOf(nodes, links), at, kLinkTolerance / _view.zoom);
    if (input.rightClicked) {
        pressRight(node, link, at, events);
    } else if (node && input.doubleClicked && !input.additive) {
        select(node);
        events.selectionChanged = true;
        events.opened = node;
        _gesture = Gesture::kNone;
    } else if (node) {
        pressNode(*node, input.additive, events);
    } else if (link) {
        selectLink(*link);
        events.selectionChanged = true;
    } else {
        if (!input.additive && (!_nodes.empty() || _link)) {
            _nodes.clear();
            _link.reset();
            events.selectionChanged = true;
        }
        _gesture = Gesture::kBoxing;
        _boxStart = at;
        _boxEnd = at;
    }
}

void NodeGraph::beginConnect(std::uint32_t from) {
    _gesture = Gesture::kConnecting;
    _connectFrom = from;
}

std::optional<std::uint32_t> NodeGraph::focusedNode() const noexcept {
    return _nodes.empty() ? std::nullopt : std::optional{_nodes.front()};
}

bool NodeGraph::isSelected(std::uint32_t id) const noexcept { return std::ranges::contains(_nodes, id); }

void NodeGraph::select(std::optional<std::uint32_t> id) {
    _nodes.clear();
    _link.reset();
    if (id) {
        _nodes.push_back(*id);
    }
}

void NodeGraph::selectLink(std::size_t index) {
    _nodes.clear();
    _link = index;
}

std::optional<std::array<glm::vec2, 2>> NodeGraph::box() const {
    return _gesture == Gesture::kBoxing ? std::optional{std::array{_boxStart, _boxEnd}} : std::nullopt;
}

std::optional<std::uint32_t> NodeGraph::connectingFrom() const noexcept {
    return _gesture == Gesture::kConnecting ? std::optional{_connectFrom} : std::nullopt;
}

void NodeGraph::frame(const std::vector<GraphNode>& nodes, glm::vec2 size) {
    if (nodes.empty()) {
        _view.offset = glm::vec2{0.0F};
        _view.zoom = 1.0F;
        return;
    }
    glm::vec2 low{std::numeric_limits<float>::max()};
    glm::vec2 high{std::numeric_limits<float>::lowest()};
    for (const GraphNode& node : nodes) {
        low = glm::min(low, node.position);
        high = glm::max(high, node.position + node.size);
    }
    const glm::vec2 room = glm::max(size - glm::vec2{2.0F * kFrameMargin}, glm::vec2{1.0F});
    const glm::vec2 extent = glm::max(high - low, glm::vec2{1.0F});
    _view.zoom = std::clamp(std::min(room.x / extent.x, room.y / extent.y), kMinZoom, 1.0F);
    _view.offset = ((low + high) * 0.5F) - ((size * 0.5F) / _view.zoom);
}

}  // namespace aylo::editor::graph
