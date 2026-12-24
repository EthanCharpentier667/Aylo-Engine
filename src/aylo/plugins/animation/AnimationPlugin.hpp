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
/// resource and registers `aylo.animation.load` (`engine.assets.animations`) and `aylo.animation.clips`.
///
/// @details One system, on both sides: PreUpdate "aylo.Animation.Read" reads each queued file
/// (model::loadAnimations()); a file that cannot be read fails with a message on the error output naming it. It
/// requires no other plugin.
class AYLO_PLUGIN_ANIMATION_API AnimationPlugin : public ecs::Plugin {
  public:
    static constexpr std::string_view kName = "aylo.Animation";             ///< The plugin's name.
    static constexpr std::string_view kReadSystem = "aylo.Animation.Read";  ///< Reads the queued files.
    /// Advances the Animators and computes their poses (PostUpdate, both sides).
    static constexpr std::string_view kAnimateSystem = "aylo.Animation.Animate";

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
