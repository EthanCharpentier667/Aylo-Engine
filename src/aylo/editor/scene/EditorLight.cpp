/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorLight
*/

#include "editor/scene/EditorLight.hpp"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/trigonometric.hpp>
#include <optional>

#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/graphics/Light.hpp"

namespace aylo::editor::scene {

namespace {
/// @return Whether @p entity is @p ancestor or somewhere under it.
bool isUnder(const ecs::Components& components, ecs::Entity entity, ecs::Entity ancestor) {
    while (entity != ancestor) {
        const auto* parent = components.get<ecs::Parent>(entity);
        if (parent == nullptr) {
            return false;
        }
        entity = parent->entity;
    }
    return true;
}

/// @return Whether an enabled Component of the world passes @p shines, called with its entity.
template <typename Component, typename Shines>
bool anyShines(const ecs::Components& components, const Shines& shines) {
    const std::optional<ecs::ComponentId> id = components.find(ecs::ComponentTraits<Component>::kName);
    const auto* pool = id ? components.findPool(*id) : nullptr;
    return pool != nullptr && std::ranges::any_of(pool->getEntities(), [&](const ecs::Entity entity) {
               const auto* component = components.get<Component>(entity);
               return component != nullptr && !components.has<ecs::Disabled>(entity) && shines(entity, *component);
           });
}
}  // namespace

contract::renderer::PreviewLighting EditorLight::lighting() const {
    const float around = glm::radians(heading);
    const float up = glm::radians(std::clamp(height, -90.0F, 90.0F));
    // From the sun to the ground: the opposite of where the sun is.
    const glm::vec3 direction{-std::cos(up) * std::sin(around), -std::sin(up), -std::cos(up) * std::cos(around)};
    return contract::renderer::PreviewLighting{
        .lights = {contract::renderer::Light3D{.kind = contract::renderer::LightKind3D::kDirectional,
                                               .direction = direction,
                                               .color = glm::max(color, glm::vec3{0.0F}),
                                               .intensity = std::max(intensity, 0.0F),
                                               .castShadows = shadows}},
        .ambient = glm::max(ambient, glm::vec3{0.0F})};
}

bool isLit(const ecs::World& world, std::optional<ecs::Entity> actor, std::optional<ecs::Entity> isolated) {
    const ecs::Components& components = world.getComponents();
    const auto isNear = [&](const ecs::Entity entity) {
        return actor ? isUnder(components, entity, *actor) : !isolated || !isUnder(components, entity, *isolated);
    };
    const bool light = anyShines<plugins::graphics::Light3D>(
        components, [&](const ecs::Entity entity, const plugins::graphics::Light3D& candidate) {
            const bool sun = candidate.kind == plugins::graphics::LightKind::kDirectional;
            return candidate.enabled && (sun ? candidate.intensity : candidate.power) > 0.0F && (sun || isNear(entity));
        });
    return light ||
           anyShines<plugins::graphics::Environment3D>(
               components, [](const ecs::Entity /*entity*/, const plugins::graphics::Environment3D& environment) {
                   const bool sky = environment.skyGradient || environment.skyTexture != core::asset::AssetId{};
                   const float ambient =
                       std::max({environment.ambient.x, environment.ambient.y, environment.ambient.z});
                   return ambient * environment.strength > 0.0F ||
                          (sky && environment.lightingFromSky && environment.skyIntensity > 0.0F);
               });
}

std::optional<contract::renderer::PreviewLighting> lightingOf(const EditorLight& light, const ecs::World& world,
                                                              std::optional<ecs::Entity> actor,
                                                              std::optional<ecs::Entity> isolated) {
    const bool used = light.mode == EditorLightMode::kAlways ||
                      (light.mode == EditorLightMode::kAuto && !isLit(world, actor, isolated));
    return used ? std::optional{light.lighting()} : std::nullopt;
}

}  // namespace aylo::editor::scene
