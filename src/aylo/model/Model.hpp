/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Model
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/model/Skeleton.hpp"

namespace aylo::model {

/// @brief An image a model uses: a file next to it, or bytes inside it (a `.glb`, a data URI, an FBX's embedded image).
struct ModelImage {
    std::string path;                ///< The image file, from the assets folder; empty for one inside the file.
    std::vector<std::byte> encoded;  ///< The encoded image (PNG, JPEG), for one inside the file.
};

/// @brief The maps of a part besides its base colour, in the order of Model::partMaps.
enum class PartMap : std::uint8_t {
    kMetallicRoughness,  ///< Roughness in green, metallic in blue: data, read linear.
    kNormal,             ///< A tangent-space normal map: data, read linear.
    kOcclusion,          ///< Ambient occlusion in red: data, read linear.
    kEmissive,           ///< The light it gives off: a colour, read as sRGB.
};
/// @brief Number of PartMap values.
inline constexpr std::size_t kPartMapCount = 4;

/// @brief One level of detail of a model: a mesh, and the images of its parts, in Model::images.
struct ModelLevel {
    contract::renderer::StaticMeshDesc mesh;  ///< The vertices, indices and parts; the parts' textures unset.
    std::vector<std::optional<std::size_t>> partImages;  ///< Per part: its base colour image in `images`, or none.
    /// Per part: the images of its other maps in `images`, by PartMap; none for a map it does not have.
    std::vector<std::array<std::optional<std::size_t>, kPartMapCount>> partMaps;
    std::vector<std::string> partNames;  ///< Per part: the name of its material in the file, or empty without one.
};

/// @brief What a model file holds for the renderer, whatever its format: one mesh, its nodes flattened, and the images
/// of its parts. The model itself is its most detailed level.
struct Model : ModelLevel {
    std::vector<ModelLevel> levels;  ///< The less detailed ones, from the nearest to the farthest (glTF's MSFT_lod).
    /// Per level, the most detailed first: the share of the view's height under which the next one is drawn, and after
    /// the last level, nothing. Empty when the file gives none.
    std::vector<float> levelSizes;
    std::vector<ModelImage> images;  ///< The images the parts of every level use.
    /// The bones that move its vertices; empty for a model with nothing that moves (see Skeleton). When it is not,
    /// `mesh.joints` gives each vertex up to four bones, indices in `skeleton.bones`, and `mesh.weights` their weights,
    /// adding up to 1: the joint matrices of a draw follow the order of the bones.
    Skeleton skeleton;
};

}  // namespace aylo::model
