/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** AnimatorHold
*/

#pragma once

#include <cstdint>

#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"

namespace aylo::plugins::animation {

/// @brief What the animators do in a frame.
enum class HoldMode : std::uint8_t {
    kNone,   ///< They play.
    kRest,   ///< They show their skeleton's rest pose, and none of their values moves.
    kStill,  ///< They keep the pose they have, and none of their values moves.
};

/// @brief Whether the animators play ("aylo.AnimatorHold"): a game's always do. The editor holds them while the scene
/// is edited or the game is paused, all but the one it previews.
struct AnimatorHold {
    HoldMode mode{HoldMode::kNone};  ///< What every animator does...
    ecs::Entity except;              ///< ...but this entity's, which plays; null: none.
};
AYLO_ECS_RESOURCE(AnimatorHold, "aylo.AnimatorHold");

}  // namespace aylo::plugins::animation
