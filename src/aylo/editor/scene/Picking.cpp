/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Picking
*/

#include "editor/scene/Picking.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <vector>

#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/scene/Instance.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleInstance.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {
namespace {
constexpr float kMinPickRadius = 0.25F;  ///< The smallest sphere a 3D entity is picked by, in world units.
constexpr std::size_t kMaxDepth = 16;    ///< How deep instances are followed: one of itself has no end.

/// @return The entities that have the component @p Component.
template <typename Component>
std::span<const ecs::Entity> entitiesWith(const ecs::World& world) {
    const ecs::Components& components = world.getComponents();
    const std::optional<ecs::ComponentId> id = components.find(ecs::ComponentTraits<Component>::kName);
    const auto* pool = id ? components.findPool(*id) : nullptr;
    return pool != nullptr ? pool->getEntities() : std::span<const ecs::Entity>{};
}

/// @return The radius of the sphere an entity at @p pose is picked by.
float pickRadius(const plugins::transform::GlobalTransform3D& pose) {
    return std::max(kMinPickRadius,
                    0.5F * std::max({std::abs(pose.scale.x), std::abs(pose.scale.y), std::abs(pose.scale.z)}));
}

/// @return How far along @p ray it meets the sphere, or nothing.
std::optional<float> hitSphere(const contract::renderer::Ray3D& ray, glm::vec3 center, float radius) {
    const glm::vec3 toCenter = center - ray.origin;
    const float along = glm::dot(toCenter, ray.direction);
    const float across = glm::dot(toCenter, toCenter) - (along * along);
    if (across > radius * radius) {
        return std::nullopt;
    }
    const float half = std::sqrt((radius * radius) - across);
    const float near = along - half;
    const float far = along + half;
    if (far < 0.0F) {
        return std::nullopt;
    }
    return near >= 0.0F ? near : far;
}

/// @return The name node @p index of @p capsule gives its entity: its own Name if it has one, else its name.
std::string_view expectedName(const ecs::World& world, const plugins::capsule::Capsule& capsule, std::uint32_t index) {
    const plugins::capsule::CapsuleNode& node = *std::next(capsule.getNodes().begin(), index);
    const std::optional<ecs::ComponentId> id = world.getComponents().find(ecs::ComponentTraits<ecs::Name>::kName);
    if (id && node.values.has(*id)) {
        const std::span<const std::byte> bytes = node.values.get(*id);
        if (bytes.size() >= sizeof(ecs::Name)) {
            return reinterpret_cast<const ecs::Name*>(bytes.data())->value.view();  // NOLINT(*-reinterpret-cast)
        }
    }
    return node.name;
}

/// @return The child of @p entity named @p name.
std::optional<ecs::Entity> childNamed(const ecs::World& world, ecs::Entity entity, std::string_view name) {
    const auto* children = world.getComponents().get<ecs::Children>(entity);
    if (children == nullptr) {
        return std::nullopt;
    }
    for (const ecs::Entity child : children->entities) {
        const auto* label = world.getComponents().get<ecs::Name>(child);
        if (label != nullptr && label->value.view() == name) {
            return child;
        }
    }
    return std::nullopt;
}

/// @return The entity of node @p node of @p capsule, whose root is @p root: found from there down, by the names.
std::optional<ecs::Entity> descend(const ecs::World& world, const plugins::capsule::Capsule& capsule, ecs::Entity root,
                                   std::uint32_t node) {
    std::vector<std::uint32_t> path;  // from the node up to the root's child
    for (std::uint32_t index = node; index != 0; index = std::next(capsule.getNodes().begin(), index)->parent) {
        path.push_back(index);
    }
    std::optional<ecs::Entity> entity = root;
    for (auto step = path.rbegin(); entity && step != path.rend(); ++step) {
        entity = childNamed(world, *entity, expectedName(world, capsule, *step));
    }
    return entity;
}

/// @return The child of node @p parent of @p capsule that gives its entity the name @p entity has.
std::optional<std::uint32_t> nodeNamedLike(const ecs::World& world, const plugins::capsule::Capsule& capsule,
                                           std::uint32_t parent, ecs::Entity entity) {
    const auto* label = world.getComponents().get<ecs::Name>(entity);
    for (std::uint32_t index = 1; label != nullptr && index < capsule.getNodes().size(); ++index) {
        if (std::next(capsule.getNodes().begin(), index)->parent == parent &&
            expectedName(world, capsule, index) == label->value.view()) {
            return index;
        }
    }
    return std::nullopt;
}

/// @param chain Filled with the entities from @p entity up to, not including, that of the node returned.
/// @return The node of @p capsule @p entity is or is under; nothing when it is not under its root.
std::optional<std::uint32_t> outerNodeOf(const ecs::World& world, const plugins::capsule::Capsule& capsule,
                                         ecs::Entity entity, std::vector<ecs::Entity>& chain) {
    const std::optional<ecs::Entity> root = rootOf(world, capsule);
    if (!root) {
        return std::nullopt;
    }
    for (ecs::Entity current = entity; current != *root;) {
        chain.push_back(current);
        const auto* parent = world.getComponents().get<ecs::Parent>(current);
        if (parent == nullptr) {
            return std::nullopt;  // not under the capsule's root
        }
        current = parent->entity;
    }
    std::uint32_t node = 0;
    while (!chain.empty()) {
        const std::optional<std::uint32_t> child = nodeNamedLike(world, capsule, node, chain.back());
        if (!child) {
            break;  // inside an instance of another capsule
        }
        node = *child;
        chain.pop_back();
    }
    return node;
}
}  // namespace

