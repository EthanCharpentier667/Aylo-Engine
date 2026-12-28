/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Toasts
*/

#pragma once

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include "editor/Export.hpp"
#include "editor/gui/Theme.hpp"

namespace aylo::editor::gui {

/// @brief The messages shown over the panels for a few seconds, for what must not be missed: why a drop did nothing, a
/// plugin the editor added.
class AYLO_EDITOR_API Toasts {
  public:
    using Clock = std::chrono::steady_clock;  ///< Not the platform's time, which starts again with each App.

    /// @brief One message.
    struct Toast {
        std::string text;         ///< What it says.
        Tone tone;                ///< What its colour says.
        Clock::time_point until;  ///< When it goes.
    };

    /// @brief Shows @p text, longer when there is more to read. One already there is shown again, not twice.
    void add(const std::string& text, Tone tone, Clock::time_point now = Clock::now());

    /// @brief Takes away those whose time is over.
    void update(Clock::time_point now = Clock::now());

    /// @return Those to show, the oldest first.
    [[nodiscard]] const std::vector<Toast>& getAll() const noexcept;

    /// @brief Draws them at the top of the window, under the toolbar. A click takes one away; the mouse over one keeps
    /// it.
    void draw();

  private:
    static constexpr std::size_t kMost = 4;  ///< How many are shown at once: the oldest go.
    std::vector<Toast> _toasts;
};

}  // namespace aylo::editor::gui
