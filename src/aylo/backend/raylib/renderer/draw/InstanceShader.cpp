/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InstanceShader
*/

#include "InstanceShader.hpp"

#include <raylib.h>
#include <rlgl.h>

#include <iostream>

namespace aylo::backend::raylib::renderer::draw {
namespace {
/// @brief The vertex shader: raylib binds vertexPosition, vertexTexCoord and instanceTransform by their names.
constexpr const char* kVertexShader = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in mat4 instanceTransform;
uniform mat4 mvp;
out vec2 fragTexCoord;

void main() {
    fragTexCoord = vertexTexCoord;
    gl_Position = mvp * (instanceTransform * vec4(vertexPosition, 1.0));
}
)";

/// @brief The fragment shader: raylib's default one.
constexpr const char* kFragmentShader = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;

void main() {
    finalColor = texture(texture0, fragTexCoord) * colDiffuse;
}
)";
}  // namespace

InstanceShader::~InstanceShader() {
    if (_shader.id != 0 && IsWindowReady()) {
        UnloadShader(_shader);
    }
}

bool InstanceShader::isAvailable() {
    if (!_tried) {
        _tried = true;
        const int version = rlGetVersion();
        if (version != RL_OPENGL_33 && version != RL_OPENGL_43) {
            return false;
        }
        const ::Shader shader = LoadShaderFromMemory(kVertexShader, kFragmentShader);
        if (shader.id == rlGetShaderIdDefault()) {  // raylib falls back to its default shader when one fails
            std::cerr << "[Renderer] The instancing shader did not compile: models are drawn one by one\n";
            return false;
        }
        _shader = shader;
    }
    return _shader.id != 0;
}

::Material InstanceShader::instancing(::Material material) const {
    material.shader = _shader;
    return material;
}

}  // namespace aylo::backend::raylib::renderer::draw
