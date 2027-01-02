/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationDebug
*/

#include "editor/anim/AnimationDebug.hpp"

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <string>
#include <utility>
#include <vector>

#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleInstance.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::anim {
namespace {
namespace animation = plugins::animation;

/// @return Where the bone whose model matrix is @p bone is, in the model's space.
glm::vec3 placeOf(const glm::mat4& bone) { return glm::vec3{glm::column(bone, 3)}; }

/// @return The capsule @p entity is the root of, unless it is a scene, which shows more than a character; null: none.
const plugins::capsule::Capsule* actorOf(const ecs::World& world, ecs::Entity entity) {
    const auto* instance = world.getComponents().get<plugins::capsule::CapsuleInstance>(entity);
    const auto* capsules = world.getResources().get<plugins::capsule::Capsules>();
    const plugins::capsule::Capsule* capsule =
        instance != nullptr && capsules != nullptr ? capsules->find(instance->capsule) : nullptr;
    return capsule != nullptr && !capsule->getPath().ends_with(".scene") ? capsule : nullptr;
}

/// @brief Adds the entities with an animator at and under @p entity to @p found, the nearest first.
void findAnimated(const ecs::World& world, ecs::Entity entity, std::vector<ecs::Entity>& found) {
    std::vector<ecs::Entity> level{entity};
    while (!level.empty()) {
        std::vector<ecs::Entity> below;
        for (const ecs::Entity one : level) {
            if (world.getComponents().has<animation::Animator>(one)) {
                found.push_back(one);
            }
            if (const auto* children = world.getComponents().get<ecs::Children>(one)) {
                below.insert(below.end(), children->entities.begin(), children->entities.end());
            }
        }
        level = std::move(below);
    }
}
}  // namespace

std::vector<BoneSegment> bonesOf(const ecs::World& world, ecs::Entity entity) {
    std::vector<BoneSegment> segments;
    if (!world.isAlive(entity)) {
        return segments;
    }
    const ecs::Components& components = world.getComponents();
    const auto* pose = components.get<animation::AnimatorPose>(entity);
    const auto* global = components.get<plugins::transform::GlobalTransform3D>(entity);
    if (pose == nullptr || global == nullptr || pose->skeleton == nullptr) {
        return segments;
    }
    const std::vector<model::Bone>& bones = pose->skeleton->skeleton.bones;
    const glm::mat4 toWorld = plugins::transform::toMatrix(*global);
    for (std::size_t bone = 0; bone < bones.size() && bone < pose->model.size(); ++bone) {
        const glm::vec3 at = placeOf(toWorld * pose->model.at(bone));
        const std::int32_t parent = bones.at(bone).parent;  // always before its children
        segments.push_back({.name = bones.at(bone).name,
                            .from = parent == model::kNoParent ? at : segments.at(static_cast<std::size_t>(parent)).to,
                            .to = at});
    }
    return segments;
}

const animation::Animator* graphAnimatorOf(const ecs::World& world, ecs::Entity entity) {
    if (!world.isAlive(entity)) {
        return nullptr;
    }
    const auto* animator = world.getComponents().get<animation::Animator>(entity);
    return animator != nullptr && animator->graph != core::asset::AssetId{} ? animator : nullptr;
}

ecs::Entity animatedOf(const ecs::World& world, ecs::Entity entity) {
    if (!world.isAlive(entity)) {
        return {};
    }
    std::vector<ecs::Entity> found;
    findAnimated(world, entity, found);
    if (!found.empty() && (found.size() == 1 || found.front() == entity || actorOf(world, entity) != nullptr)) {
        return found.front();
    }
    if (!found.empty()) {
        return {};  // a scene, or a group: which one is not known
    }
    for (const auto* parent = world.getComponents().get<ecs::Parent>(entity); parent != nullptr;
         parent = world.getComponents().get<ecs::Parent>(parent->entity)) {
        if (!world.isAlive(parent->entity)) {
            return {};
        }
        if (world.getComponents().has<animation::Animator>(parent->entity)) {
            return parent->entity;
        }
    }
    return {};
}

std::string previewFileOf(const ecs::World& world, ecs::Entity animated) {
    if (!world.isAlive(animated)) {
        return {};
    }
    const ecs::Components& components = world.getComponents();
    for (ecs::Entity above = animated; world.isAlive(above);) {
        if (const plugins::capsule::Capsule* actor = actorOf(world, above)) {
            return std::string{actor->getPath()};
        }
        const auto* parent = components.get<ecs::Parent>(above);
        above = parent != nullptr ? parent->entity : ecs::Entity{};
    }
    const auto* renderer = components.get<plugins::mesh::MeshRenderer>(animated);
    const auto* meshes = world.getResources().get<plugins::mesh::MeshAssets>();
    if (const auto* mesh = renderer != nullptr && meshes != nullptr ? meshes->get(renderer->mesh) : nullptr) {
        return mesh->path;
    }
    const auto* animator = components.get<animation::Animator>(animated);
    const auto* files = world.getResources().get<animation::AnimationAssets>();
    const auto* file = animator != nullptr && files != nullptr ? files->get(animator->skeleton) : nullptr;
    return file != nullptr ? file->path : std::string{};
}

}  // namespace aylo::editor::anim
