/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ComponentRegistration
*/

#include "ComponentRegistration.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <tl/expected.hpp>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ComponentDeclaration.hpp"
#include "ComponentLayout.hpp"
#include "ListFields.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/error/Error.hpp"
#include "aylo/ecs/error/Result.hpp"
#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/scripting/Error.hpp"
#include "aylo/scripting/ErrorKind.hpp"
#include "aylo/scripting/Result.hpp"

namespace aylo::scripting::component {
namespace {
[[nodiscard]] std::size_t alignUp(const std::size_t value, const std::size_t alignment) noexcept {
    return (value + alignment - 1) / alignment * alignment;
}

[[nodiscard]] Result<void> validateDeclaration(const ComponentDeclaration& declaration) {
    if (declaration.name.empty()) {
        return fail(ErrorKind::kInvalidDeclaration, "A component needs a name");
    }
    std::unordered_set<std::string> seen;
    for (const auto& [name, type, defaultValue, list] : declaration.fields) {
        if (name.empty()) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("Component '{}': a field needs a name", declaration.name));
        }
        if (!seen.insert(name).second) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("Component '{}': duplicate field '{}'", declaration.name, name));
        }
        if (list && findListAccess(type) == nullptr) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("Component '{}': field '{}' cannot be a list of {}", declaration.name, name,
                                    type == ecs::FieldType::kString ? "strings" : "this type"));
        }
        if (list && !defaultValue.empty()) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("Component '{}': list field '{}' takes no default: it starts empty",
                                    declaration.name, name));
        }
        if (list && declaration.interpolated) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("Component '{}': an interpolated component cannot have a list field ('{}')",
                                    declaration.name, name));
        }
        if (const std::size_t size = ecs::getFieldLayout(type).size;
            !defaultValue.empty() && defaultValue.size() != size) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("Component '{}': the default of field '{}' is {} bytes, expected {}",
                                    declaration.name, name, defaultValue.size(), size));
        }
    }
    return {};
}

/// @return The size and alignment of a field: those of its value, or of the vector of a list.
[[nodiscard]] ecs::FieldLayout layoutOf(const FieldDeclaration& field) noexcept {
    if (const ecs::ListAccess* list = field.list ? findListAccess(field.type) : nullptr; list != nullptr) {
        return {.size = list->size, .alignment = list->alignment};
    }
    return ecs::getFieldLayout(field.type);
}

/// @return The layout of the declaration: its fields sorted by alignment (largest first) then by name, their offsets,
/// the size, the alignment and the defaults; no id yet.
[[nodiscard]] Result<ComponentLayout> layOut(const ComponentDeclaration& declaration) {
    if (Result<void> valid = validateDeclaration(declaration); !valid) {
        return tl::unexpected{std::move(valid.error())};
    }

    std::vector<const FieldDeclaration*> sorted;
    sorted.reserve(declaration.fields.size());
    for (const FieldDeclaration& field : declaration.fields) {
        sorted.push_back(&field);
    }
    std::ranges::sort(sorted, [](const FieldDeclaration* left, const FieldDeclaration* right) {
        const std::uint32_t leftAlignment = layoutOf(*left).alignment;
        const std::uint32_t rightAlignment = layoutOf(*right).alignment;
        return leftAlignment != rightAlignment ? leftAlignment > rightAlignment : left->name < right->name;
    });

    ComponentLayout layout;
    std::size_t offset = 0;
    for (const FieldDeclaration* field : sorted) {
        const auto [size, alignment] = layoutOf(*field);
        offset = alignUp(offset, alignment);
        layout.fields.push_back(ecs::FieldInfo{.name = field->name,
                                               .type = field->type,
                                               .offset = static_cast<std::uint32_t>(offset),
                                               .count = 1,
                                               .list = field->list ? findListAccess(field->type) : nullptr});
        layout.alignment = std::max<std::size_t>(layout.alignment, alignment);
        layout.hasLists = layout.hasLists || field->list;
        offset += size;
    }
    layout.size = alignUp(offset, layout.alignment);

    layout.defaults.assign(layout.size, std::byte{0});
    for (std::size_t i = 0; i < sorted.size(); ++i) {
        std::ranges::copy(sorted.at(i)->defaultValue, layout.defaults.begin() + layout.fields.at(i).offset);
    }

    return layout;
}

/// @return The error of the scripting module for a registration the ECS refused.
[[nodiscard]] tl::unexpected<Error> refused(const ecs::Error& error) {
    const ErrorKind kind =
        error.getKind() == ecs::ErrorKind::kLayoutMismatch ? ErrorKind::kLayoutMismatch : ErrorKind::kRegistration;
    return fail(kind, std::string{error.getMessage()});
}
}  // namespace

Result<ComponentLayout> registerComponent(ecs::Components& components, const ComponentDeclaration& declaration) {
    auto laidOut = layOut(declaration);
    if (!laidOut) {
        return tl::unexpected{std::move(laidOut.error())};
    }
    ComponentLayout layout = std::move(*laidOut);
    ecs::ComponentInfo info;
    info.type.name = declaration.name;
    info.type.size = layout.size;
    info.type.alignment = layout.alignment;
    info.type.replication = declaration.replication;
    info.type.presence = declaration.presence;
    info.interpolated = declaration.interpolated;
    info.type.fields = layout.fields;
    // The declared defaults: every new value starts from them, however it is made (a capsule, the editor, C++). A
    // type with lists gets them through its construct hook, which also builds the empty lists.
    info.type.defaults = layout.defaults;
    giveListHooks(info.type, layout.defaults);

    const ecs::Result<ecs::ComponentId> registered = components.registerType(std::move(info));
    if (!registered) {
        return refused(registered.error());
    }
    layout.id = *registered;
    layout.clientWritable =
        declaration.replication == ecs::ReplicationMode::kNone && declaration.presence != ecs::Presence::kServerOnly;
    return layout;
}

Result<ComponentLayout> registerEvent(ecs::Events& events, const ComponentDeclaration& declaration) {
    auto laidOut = layOut(declaration);
    if (!laidOut) {
        return tl::unexpected{std::move(laidOut.error())};
    }
    ComponentLayout layout = std::move(*laidOut);
    if (layout.hasLists) {
        return fail(ErrorKind::kInvalidDeclaration,
                    std::format("Event '{}': an event cannot have a list field", declaration.name));
    }
    ecs::EventInfo info;
    info.type.name = declaration.name;
    info.type.size = layout.size;
    info.type.alignment = layout.alignment;
    info.type.fields = layout.fields;
    const ecs::Result<ecs::EventId> registered = events.registerType(std::move(info));
    if (!registered) {
        return refused(registered.error());
    }
    layout.id = *registered;
    layout.clientWritable = true;
    return layout;
}
}  // namespace aylo::scripting::component
