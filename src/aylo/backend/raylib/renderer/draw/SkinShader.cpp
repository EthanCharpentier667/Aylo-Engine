/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkinShader
*/

#include "SkinShader.hpp"

#include <raylib.h>
#include <rlgl.h>

#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <iostream>
#include <print>
#include <span>
#include <string>
#include <vector>

#include "backend/raylib/renderer/draw/Skin.hpp"

namespace aylo::backend::raylib::renderer::draw {
namespace {

/// @brief raylib binds its default attribute names to these locations in every shader it loads.
constexpr unsigned int kJointsLocation = RL_DEFAULT_SHADER_ATTRIB_LOCATION_BONEINDICES;
constexpr unsigned int kWeightsLocation = RL_DEFAULT_SHADER_ATTRIB_LOCATION_BONEWEIGHTS;

/// @return The vertex shader: the vertex moved by its joints, then raylib's default.
std::string vertexShader() {
    return std::format(R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexBoneIndices;
in vec4 vertexBoneWeights;
uniform mat4 mvp;
uniform vec4 ayloJoints[{}];
uniform int ayloJointCount;
out vec2 fragTexCoord;

mat4 ayloJoint(float index) {{
    int joint = int(index + 0.5);
    if (joint >= ayloJointCount) {{
        return mat4(1.0);
    }}
    return mat4(ayloJoints[joint * 4], ayloJoints[joint * 4 + 1], ayloJoints[joint * 4 + 2], ayloJoints[joint * 4 + 3]);
}}

void main() {{
    mat4 skin = mat4(1.0);
    if (ayloJointCount > 0 && dot(vertexBoneWeights, vec4(1.0)) > 0.0) {{
        skin = vertexBoneWeights.x * ayloJoint(vertexBoneIndices.x) + vertexBoneWeights.y * ayloJoint(vertexBoneIndices.y) +
               vertexBoneWeights.z * ayloJoint(vertexBoneIndices.z) + vertexBoneWeights.w * ayloJoint(vertexBoneIndices.w);
    }}
    fragTexCoord = vertexTexCoord;
    gl_Position = mvp * (skin * vec4(vertexPosition, 1.0));
}}
)",
                       kMaxSkinJoints * 4);
}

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

/// @return A vertex buffer of @p values in the vertex array bound, read as vec4 at @p location.
unsigned int attach(const std::vector<float>& values, unsigned int location) {
    const unsigned int buffer =
        rlLoadVertexBuffer(values.data(), static_cast<int>(values.size() * sizeof(float)), false);
    rlSetVertexAttribute(location, 4, RL_FLOAT, false, 0, 0);
    rlEnableVertexAttribute(location);
    return buffer;
}
}  // namespace

SkinShader::~SkinShader() {
    if (_shader.id != 0 && IsWindowReady()) {
        UnloadShader(_shader);
    }
}

bool SkinShader::isAvailable() {
    if (!_tried) {
        _tried = true;
        const int version = rlGetVersion();
        if (version != RL_OPENGL_33 && version != RL_OPENGL_43) {
            std::println(std::cerr, "[Renderer] Skinned meshes need OpenGL 3.3: they are drawn in their bind pose");
            return false;
        }
        const ::Shader shader = LoadShaderFromMemory(vertexShader().c_str(), kFragmentShader);
        if (shader.id == rlGetShaderIdDefault()) {  // raylib falls back to its default shader when one fails
            std::println(std::cerr, "[Renderer] The skinning shader did not compile: skinned meshes stay in bind pose");
            return false;
        }
        _shader = shader;
        _joints = GetShaderLocation(_shader, "ayloJoints");
        _jointCount = GetShaderLocation(_shader, "ayloJointCount");
    }
    return _shader.id != 0;
}

SkinShader::Buffers SkinShader::upload(const ::Mesh& mesh, const SkinAttributes& skin) {
    rlEnableVertexArray(mesh.vaoId);
    const Buffers buffers{attach(skin.joints, kJointsLocation), attach(skin.weights, kWeightsLocation)};
    rlDisableVertexArray();
    return buffers;
}

void SkinShader::release(const Buffers& buffers) {
    for (const unsigned int buffer : buffers) {
        if (buffer != 0) {
            rlUnloadVertexBuffer(buffer);
        }
    }
}

::Material SkinShader::skinning(::Material material) const {
    material.shader = _shader;
    return material;
}

void SkinShader::setJoints(std::span<const glm::mat4> joints) const {
    const std::vector<glm::vec4> columns = jointColumnsOf(joints);
    const int count = static_cast<int>(columns.size() / 4);
    rlEnableShader(_shader.id);
    rlSetUniform(_jointCount, &count, RL_SHADER_UNIFORM_INT, 1);
    if (count > 0) {
        rlSetUniform(_joints, columns.data(), RL_SHADER_UNIFORM_VEC4, static_cast<int>(columns.size()));
    }
}

}  // namespace aylo::backend::raylib::renderer::draw
