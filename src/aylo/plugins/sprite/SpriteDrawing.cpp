/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SpriteDrawing
*/

#include "plugins/sprite/SpriteDrawing.hpp"

#include <optional>

#include "aylo/contract/renderer/drawing/Sprite.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/shader/MaterialInstance.hpp"
#include "plugins/shader/ShaderHandles.hpp"
#include "plugins/sprite/SpriteRenderer.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::sprite {

std::optional<contract::renderer::Sprite> toSprite(const transform::GlobalTransform2D& global,
                                                   const SpriteRenderer& sprite,
                                                   const shader::MaterialInstance* instance,
                                                   const graphics::TextureAssets& textures,
                                                   const shader::ShaderHandles& handles) {
    const std::optional<contract::renderer::TextureId> texture = textures.getTexture(sprite.texture);
    if (!texture) {
        return std::nullopt;
    }
    contract::renderer::Sprite drawn{.texture = *texture,
                                     .source = sprite.source,
                                     .position = global.position,
                                     .scale = global.scale,
                                     .origin = sprite.origin,
                                     .rotation = global.rotation,
                                     .color = sprite.color,
                                     .blend = sprite.blend};
    if (const shader::ShaderHandles::Material* material = handles.getMaterial(sprite.material)) {
        drawn.material = material->material;
        drawn.instanceValues = instance != nullptr ? instance->values : material->instanceDefaults;
    }
    return drawn;
}

}  // namespace aylo::plugins::sprite
