/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PlaySession
*/

#include "PlaySession.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/panels/WorldView.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/LoadedCapsule.hpp"

namespace aylo::editor::play {

namespace {
/// @return The entities of @p world that have a component, sorted by their bits.
std::vector<ecs::Entity> entitiesOf(const ecs::World& world) {
    std::vector<ecs::Entity> entities = panels::collectEntities(world, "");
    std::ranges::sort(entities, {}, &ecs::Entity::getBits);
    return entities;
}

/// @return The entities of the scene shown in @p world, but its root: every one under it.
std::vector<ecs::Entity> sceneEntitiesOf(const ecs::World& world) {
    const auto* loaded = world.getResources().get<plugins::capsule::LoadedCapsule>();
    std::vector<ecs::Entity> entities;
    const auto add = [&](const ecs::Entity parent) {
        if (const auto* children = world.getComponents().get<ecs::Children>(parent)) {
            entities.insert(entities.end(), children->entities.begin(), children->entities.end());
        }
    };
    if (loaded == nullptr || !world.isAlive(loaded->root)) {
        return entities;
    }
    add(loaded->root);
    std::size_t next = 0;
    while (next < entities.size()) {  // those added on the way have children too
        add(entities.at(next++));
    }
    return entities;
}
}  // namespace

bool PlaySession::isPlaying() const noexcept { return _playing; }

void PlaySession::edit(ecs::App& app) noexcept { app.getSchedules().setPaused(true); }

void PlaySession::play(ecs::App& app) {
    if (_playing) {
        return;
    }
    _before = entitiesOf(app.getWorld());
    _scene = sceneEntitiesOf(app.getWorld());
    _playing = true;
    app.getSchedules().setPaused(false);
}

void PlaySession::togglePause(ecs::App& app) const noexcept {
    if (_playing) {
        app.getSchedules().setPaused(!app.getSchedules().isPaused());
    }
}

void PlaySession::step(ecs::App& app) const noexcept {
    if (_playing) {
        app.getSchedules().step();
    }
}

std::optional<std::string> PlaySession::stop(ecs::App& app, std::optional<plugins::capsule::CapsuleId> scene) {
    if (!_playing) {
        return std::nullopt;
    }
    _playing = false;
    app.getSchedules().setPaused(true);
    ecs::World& world = app.getWorld();
    for (const ecs::Entity entity : entitiesOf(world)) {
        if (!std::ranges::binary_search(_before, entity.getBits(), {}, &ecs::Entity::getBits) &&
            world.isAlive(entity)) {
            static_cast<void>(world.despawn(entity));
        }
    }
    _before.clear();
    const std::vector<ecs::Entity> made = std::exchange(_scene, {});
    if (!scene) {
        return std::nullopt;
    }
    // The scene is made again whole. Those the game took out of it are no longer under its root: they would stay.
    for (const ecs::Entity entity : made) {
        if (world.isAlive(entity)) {
            static_cast<void>(world.despawn(entity));
        }
    }
    const auto* loaded = world.getResources().get<plugins::capsule::LoadedCapsule>();
    if (loaded != nullptr && loaded->capsule == *scene && world.isAlive(loaded->root)) {
        scene::respawn(world, *scene);
        return std::nullopt;
    }
    return scene::open(world, *scene);
}

}  // namespace aylo::editor::play
