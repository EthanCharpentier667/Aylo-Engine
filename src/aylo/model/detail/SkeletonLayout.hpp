/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkeletonLayout
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/model/Export.hpp"
#include "aylo/model/Skeleton.hpp"

namespace aylo::model::detail {

/// @brief A node of a model file, as both readers see it, to lay out the skeleton.
struct SourceNode {
    std::string name;                            ///< Its name in the file.
    std::int32_t parent{kNoParent};              ///< Its parent's index in the list, smaller than its own.
    glm::vec3 translation{0.0F};                 ///< Rest translation, relative to its parent.
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};  ///< Rest rotation, relative to its parent.
    glm::vec3 scale{1.0F};                       ///< Rest scale, relative to its parent.
    glm::mat4 world{1.0F};                       ///< Rest model-space matrix.
    bool moves{false};                           ///< A joint of a skin, or a node a clip animates.
    bool mesh{false};                            ///< It has a mesh.
};

/// @brief The skeleton of a file, and where its nodes are in it.
struct SkeletonLayout {
    Skeleton skeleton;                        ///< The bones; a node's inverse bind is the inverse of its rest world.
    std::vector<std::int32_t> boneOfNode;     ///< Per node: its bone, or kNoParent for a node outside the skeleton.
    std::optional<std::uint32_t> staticBone;  ///< The bone kStaticBone, once staticBoneOf() added it.

    /// @return The bone of node @p node, or none for one outside the skeleton.
    [[nodiscard]] std::optional<std::uint32_t> boneOf(std::size_t node) const;

    /// @return The bone the vertices outside the skeleton follow, added the first time.
    std::uint32_t staticBoneOf();
};

/// @return The skeleton of @p nodes (a parent before its children): the nodes that move, their ancestors, and the
/// mesh nodes below them with the nodes between. Empty when no node moves.
/// @throws core::asset::exceptions::AssetLoadException If it has more than kMaxBones bones, naming @p path.
[[nodiscard]] AYLO_MODEL_API SkeletonLayout layOutSkeleton(const std::vector<SourceNode>& nodes, std::string_view path);

/// @brief The bones of a vertex and their weights.
struct Influences {
    glm::u16vec4 bones{0};    ///< Indices in the skeleton.
    glm::vec4 weights{0.0F};  ///< Adding up to 1, the strongest first.
};

/// @return The four strongest of @p influences (bone, weight), their weights scaled to add up to 1; none if every
/// weight is 0 or less.
[[nodiscard]] AYLO_MODEL_API std::optional<Influences> strongestInfluences(
    std::vector<std::pair<std::uint32_t, float>> influences);

}  // namespace aylo::model::detail
