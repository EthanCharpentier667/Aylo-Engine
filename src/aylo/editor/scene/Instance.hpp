/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Instance
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "editor/Export.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::plugins::capsule {
class Capsules;
}  // namespace aylo::plugins::capsule

/// @brief What a node that instances a capsule shows: the components its capsule gives it, the ones it changes, and
/// the nodes inside. The capsule's root gives the node its components; the node's own values replace them
/// (plugins::capsule::CapsuleNode). No ImGui here: the Inspector and the Hierarchy call these.
namespace aylo::editor::scene {

/// @return The capsule @p node instances; null: it instances none, or one that is not loaded.
[[nodiscard]] AYLO_EDITOR_API const plugins::capsule::Capsule* instancedBy(const plugins::capsule::Capsules& capsules,
                                                                           const plugins::capsule::CapsuleNode& node);

/// @return The components @p node gets from the capsule it instances, whether it changes them or not, in the order that
/// capsule has them; empty for a node that instances none.
[[nodiscard]] AYLO_EDITOR_API std::vector<ecs::ComponentId> inheritedComponents(
    const plugins::capsule::Capsules& capsules, const plugins::capsule::CapsuleNode& node);

/// @return The value of @p component that @p node gets from the capsule it instances (empty bytes for a tag); nothing
/// if that capsule gives it none.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::span<const std::byte>> inheritedValue(
    const plugins::capsule::Capsules& capsules, const plugins::capsule::CapsuleNode& node, ecs::ComponentId component);

/// @return The component @p Component of @p node: its own, or the one the capsule it instances gives it; null when it
/// has none.
template <typename Component>
[[nodiscard]] const Component* valueOf(const plugins::capsule::Capsules& capsules,
                                       const plugins::capsule::CapsuleNode& node, const ecs::Components& components) {
    if (const auto* own = node.values.template get<Component>(components)) {
        return own;
    }
    const auto id = components.find(ecs::ComponentTraits<Component>::kName);
    const auto inherited = id ? inheritedValue(capsules, node, *id) : std::nullopt;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a live value of that type, by its id
    return inherited ? reinterpret_cast<const Component*>(inherited->data()) : nullptr;
}

/// @return Whether the component @p name only says where an instance is (a transform): each instance has its own, which
/// is not a change of its capsule.
[[nodiscard]] AYLO_EDITOR_API bool isPlacement(std::string_view name) noexcept;

/// @return The components @p node, an instance, changes or adds to what its capsule gives it, but for its placement
/// (isPlacement()); empty for a node that instances no loaded capsule.
[[nodiscard]] AYLO_EDITOR_API std::vector<ecs::ComponentId> changesOf(const plugins::capsule::Capsules& capsules,
                                                                      const plugins::capsule::CapsuleNode& node);

/// @return Why the value of @p component of @p node, a node of @p capsule, cannot be given to the capsule it instances:
/// it names a node of @p capsule, which the other does not have; nothing: it can.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::string> whyNotApplied(const plugins::capsule::Capsule& capsule,
                                                                       const plugins::capsule::CapsuleNode& node,
                                                                       ecs::ComponentId component);

/// @return A copy of the capsule @p node instances whose root takes the values @p node has for @p applied, to commit().
/// @throws plugins::capsule::exceptions::CapsuleException When @p node instances no loaded capsule.
[[nodiscard]] AYLO_EDITOR_API plugins::capsule::Capsule applyChanges(const plugins::capsule::Capsules& capsules,
                                                                     const plugins::capsule::CapsuleNode& node,
                                                                     const ecs::Components& components,
                                                                     std::span<const ecs::ComponentId> applied);

/// @brief A node inside an instance: the capsule that has it, and which node of it.
struct InnerNode {
    const plugins::capsule::Capsule* capsule{nullptr};  ///< The capsule the node is written in.
    std::uint32_t node{0};                              ///< Its index there.
};

/// @return The node @p path leads to from @p instance: the index of a node of the capsule it instances, then, when that
/// node is an instance too, of a node of its capsule, and so on. Nothing if one of them does not exist, or for an empty
/// path.
[[nodiscard]] AYLO_EDITOR_API std::optional<InnerNode> findInner(const plugins::capsule::Capsules& capsules,
                                                                 const plugins::capsule::CapsuleNode& instance,
                                                                 std::span<const std::uint32_t> path);

/// @return Whether the node @p path leads to from @p instance is above the one @p target leads to: whether its row of
/// the Hierarchy is to be unfolded to show the other.
[[nodiscard]] AYLO_EDITOR_API bool isAbove(const plugins::capsule::Capsules& capsules,
                                           const plugins::capsule::CapsuleNode& instance,
                                           std::span<const std::uint32_t> path, std::span<const std::uint32_t> target);

/// @param disabled The id of aylo.Disabled.
/// @return The node that switches @p node off: itself when it has aylo.Disabled, else the root of the capsule it
/// instances, and so on, which is where to switch it on again. Nothing when it is active, whatever its parents are.
[[nodiscard]] AYLO_EDITOR_API std::optional<InnerNode> findDisabled(const plugins::capsule::Capsules& capsules,
                                                                    InnerNode node, ecs::ComponentId disabled);

}  // namespace aylo::editor::scene
