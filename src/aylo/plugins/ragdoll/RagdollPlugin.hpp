/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollPlugin
*/

#pragma once

#include <span>
#include <string_view>

#include "aylo/ecs/app/Plugin.hpp"
#include "plugins/ragdoll/Export.hpp"

namespace aylo::ecs {
class App;
}  // namespace aylo::ecs

namespace aylo::plugins::ragdoll {

/// @brief Ragdolls: the bones of an animated entity moved by the physics while its Ragdoll is active, and back to the
/// animation with a blend (docs/animation/design.md).
///
/// @details It stands between the animation and the physics, which do not know each other. The server simulates; the
/// clients draw the RagdollPose it replicates. Its systems run in PostUpdate, after the animators and before the
/// hitboxes and the exposed bones are placed, so those follow the ragdoll:
/// - "aylo.Ragdoll.Follow", on the server: writes the RagdollPose from the bodies and moves the entity under its hips;
/// - "aylo.Ragdoll.Pose", on both sides: puts the bones where the RagdollPose says, or blends back;
/// - "aylo.Ragdoll.Switch", on the server: spawns and despawns the bodies when Ragdoll::active changes;
/// - "aylo.Ragdoll.Tidy", on the server: despawns the bodies whose entity is gone, and keeps its hitboxes off the
/// others. It requires aylo.Animation, aylo.Physics and aylo.Transform.
class AYLO_PLUGIN_RAGDOLL_API RagdollPlugin : public ecs::Plugin {
  public:
    static constexpr std::string_view kName = "aylo.Ragdoll";                 ///< The plugin's name.
    static constexpr std::string_view kFollowSystem = "aylo.Ragdoll.Follow";  ///< Reads the bodies.
    static constexpr std::string_view kPoseSystem = "aylo.Ragdoll.Pose";      ///< Moves the bones.
    static constexpr std::string_view kSwitchSystem = "aylo.Ragdoll.Switch";  ///< Makes and removes the bodies.
    static constexpr std::string_view kTidySystem = "aylo.Ragdoll.Tidy";      ///< Bodies left behind, and hitboxes.

    RagdollPlugin() = default;
    ~RagdollPlugin() override = default;
    RagdollPlugin(const RagdollPlugin& other) = default;
    RagdollPlugin& operator=(const RagdollPlugin& other) = default;
    RagdollPlugin(RagdollPlugin&& other) noexcept = default;
    RagdollPlugin& operator=(RagdollPlugin&& other) noexcept = default;

    /// @return "aylo.Ragdoll".
    [[nodiscard]] std::string_view getName() const noexcept override;
    /// @return The AnimationPlugin, the PhysicsPlugin and the TransformPlugin.
    [[nodiscard]] std::span<const std::string_view> getDependencies() const noexcept override;
    /// @brief Registers the components and adds the systems.
    void build(ecs::App& app) override;
};

}  // namespace aylo::plugins::ragdoll
