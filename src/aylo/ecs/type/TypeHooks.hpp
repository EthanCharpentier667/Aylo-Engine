/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TypeHooks
*/

#pragma once

namespace aylo::ecs {
/// @brief Type-erased lifecycle of the bytes of a component or a resource. A null hook means trivial: zero-fill, memcpy
/// or nothing.
///
/// @details Hooks only manage the value's own memory (a C++ type holding a `std::vector`, a Luau type with a list
/// field); gameplay reactions belong in systems. They are null for plain data. Moving and destroying cannot throw:
/// their pointer types are `noexcept`. Every hook gets `context`: a C++ type ignores it, a type described at run time
/// (a Luau component) finds there where its lists are. Whoever keeps the hooks past the call that read them keeps
/// TypeInfo::hookContext too, which owns it.
struct TypeHooks {
    /// Default-constructs in raw storage.
    void (*construct)(void* destination, const void* context) = nullptr;
    /// Destroys a value.
    void (*destruct)(void* target, const void* context) noexcept = nullptr;
    /// Move-constructs into raw storage.
    void (*move)(void* destination, void* source, const void* context) noexcept = nullptr;
    /// Copy-constructs into raw storage.
    void (*copy)(void* destination, const void* source, const void* context) = nullptr;
    /// What the hooks of a type described at run time need to know about its bytes; null for a C++ type.
    const void* context = nullptr;
};

namespace detail {
/// @brief Builds the lifecycle hooks of `T`: `nullptr` for every operation that is trivial, or that `T` does not
/// support (no default constructor, not copyable), so the same builder serves components and resources.
template <typename T>
[[nodiscard]] constexpr TypeHooks makeHooks() noexcept;
}  // namespace detail
}  // namespace aylo::ecs

#include "TypeHooks.tpp"
