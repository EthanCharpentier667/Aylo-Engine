/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** FieldEditor
*/

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "BoneField.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::plugins::capsule {
class Capsule;
}  // namespace aylo::plugins::capsule

namespace aylo::editor::panels {

/// @brief The ImGui drag-and-drop payload of a file of the assets: its path in them, as text without a terminator.
inline constexpr const char* kAssetPayload = "AYLO_ASSET";
/// @return The file of the assets being dragged, by its normalized path in them; none while none is.
[[nodiscard]] std::optional<std::string> draggedAsset();

/// @return The file of the assets dropped on the last item this frame, by its normalized path in them; none otherwise.
[[nodiscard]] std::optional<std::string> droppedAsset();

/// @brief The ImGui drag-and-drop payload of a node of the scene: its index, a std::uint32_t.
inline constexpr const char* kNodePayload = "AYLO_NODE";

/// @brief A value of a component or a resource, built as its type builds it by default and destroyed with this: what
/// "Add component" adds.
class AYLO_EDITOR_API DefaultValue {
  public:
    /// @pre @p type's alignment is at most alignof(std::max_align_t).
    explicit DefaultValue(const ecs::TypeInfo& type);
    ~DefaultValue();
    DefaultValue(const DefaultValue& other) = delete;
    DefaultValue& operator=(const DefaultValue& other) = delete;
    DefaultValue(DefaultValue&& other) = delete;
    DefaultValue& operator=(DefaultValue&& other) = delete;

    /// @return The value's bytes, the type's size.
    [[nodiscard]] std::span<const std::byte> getBytes() const noexcept;

  private:
    const ecs::TypeInfo* _type;              ///< The value's type.
    std::vector<std::max_align_t> _storage;  ///< Aligned for any field type; the value lives at its start.
};

/// @brief A copy of a value, made with its type's hooks and destroyed with this: it owns what it holds (a list's
/// elements), so the fields editor can change a list in it.
class AYLO_EDITOR_API ValueCopy {
  public:
    /// @param source A live value of @p type.
    /// @pre @p type's alignment is at most alignof(std::max_align_t).
    ValueCopy(const ecs::TypeInfo& type, std::span<const std::byte> source);
    ~ValueCopy();
    ValueCopy(const ValueCopy& other) = delete;
    ValueCopy& operator=(const ValueCopy& other) = delete;
    ValueCopy(ValueCopy&& other) = delete;
    ValueCopy& operator=(ValueCopy&& other) = delete;

    /// @return The value's bytes, the type's size.
    [[nodiscard]] std::span<std::byte> getBytes() noexcept;

  private:
    const ecs::TypeInfo* _type;              ///< The value's type.
    std::vector<std::max_align_t> _storage;  ///< Aligned for any field type; the value lives at its start.
};

/// @brief Replaces the live value @p target of @p type by a copy of @p source, with the type's hooks.
AYLO_EDITOR_API void assignValue(const ecs::TypeInfo& type, std::span<std::byte> target,
                                 std::span<const std::byte> source);

/// @brief Gives @p field of the live value @p target what it is in @p source, another live value of the same type: what
/// "Reset" in the menu of a field does.
AYLO_EDITOR_API void copyField(const ecs::FieldInfo& field, std::span<std::byte> target,
                               std::span<const std::byte> source);

/// @return Whether @p name is a component the editor never shows, adds or removes: the hierarchy (Parent, Children,
/// set by the tree), what a capsule's spawn sets (CapsuleInstance) and, in a scene, what the node itself gives
/// (Name, its name) or the engine computes (GlobalTransform2D).
[[nodiscard]] AYLO_EDITOR_API bool isHiddenComponent(std::string_view name, bool inScene) noexcept;

/// @brief Shows the fields of a value with the widget of their type, and lets the user change them in place.
/// @details @p value is a live value the caller owns (a ValueCopy) and writes back when this returns true: a list is
/// changed in it through its field's ListAccess. An asset field shows the path the capsules know it by, takes a file
/// dropped from the Assets panel, and an image dropped there is loaded as a texture (TextureAssets) so it shows at
/// once. A list shows its items, each with the widget of its type, with add, remove and move up and down. An entity
/// field of a capsule's node names another node of @p capsule: it shows the node's path, offers every node, takes a
/// node dropped from the Hierarchy, and "(missing)" when it names a node the capsule no longer has.
/// @param capsule The capsule whose node @p value belongs to; null for a value of the world (an entity field is then
/// shown, not edited).
/// @param base A live value of the same type each field can be reset to, by its menu (a right-click); empty: no menu.
/// The `exposedBones` of an aylo.Animator show the names of the bones of its `skeleton`, picked in a list of them.
/// @param search What is typed in that list, kept between frames.
/// @return Whether a field changed.
AYLO_EDITOR_API bool editFields(ecs::World& world, const ecs::TypeInfo& type, std::span<std::byte> value,
                                const plugins::capsule::Capsule* capsule = nullptr,
                                std::span<const std::byte> base = {}, BoneSearch* search = nullptr);

}  // namespace aylo::editor::panels
