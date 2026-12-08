/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Gizmo
*/

#include "editor/scene/Gizmo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <span>

#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {
namespace {
constexpr float kTurnPerPixel = 0.01F;  ///< Radians a pixel of drag turns.
constexpr float kMinScale = 0.01F;      ///< The smallest scale a drag leaves.

/// @return The distance from @p point to the segment @p from - @p to.
float distanceToSegment(glm::vec2 point, glm::vec2 from, glm::vec2 to) {
    const glm::vec2 along = to - from;
    const float length = glm::dot(along, along);
    const float share = length > 0.0F ? std::clamp(glm::dot(point - from, along) / length, 0.0F, 1.0F) : 0.0F;
    return glm::length(point - (from + (along * share)));
}

/// @return The world axis @p axis (0 X, 1 Y, 2 Z).
glm::vec3 axisOf(std::uint8_t axis) {
    switch (axis) {
        case 0:
            return {1.0F, 0.0F, 0.0F};
        case 1:
            return {0.0F, 1.0F, 0.0F};
        default:
            return {0.0F, 0.0F, 1.0F};
    }
}

/// @return The component @p axis of @p value (0 X, 1 Y, else Z).
float& componentOf(glm::vec3& value, std::uint8_t axis) {
    if (axis == 0) {
        return value.x;
    }
    return axis == 1 ? value.y : value.z;
}

/// @return The component @p axis of @p value (0 X, else Y).
float& componentOf(glm::vec2& value, std::uint8_t axis) { return axis == 0 ? value.x : value.y; }

/// @return How far along the handle, in handle lengths, a mouse move of @p mouse goes; and across it, in pixels.
glm::vec2 along(const GizmoHandle& handle, glm::vec2 mouse) {
    const glm::vec2 screen = handle.to - handle.from;
    const float length = glm::length(screen);
    if (!(length > 0.0F)) {
        return glm::vec2{0.0F};
    }
    const glm::vec2 unit = screen / length;
    return {glm::dot(mouse, unit) / length, (unit.x * mouse.y) - (unit.y * mouse.x)};
}
}  // namespace

std::optional<std::uint8_t> hitGizmo(std::span<const GizmoHandle> handles, glm::vec2 mouse, float tolerance) {
    std::optional<std::uint8_t> best;
    float nearest = tolerance;
    for (const GizmoHandle& handle : handles) {
        const float distance = distanceToSegment(mouse, handle.from, handle.to);
        if (distance <= nearest) {
            nearest = distance;
            best = handle.axis;
        }
    }
    return best;
}

plugins::transform::Transform3D dragGizmo(GizmoTool tool, const GizmoHandle& handle,
                                          const plugins::transform::Transform3D& start, glm::vec2 mouse) {
    plugins::transform::Transform3D result = start;
    const glm::vec2 moved = along(handle, mouse);
    const glm::vec3 axis = axisOf(handle.axis);
    switch (tool) {
        case GizmoTool::kMove:
            result.position += axis * (moved.x * handle.worldLength);
            break;
        case GizmoTool::kRotate: {
            const glm::quat turn = glm::angleAxis(moved.y * kTurnPerPixel, axis);
            const glm::quat from{start.rotation.w, start.rotation.x, start.rotation.y, start.rotation.z};
            const glm::quat to = glm::normalize(turn * from);
            result.rotation = {to.x, to.y, to.z, to.w};
            break;
        }
        case GizmoTool::kScale: {
            glm::vec3 from = start.scale;
            componentOf(result.scale, handle.axis) =
                std::max(kMinScale, componentOf(from, handle.axis) * (1.0F + moved.x));
            break;
        }
    }
    return result;
}

plugins::transform::Transform2D dragGizmo2D(GizmoTool tool, const GizmoHandle& handle,
                                            const plugins::transform::Transform2D& start, glm::vec2 mouse) {
    plugins::transform::Transform2D result = start;
    const glm::vec2 moved = along(handle, mouse);
    switch (tool) {
        case GizmoTool::kMove:
            componentOf(result.position, handle.axis) += moved.x * handle.worldLength;
            break;
        case GizmoTool::kRotate:
            result.rotation = start.rotation + ((mouse.x + mouse.y) * kTurnPerPixel);
            break;
        case GizmoTool::kScale: {
            glm::vec2 from = start.scale;
            componentOf(result.scale, handle.axis) =
                std::max(kMinScale, componentOf(from, handle.axis) * (1.0F + moved.x));
            break;
        }
    }
    return result;
}

namespace {
/// @return @p value times how much @p to is of @p from; @p value when @p from is 0.
float scaledLike(float value, float from, float to) { return from == 0.0F ? value : value * (to / from); }

/// @return scaledLike() on each axis.
glm::vec3 scaledLike(const glm::vec3& value, const glm::vec3& from, const glm::vec3& to) {
    return {scaledLike(value.x, from.x, to.x), scaledLike(value.y, from.y, to.y), scaledLike(value.z, from.z, to.z)};
}

/// @return scaledLike() on each axis.
glm::vec2 scaledLike(const glm::vec2& value, const glm::vec2& from, const glm::vec2& to) {
    return {scaledLike(value.x, from.x, to.x), scaledLike(value.y, from.y, to.y)};
}
}  // namespace

plugins::transform::Transform3D followGizmo(const plugins::transform::Transform3D& leaderStart,
                                            const plugins::transform::Transform3D& leader,
                                            const plugins::transform::Transform3D& follower,
                                            std::optional<glm::vec3> center) {
    plugins::transform::Transform3D result = follower;
    result.position = follower.position + (leader.position - leaderStart.position);
    const glm::quat from{leaderStart.rotation.w, leaderStart.rotation.x, leaderStart.rotation.y,
                         leaderStart.rotation.z};
    const glm::quat to{leader.rotation.w, leader.rotation.x, leader.rotation.y, leader.rotation.z};
    const glm::quat own{follower.rotation.w, follower.rotation.x, follower.rotation.y, follower.rotation.z};
    const glm::quat turn = to * glm::inverse(from);
    const glm::quat turned = glm::normalize(turn * own);
    result.rotation = {turned.x, turned.y, turned.z, turned.w};
    result.scale = scaledLike(follower.scale, leaderStart.scale, leader.scale);
    if (center) {
        const glm::vec3 offset = scaledLike(follower.position - *center, leaderStart.scale, leader.scale);
        result.position = *center + (leader.position - leaderStart.position) + (turn * offset);
    }
    return result;
}

plugins::transform::Transform2D followGizmo2D(const plugins::transform::Transform2D& leaderStart,
                                              const plugins::transform::Transform2D& leader,
                                              const plugins::transform::Transform2D& follower,
                                              std::optional<glm::vec2> center) {
    plugins::transform::Transform2D result = follower;
    const float turn = leader.rotation - leaderStart.rotation;
    result.position = follower.position + (leader.position - leaderStart.position);
    result.rotation = follower.rotation + turn;
    result.scale = scaledLike(follower.scale, leaderStart.scale, leader.scale);
    if (center) {
        // Clockwise on screen with Y down, as Transform2D's rotation.
        const glm::vec2 offset = scaledLike(follower.position - *center, leaderStart.scale, leader.scale);
        const glm::vec2 turned{(std::cos(turn) * offset.x) - (std::sin(turn) * offset.y),
                               (std::sin(turn) * offset.x) + (std::cos(turn) * offset.y)};
        result.position = *center + (leader.position - leaderStart.position) + turned;
    }
    return result;
}

}  // namespace aylo::editor::scene
