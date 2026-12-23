/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkinShader
*/

#pragma once

#include <raylib.h>

#include <array>
#include <glm/ext/matrix_float4x4.hpp>
#include <span>

#include "backend/raylib/renderer/draw/Skin.hpp"

namespace aylo::backend::raylib::renderer::draw {

/// @brief The skinning of the raylib renderer: its shader, and the joint and weight buffers of its meshes.
///
/// @details raylib's own GPU skinning goes with its models and animations, which the engine does not use: this shader
/// skins a mesh with the joint matrices of each draw, as the Vulkan renderer's mesh shader does (a vertex of no weight,
/// or a draw with no matrices, stays in its bind pose; a joint past the draw's matrices is the identity), and draws it
/// as raylib's default shader does (texture times colour, unlit). It needs OpenGL 3.3: on an older context
/// isAvailable() is false and skinned meshes are drawn in their bind pose.
class SkinShader {
  public:
    /// @brief The buffers a skinned mesh keeps besides raylib's own.
    using Buffers = std::array<unsigned int, 2>;

    SkinShader() = default;
    /// @brief Frees the shader, if the window (and its OpenGL context) is still open.
    ~SkinShader();
    SkinShader(const SkinShader&) = delete;
    SkinShader& operator=(const SkinShader&) = delete;
    SkinShader(SkinShader&&) = delete;
    SkinShader& operator=(SkinShader&&) = delete;

    /// @return Whether skinned draws can be skinned; compiles the shader on the first call.
    [[nodiscard]] bool isAvailable();

    /// @brief Adds @p skin to the vertex array of @p mesh, uploaded: its joints and weights.
    /// @return The buffers to give release() with the mesh.
    [[nodiscard]] static Buffers upload(const ::Mesh& mesh, const SkinAttributes& skin);
    /// @brief Frees the buffers upload() made.
    static void release(const Buffers& buffers);

    /// @return A copy of @p material drawing with this shader, once the joints of the next draw are set.
    /// @pre isAvailable().
    [[nodiscard]] ::Material skinning(::Material material) const;
    /// @brief Sets the joint matrices of the next draw (kMaxSkinJoints at most).
    /// @pre isAvailable().
    void setJoints(std::span<const glm::mat4> joints) const;

  private:
    bool _tried = false;   ///< Whether isAvailable() tried to compile the shader.
    ::Shader _shader{};    ///< The shader; its id is 0 until it compiled.
    int _joints = -1;      ///< The location of the joint matrices.
    int _jointCount = -1;  ///< The location of their count.
};

}  // namespace aylo::backend::raylib::renderer::draw
