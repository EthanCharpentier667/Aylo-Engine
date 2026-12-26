/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InstanceShader
*/

#pragma once

#include <raylib.h>

namespace aylo::backend::raylib::renderer::draw {

/// @brief The shader of the raylib renderer's instanced calls (DrawMeshInstanced()): raylib's default one, whose model
/// matrix comes from the instance. It needs OpenGL 3.3: on an older context isAvailable() is false and the models are
/// drawn one by one.
class InstanceShader {
  public:
    InstanceShader() = default;
    /// @brief Frees the shader, if the window (and its OpenGL context) is still open.
    ~InstanceShader();
    InstanceShader(const InstanceShader&) = delete;
    InstanceShader& operator=(const InstanceShader&) = delete;
    InstanceShader(InstanceShader&&) = delete;
    InstanceShader& operator=(InstanceShader&&) = delete;

    /// @return Whether calls can be instanced; compiles the shader on the first call.
    [[nodiscard]] bool isAvailable();

    /// @return A copy of @p material drawing with this shader.
    /// @pre isAvailable().
    [[nodiscard]] ::Material instancing(::Material material) const;

  private:
    bool _tried = false;  ///< Whether isAvailable() tried to compile the shader.
    ::Shader _shader{};   ///< The shader; its id is 0 until it compiled.
};

}  // namespace aylo::backend::raylib::renderer::draw
