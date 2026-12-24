/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPlugin
*/

#pragma once

#include <span>
#include <string_view>

#include "aylo/ecs/app/Plugin.hpp"
#include "plugins/animation/Export.hpp"

namespace aylo::ecs {
class App;
}  // namespace aylo::ecs

namespace aylo::plugins::animation {

/// @brief Skeletal animation (docs/animation/design.md), on the server and the client: inserts the AnimationAssets
/// and AnimGraphAssets resources and registers `aylo.animation.load` (`engine.assets.animations`),
/// `aylo.animation.clips` and `aylo.animation.loadGraph` (`engine.assets.animgraph`).
///
/// @details Its systems run on both sides: PreUpdate "aylo.Animation.Read" reads each queued model file
/// (model::loadAnimations()) and "aylo.Animation.ReadGraphs" each queued `.animgraph`; a file that cannot be read fails
/// with a message on the error output naming it. PostUpdate "aylo.Animation.Animate" steps the graph of each Animator
/// that has one, advances it and computes its pose; "aylo.Animation.ExposeBones" then gives each bone an Animator
/// exposes an entity (aylo.Bone), child of the animated one, on its bone. Both run before the transforms are
/// propagated. Graph files are hot reloaded. It requires aylo.Transform.
class AYLO_PLUGIN_ANIMATION_API AnimationPlugin : public ecs::Plugin {
  public:
    static constexpr std::string_view kName = "aylo.Animation";             ///< The plugin's name.
    static constexpr std::string_view kReadSystem = "aylo.Animation.Read";  ///< Reads the queued files.
    /// @brief Reads the queued animation graphs.
    static constexpr std::string_view kReadGraphsSystem = "aylo.Animation.ReadGraphs";
    /// Advances the Animators and computes their poses (PostUpdate, both sides).
    static constexpr std::string_view kAnimateSystem = "aylo.Animation.Animate";
    /// Spawns, despawns and places the entities of the exposed bones (PostUpdate, both sides).
    static constexpr std::string_view kExposeBonesSystem = "aylo.Animation.ExposeBones";
    /// PostUpdate, after the animators: moves each Transform3D by its root motion, when its animator applies it.
    static constexpr std::string_view kApplyRootMotionSystem = "aylo.Animation.ApplyRootMotion";
    /// @brief The PostUpdate system turning the bones of the LookAt and TwoBoneIK constraints, after the root motion.
    static constexpr std::string_view kConstrainSystem = "aylo.Animation.Constrain";
    /// @brief The PostUpdate system placing each BoneHitbox on its bone, after the constraints.
    static constexpr std::string_view kPlaceHitboxesSystem = "aylo.Animation.PlaceHitboxes";
    /// PostUpdate, server side, after the animators: writes what each plays in its AnimatorSync.
    static constexpr std::string_view kSyncSystem = "aylo.Animation.Sync";
    /// PostUpdate, client side, before the animators: makes each follow the AnimatorSync the server wrote.
    static constexpr std::string_view kFollowSystem = "aylo.Animation.Follow";

    AnimationPlugin() = default;
    ~AnimationPlugin() override = default;
    AnimationPlugin(const AnimationPlugin& other) = default;
    AnimationPlugin& operator=(const AnimationPlugin& other) = default;
    AnimationPlugin(AnimationPlugin&& other) noexcept = default;
    AnimationPlugin& operator=(AnimationPlugin&& other) noexcept = default;

    /// @return "aylo.Animation".
    [[nodiscard]] std::string_view getName() const noexcept override;
    /// @return No plugin: it needs none.
    [[nodiscard]] std::span<const std::string_view> getDependencies() const noexcept override;
    /// @brief Inserts the resource, registers the calls and adds the system.
    void build(ecs::App& app) override;
};

}  // namespace aylo::plugins::animation
