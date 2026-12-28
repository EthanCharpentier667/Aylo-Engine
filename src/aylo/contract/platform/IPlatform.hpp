/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** IPlatform
*/

#pragma once

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/contract/platform/WindowConfig.hpp"
#include "aylo/contract/platform/WindowPlacement.hpp"
#include "aylo/contract/platform/event/Event.hpp"
#include "core/Export.hpp"

namespace aylo::contract::platform {

/// @brief The window and the input devices, implemented by a windowing backend (GLFW for now).
///
/// @details Every native event is translated into an engine Event: the engine, Input included, never sees the
/// windowing library. The engine starts a platform and a renderer together (BackendRegistry::createBackend()):
/// @code
/// renderer.setup(platform);  // the renderer sets the platform up, before the window exists
/// platform.init(config);       // creates the window
/// renderer.init(platform);     // attaches the renderer to it
/// @endcode
/// What a renderer needs beyond this interface (a Vulkan surface...) comes from an interop interface the platform
/// also implements (aylo::interop::vulkan::IVulkanSurfaceSource): IPlatform stays free of any graphics API.
class AYLO_HEADER_ONLY_API IPlatform {
  public:
    IPlatform() = default;
    virtual ~IPlatform() = default;
    IPlatform(const IPlatform&) = delete;
    IPlatform& operator=(const IPlatform&) = delete;
    IPlatform(IPlatform&&) = delete;
    IPlatform& operator=(IPlatform&&) = delete;

    /// @return Size of the framebuffer, in pixels. May differ from the window size on high-DPI screens.
    [[nodiscard]] virtual glm::uvec2 getFramebufferSize() const = 0;

    /// @return The window's size in the units of the mouse events, which differs from the framebuffer on a high density
    /// display.
    [[nodiscard]] virtual glm::uvec2 getWindowSize() const { return getFramebufferSize(); }

    /// @return The scale the desktop asks of the window's content: 2 on a screen set to 200%. Where the window is
    /// measured in points (macOS, Wayland), the framebuffer is already that much bigger than the window; where both are
    /// pixels (Windows, X11), it is not, and what is drawn in window units must be scaled by this. So a tool scales its
    /// interface by getContentScale() over the framebuffer to window ratio. Default: 1, for a platform that cannot
    /// tell.
    [[nodiscard]] virtual glm::vec2 getContentScale() const { return {1.0F, 1.0F}; }

    /// @return Current window title.
    [[nodiscard]] virtual const std::string& getTitle() const = 0;

    /// @brief Sets the window title.
    virtual void setTitle(const std::string& title) = 0;

    /// @brief Changes the window size, in screen coordinates.
    virtual void setSize(glm::uvec2 size) = 0;

    /// @return Where the window is, to open another one there (WindowConfig::placement); nothing from a platform that
    /// cannot tell, or before init().
    [[nodiscard]] virtual std::optional<WindowPlacement> getPlacement() const { return std::nullopt; }

    /// @brief Creates the window. Called once by the engine, after initLoader().
    virtual void init(const WindowConfig& config) = 0;

    /// @return Every event received since the previous call. Call once per frame.
    [[nodiscard]] virtual std::vector<Event> pollEvents() = 0;

    /// @brief Like pollEvents(), but blocks until at least one event arrives, instead of spinning: for when there is
    /// nothing to render, e.g. while the window is minimized.
    /// @details Defaults to pollEvents() for platforms that cannot wait.
    /// @return Every event received since the previous call.
    [[nodiscard]] virtual std::vector<Event> waitEvents() { return pollEvents(); }

    /// @return True while the window is open.
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    /// @brief Closes the window.
    virtual void close() = 0;

    /// @brief Hides and locks the cursor. Mouse deltas keep flowing.
    virtual void setCursorLocked(bool locked) = 0;

    /// @return Seconds elapsed since init(), to compute the frame delta time.
    [[nodiscard]] virtual double getTime() const = 0;

    /// @brief Puts @p text, UTF-8, on the system's clipboard. Default: does nothing, for a platform without one.
    virtual void setClipboardText(std::string_view /*text*/) {}

    /// @return The text on the system's clipboard, UTF-8; empty when it holds none. Default: empty.
    [[nodiscard]] virtual std::string getClipboardText() const { return {}; }
};
}  // namespace aylo::contract::platform
