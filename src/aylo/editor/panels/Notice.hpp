/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Notice
*/

#pragma once

#include <optional>
#include <span>
#include <string_view>

namespace aylo::editor::panels {

/// @brief A message in the middle of the last item (a panel's picture), over it, with a button per action: why the
/// picture is empty, and what to do about it.
/// @param title The message, in a few words.
/// @param detail A sentence more.
/// @param actions The labels of the buttons; none: a message only, which lets the mouse through.
/// @return The index of the button clicked, if any.
std::optional<int> drawNotice(std::string_view title, std::string_view detail,
                              std::span<const std::string_view> actions = {});

/// @brief Lets drawNotice()'s buttons be over the item drawn next.
void allowNotice();

}  // namespace aylo::editor::panels
