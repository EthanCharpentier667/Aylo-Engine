/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ColliderOutline
*/

#include "editor/scene/ColliderOutline.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <iterator>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/world/World.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {

namespace {
namespace physics = plugins::physics;
namespace transform = plugins::transform;

constexpr int kArcSegments = 32;  ///< Segments of a whole turn.
constexpr float kTurn = 2.0F * std::numbers::pi_v<float>;

/// @brief Adds the segments of the arc from @p from over @p sweep (radians) around @p center, in the plane of
/// @p first and @p second.
template <typename Point>
void addArc(std::vector<Point>& points, Point center, Point first, Point second, float from, float sweep) {
    const int segments = std::max(1, static_cast<int>(std::round(kArcSegments * std::abs(sweep) / kTurn)));
    const auto at = [&](int index) {
        const float angle = from + (sweep * static_cast<float>(index) / static_cast<float>(segments));
        return center + (std::cos(angle) * first) + (std::sin(angle) * second);
    };
    for (int index = 0; index < segments; ++index) {
        points.push_back(at(index));
        points.push_back(at(index + 1));
    }
}

/// @brief Adds a rectangle of half sides @p first and @p second around @p center.
template <typename Point>
void addRectangle(std::vector<Point>& points, Point center, Point first, Point second) {
    const std::vector<Point> corners{center - first - second, center + first - second, center + first + second,
                                     center - first + second};
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        points.push_back(corners.at(corner));
        points.push_back(corners.at((corner + 1) % corners.size()));
    }
}

/// @brief Adds a capsule along @p up, seen in the plane of @p up and @p side: two halves of a circle and what joins
/// them.
template <typename Point>
void addCapsule(std::vector<Point>& points, Point side, Point up, float radius, float halfHeight) {
    constexpr float kHalfTurn = kTurn / 2.0F;
    const Point top = halfHeight * up;
    addArc(points, top, radius * side, radius * up, 0.0F, kHalfTurn);
    addArc(points, -top, radius * side, radius * up, kHalfTurn, kHalfTurn);
    for (const float direction : {1.0F, -1.0F}) {
        points.push_back(top + (direction * radius * side));
        points.push_back((direction * radius * side) - top);
    }
}

/// @return The segments of @p collider around its own centre.
std::vector<glm::vec3> shapeOf(const physics::Collider3D& collider) {
    const glm::vec3 x{1.0F, 0.0F, 0.0F};
    const glm::vec3 y{0.0F, 1.0F, 0.0F};
    const glm::vec3 z{0.0F, 0.0F, 1.0F};
    std::vector<glm::vec3> points;
    switch (collider.shape) {
        case physics::Shape3DType::kBox: {
            const glm::vec3 half = 0.5F * collider.size;
            for (const float side : {1.0F, -1.0F}) {
                addRectangle(points, side * half.y * y, half.x * x, half.z * z);
            }
            for (const glm::vec3 corner : {half.x * x + half.z * z, half.x * x - half.z * z}) {
                for (const float side : {1.0F, -1.0F}) {
                    points.push_back((side * corner) - (half.y * y));
                    points.push_back((side * corner) + (half.y * y));
                }
            }
            break;
        }
        case physics::Shape3DType::kSphere:
            addArc(points, glm::vec3{0.0F}, collider.radius * x, collider.radius * y, 0.0F, kTurn);
            addArc(points, glm::vec3{0.0F}, collider.radius * x, collider.radius * z, 0.0F, kTurn);
            addArc(points, glm::vec3{0.0F}, collider.radius * y, collider.radius * z, 0.0F, kTurn);
            break;
        case physics::Shape3DType::kCapsule:
            addCapsule(points, x, y, collider.radius, collider.halfHeight);
            addCapsule(points, z, y, collider.radius, collider.halfHeight);
            for (const float side : {1.0F, -1.0F}) {
                addArc(points, side * collider.halfHeight * y, collider.radius * x, collider.radius * z, 0.0F, kTurn);
            }
            break;
    }
    return points;
}

