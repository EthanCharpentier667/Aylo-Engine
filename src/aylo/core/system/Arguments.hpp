/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Arguments
*/

#pragma once

#include <span>
#include <string>
#include <vector>

namespace aylo::core::system {

/// @return The arguments the program was given, without its own name, in UTF-8 on every system.
/// @details On Windows `main()` gets them in the machine's code page, which loses the characters it does not have: they
/// are read from the system instead. Elsewhere they are those of @p argv, which may be empty.
[[nodiscard]] std::vector<std::string> getArguments(std::span<char* const> argv);

}  // namespace aylo::core::system
