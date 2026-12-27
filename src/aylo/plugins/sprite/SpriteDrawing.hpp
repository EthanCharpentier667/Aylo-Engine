/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SpriteDrawing
*/

#pragma once

#include <optional>

#include "aylo/contract/renderer/drawing/Sprite.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/shader/MaterialInstance.hpp"
#include "plugins/shader/ShaderHandles.hpp"
#include "plugins/sprite/Export.hpp"
#include "plugins/sprite/SpriteRenderer.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::sprite {

/// @return What the renderer draws for @p sprite at @p global: with its material if it is created, and then with
/// @p instance's values or else its shader's defaults. Nothing while its texture is not loaded.
[[nodiscard]] AYLO_PLUGIN_SPRITE_API std::optional<contract::renderer::Sprite> toSprite(
    const transform::GlobalTransform2D& global, const SpriteRenderer& sprite, const shader::MaterialInstance* instance,
    const graphics::TextureAssets& textures, const shader::ShaderHandles& handles);

}  // namespace aylo::plugins::sprite
