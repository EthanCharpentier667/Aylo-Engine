/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleFile
*/

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "plugins/particle/Export.hpp"
#include "plugins/particle/IParticleEffectLoader.hpp"
#include "plugins/particle/ParticleEffect.hpp"

namespace aylo::plugins::graphics {
class TextureAssets;
}  // namespace aylo::plugins::graphics

namespace aylo::plugins::shader {
class MaterialAssets;
class ShaderAssets;
}  // namespace aylo::plugins::shader

namespace aylo::plugins::particle {

/// @brief The extension of a particle effect file.
inline constexpr std::string_view kParticleExtension = ".particles";

/// @brief A `.particles` file as written: an effect with the fields of `engine.assets.particle` (no name: the file's
/// path is its name), its texture and material by path in the assets. JSON:
/// @code{.json}
/// { "texture": "particles/spark.png", "blend": "additive", "rate": 40, "lifetime": { "min": 0.5, "max": 1 },
///   "speed": 120, "shape": { "type": "circle", "radius": 8 }, "bursts": [ { "time": 0, "count": 16 } ],
///   "colorOverLife": [ { "t": 0, "color": [1, 0.8, 0.2, 1] }, { "t": 1, "color": [1, 0.2, 0, 0] } ],
///   "sizeOverLife": [ { "t": 0, "value": 1 }, { "t": 1, "value": 0 } ] }
/// @endcode
/// @details What it leaves out keeps the setup form's default. A range is a number (both ends) or `{ "min", "max" }`,
/// a colour 3 or 4 numbers, a vector 2 numbers; `shape` is a name or `{ "type", "radius", "edgeOnly", "size" }`,
/// `source` `{ "position", "size" }` and `flipbook` `{ "columns", "rows", "frames", "cycles" }`.
struct AYLO_PLUGIN_PARTICLE_API ParticleFile {
    ParticleEffect effect;  ///< Everything but the texture and the material, whose ids it leaves empty.
    std::string texture;    ///< The image, in the assets; empty: none.
    std::string material;   ///< The `.material`, in the assets; empty: the default material.

    /// @return The effect read from @p text, a file named @p path for the messages.
    /// @throws core::asset::exceptions::AssetLoadException If it is not JSON or not an effect: naming the file, the key
    /// and what is wrong.
    [[nodiscard]] static ParticleFile parse(std::string_view text, std::string_view path);

    /// @return This effect as the JSON of a file, indented, ending with a new line: only what differs from the
    /// defaults, so a file written by hand keeps its shape.
    [[nodiscard]] std::string write() const;
};

/// @return The file of @p effect, its texture and material named by the paths they were loaded from (empty for one
/// made in memory); for the editor to save it.
[[nodiscard]] AYLO_PLUGIN_PARTICLE_API ParticleFile describeParticleEffect(const ParticleEffect& effect,
                                                                           const graphics::TextureAssets& textures,
                                                                           const shader::MaterialAssets& materials);

/// @brief Reads `.particles` files for ParticleEffectAssets (the ParticlePlugin registers it): ParticleFile::parse(),
/// then the texture asked of the TextureAssets and the material read with shader::loadMaterialFile().
class AYLO_PLUGIN_PARTICLE_API ParticleFileLoader : public IParticleEffectLoader {
  public:
    /// @param textures, shaders, materials The game's assets; they must outlive the loader.
    ParticleFileLoader(graphics::TextureAssets* textures, shader::ShaderAssets* shaders,
                       shader::MaterialAssets* materials);

    /// @throws core::asset::exceptions::AssetLoadException As ParticleFile::parse() and shader::loadMaterialFile().
    [[nodiscard]] ParticleEffect load(std::string_view text, const std::filesystem::path& path) const override;

  private:
    graphics::TextureAssets* _textures;  ///< Where the texture is asked for.
    shader::ShaderAssets* _shaders;      ///< The material's shader.
    shader::MaterialAssets* _materials;  ///< Where the material is read.
};

}  // namespace aylo::plugins::particle
