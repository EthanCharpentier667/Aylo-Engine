/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Ktx2Decoding
*/

#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "plugins/graphics/Export.hpp"

namespace aylo::plugins::graphics {

/// @brief A texture read from a file, ready for IRenderer::createTexture().
struct DecodedTexture {
    contract::renderer::TextureDesc desc;  ///< Its size, format, layout, layers, levels and encoding.
    std::vector<std::byte> pixels;         ///< Every layer of every level (contract::renderer::textureBytes()).
};

/// @brief Whether the renderer samples a format (IRenderer::supportsTexture()).
using TextureSupport = std::function<bool(contract::renderer::TextureFormat, contract::renderer::TextureLayout,
                                          contract::renderer::TextureEncoding)>;

/// @return Whether @p file starts as a KTX2 file does.
[[nodiscard]] AYLO_PLUGIN_GRAPHICS_API bool isKtx2(std::span<const std::byte> file) noexcept;

/// @brief Reads a KTX2 file (through libktx) in a format @p supports takes: an image, an array or a cube, with the mip
/// levels it holds.
///
/// @details A Basis Universal file (UASTC, ETC1S) is made into the best compressed format there is: ASTC first on
/// Apple's GPUs, BC7 first elsewhere, and plain RGBA if there is none. So is one whose colours are not multiplied by an
/// alpha they use, since that cannot be done in a compressed format. A file in a format of the GPU (BCn, ASTC) is given
/// as it is.
/// @param name Names the file in errors.
/// @param asked The filter and repeat mode, kept; TextureEncoding::kLinear if the file is to be read as data, else the
/// file says it.
/// @throws core::asset::exceptions::AssetLoadException If it is not a KTX2 file, or one nothing here can show: a 3D
/// texture, an array of cubes, a format @p supports refuses...
[[nodiscard]] AYLO_PLUGIN_GRAPHICS_API DecodedTexture decodeKtx2(std::string_view name, std::span<const std::byte> file,
                                                                 const contract::renderer::TextureDesc& asked,
                                                                 const TextureSupport& supports);

}  // namespace aylo::plugins::graphics
