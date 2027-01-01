/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** BoneField
*/

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>

namespace aylo::editor::panels {

/// @brief What the user types in the search field of a list of bones; one list is open at a time.
using BoneSearch = std::array<char, 64>;

/// @brief A list of the bones @p bones of a model, with a field that keeps those whose name holds what is typed in it
/// (Enter takes the first).
/// @param label The ImGui label of the list.
/// @param shown What the closed list shows: the bone chosen, or what it is for.
/// @param search What is typed; emptied when the list opens.
/// @return The bone the user picked, or none.
std::optional<std::string> pickBone(const char* label, const std::string& shown, std::span<const std::string> bones,
                                    BoneSearch& search);

}  // namespace aylo::editor::panels
