/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationSides
*/

#pragma once

#include "aylo/ecs/resource/ResourceTraits.hpp"

namespace aylo::plugins::animation {

/// @brief Which sides of the network this App runs ("aylo.AnimationSides"), from its run mode: the AnimationPlugin
/// sends a marker only where its side runs, so a marker of both sides is heard once, even in a standalone App.
struct AnimationSides {
    bool server = true;  ///< Whether the App runs the server's systems.
    bool client = true;  ///< Whether it runs the clients'.
};
AYLO_ECS_RESOURCE(AnimationSides, "aylo.AnimationSides");

}  // namespace aylo::plugins::animation
