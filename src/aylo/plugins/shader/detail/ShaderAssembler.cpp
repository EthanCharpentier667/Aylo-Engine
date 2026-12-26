/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ShaderAssembler
*/

#include "plugins/shader/detail/ShaderAssembler.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/vector_float4.hpp>
#include <string>
#include <string_view>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "plugins/shader/detail/ShaderParser.hpp"

namespace aylo::plugins::shader::detail {

namespace {

using contract::renderer::ShaderTarget;
using contract::renderer::ShaderValueType;

// The prelude, the shaders ABI of the renderer contract (contract/renderer/shaders/*.glsl), embedded by xmake's
// utils.bin2c rule: null-terminated, ASCII (the files are kept so, as they become chars).
constexpr auto kCommon = std::to_array<char>({
#include "common.glsl.h"
});
constexpr auto kParticleConstants = std::to_array<char>({
#include "particle_constants.glsl.h"
});
constexpr auto kFragmentCommon = std::to_array<char>({
#include "fragment_common.glsl.h"
});
constexpr auto kInstanceInput = std::to_array<char>({
#include "instance_input.glsl.h"
});
constexpr auto kSpriteVertex = std::to_array<char>({
#include "sprite.vert.glsl.h"
});
constexpr auto kParticleVertex = std::to_array<char>({
#include "particle.vert.glsl.h"
});
constexpr auto kSpriteFragment = std::to_array<char>({
#include "sprite.frag.glsl.h"
});
constexpr auto kGlyphFragment = std::to_array<char>({
#include "glyph.frag.glsl.h"
});
constexpr auto kShapeVertex = std::to_array<char>({
#include "shape.vert.glsl.h"
});
constexpr auto kShapeFragment = std::to_array<char>({
#include "shape.frag.glsl.h"
});
constexpr auto kScreenVertex = std::to_array<char>({
#include "screen.vert.glsl.h"
});
constexpr auto kScreenFragment = std::to_array<char>({
#include "screen.frag.glsl.h"
});
constexpr auto kMeshVertex = std::to_array<char>({
#include "mesh.vert.glsl.h"
});
constexpr auto kMeshFragment = std::to_array<char>({
#include "mesh.frag.glsl.h"
});
constexpr auto kLighting = std::to_array<char>({
#include "lighting.glsl.h"
});

/// @brief Where a template takes the shader's declarations and body, and where its main() takes the instance values
/// and the shader's call.
constexpr std::string_view kShaderMarker = "#pragma aylo_shader";
constexpr std::string_view kMainMarker = "#pragma aylo_main";

/// @return The text of an embedded file, without its null terminator.
template <std::size_t N>
constexpr std::string_view text(const std::array<char, N>& file) noexcept {
    return {file.data(), N - 1};
}

/// @return @p glsl with its line @p marker replaced by @p replacement, or kept if @p replacement is empty.
std::string replaceMarker(std::string glsl, std::string_view marker, std::string_view replacement) {
    const std::size_t at = glsl.find(marker);
    if (at != std::string::npos && !replacement.empty()) {
        glsl.replace(at, marker.size(), replacement);
    }
    return glsl;
}

/// @return Whether @p shader adds nothing to the prelude: the default shader.
bool isEmpty(const ParsedShader& shader) noexcept {
    return shader.materialValues.empty() && shader.instanceValues.empty() && shader.textures.empty() &&
           shader.varyings.empty() && !shader.hasVertex && !shader.hasFragment && shader.body.empty();
}

/// @return The GLSL type of @p type.
std::string_view glslType(ShaderValueType type) noexcept {
    switch (type) {
        case ShaderValueType::kVec2:
            return "vec2";
        case ShaderValueType::kVec3:
            return "vec3";
        case ShaderValueType::kVec4:
            return "vec4";
        case ShaderValueType::kInt:
            return "int";
        case ShaderValueType::kFloat:
            break;
    }
    return "float";
}

/// @return How the instance value @p value is read from @p source (4 vec4): its vec4 and components.
std::string instanceAccess(const contract::renderer::ShaderValue& value, std::string_view source) {
    constexpr std::string_view kComponents = "xyzw";
    const std::uint32_t slot = value.offset / 16;
    const std::uint32_t first = (value.offset % 16) / 4;
    std::uint32_t count = 1;
    switch (value.type) {
        case ShaderValueType::kVec2:
            count = 2;
            break;
        case ShaderValueType::kVec3:
            count = 3;
            break;
        case ShaderValueType::kVec4:
            count = 4;
            break;
        case ShaderValueType::kFloat:
        case ShaderValueType::kInt:
            break;
    }
    std::string access = std::format("{}[{}].{}", source, slot, kComponents.substr(first, count));
    return value.type == ShaderValueType::kInt ? std::format("floatBitsToInt({})", access) : access;
}

/// @return The GLSL sampler that reads textures of @p layout.
std::string_view samplerOf(contract::renderer::TextureLayout layout) noexcept {
    switch (layout) {
        case contract::renderer::TextureLayout::kFlat:
            return "sampler2D";
        case contract::renderer::TextureLayout::kArray:
            return "sampler2DArray";
        case contract::renderer::TextureLayout::kCube:
            return "samplerCube";
    }
    return "sampler2D";
}

/// @return The material block, its textures and the instance values, each under its own name. The material block is
/// anonymous, so its members are names of their own, and the instance values are plain globals main() fills: no macro,
/// which would also replace the name after a '.' (a member, a swizzle).
std::string declareValues(const ParsedShader& shader) {
    std::string glsl = "\n// The shader's values.\n";
    if (!shader.materialValues.empty()) {
        glsl += "layout(set = 2, binding = 0, std140) uniform AyloMaterial {\n";
        for (const DeclaredValue& declared : shader.materialValues) {
            glsl += std::format("    layout(offset = {}) {} {};\n", declared.value.offset,
                                glslType(declared.value.type), declared.value.name);
        }
        glsl += "};\n";
    }
    for (const contract::renderer::ShaderTexture& texture : shader.textures) {
        glsl += std::format("layout(set = 2, binding = {}) uniform {} {};\n", texture.slot + 1,
                            samplerOf(texture.layout), texture.name);
    }
    for (const DeclaredValue& declared : shader.instanceValues) {
        glsl += std::format("{} {};\n", glslType(declared.value.type), declared.value.name);
    }
    return glsl;
}

/// @return The first location @p target leaves to the shader's varyings: after the template's own outputs.
std::uint32_t firstVaryingLocation(ShaderTarget target) noexcept {
    switch (target) {
        case ShaderTarget::kShape:
            return 11;  // the shape's own end at 10
        case ShaderTarget::kMesh:
            return 9;  // the world and local positions, tangent, vertex colour, normal and second UV take 3 to 8
        case ShaderTarget::kSprite:
        case ShaderTarget::kGlyph:
        case ShaderTarget::kParticle:
        case ShaderTarget::kScreen:
            break;
    }
    return 7;  // the instance values take 3 to 6
}

/// @return The shader's varyings, `out` in the vertex stage and `in` in the fragment stage, each at its location from
/// firstVaryingLocation(); an `int` is flat, as GLSL wants.
std::string declareVaryings(const ParsedShader& shader, ShaderTarget target, bool vertex) {
    std::string glsl;
    std::uint32_t location = firstVaryingLocation(target);
    for (const DeclaredVarying& varying : shader.varyings) {
        glsl += std::format("layout(location = {}) {}{} {} {};\n", location++, varying.type == "int" ? "flat " : "",
                            vertex ? "out" : "in", varying.type, varying.name);
    }
    return glsl;
}

/// @return The `#define`s that choose what the prelude of @p stage of @p shader on @p target holds.
std::string definesOf(const ParsedShader& shader, ShaderTarget target, ShaderStage stage) {
    std::string defines;
    if (!shader.instanceValues.empty()) {
        defines += "#define AYLO_INSTANCE_VALUES\n";
    }
    if (target != ShaderTarget::kMesh) {
        return defines;
    }
    defines += "#define AYLO_MESH\n";
    if (stage == ShaderStage::kVertex) {
        return defines;
    }
    // The cutout is only compiled in when the shader writes it: a discard can cost the early depth test.
    if (shader.body.contains("ALPHA_SCISSOR")) {
        defines += "#define AYLO_ALPHA_SCISSOR\n";
    }
    if (shader.lit) {
        defines += "#define AYLO_LIT\n";
        if (shader.hasLight) {
            defines += "#define AYLO_CUSTOM_LIGHT\n";
        }
    }
    return defines;
}

/// @return The template of @p target's vertex stage.
std::string_view vertexTemplate(ShaderTarget target) noexcept {
    switch (target) {
        case ShaderTarget::kParticle:
            return text(kParticleVertex);
        case ShaderTarget::kShape:
            return text(kShapeVertex);
        case ShaderTarget::kScreen:
            return text(kScreenVertex);
        case ShaderTarget::kMesh:
            return text(kMeshVertex);
        case ShaderTarget::kSprite:
        case ShaderTarget::kGlyph:
            break;
    }
    return text(kSpriteVertex);
}

/// @return The template of @p target's fragment stage.
std::string_view fragmentTemplate(ShaderTarget target) noexcept {
    switch (target) {
        case ShaderTarget::kGlyph:
            return text(kGlyphFragment);
        case ShaderTarget::kShape:
            return text(kShapeFragment);
        case ShaderTarget::kScreen:
            return text(kScreenFragment);
        case ShaderTarget::kMesh:
            return text(kMeshFragment);
        case ShaderTarget::kSprite:
        case ShaderTarget::kParticle:
            break;
    }
    return text(kSpriteFragment);
}

/// @return The statement that fills `ayloInstance` (4 vec4, a global of a screen effect's vertex stage) with
/// @p shader's instance defaults, their bits as they are, for main(): a screen effect has no drawing to carry its own.
/// A statement, not a constant: GLSL does not fold uintBitsToFloat() in a constant's initializer.
std::string screenInstanceValues(const ParsedShader& shader) {
    std::string glsl = "    ayloInstance = vec4[4](";
    for (std::size_t vector = 0; vector < shader.instanceDefaults.size(); ++vector) {
        const glm::vec4& value = shader.instanceDefaults.at(vector);
        glsl += std::format("{}uintBitsToFloat(uvec4({}u, {}u, {}u, {}u))", vector == 0 ? "" : ", ",
                            std::bit_cast<std::uint32_t>(value.x), std::bit_cast<std::uint32_t>(value.y),
                            std::bit_cast<std::uint32_t>(value.z), std::bit_cast<std::uint32_t>(value.w));
    }
    glsl += ");\n";
    return glsl;
}

/// @return Where @p target's main() reads the instance values from: 4 vec4.
std::string_view instanceSource(ShaderTarget target) noexcept {
    switch (target) {
        case ShaderTarget::kParticle:
            return "ayloParticles.instance";
        case ShaderTarget::kMesh:
            return "ayloMeshDraws[ayloDraw].instance";
        case ShaderTarget::kSprite:
        case ShaderTarget::kGlyph:
        case ShaderTarget::kShape:
        case ShaderTarget::kScreen:
            break;
    }
    return "ayloInstance";
}

/// @return The statements that fill the instance values from @p source (4 vec4), for main().
std::string loadInstanceValues(const ParsedShader& shader, std::string_view source) {
    std::string glsl;
    for (const DeclaredValue& declared : shader.instanceValues) {
        glsl += std::format("    {} = {};\n", declared.value.name, instanceAccess(declared.value, source));
    }
    return glsl;
}

}  // namespace

std::string blankFunction(std::string_view body, std::string_view name) {
    std::string blanked{body};
    const std::string signature = std::format("void {}", name);
    for (std::size_t at = blanked.find(signature); at != std::string::npos; at = blanked.find(signature, at + 1)) {
        const std::size_t after = at + signature.size();
        const std::size_t parenthesis = blanked.find_first_not_of(" \t\r\n", after);
        if (parenthesis == std::string::npos || blanked.at(parenthesis) != '(') {
            continue;
        }
        const std::size_t brace = blanked.find('{', parenthesis);
        if (brace == std::string::npos) {
            return blanked;
        }
        std::size_t depth = 0;
        std::size_t end = brace;
        for (; end < blanked.size(); ++end) {
            if (blanked.at(end) == '{') {
                ++depth;
            } else if (blanked.at(end) == '}' && --depth == 0) {
                break;
            }
        }
        for (std::size_t i = at; i <= end && i < blanked.size(); ++i) {
            if (blanked.at(i) != '\n') {
                blanked.at(i) = ' ';
            }
        }
        return blanked;
    }
    return blanked;
}

std::string assembleShader(const ParsedShader& shader, ShaderTarget target, ShaderStage stage) {
    const bool particle = target == ShaderTarget::kParticle;
    const bool mesh = target == ShaderTarget::kMesh;
    const bool vertex = stage == ShaderStage::kVertex;
    std::string glsl = std::format("#version 450\n{}", definesOf(shader, target, stage));
    glsl += text(kCommon);
    if (particle) {
        glsl += text(kParticleConstants);
    }
    // A screen effect's vertex stage has no drawing to carry instance values: their defaults are written in. A mesh
    // reads its draw's from the frame's buffer of mesh draws.
    const bool screenValues = target == ShaderTarget::kScreen && vertex && !shader.instanceValues.empty();
    if (screenValues) {
        glsl += "vec4 ayloInstance[4];\n";
    }
    if (!vertex) {
        glsl += text(kFragmentCommon);
        if (mesh && shader.lit) {
            glsl += text(kLighting);
        }
        if (!particle && !mesh) {
            glsl += text(kInstanceInput);
        }
    }
    const std::string_view stageTemplate = vertex ? vertexTemplate(target) : fragmentTemplate(target);
    const std::string shaderCode =
        isEmpty(shader)
            ? std::string{}
            : std::format("{}{}\n#line 1\n{}\n", declareValues(shader), declareVaryings(shader, target, vertex),
                          vertex ? blankFunction(blankFunction(shader.body, "fragment"), "light")
                                 : blankFunction(shader.body, "vertex"));
    const bool calls = vertex ? shader.hasVertex : shader.hasFragment;
    const std::string_view call = vertex ? "    vertex();" : "    fragment();";
    const std::string mainCode =
        std::format("{}{}{}", screenValues ? screenInstanceValues(shader) : std::string{},
                    loadInstanceValues(shader, instanceSource(target)), calls ? call : std::string_view{});
    glsl += replaceMarker(replaceMarker(std::string{stageTemplate}, kShaderMarker, shaderCode), kMainMarker, mainCode);
    return glsl;
}

}  // namespace aylo::plugins::shader::detail
