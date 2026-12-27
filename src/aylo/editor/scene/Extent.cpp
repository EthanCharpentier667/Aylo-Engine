/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Extent
*/

#include "Extent.hpp"

#include <algorithm>
#include <cstddef>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <vector>

#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::scene {

namespace {
namespace mesh = plugins::mesh;
namespace transform = plugins::transform;

constexpr float kPlaceSize = 0.5F;  ///< How far around its place an entity without a model reaches.

/// @return @p entity, then everything below it.
std::vector<ecs::Entity> subtreeOf(const ecs::World& world, ecs::Entity entity) {
    std::vector<ecs::Entity> subtree{entity};
    for (std::size_t next = 0; next < subtree.size(); ++next) {
        if (const auto* children = world.getComponents().get<ecs::Children>(subtree.at(next))) {
            subtree.insert(subtree.end(), children->entities.begin(), children->entities.end());
        }
    }
    return subtree;
}

/// @brief A box grown point by point.
struct Box {
    std::optional<glm::vec3> min;  ///< Its smallest corner; none: it is empty.
    glm::vec3 max{0.0F};           ///< Its largest corner.

    /// @brief Makes it hold @p point.
    void add(glm::vec3 point) {
        max = min ? glm::max(max, point) : point;
        min = min ? glm::min(*min, point) : point;
    }
};
}  // namespace

bool isIn3D(const ecs::World& world, ecs::Entity entity) {
    return std::ranges::any_of(subtreeOf(world, entity), [&world](const ecs::Entity below) {
        return world.getComponents().get<transform::Transform3D>(below) != nullptr;
    });
}

std::optional<Extent> extentOf(const ecs::World& world, ecs::Entity entity) {
    const ecs::Components& components = world.getComponents();
    const auto* meshes = world.getResources().get<mesh::MeshAssets>();
    Extent extent;
    Box models;
    Box places;
    for (const ecs::Entity part : subtreeOf(world, entity)) {
        const auto* pose = components.get<transform::GlobalTransform3D>(part);
        if (pose == nullptr) {
            continue;
        }
        places.add(pose->position - glm::vec3{kPlaceSize});
        places.add(pose->position + glm::vec3{kPlaceSize});
        const auto* renderer = components.get<mesh::MeshRenderer>(part);
        const mesh::MeshAssets::Entry* model =
            renderer != nullptr && meshes != nullptr ? meshes->get(renderer->mesh) : nullptr;
        if (model == nullptr || model->state == mesh::MeshState::kFailed) {
            continue;
        }
        if (model->state != mesh::MeshState::kLoaded) {
            extent.settled = false;
            continue;
        }
        const glm::mat4 matrix = transform::toMatrix(*pose);
        for (const float x : {model->bounds.min.x, model->bounds.max.x}) {
            for (const float y : {model->bounds.min.y, model->bounds.max.y}) {
                for (const float z : {model->bounds.min.z, model->bounds.max.z}) {
                    models.add(glm::vec3{matrix * glm::vec4{x, y, z, 1.0F}});
                }
            }
        }
    }
    const Box& box = models.min ? models : places;
    if (!box.min) {
        return std::nullopt;
    }
    extent.center = (*box.min + box.max) * 0.5F;
    extent.radius = glm::length(box.max - *box.min) * 0.5F;
    return extent;
}

}  // namespace aylo::editor::scene
