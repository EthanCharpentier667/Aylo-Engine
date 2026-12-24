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
#include <utility>
#include <vector>

#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::anim {
namespace {
namespace animation = plugins::animation;

/// @return Where the bone whose model matrix is @p bone is, in the model's space.
glm::vec3 placeOf(const glm::mat4& bone) { return glm::vec3{glm::column(bone, 3)}; }
}  // namespace

std::vector<contract::renderer::Lines3D> boneLines(const ecs::World& world, ecs::Entity entity) {
    if (!world.isAlive(entity)) {
        return {};
    }
    const ecs::Components& components = world.getComponents();
    const auto* pose = components.get<animation::AnimatorPose>(entity);
    const auto* global = components.get<plugins::transform::GlobalTransform3D>(entity);
    if (pose == nullptr || global == nullptr || pose->skeleton == nullptr) {
        return {};
    }
    const std::vector<model::Bone>& bones = pose->skeleton->skeleton.bones;
    contract::renderer::Lines3D lines{.color = {1.0F, 0.75F, 0.2F, 1.0F},
                                      .world = plugins::transform::toMatrix(*global)};
    for (std::size_t bone = 0; bone < bones.size() && bone < pose->model.size(); ++bone) {
        const std::int32_t parent = bones.at(bone).parent;
        if (parent == model::kNoParent || static_cast<std::size_t>(parent) >= pose->model.size()) {
            continue;
        }
        lines.points.push_back(placeOf(pose->model.at(static_cast<std::size_t>(parent))));
        lines.points.push_back(placeOf(pose->model.at(bone)));
    }
    if (lines.points.empty()) {
        return {};
    }
    return {std::move(lines)};
}

const animation::Animator* graphAnimatorOf(const ecs::World& world, ecs::Entity entity) {
    if (!world.isAlive(entity)) {
        return nullptr;
    }
    const auto* animator = world.getComponents().get<animation::Animator>(entity);
    return animator != nullptr && animator->graph != core::asset::AssetId{} ? animator : nullptr;
}

}  // namespace aylo::editor::anim
