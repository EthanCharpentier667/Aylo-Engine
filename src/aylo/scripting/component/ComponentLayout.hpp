/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ComponentLayout
*/

#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/type/Field.hpp"

namespace aylo::scripting::component {
/// @brief What registering a script component produced: its id and the layout every process computes the same way.
struct ComponentLayout {
    ecs::ComponentId id{ecs::kInvalidComponentId};  ///< Id in the world it was registered in.
    std::size_t size{0};                            ///< Bytes per value, a multiple of the alignment.
    std::size_t alignment{1};                       ///< Alignment of a value, the largest of its fields'.
    std::vector<ecs::FieldInfo> fields;             ///< Fields with their offsets, sorted by alignment then name.
    /// A default value: `size` bytes, fields set and padding zeroed. Plain bytes only without lists: a type with
    /// lists builds a value with its construct hook (`hasLists`).
    std::vector<std::byte> defaults;
    bool hasLists{false};  ///< Whether a field is a list: the values own memory and have lifecycle hooks.
    bool clientWritable{
        true};  ///< False if the component is replicated or server-only: client systems cannot write it.
};

/// @brief The components scripts declared, by name.
using ComponentLayouts = std::unordered_map<std::string, ComponentLayout>;
}  // namespace aylo::scripting::component
