/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Isolation
*/

#include "Isolation.hpp"

#include <algorithm>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <string>

#include "Extent.hpp"
#include "SceneCamera.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/world/World.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleSpawn.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {

namespace {
namespace transform = plugins::transform;

constexpr float kFirstZoom = 2.0F;  ///< 2D: pixels per world unit when an actor opens.

/// @brief Puts the position of @p root at 0 in one family, giving it the family's transform if it has none.
template <typename Local>
void holdFamily(ecs::Commands& commands, ecs::Query<Local>& transforms, ecs::Entity root) {
    auto found = transforms.get(root);
    if (!found) {
        commands.entity(root).add(Local{});
        return;
    }
    auto& local = std::get<1>(*found);
    if (local.get().position != decltype(Local::position){0.0F}) {
        local->position = decltype(Local::position){0.0F};
    }
}

/// @brief PreUpdate, before the world poses are computed: a respawn gives the root its capsule's values again.
void holdActor(ecs::Commands& commands, ecs::Res<IsolatedRoot> isolated, ecs::Query<transform::Transform2D> flat,
               ecs::Query<transform::Transform3D> spatial, ecs::Query<const ecs::Parent> parents) {
    if (!isolated->entity.isNull() && parents.contains(isolated->entity)) {
        holdFamily(commands, flat, isolated->entity);
        holdFamily(commands, spatial, isolated->entity);
    }
}

/// @return Whether @p entity or one below it is placed in the 2D world.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the world's hierarchy.
bool isIn2D(const ecs::World& world, ecs::Entity entity) {
    const ecs::Components& components = world.getComponents();
    const auto* children = components.get<ecs::Children>(entity);
    return components.get<transform::Transform2D>(entity) != nullptr ||
           (children != nullptr &&
            // NOLINTNEXTLINE(misc-no-recursion): the same.
            std::ranges::any_of(children->entities, [&world](ecs::Entity child) { return isIn2D(world, child); }));
}
}  // namespace

void addHoldActorSystem(ecs::App& app) {
    app.getWorld().getResources().insertIfAbsent<IsolatedRoot>();
    app.addSystem(ecs::Phase::kPreUpdate, "aylo.editor.HoldActor", &holdActor).setSide(ecs::Side::kBoth);
}

std::optional<Isolation> isolate(ecs::World& world, plugins::capsule::CapsuleId id, std::string& error) {
    const auto* capsules = world.getResources().get<plugins::capsule::Capsules>();
    if (capsules == nullptr) {
        error = "The game has no capsules";
        return std::nullopt;
    }
    Isolation isolation{.capsule = id};
    try {
        ecs::Commands commands{world};
        isolation.anchor = commands.spawn()
                               .add(plugins::transform::Transform2D{.position = kIsolatedOrigin})
                               .add(plugins::transform::Transform3D{.position = kIsolatedOrigin3D})
                               .add(ecs::Name{.value = ecs::String{"Prefab mode"}})
                               .getEntity();
        isolation.root = plugins::capsule::spawnCapsule(commands, *capsules, id)
                             .add(ecs::Parent{.entity = isolation.anchor})
                             .getEntity();
        commands.flush();
        world.getResources().insertIfAbsent<IsolatedRoot>();
        world.getResources().getMut<IsolatedRoot>()->entity = isolation.root;
        if (isIn3D(world, isolation.root)) {
            isolation.world = SceneMode::k3D;
        } else if (isIn2D(world, isolation.root)) {
            isolation.world = SceneMode::k2D;
        }
    } catch (const plugins::capsule::exceptions::CapsuleException& failure) {
        error = failure.what();
        return std::nullopt;
    }
    return isolation;
}

glm::vec2 centerOf(const ecs::World& world, const Isolation& isolation) {
    const auto* root = world.getComponents().get<plugins::transform::GlobalTransform2D>(isolation.root);
    return root != nullptr ? root->position : kIsolatedOrigin;
}

void frameActor(const ecs::World& world, const Isolation& isolation, ActorView& view) {
    if (view.framed) {
        return;
    }
    view.camera.mode = isolation.world.value_or(view.camera.mode);
    if (view.camera.mode == SceneMode::k2D) {
        view.camera.center = centerOf(world, isolation);
        view.camera.zoom = kFirstZoom;
        view.framed = world.getComponents().get<plugins::transform::GlobalTransform2D>(isolation.root) != nullptr;
        return;
    }
    view.camera.pivot = kIsolatedOrigin3D;
    if (const std::optional<Extent> extent = extentOf(world, isolation.root)) {
        view.camera.frame(extent->center, extent->radius);
        view.framed = extent->settled;
    }
}

void endIsolation(ecs::World& world, const Isolation& isolation) {
    if (auto isolated = world.getResources().getMut<IsolatedRoot>()) {
        isolated->entity = ecs::Entity{};
    }
    if (world.isAlive(isolation.anchor)) {
        static_cast<void>(world.despawn(isolation.anchor));
    }
}

}  // namespace aylo::editor::scene
