/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ListFields
*/

#include "ListFields.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/FieldList.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"

namespace aylo::scripting::component {
namespace {
/// @brief The lifecycle of one `std::vector` inside a value.
struct ListOps {
    void (*construct)(void* list) noexcept;
    void (*destruct)(void* list) noexcept;
    void (*copy)(void* destination, const void* source);
    void (*move)(void* destination, void* source) noexcept;
};

template <typename List>
constexpr ListOps kListOps{
    .construct = [](void* list) noexcept { std::construct_at(static_cast<List*>(list)); },
    .destruct = [](void* list) noexcept { std::destroy_at(static_cast<List*>(list)); },
    .copy =
        [](void* destination, const void* source) {
            std::construct_at(static_cast<List*>(destination), *static_cast<const List*>(source));
        },
    .move =
        [](void* destination, void* source) noexcept {
            std::construct_at(static_cast<List*>(destination), std::move(*static_cast<List*>(source)));
        },
};

/// @brief A list of values of one size: the type of its values only matters for their bytes, so values of the same
/// size share it (an `f32` list and a `u32` list are both `std::vector<std::uint32_t>`).
template <typename Value>
using ListOf = std::vector<Value>;

/// @brief One list field of a value: where it is and how to handle it.
struct ListSlot {
    std::size_t offset{0};        ///< Where the vector is in the value.
    const ListOps* ops{nullptr};  ///< Its lifecycle.
};

/// @brief The context of the hooks of a type with lists.
struct ListContext {
    std::vector<std::byte> defaults;  ///< A new value's bytes, lists aside.
    std::vector<ListSlot> lists;      ///< The list fields.
};

/// @return The ops and access of the list of values of `element`, both null for a type no list holds.
[[nodiscard]] std::pair<const ListOps*, const ecs::ListAccess*> listOf(const ecs::FieldType element) noexcept {
    using Vec2 = std::array<std::uint32_t, 2>;
    using Vec3 = std::array<std::uint32_t, 3>;
    using Vec4 = std::array<std::uint32_t, 4>;
    switch (element) {
        case ecs::FieldType::kBool:
        case ecs::FieldType::kI8:
        case ecs::FieldType::kU8:
            return {&kListOps<ListOf<std::uint8_t>>, &ecs::detail::kListAccess<ListOf<std::uint8_t>>};
        case ecs::FieldType::kI16:
        case ecs::FieldType::kU16:
            return {&kListOps<ListOf<std::uint16_t>>, &ecs::detail::kListAccess<ListOf<std::uint16_t>>};
        case ecs::FieldType::kI32:
        case ecs::FieldType::kU32:
        case ecs::FieldType::kF32:
            return {&kListOps<ListOf<std::uint32_t>>, &ecs::detail::kListAccess<ListOf<std::uint32_t>>};
        case ecs::FieldType::kI64:
        case ecs::FieldType::kU64:
        case ecs::FieldType::kF64:
        case ecs::FieldType::kEntity:
        case ecs::FieldType::kAssetId:
            return {&kListOps<ListOf<std::uint64_t>>, &ecs::detail::kListAccess<ListOf<std::uint64_t>>};
        case ecs::FieldType::kVec2:
            return {&kListOps<ListOf<Vec2>>, &ecs::detail::kListAccess<ListOf<Vec2>>};
        case ecs::FieldType::kVec3:
            return {&kListOps<ListOf<Vec3>>, &ecs::detail::kListAccess<ListOf<Vec3>>};
        case ecs::FieldType::kVec4:
            return {&kListOps<ListOf<Vec4>>, &ecs::detail::kListAccess<ListOf<Vec4>>};
        case ecs::FieldType::kText:
        case ecs::FieldType::kString:
            break;
    }
    return {nullptr, nullptr};
}

[[nodiscard]] const ListContext& contextOf(const void* context) noexcept {
    return *static_cast<const ListContext*>(context);
}

/// @return The bytes of a value of the type the context describes.
[[nodiscard]] std::span<std::byte> bytesOf(void* value, const ListContext& lists) noexcept {
    return {static_cast<std::byte*>(value), lists.defaults.size()};
}

/// @return The bytes of a value of the type the context describes.
[[nodiscard]] std::span<const std::byte> bytesOf(const void* value, const ListContext& lists) noexcept {
    return {static_cast<const std::byte*>(value), lists.defaults.size()};
}

void constructValue(void* destination, const void* context) {
    const ListContext& lists = contextOf(context);
    const std::span<std::byte> bytes = bytesOf(destination, lists);
    std::ranges::copy(lists.defaults, bytes.begin());
    for (const ListSlot& list : lists.lists) {
        list.ops->construct(bytes.subspan(list.offset).data());
    }
}

void destructValue(void* target, const void* context) noexcept {
    const ListContext& lists = contextOf(context);
    const std::span<std::byte> bytes = bytesOf(target, lists);
    for (const ListSlot& list : lists.lists) {
        list.ops->destruct(bytes.subspan(list.offset).data());
    }
}

void moveValue(void* destination, void* source, const void* context) noexcept {
    const ListContext& lists = contextOf(context);
    const std::span<std::byte> to = bytesOf(destination, lists);
    const std::span<std::byte> from = bytesOf(source, lists);
    std::ranges::copy(from, to.begin());  // the plain fields; each vector is then built over its copy
    for (const ListSlot& list : lists.lists) {
        list.ops->move(to.subspan(list.offset).data(), from.subspan(list.offset).data());
    }
}

void copyValue(void* destination, const void* source, const void* context) {
    const ListContext& lists = contextOf(context);
    const std::span<std::byte> to = bytesOf(destination, lists);
    const std::span<const std::byte> from = bytesOf(source, lists);
    std::ranges::copy(from, to.begin());
    const std::span<const ListSlot> slots{lists.lists};
    std::size_t built = 0;
    try {
        for (const ListSlot& list : slots) {
            list.ops->copy(to.subspan(list.offset).data(), from.subspan(list.offset).data());
            ++built;
        }
    } catch (...) {  // out of memory: the lists already copied are destroyed, and the storage holds no value
        for (const ListSlot& list : slots.first(built)) {
            list.ops->destruct(to.subspan(list.offset).data());
        }
        throw;
    }
}
}  // namespace

const ecs::ListAccess* findListAccess(const ecs::FieldType element) noexcept { return listOf(element).second; }

void giveListHooks(ecs::TypeInfo& info, const std::span<const std::byte> defaults) {
    auto context = std::make_shared<ListContext>();
    for (const ecs::FieldInfo& field : info.fields) {
        if (field.list != nullptr) {
            context->lists.push_back(ListSlot{.offset = field.offset, .ops = listOf(field.type).first});
        }
    }
    if (context->lists.empty()) {
        return;
    }
    context->defaults.assign(defaults.begin(), defaults.end());
    context->defaults.resize(info.size);
    info.hooks = ecs::TypeHooks{.construct = &constructValue,
                                .destruct = &destructValue,
                                .move = &moveValue,
                                .copy = &copyValue,
                                .context = context.get()};
    info.hookContext = std::move(context);
    info.defaults.clear();
    info.copyable = true;
}
}  // namespace aylo::scripting::component