std::optional<ecs::Entity> pick3D(const ecs::World& world, const contract::renderer::CameraView3D& view,
                                  glm::vec2 screen) {
    const contract::renderer::Ray3D ray = view.screenToRay(screen);
    std::optional<ecs::Entity> best;
    float nearest = 0.0F;
    for (const ecs::Entity entity : entitiesWith<plugins::transform::GlobalTransform3D>(world)) {
        const auto* pose = world.getComponents().get<plugins::transform::GlobalTransform3D>(entity);
        if (pose == nullptr) {
            continue;
        }
        const std::optional<float> hit = hitSphere(ray, pose->position, pickRadius(*pose));
        if (hit && (!best || *hit < nearest)) {
            best = entity;
            nearest = *hit;
        }
    }
    return best;
}

std::optional<ecs::Entity> pickUnder3D(const ecs::World& world, const contract::renderer::CameraView3D& view,
                                       glm::vec2 screen, ecs::Entity root) {
    const contract::renderer::Ray3D ray = view.screenToRay(screen);
    std::optional<ecs::Entity> best;
    float nearest = 0.0F;
    std::vector<ecs::Entity> under{root};
    for (std::size_t index = 0; index < under.size(); ++index) {
        const ecs::Entity entity = under.at(index);
        if (const auto* children = world.getComponents().get<ecs::Children>(entity)) {
            under.insert(under.end(), children->entities.begin(), children->entities.end());
        }
        const auto* pose = world.getComponents().get<plugins::transform::GlobalTransform3D>(entity);
        if (entity == root || pose == nullptr || !hitSphere(ray, pose->position, pickRadius(*pose))) {
            continue;
        }
        const float distance = glm::length(glm::cross(pose->position - ray.origin, ray.direction));
        if (!best || distance < nearest) {
            best = entity;
            nearest = distance;
        }
    }
    return best;
}

std::optional<ecs::Entity> pick2D(const ecs::World& world, const contract::renderer::CameraView& view, glm::vec2 screen,
                                  float tolerance) {
    std::optional<ecs::Entity> best;
    float nearest = tolerance;
    for (const ecs::Entity entity : entitiesWith<plugins::transform::GlobalTransform2D>(world)) {
        const auto* pose = world.getComponents().get<plugins::transform::GlobalTransform2D>(entity);
        if (pose == nullptr) {
            continue;
        }
        const float distance = glm::length(view.worldToScreen(pose->position) - screen);
        if (distance <= nearest) {
            best = entity;
            nearest = distance;
        }
    }
    return best;
}

