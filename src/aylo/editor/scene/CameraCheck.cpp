/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CameraCheck
*/

#include "CameraCheck.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/world/World.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {

namespace {
/// @brief What draws in the 3D world, and what draws in the 2D world or over it. By name: the editor links few plugins.
constexpr std::array<std::string_view, 2> kDrawn3D{"aylo.MeshRenderer", "aylo.Lines3D"};
constexpr std::array<std::string_view, 6> kDrawn2D{"aylo.SpriteRenderer",  "aylo.ShapeRenderer", "aylo.TextRenderer",
                                                   "aylo.ParticleEmitter", "aylo.TilemapLayer",  "aylo.UiNode"};

/// @return Whether neither @p entity nor an ancestor of it is switched off.
bool isEnabled(const ecs::Components& components, ecs::Entity entity) {
    const std::optional<ecs::ComponentId> disabled = components.find(ecs::ComponentTraits<ecs::Disabled>::kName);
    while (!entity.isNull()) {
        if (disabled && components.has(entity, *disabled)) {
            return false;
        }
        const auto* parent = components.get<ecs::Parent>(entity);
        entity = parent != nullptr ? parent->entity : ecs::Entity{};
    }
    return true;
}

/// @return Whether an enabled entity has the component named @p name, and @p also if it is given.
bool anyHas(const ecs::Components& components, std::string_view name, std::string_view also = {}) {
    const std::optional<ecs::ComponentId> id = components.find(name);
    const std::optional<ecs::ComponentId> other = also.empty() ? std::nullopt : components.find(also);
    const auto* pool = id ? components.findPool(*id) : nullptr;
    if (pool == nullptr || (!also.empty() && !other)) {
        return false;
    }
    return std::ranges::any_of(pool->getEntities(), [&](const ecs::Entity entity) {
        return (!other || components.has(entity, *other)) && isEnabled(components, entity);
    });
}
}  // namespace

ViewProblem checkCamera(const ecs::World& world) {
    namespace graphics = plugins::graphics;
    namespace transform = plugins::transform;
    const ecs::Components& components = world.getComponents();
    const auto drawn = [&components](std::string_view name) { return anyHas(components, name); };
    if (anyHas(components, ecs::ComponentTraits<graphics::Camera3D>::kName,
               ecs::ComponentTraits<transform::GlobalTransform3D>::kName)) {
        return ViewProblem::kNone;
    }
    if (std::ranges::any_of(kDrawn3D, drawn)) {
        return ViewProblem::kNoCamera3D;
    }
    if (std::ranges::any_of(kDrawn2D, drawn) || drawn(ecs::ComponentTraits<graphics::Camera2D>::kName)) {
        return ViewProblem::kNone;
    }
    return ViewProblem::kNothingSeen;
}

}  // namespace aylo::editor::scene
