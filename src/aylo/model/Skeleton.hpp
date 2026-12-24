/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Skeleton
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/model/Export.hpp"

namespace aylo::model {

/// @brief A bone has no parent: it hangs from the model's origin.
inline constexpr std::int32_t kNoParent = -1;

/// @brief The most bones a skeleton holds: a bone's index fits a vertex's 16-bit bone index.
inline constexpr std::size_t kMaxBones = 4096;

/// @brief One bone of a skeleton: a node of the file that moves, and its rest pose.
struct Bone {
    std::string name;                ///< Its node's name in the file; clips of other files find it by this name.
    std::int32_t parent{kNoParent};  ///< Its parent's index in Skeleton::bones, always smaller than its own.
    glm::vec3 translation{0.0F};     ///< Rest position, relative to its parent, in metres.
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};  ///< Rest rotation, relative to its parent (w, x, y, z).
    glm::vec3 scale{1.0F};                       ///< Rest scale, relative to its parent.
    /// From the model's space (where Model's vertices are, the file's nodes already applied) to the bone's own space,
    /// at the bind pose. The matrix that moves a vertex is the bone's model-space pose times this one: at rest it is
    /// the identity, unless the file was bound in another pose.
    glm::mat4 inverseBind{1.0F};
};

/// @brief The bones of a model, a parent before its children: the joints of its skins, the nodes its clips move,
/// their ancestors, and the meshes hanging from them (which then follow their node rigidly).
/// @details Empty for a model with nothing that moves. A model whose skeleton is not empty gives each of its vertices
/// up to four bones (Model::boneIndices, Model::boneWeights); the vertices of a mesh outside the skeleton follow the
/// last bone, kStaticBone, which never moves.
struct AYLO_MODEL_API Skeleton {
    std::vector<Bone> bones;  ///< A parent before its children.

    /// @return The index of the first bone named @p name; none if no bone has that name.
    [[nodiscard]] std::optional<std::uint32_t> find(std::string_view name) const noexcept;

    /// @return The model-space matrix of each bone at rest, in the order of `bones`.
    [[nodiscard]] std::vector<glm::mat4> restPose() const;
};

/// @brief The name of the bone the vertices outside the skeleton follow: it has no parent, never moves and is never
/// animated.
inline constexpr std::string_view kStaticBone = "(static)";

/// @return The matrix of a bone's translation, rotation and scale.
[[nodiscard]] AYLO_MODEL_API glm::mat4 composeTransform(const glm::vec3& translation, const glm::quat& rotation,
                                                        const glm::vec3& scale) noexcept;

}  // namespace aylo::model
