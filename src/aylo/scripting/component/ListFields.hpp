/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ListFields
*/

#pragma once

#include <cstddef>
#include <span>

#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/scripting/Export.hpp"

namespace aylo::scripting::component {
/// @return How to reach a list of `element` values, held by a script component as a `std::vector` of plain data of
/// the same size, or null when no list holds this type (a `string`).
[[nodiscard]] AYLO_SCRIPTING_API const ecs::ListAccess* findListAccess(ecs::FieldType element) noexcept;

/// @brief Gives a type described at run time with list fields (those of @p info whose `list` is set, made by
/// findListAccess()) the hooks that build, copy, move and destroy their vectors.
///
/// @details A new value starts from @p defaults (`info.size` bytes, the declared values of the other fields) with
/// every list empty: the construct hook does it, so `info.defaults` stays empty. The hooks' context, owned by
/// `info.hookContext`, holds the defaults and where the lists are. A type without list fields is left unchanged.
AYLO_SCRIPTING_API void giveListHooks(ecs::TypeInfo& info, std::span<const std::byte> defaults);
}  // namespace aylo::scripting::component