std::optional<ecs::Entity> rootOf(const ecs::World& world, const plugins::capsule::Capsule& capsule) {
    std::optional<ecs::Entity> root;
    for (const ecs::Entity entity : entitiesWith<plugins::capsule::CapsuleInstance>(world)) {
        const auto* instance = world.getComponents().get<plugins::capsule::CapsuleInstance>(entity);
        if (instance == nullptr || instance->nested || instance->capsule != capsule.getId()) {
            continue;
        }
        if (world.getComponents().get<ecs::Parent>(entity) != nullptr) {
            return entity;  // shown alone, under its anchor (isolate()): the one edited, whatever the game spawned
        }
        root = root.value_or(entity);
    }
    return root;
}

std::optional<ecs::Entity> entityOfNode(const ecs::World& world, const plugins::capsule::Capsule& capsule,
                                        std::uint32_t node) {
    if (node >= capsule.getNodes().size()) {
        return std::nullopt;
    }
    const std::optional<ecs::Entity> root = rootOf(world, capsule);
    return root ? descend(world, capsule, *root, node) : std::nullopt;
}

std::optional<std::uint32_t> nodeOfEntity(const ecs::World& world, const plugins::capsule::Capsule& capsule,
                                          ecs::Entity entity) {
    std::vector<ecs::Entity> chain;
    return outerNodeOf(world, capsule, entity, chain);
}

std::optional<PickedNode> pickedNodeOf(const ecs::World& world, const plugins::capsule::Capsules& capsules,
                                       const plugins::capsule::Capsule& capsule, ecs::Entity entity) {
    std::vector<ecs::Entity> chain;
    const std::optional<std::uint32_t> node = outerNodeOf(world, capsule, entity, chain);
    if (!node) {
        return std::nullopt;
    }
    PickedNode picked{.node = *node, .path = {}};
    const plugins::capsule::Capsule* inner = instancedBy(capsules, *std::next(capsule.getNodes().begin(), *node));
    std::vector<std::uint32_t> entered;  // the nodes of each capsule gone through to reach `inner`
    std::uint32_t at = 0;
    for (const ecs::Entity step : std::views::reverse(chain)) {
        // A child of the node in its capsule, or of the root of the capsule it instances, and so on.
        std::optional<std::uint32_t> child;
        while (inner != nullptr && entered.size() < kMaxDepth) {
            child = nodeNamedLike(world, *inner, at, step);
            if (child) {
                break;
            }
            entered.push_back(at);
            inner = instancedBy(capsules, *std::next(inner->getNodes().begin(), at));
            at = 0;
        }
        if (!child) {
            break;  // no node made it
        }
        at = *child;
        picked.path = entered;
        picked.path.push_back(at);
    }
    return picked;
}

std::optional<ecs::Entity> entityOfPicked(const ecs::World& world, const plugins::capsule::Capsules& capsules,
                                          const plugins::capsule::Capsule& capsule, const PickedNode& picked) {
    std::optional<ecs::Entity> entity = entityOfNode(world, capsule, picked.node);
    const plugins::capsule::CapsuleNode* node = entity ? &*std::next(capsule.getNodes().begin(), picked.node) : nullptr;
    for (const std::uint32_t index : picked.path) {
        if (!entity) {
            return std::nullopt;
        }
        const plugins::capsule::Capsule* inner = instancedBy(capsules, *node);
        if (inner == nullptr || index >= inner->getNodes().size()) {
            return std::nullopt;
        }
        entity = descend(world, *inner, *entity, index);
        node = &*std::next(inner->getNodes().begin(), index);
    }
    return entity;
}

}  // namespace aylo::editor::scene
