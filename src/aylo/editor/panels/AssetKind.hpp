/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetKind
*/

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "editor/Export.hpp"

namespace aylo::editor::panels {

/// @brief The kinds of entries the Assets panel tells apart, each with its own icon and color.
enum class AssetKind : std::uint8_t {
    kFolder,
    kScene,      ///< A `.scene` capsule.
    kActor,      ///< An `.actor` capsule.
    kCapsule,    ///< Any other capsule file.
    kScript,     ///< Luau: a module, required by another file.
    kBehaviour,  ///< A file of `scripts/behaviours/`: Behaviours, run on the entities that carry them.
    kEntry,      ///< An entry point `project.luau` names (`scripts.main`, `server`, `client`).
    kTypes,      ///< Luau type definitions (`.d.luau`), for luau-lsp.
    kImage,
    kAudio,
    kFont,
    kShader,     ///< A game shader (`.glsl`).
    kMaterial,   ///< A material file (`.material`).
    kParticles,  ///< A particle effect file (`.particles`).
    kAnimGraph,  ///< An animation graph (`.animgraph`).
    kModel,      ///< A 3D model (`.glb`, `.gltf`, `.fbx`, `.obj`).
    kData,       ///< Structured data: JSON, tilemaps.
    kText,
    kOther,
};

/// @return The kind of the entry named @p name (a file name or a path), from its extension; a folder is told by
/// @p isFolder, not by its name.
[[nodiscard]] AYLO_EDITOR_API AssetKind kindOf(std::string_view name, bool isFolder);

/// @return The kind of the file @p relative of the game's `scripts/` (a path with forward slashes): a type definition
/// file, a file of `behaviours/`, one of the @p entries (paths without their extension), or a module; a file that is
/// not Luau is told by kindOf().
[[nodiscard]] AYLO_EDITOR_API AssetKind scriptKindOf(std::string_view relative, std::span<const std::string> entries,
                                                     bool isFolder);

/// @return The glyph (a code point of the Nerd Font the editor embeds) that is the icon of @p kind; the folder's is the
/// open one when @p open.
[[nodiscard]] AYLO_EDITOR_API char32_t iconOf(AssetKind kind, bool open = false);

/// @return The name of @p kind, as shown in a tooltip.
[[nodiscard]] AYLO_EDITOR_API std::string_view labelOf(AssetKind kind);

/// @return The color of the icon of @p kind, as 0xRRGGBB.
[[nodiscard]] AYLO_EDITOR_API std::uint32_t colorOf(AssetKind kind);

/// @return @p codePoint encoded as UTF-8, to hand to ImGui as text.
[[nodiscard]] AYLO_EDITOR_API std::string toUtf8(char32_t codePoint);

}  // namespace aylo::editor::panels
