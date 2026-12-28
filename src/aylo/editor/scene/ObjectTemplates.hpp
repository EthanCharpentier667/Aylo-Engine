/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ObjectTemplates
*/

#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::plugins::capsule {
class Capsules;
}  // namespace aylo::plugins::capsule

namespace aylo::ecs {
class Components;
}  // namespace aylo::ecs

/// @brief The ready-made objects of the Create menu, and the node an asset dropped in a scene becomes: capsules of a
/// few nodes to paste (pasteNodes()), built from the components the project's plugins registered, found by name.
namespace aylo::editor::scene {

/// @brief The world an object is placed in.
enum class ObjectWorld : std::uint8_t {
    kNone,  ///< No place: it has no transform.
    k2D,    ///< The 2D world: it has a Transform2D.
    k3D,    ///< The 3D world: it has a Transform3D.
    kUi,    ///< The interface: it is laid out by the UI node it is in.
};

/// @brief An object of the Create menu.
struct ObjectTemplate {
    std::string_view group;  ///< The submenu it is in; "": the menu itself.
    std::string_view name;   ///< Its name in the menu, and its node's.
    ObjectWorld world;       ///< Where it goes.
    /// Its nodes, as in a capsule file, without the root. A component whose line starts with `?` is left out when no
    /// plugin of the project has it. `{font}`, `{image}` and `{effect}` stand for a file of the project (ObjectAssets).
    std::string_view nodes;
};

/// @brief A file of the project for each kind of asset an object needs to show something; "" when it has none.
struct ObjectAssets {
    std::string font;    ///< A font: a `.json` of msdf-atlas-gen.
    std::string image;   ///< An image.
    std::string effect;  ///< A `.particles` effect.
};

/// @return The objects of the Create menu, a group after the other.
[[nodiscard]] AYLO_EDITOR_API std::span<const ObjectTemplate> getObjectTemplates() noexcept;

/// @return The container a UI object is put in when its parent is not a UI node: as big as the view, centring what it
/// holds.
[[nodiscard]] AYLO_EDITOR_API const ObjectTemplate& getCanvasTemplate() noexcept;

/// @return Whether @p file is a font msdf-atlas-gen wrote: a `.json` with its image beside it.
[[nodiscard]] AYLO_EDITOR_API bool isFontFile(const std::filesystem::path& file);

/// @return The first file of each kind, by path, under the folder @p assets.
[[nodiscard]] AYLO_EDITOR_API ObjectAssets findObjectAssets(const std::filesystem::path& assets);

/// @return The plugins the project has to list for @p object to be made, none of which it has; none when it has them,
/// or when a component is of a plugin the editor does not know.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> findMissingPlugins(const ObjectTemplate& object,
                                                                          const ecs::Components& components);

/// @return The same for what the asset file @p path becomes when it is dropped in @p where (makeAssetObject()).
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> findMissingPlugins(std::string_view path,
                                                                          const ecs::Components& components,
                                                                          ObjectWorld where);

/// @return The asset @p object needs and the project has not, in a sentence; nothing when it has it.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::string> whyNoAsset(const ObjectTemplate& object,
                                                                    const ObjectAssets& assets);

/// @return Why @p object cannot be made here: the plugin to list in `project.luau`, or the asset the project needs;
/// nothing when it can.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::string> whyUnavailable(const ObjectTemplate& object,
                                                                        const ecs::Components& components,
                                                                        const ObjectAssets& assets);

/// @return The nodes of @p object, under the root of a capsule no file holds.
/// @throws plugins::capsule::exceptions::CapsuleException When it is unavailable (whyUnavailable()).
[[nodiscard]] AYLO_EDITOR_API plugins::capsule::Capsule makeObject(const ObjectTemplate& object,
                                                                   const ecs::Components& components,
                                                                   plugins::capsule::Capsules& capsules,
                                                                   const ObjectAssets& assets);

/// @brief The node of an asset, and the world it goes in.
struct AssetObject {
    plugins::capsule::Capsule nodes;  ///< The node, named after the file, under a root.
    ObjectWorld world;                ///< Where it goes.
};

/// @return The node that shows, or plays, the asset file @p path: a model with an `aylo.MeshRenderer`, an image with an
/// `aylo.SpriteRenderer` (an `aylo.UiImage` when @p where is kUi), a particle effect with an `aylo.ParticleEmitter`, a
/// sound with an `aylo.AudioSource`; or why there is none: a file of another kind, or a plugin the project does not
/// list.
/// @param where The world it is dropped in, for what can be in several.
[[nodiscard]] AYLO_EDITOR_API std::expected<AssetObject, std::string> makeAssetObject(
    std::string_view path, const ecs::Components& components, plugins::capsule::Capsules& capsules, ObjectWorld where);

/// @brief Makes the model of @p node drawn with the material file @p path, remembered in @p capsules.
/// @return False, changing nothing, when the node has no `aylo.MeshRenderer`.
AYLO_EDITOR_API bool setMaterial(plugins::capsule::CapsuleNode& node, ecs::Components& components,
                                 plugins::capsule::Capsules& capsules, std::string_view path);

/// @return Whether @p node is a node of the interface: it has an `aylo.UiNode`.
[[nodiscard]] AYLO_EDITOR_API bool isUiNode(const plugins::capsule::CapsuleNode& node,
                                            const ecs::Components& components);

/// @return The node of @p capsule a UI object goes under when it is made on @p parent: @p parent if it is a UI node,
/// the UI node named "Canvas" among its children, or a canvas added there (getCanvasTemplate()).
/// @throws plugins::capsule::exceptions::CapsuleException When the project does not list the UI plugin.
AYLO_EDITOR_API std::uint32_t findCanvas(plugins::capsule::Capsule& capsule, const ecs::Components& components,
                                         plugins::capsule::Capsules& capsules, std::uint32_t parent);

}  // namespace aylo::editor::scene
