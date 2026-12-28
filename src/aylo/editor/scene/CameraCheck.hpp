/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CameraCheck
*/

#pragma once

#include <cstdint>

#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

/// @brief Whether a camera shows what the world holds: what the Game panel says instead of staying black.
namespace aylo::editor::scene {

/// @brief Why the game's picture may be empty.
enum class ViewProblem : std::uint8_t {
    kNone,         ///< It is not: a camera shows the 3D world, or something is drawn in 2D, which needs none.
    kNoCamera3D,   ///< There are 3D things and no camera to see them.
    kNothingSeen,  ///< There is nothing to draw, and no camera either.
};

/// @return What keeps @p world out of the game's picture. Things switched off (`aylo.Disabled`, theirs or an
/// ancestor's) do not count, as they are not drawn.
[[nodiscard]] AYLO_EDITOR_API ViewProblem checkCamera(const ecs::World& world);

}  // namespace aylo::editor::scene
