/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** WindowConfig
*/

#pragma once

#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>

#include "aylo/contract/platform/Export.hpp"
#include "aylo/contract/platform/WindowPlacement.hpp"
#include "core/config/Settings.hpp"

namespace aylo::contract::platform {

/// @brief How the window is created, passed to IPlatform::init(). Usually read from the `window` section of the
/// config file (fromSettings()); every field has a default.
struct AYLO_CONTRACT_PLATFORM_API WindowConfig {
    glm::uvec2 size{1280, 720};  ///< In screen coordinates.
    std::string title = "AYLO";
    bool resizable = true;
    bool fullscreen = false;  ///< On the primary monitor, at its current resolution.
    /// @brief Whether the game wants the cursor captured (hidden, locked to the window, mouse deltas unbounded) from
    /// the start. The platform does not read it: the graphics plugin applies it (IPlatform::setCursorLocked()) while
    /// the window has the focus.
    bool captureCursor = false;
    /// @brief The window system, on Linux: "auto" (Wayland in a Wayland session, X11 otherwise or if Wayland fails),
    /// "x11" or "wayland". Elsewhere there is only one, and this is not read.
    std::string system = "auto";
    /// @brief Where a tool wants its window (the editor, back where it was): it replaces `size`, and the window is then
    /// neither fullscreen nor of a fixed size, whatever the game asks for its own. No setting gives it. A position on
    /// no screen (one unplugged since) is ignored.
    std::optional<WindowPlacement> placement;

    /// @brief Reads the keys `size` ({width, height}), `title`, `resizable`, `fullscreen`, `system` and
    /// `captureCursor`; the missing ones keep their default.
    /// @throws core::config::exceptions::SettingsException If a key is unknown or has the wrong type, or `system` is
    /// not "auto", "x11" or "wayland".
    [[nodiscard]] static WindowConfig fromSettings(const core::config::Settings& settings);
};
}  // namespace aylo::contract::platform
