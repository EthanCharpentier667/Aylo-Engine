/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationCalls
*/

#pragma once

#include <string_view>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/call/CallTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/String.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/animation/Export.hpp"

namespace aylo::plugins::animation {

inline constexpr std::string_view kLoadAnimationsCall = "aylo.animation.load";  ///< AnimationAssets::load().
inline constexpr std::string_view kClipsCall = "aylo.animation.clips";          ///< The clip names of a file.
inline constexpr std::string_view kLoadGraphCall = "aylo.animation.loadGraph";  ///< AnimGraphAssets::load().
inline constexpr std::string_view kBoneCall = "aylo.animation.bone";            ///< The entity of an exposed bone.

/// @brief The arguments of `aylo.animation.load`: asks for a model file, for its skeleton and clips.
struct LoadAnimationsArguments {
    ecs::String path;  ///< The `.gltf`, `.glb` or `.fbx` file, from the assets folder.
};
AYLO_ECS_CALL_DATA(LoadAnimationsArguments, "aylo.animation.LoadAnimationsArguments", path);

/// @brief The result of `aylo.animation.load`.
struct AnimationsResult {
    core::asset::AssetId animations;  ///< The file's id.
};
AYLO_ECS_CALL_DATA(AnimationsResult, "aylo.animation.AnimationsResult", animations);

/// @brief The arguments of `aylo.animation.clips`: a file of animations.
struct ClipsArguments {
    core::asset::AssetId animations;  ///< The file, from `aylo.animation.load`.
};
AYLO_ECS_CALL_DATA(ClipsArguments, "aylo.animation.ClipsArguments", animations);

/// @brief The result of `aylo.animation.clips`.
struct ClipsResult {
    std::vector<ecs::String> names;  ///< Its clips' names, in the file's order; empty if it has none or failed.
    ecs::String error;               ///< Why the file could not be read; empty when it was.
};
AYLO_ECS_CALL_DATA(ClipsResult, "aylo.animation.ClipsResult", names, error);

/// @brief The arguments of `aylo.animation.loadGraph`: asks for an animation graph file.
struct LoadGraphArguments {
    ecs::String path;  ///< The `.animgraph` file, from the assets folder.
};
AYLO_ECS_CALL_DATA(LoadGraphArguments, "aylo.animation.LoadGraphArguments", path);

/// @brief The result of `aylo.animation.loadGraph`.
struct GraphResult {
    core::asset::AssetId graph;  ///< The file's id.
};
AYLO_ECS_CALL_DATA(GraphResult, "aylo.animation.GraphResult", graph);

/// @brief The arguments of `aylo.animation.bone`: an animated entity and the name of one of its exposed bones.
struct BoneArguments {
    ecs::Entity entity;  ///< The entity with the aylo.Animator.
    ecs::String name;    ///< The bone's name, as the model file names it.
};
AYLO_ECS_CALL_DATA(BoneArguments, "aylo.animation.BoneArguments", entity, name);

/// @brief The result of `aylo.animation.bone`.
struct BoneResult {
    ecs::Entity bone;    ///< The bone's entity, alive; null if the bone is not exposed, or not yet.
    bool found = false;  ///< Whether `bone` is one.
};
AYLO_ECS_CALL_DATA(BoneResult, "aylo.animation.BoneResult", bone, found);

/// @brief Registers `aylo.animation.load` and `aylo.animation.clips` on @p app, on the `aylo.AnimationAssets`
/// resource, `aylo.animation.loadGraph` on `aylo.AnimGraphAssets`, and the plugin's setup forms. Called by the
/// AnimationPlugin.
AYLO_PLUGIN_ANIMATION_API void addAnimationCalls(ecs::App& app);

/// @brief Registers the setup forms `engine.assets.animations` and `engine.animation.clips` on @p registry: its library
/// does it on every side.
AYLO_PLUGIN_ANIMATION_API void addAnimationForms(ecs::PluginRegistry& registry);

}  // namespace aylo::plugins::animation
