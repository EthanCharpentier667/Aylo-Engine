/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** WindowPlacement
*/

#pragma once

#include <glm/ext/vector_int2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>

namespace aylo::contract::platform {

/// @brief Where a window is on the desktop (IPlatform::getPlacement()): what a tool keeps to open its next window in
/// the same place.
struct WindowPlacement {
    glm::uvec2 size{1280, 720};          ///< In screen coordinates, as WindowConfig::size.
    std::optional<glm::ivec2> position;  ///< Its top left corner, in screen coordinates; none: the desktop chooses, or
                                         ///< does not tell (Wayland).
    bool maximized{false};               ///< Whether it fills the desktop; its size is then the desktop's.

    /// @return Whether both are the same place.
    [[nodiscard]] bool operator==(const WindowPlacement& other) const = default;
};

}  // namespace aylo::contract::platform
