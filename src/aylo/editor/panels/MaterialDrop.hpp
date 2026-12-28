/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MaterialDrop
*/

#pragma once

#include <string>

#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::editor {
struct EditorState;
}  // namespace aylo::editor

/// @brief A material held over a model, before the mouse lets go of it: the model wears it in the world at once, and
/// takes its own back when the material leaves it. The scene edited is only changed by the drop (placeAsset()).
namespace aylo::editor::panels {

/// @brief Shows the model @p entity with the material file @p path, read if the game did not load it, for this frame:
/// called each frame the material is held over it.
/// @return Whether it is shown: false for an entity with no aylo.MeshRenderer, or a file that cannot be read.
AYLO_EDITOR_API bool tryMaterial(EditorState& state, ecs::Entity entity, const std::string& path);

/// @brief Gives the model its material back, if one was tried on it and tryMaterial() was not called since the last
/// call: at the end of each frame, and with @p now before a drop.
AYLO_EDITOR_API void settleMaterial(EditorState& state, bool now = false);

}  // namespace aylo::editor::panels
