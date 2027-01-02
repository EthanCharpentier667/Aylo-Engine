/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** AnimationHold
*/

#pragma once

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/Export.hpp"

/// @brief Which animators play in the editor: none while the scene is edited, so its characters stand where it puts
/// them, in their rest pose; those of the game while it is played, still while it is paused; always the one previewed.
namespace aylo::editor::anim {

/// @brief Adds to @p app the systems that hold its animators (plugins::animation::AnimatorHold), which follow
/// holdAnimators(). Before the first frame, nothing plays.
AYLO_EDITOR_API void addHoldAnimatorsSystems(ecs::App& app);

/// @brief Says whether the game of @p world is played (paused or not), and which entity the editor previews (null:
/// none), whose animator always plays.
AYLO_EDITOR_API void holdAnimators(ecs::World& world, bool playing, ecs::Entity previewed);

}  // namespace aylo::editor::anim