/// @return The segments of @p collider around its own centre.
std::vector<glm::vec2> shapeOf(const physics::Collider& collider) {
    const glm::vec2 x{1.0F, 0.0F};
    const glm::vec2 y{0.0F, 1.0F};
    std::vector<glm::vec2> points;
    switch (collider.shape) {
        case physics::ShapeType::kBox:
            addRectangle(points, glm::vec2{0.0F}, 0.5F * collider.size.x * x, 0.5F * collider.size.y * y);
            break;
        case physics::ShapeType::kCircle:
            addArc(points, glm::vec2{0.0F}, collider.radius * x, collider.radius * y, 0.0F, kTurn);
            break;
        case physics::ShapeType::kCapsule:
            addCapsule(points, x, y, collider.radius, collider.halfHeight);
            break;
    }
    return points;
}

/// @return The Component of @p entity; nullptr if the game did not load the plugin that has it.
template <typename Component>
const Component* componentOf(const ecs::Components& components, ecs::Entity entity) {
    return components.find(ecs::ComponentTraits<Component>::kName) ? components.get<Component>(entity) : nullptr;
}
}  // namespace

bool isCollider(std::string_view component) {
    return component == ecs::ComponentTraits<physics::Collider>::kName ||
           component == ecs::ComponentTraits<physics::Collider3D>::kName;
}

std::vector<ColliderOutline> outlinesOf(const ecs::World& world, ecs::Entity entity) {
    const ecs::Components& components = world.getComponents();
    std::vector<ColliderOutline> outlines;
    const auto* collider3D = componentOf<physics::Collider3D>(components, entity);
    const auto* pose3D = componentOf<transform::GlobalTransform3D>(components, entity);
    if (collider3D != nullptr && pose3D != nullptr) {
        const glm::quat turn{pose3D->rotation.w, pose3D->rotation.x, pose3D->rotation.y, pose3D->rotation.z};
        std::vector<glm::vec3> points = shapeOf(*collider3D);
        for (glm::vec3& point : points) {
            point = pose3D->position + (turn * (collider3D->offset + point));
        }
        outlines.push_back(
            ColliderOutline{.entity = entity, .sensor = collider3D->sensor, .in3D = std::move(points), .in2D = {}});
    }
    const auto* collider2D = componentOf<physics::Collider>(components, entity);
    const auto* pose2D = componentOf<transform::GlobalTransform2D>(components, entity);
    if (collider2D != nullptr && pose2D != nullptr) {
        const float cosine = std::cos(pose2D->rotation);
        const float sine = std::sin(pose2D->rotation);
        std::vector<glm::vec2> points = shapeOf(*collider2D);
        for (glm::vec2& point : points) {
            const glm::vec2 local = collider2D->offset + point;
            point = pose2D->position +
                    glm::vec2{(cosine * local.x) - (sine * local.y), (sine * local.x) + (cosine * local.y)};
        }
        outlines.push_back(
            ColliderOutline{.entity = entity, .sensor = collider2D->sensor, .in3D = {}, .in2D = std::move(points)});
    }
    return outlines;
}

std::vector<ColliderOutline> allOutlines(const ecs::World& world) {
    const ecs::Components& components = world.getComponents();
    std::vector<ecs::Entity> entities;
    for (const std::string_view name :
         {ecs::ComponentTraits<physics::Collider3D>::kName, ecs::ComponentTraits<physics::Collider>::kName}) {
        const std::optional<ecs::ComponentId> id = components.find(name);
        if (const auto* pool = id ? components.findPool(*id) : nullptr) {
            for (const ecs::Entity entity : pool->getEntities()) {
                if (std::ranges::find(entities, entity) == entities.end()) {
                    entities.push_back(entity);
                }
            }
        }
    }
    std::vector<ColliderOutline> outlines;
    for (const ecs::Entity entity : entities) {
        std::ranges::move(outlinesOf(world, entity), std::back_inserter(outlines));
    }
    return outlines;
}

}  // namespace aylo::editor::scene
