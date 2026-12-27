/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ModelFile
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "core/vfs/FileSource.hpp"
#include "editor/Export.hpp"
#include "plugins/graphics/ImageDecoding.hpp"

namespace aylo::editor::preview {

/// @return @p image no bigger than @p maxSide on a side, its proportions kept: each pixel the average of those it
/// covers. An image already as small is given back as it is; an HDR one becomes 8-bit colours.
[[nodiscard]] AYLO_EDITOR_API plugins::graphics::DecodedImage shrink(plugins::graphics::DecodedImage image,
                                                                     std::uint32_t maxSide);

/// @brief An image of a model, decoded.
struct ModelTexture {
    plugins::graphics::DecodedImage image;  ///< Its pixels, shrunk.
    bool linear{false};                     ///< Data (a normal map), not colours.
};

/// @brief A model file read for a picture of it: what the renderer needs, all in memory.
struct ModelFile {
    /// @brief The maps of a part: its base colour, then those of model::PartMap.
    static constexpr std::size_t kMaps = 5;

    contract::renderer::StaticMeshDesc mesh;                           ///< Its geometry; the parts' textures unset.
    std::vector<ModelTexture> textures;                                ///< Its images, once per use (colour, data).
    std::vector<std::array<std::optional<std::size_t>, kMaps>> parts;  ///< Per part: its maps in textures.
    std::size_t bones{0};                                              ///< The bones that move it.
};

/// @return The model file @p path of @p source, its images no bigger than @p maxSide on a side. An image that cannot
/// be read is left out. It uses nothing of the game, so any thread may call it.
/// @throws core::asset::exceptions::AssetLoadException If the file cannot be read or is not a model.
[[nodiscard]] AYLO_EDITOR_API ModelFile readModelFile(const std::string& path, const core::vfs::FileSource& source,
                                                      std::uint32_t maxSide);

/// @brief A ModelFile in the renderer, the editor's own: the game neither sees it nor keeps it.
struct GpuModel {
    contract::renderer::StaticMeshId mesh;                ///< Its geometry.
    std::vector<contract::renderer::TextureId> textures;  ///< Its images.
    contract::renderer::StaticMeshBounds bounds;          ///< The box it fits in.
};

/// @return @p file created in @p renderer; destroyModel() frees it.
/// @throws std::exception If the renderer refuses the mesh or a texture; nothing is left in it then.
[[nodiscard]] AYLO_EDITOR_API GpuModel createModel(const ModelFile& file, contract::renderer::IRenderer& renderer);

/// @brief Frees @p model in @p renderer.
AYLO_EDITOR_API void destroyModel(const GpuModel& model, contract::renderer::IRenderer& renderer);

}  // namespace aylo::editor::preview
