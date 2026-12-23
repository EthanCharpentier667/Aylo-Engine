/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphException
*/

#pragma once

#include <stdexcept>
#include <string>

#include "core/Export.hpp"

namespace aylo::plugins::animation::exceptions {
/// @brief Exception thrown when an animation graph file cannot be read: its message names the file, the line and the
/// column, then what is wrong (`characters/hero.animgraph:12:7: unknown state 'jump'`).
class AYLO_HEADER_ONLY_API AnimGraphException : public std::runtime_error {
  public:
    explicit AnimGraphException(const std::string& message) : std::runtime_error{message} {}
    ~AnimGraphException() override = default;
    AnimGraphException(const AnimGraphException& other) = default;
    AnimGraphException& operator=(const AnimGraphException& other) = default;
    AnimGraphException(AnimGraphException&& other) noexcept = default;
    AnimGraphException& operator=(AnimGraphException&& other) noexcept = default;
};
}  // namespace aylo::plugins::animation::exceptions
