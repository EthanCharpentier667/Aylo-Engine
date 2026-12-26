/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ShaderParser
*/

#include "plugins/shader/detail/ShaderParser.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <locale>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "plugins/shader/RenderStateNames.hpp"
#include "plugins/shader/exceptions/ShaderExceptions.hpp"

namespace aylo::plugins::shader::detail {

namespace {

using contract::renderer::ShaderValueType;

/// @brief Names a shader cannot declare: the engine's built-ins (docs/Shaders.md).
constexpr auto kBuiltins = std::to_array<std::string_view>({"VERTEX",
                                                            "UV",
                                                            "COLOR",
                                                            "TEXTURE",
                                                            "TIME",
                                                            "SCREEN_TEXTURE",
                                                            "SCREEN_UV",
                                                            "NORMAL",
                                                            "SCREEN_PIXEL_SIZE",
                                                            "MODEL_MATRIX",
                                                            "INV_MODEL_MATRIX",
                                                            "NORMAL_MATRIX",
                                                            "AABB_MIN",
                                                            "AABB_MAX",
                                                            "WORLD_POSITION",
                                                            "LOCAL_POSITION",
                                                            "VIEW_DIR",
                                                            "CAMERA_POSITION",
                                                            "VIEW_MATRIX",
                                                            "PROJECTION_MATRIX",
                                                            "INV_VIEW_MATRIX",
                                                            "INV_PROJECTION_MATRIX",
                                                            "FRONT_FACING",
                                                            "FRAGCOORD",
                                                            "ALPHA_SCISSOR",
                                                            "ALBEDO",
                                                            "ALPHA",
                                                            "METALLIC",
                                                            "ROUGHNESS",
                                                            "SPECULAR",
                                                            "EMISSION",
                                                            "AO",
                                                            "ENV_DIFFUSE",
                                                            "ENV_SPECULAR",
                                                            "LIGHT_DIR",
                                                            "LIGHT_COLOR",
                                                            "ATTENUATION",
                                                            "SHADOW",
                                                            "DIFFUSE_LIGHT",
                                                            "TANGENT",
                                                            "BINORMAL",
                                                            "VERTEX_COLOR",
                                                            "UV2",
                                                            "SPECULAR_LIGHT",
                                                            "DEPTH_TEXTURE",
                                                            "SCENE_TEXTURE",
                                                            "PREVIOUS_FRAME"});

/// @return @p names quoted and joined, for a message.
std::string joinNames(std::span<const std::string_view> names) {
    std::string joined;
    for (const std::string_view name : names) {
        joined += std::format("{}'{}'", joined.empty() ? "" : ", ", name);
    }
    return joined;
}

/// @brief The types a varying may have.
constexpr std::array<std::string_view, 5> kVaryingTypes{"float", "vec2", "vec3", "vec4", "int"};

/// @brief The line that makes a shader a screen effect (ParsedShader::screen).
constexpr std::string_view kScreenPragma = "#pragma screen";
constexpr std::string_view kMeshPragma = "#pragma mesh";
constexpr std::string_view kLitPragma = "#pragma lit";
constexpr std::string_view kShadowOffPragma = "#pragma shadow off";

/// @brief What the parser knows of a value type: its GLSL name, its components, its std430 size and alignment.
struct TypeInfo {
    std::string_view name;                          ///< As written in GLSL.
    ShaderValueType type{ShaderValueType::kFloat};  ///< Its contract value.
    std::uint32_t components{1};                    ///< Numbers in a default.
    std::uint32_t alignment{4};                     ///< std140 and std430 alignment, in bytes.
};

/// @brief The value types a shader may declare.
constexpr std::array<TypeInfo, 5> kTypes{{
    {.name = "float", .type = ShaderValueType::kFloat, .components = 1, .alignment = 4},
    {.name = "vec2", .type = ShaderValueType::kVec2, .components = 2, .alignment = 8},
    {.name = "vec3", .type = ShaderValueType::kVec3, .components = 3, .alignment = 16},
    {.name = "vec4", .type = ShaderValueType::kVec4, .components = 4, .alignment = 16},
    {.name = "int", .type = ShaderValueType::kInt, .components = 1, .alignment = 4},
}};

/// @brief A value read from a declaration, before it is laid out.
struct Declaration {
    bool instance{false};                     ///< `instance uniform`.
    std::string type;                         ///< The GLSL type.
    std::string name;                         ///< The value's name.
    std::optional<std::string> defaultValue;  ///< The text after `=`, trimmed.
};

/// @brief Throws a ShaderException naming the shader and the line.
[[noreturn]] void fail(std::string_view shader, std::uint32_t line, std::string_view problem) {
    throw exceptions::ShaderException{std::format("Shader '{}', line {}: {}", shader, line, problem)};
}

/// @return @p text without its leading and trailing spaces.
std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

/// @return Whether @p name is a GLSL identifier.
bool isIdentifier(std::string_view name) noexcept {
    const auto isStart = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_'; };
    const auto isPart = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; };
    return !name.empty() && isStart(name.front()) && std::ranges::all_of(name, isPart);
}

/// @return @p line without its comments, @p inComment telling whether a block comment is still open at its end.
std::string removeComments(std::string_view line, bool& inComment) {
    std::string code;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (inComment) {
            if (line.substr(i, 2) == "*/") {
                inComment = false;
                ++i;
            }
            continue;
        }
        if (line.substr(i, 2) == "//") {
            break;
        }
        if (line.substr(i, 2) == "/*") {
            inComment = true;
            ++i;
            continue;
        }
        code += line.at(i);
    }
    return code;
}

/// @return The declaration on @p code, already stripped of comments and starting with `uniform` or `instance`.
Declaration readDeclaration(std::string_view code, std::string_view shader, std::uint32_t line) {
    const auto semicolon = code.find(';');
    if (semicolon == std::string_view::npos || !trim(code.substr(semicolon + 1)).empty()) {
        fail(shader, line, "a declaration ends with ';' and is alone on its line");
    }
    std::string_view head = code.substr(0, semicolon);
    Declaration declaration;
    if (const auto equal = head.find('='); equal != std::string_view::npos) {
        declaration.defaultValue = std::string{trim(head.substr(equal + 1))};
        head = head.substr(0, equal);
    }
    std::vector<std::string> words;
    std::istringstream stream{std::string{head}};
    for (std::string word; stream >> word;) {
        words.push_back(std::move(word));
    }
    if (!words.empty() && words.front() == "instance") {
        declaration.instance = true;
        words.erase(words.begin());
    }
    if (words.size() != 3 || words.at(0) != "uniform") {
        fail(shader, line, "expected '[instance] uniform <type> <name> [= <default>];'");
    }
    declaration.type = words.at(1);
    declaration.name = words.at(2);
    if (!isIdentifier(declaration.name)) {
        fail(shader, line, std::format("'{}' is not a name (arrays are not supported)", declaration.name));
    }
    return declaration;
}

/// @return The number written in @p text, read whatever the locale.
std::optional<float> readNumber(std::string_view text) {
    std::istringstream stream{std::string{trim(text)}};
    stream.imbue(std::locale::classic());
    float value = 0.0F;
    if (!(stream >> value) || !stream.eof()) {
        return std::nullopt;
    }
    return value;
}

/// @return The @p components numbers of the default @p text of a @p type: a number, or `type(...)` of one number
/// (every component) or of one number per component.
std::vector<float> readDefault(std::string_view text, const TypeInfo& type, std::string_view shader,
                               std::uint32_t line) {
    std::vector<std::string_view> parts;
    if (text.starts_with(type.name) && trim(text.substr(type.name.size())).starts_with('(') && text.ends_with(')')) {
        std::string_view arguments = trim(text.substr(type.name.size()));
        arguments = arguments.substr(1, arguments.size() - 2);
        for (std::size_t start = 0;;) {
            const auto comma = arguments.find(',', start);
            parts.push_back(arguments.substr(start, comma - start));
            if (comma == std::string_view::npos) {
                break;
            }
            start = comma + 1;
        }
    } else {
        parts.push_back(text);
    }
    std::vector<float> numbers;
    for (const std::string_view part : parts) {
        const std::optional<float> number = readNumber(part);
        if (!number) {
            fail(shader, line, std::format("cannot read '{}' as a default of type {}", text, type.name));
        }
        numbers.push_back(*number);
    }
    if (numbers.size() == 1) {
        numbers.resize(type.components, numbers.front());
    }
    if (numbers.size() != type.components) {
        fail(shader, line, std::format("a {} default has {} numbers", type.name, type.components));
    }
    return numbers;
}

/// @brief Writes @p numbers, of @p type, at @p offset of @p block: floats, or one int32.
void writeDefault(std::span<std::byte> block, std::uint32_t offset, const TypeInfo& type,
                  const std::vector<float>& numbers) {
    if (type.type == ShaderValueType::kInt) {
        const auto value = static_cast<std::int32_t>(numbers.front());
        std::memcpy(block.subspan(offset, sizeof(value)).data(), &value, sizeof(value));
        return;
    }
    std::memcpy(block.subspan(offset, numbers.size() * sizeof(float)).data(), numbers.data(),
                numbers.size() * sizeof(float));
}

/// @return The value type named @p name, or nullptr if it is not one.
const TypeInfo* findType(std::string_view name) noexcept {
    for (const TypeInfo& type : kTypes) {
        if (type.name == name) {
            return &type;
        }
    }
    return nullptr;
}

/// @return @p value rounded up to a multiple of @p alignment.
std::uint32_t alignUp(std::uint32_t value, std::uint32_t alignment) noexcept {
    return (value + alignment - 1) / alignment * alignment;
}

/// @return Whether @p code, stripped of comments and with its spaces collapsed, defines `void <function>()`.
bool definesFunction(std::string_view code, std::string_view function) {
    return code.contains(std::format("void {}(", function));
}

/// @return @p code with every run of spaces made one space, and no space before '('.
std::string collapseSpaces(std::string_view code) {
    std::string collapsed;
    for (const char c : code) {
        const bool space = std::isspace(static_cast<unsigned char>(c)) != 0;
        if (space && (collapsed.empty() || collapsed.back() == ' ')) {
            continue;
        }
        if (c == '(' && !collapsed.empty() && collapsed.back() == ' ') {
            collapsed.pop_back();
        }
        collapsed += space ? ' ' : c;
    }
    return collapsed;
}

}  // namespace

namespace {

/// @return The textures the sampler @p type reads, or nothing if it is no sampler.
std::optional<contract::renderer::TextureLayout> samplerLayout(std::string_view type) noexcept {
    if (type == "sampler2D") {
        return contract::renderer::TextureLayout::kFlat;
    }
    if (type == "sampler2DArray") {
        return contract::renderer::TextureLayout::kArray;
    }
    if (type == "samplerCube") {
        return contract::renderer::TextureLayout::kCube;
    }
    return std::nullopt;
}

/// @brief What parseShader() builds while it reads a shader.
struct Parser {
    ParsedShader shader;                   ///< The result.
    std::vector<std::byte> instanceBlock;  ///< The instance values' defaults, kShaderInstanceBytes.
    std::uint32_t materialCursor{0};       ///< End of the material block so far.
    std::uint32_t instanceCursor{0};       ///< End of the instance block so far.
    std::vector<std::string> names;        ///< Every name declared so far.

    /// @brief Adds the texture @p declaration, read by a sampler of @p layout, read on @p line.
    void addTexture(const Declaration& declaration, contract::renderer::TextureLayout layout, std::uint32_t line) {
        if (declaration.instance || declaration.defaultValue) {
            fail(shader.name, line, std::format("a texture is a plain 'uniform {} <name>;'", declaration.type));
        }
        if (shader.textures.size() == contract::renderer::kShaderMaxTextures) {
            fail(shader.name, line, std::format("more than {} textures", contract::renderer::kShaderMaxTextures));
        }
        shader.textures.push_back(
            {.name = declaration.name, .slot = static_cast<std::uint32_t>(shader.textures.size()), .layout = layout});
    }

    /// @brief Lays out the value @p declaration, read on @p line, in its block, with its default.
    void addValue(const Declaration& declaration, std::uint32_t line) {
        const TypeInfo* type = findType(declaration.type);
        if (type == nullptr) {
            fail(shader.name, line,
                 std::format("type '{}' is not float, vec2, vec3, vec4, int, sampler2D, sampler2DArray or "
                             "samplerCube",
                             declaration.type));
        }
        const std::vector<float> numbers = declaration.defaultValue
                                               ? readDefault(*declaration.defaultValue, *type, shader.name, line)
                                               : std::vector<float>(type->components, 0.0F);
        std::uint32_t& cursor = declaration.instance ? instanceCursor : materialCursor;
        const std::uint32_t offset = alignUp(cursor, type->alignment);
        cursor = offset + (type->components * 4);
        const DeclaredValue value{.value = {.name = declaration.name, .type = type->type, .offset = offset},
                                  .line = line};
        if (declaration.instance) {
            if (cursor > contract::renderer::kShaderInstanceBytes) {
                fail(shader.name, line,
                     std::format("the instance values take more than {} bytes",
                                 contract::renderer::kShaderInstanceBytes));
            }
            writeDefault(instanceBlock, offset, *type, numbers);
            shader.instanceValues.push_back(value);
        } else {
            shader.materialDefaults.resize(alignUp(cursor, 16));
            writeDefault(shader.materialDefaults, offset, *type, numbers);
            shader.materialValues.push_back(value);
        }
    }

    std::optional<std::uint32_t> renderStateLine;  ///< The first render state pragma, if any.
    bool depthGiven{false};                        ///< Whether a `#pragma depth` was read.

    /// @return Whether @p code, a line stripped of its comments, is a render state pragma, read into the shader.
    bool addRenderPragma(std::string_view code, std::uint32_t line) {
        std::vector<std::string> words;
        std::istringstream stream{std::string{code}};
        for (std::string word; stream >> word;) {
            words.push_back(std::move(word));
        }
        if (words.size() < 2 || words.at(0) != "#pragma") {
            return false;
        }
        const std::string& kind = words.at(1);
        std::string value;
        for (std::size_t index = 2; index < words.size(); ++index) {
            value += (index == 2 ? "" : " ") + words.at(index);
        }
        contract::renderer::RenderState& state = shader.renderState;
        if (kind == "cull") {
            const auto mode = cullModeNamed(value);
            if (!mode) {
                fail(shader.name, line,
                     std::format("'#pragma cull' takes {}, not '{}'", joinNames(cullModeNames()), value));
            }
            state.cull = *mode;
        } else if (kind == "blend") {
            const auto mode = blendNamed(value);
            if (!mode) {
                fail(shader.name, line,
                     std::format("'#pragma blend' takes {}, not '{}'", joinNames(blendNames()), value));
            }
            state.blend = *mode;
        } else if (kind == "depth") {
            const auto mode = depthModeNamed(value);
            if (!mode) {
                fail(shader.name, line,
                     std::format("'#pragma depth' takes {}, not '{}'", joinNames(depthModeNames()), value));
            }
            state.depth = *mode;
            depthGiven = true;
        } else if (kind == "depth_bias") {
            const std::optional<float> constant = words.size() >= 3 ? readNumber(words.at(2)) : std::nullopt;
            const std::optional<float> slope = words.size() == 4 ? readNumber(words.at(3)) : std::optional{0.0F};
            if (!constant || !slope || words.size() > 4) {
                fail(shader.name, line, "'#pragma depth_bias' takes a number, and optionally a slope factor");
            }
            state.depthBias = *constant;
            state.depthBiasSlope = *slope;
        } else {
            return false;
        }
        renderStateLine = renderStateLine.value_or(line);
        return true;
    }

    /// @brief Checks what only the whole shader tells, @p code being its code without comments and @p lastLine its
    /// last line: its functions, its pragmas together, the depth mode a blended shader defaults to.
    void finish(const std::string& code, std::uint32_t lastLine) {
        if (renderStateLine && !shader.mesh) {
            fail(shader.name, *renderStateLine, "a render state pragma is for a '#pragma mesh' shader");
        }
        if (!depthGiven && contract::renderer::isTransparent(shader.renderState)) {
            shader.renderState.depth = contract::renderer::DepthMode::kTestNoWrite;
        }
        shader.hasVertex = definesFunction(code, "vertex");
        shader.hasFragment = definesFunction(code, "fragment");
        shader.hasLight = definesFunction(code, "light");
        if (shader.lit && !shader.mesh) {
            fail(shader.name, lastLine, "'#pragma lit' is for a '#pragma mesh' shader");
        }
        if (shader.hasLight && !shader.lit) {
            fail(shader.name, lastLine, "'void light()' shades a lit surface: the shader needs '#pragma lit'");
        }
        if (!shader.hasVertex && !shader.hasFragment) {
            fail(shader.name, lastLine, "the shader defines neither 'void vertex()' nor 'void fragment()'");
        }
    }

    /// @brief Reads the varying declared on @p code, line @p line: `varying <type> <name>;`.
    void addVarying(std::string_view code, std::uint32_t line) {
        const auto semicolon = code.find(';');
        if (semicolon == std::string_view::npos || !trim(code.substr(semicolon + 1)).empty()) {
            fail(shader.name, line, "a declaration ends with ';' and is alone on its line");
        }
        std::vector<std::string> words;
        std::istringstream stream{std::string{code.substr(0, semicolon)}};
        for (std::string word; stream >> word;) {
            words.push_back(std::move(word));
        }
        if (words.size() != 3) {
            fail(shader.name, line, "expected 'varying <type> <name>;'");
        }
        const std::string& type = words.at(1);
        const std::string& name = words.at(2);
        if (std::ranges::find(kVaryingTypes, type) == kVaryingTypes.end()) {
            fail(shader.name, line, std::format("a varying is a float, vec2, vec3, vec4 or int, not '{}'", type));
        }
        if (!isIdentifier(name)) {
            fail(shader.name, line, std::format("'{}' is not a name (arrays are not supported)", name));
        }
        checkName(name, line);
        if (shader.varyings.size() == kShaderMaxVaryings) {
            fail(shader.name, line, std::format("more than {} varyings", kShaderMaxVaryings));
        }
        shader.varyings.push_back(DeclaredVarying{.type = type, .name = name, .line = line});
    }

    /// @brief Checks @p name, declared on @p line, is neither reserved nor declared already, and records it.
    void checkName(const std::string& name, std::uint32_t line) {
        if (std::ranges::find(kBuiltins, name) != kBuiltins.end() || name.starts_with("aylo") ||
            name.starts_with("gl_")) {
            fail(shader.name, line, std::format("'{}' is reserved by the engine", name));
        }
        if (std::ranges::find(names, name) != names.end()) {
            fail(shader.name, line, std::format("'{}' is declared twice", name));
        }
        names.push_back(name);
    }

    /// @brief Reads the declaration on @p code, line @p line.
    void addDeclaration(std::string_view code, std::uint32_t line) {
        const Declaration declaration = readDeclaration(code, shader.name, line);
        checkName(declaration.name, line);
        if (const std::optional<contract::renderer::TextureLayout> layout = samplerLayout(declaration.type)) {
            addTexture(declaration, *layout, line);
        } else {
            addValue(declaration, line);
        }
    }
};

}  // namespace

ParsedShader parseShader(std::string_view source, std::string_view name) {
    Parser parser{.shader = {.name = std::string{name}},
                  .instanceBlock = std::vector<std::byte>(contract::renderer::kShaderInstanceBytes)};
    ParsedShader& shader = parser.shader;
    std::string code;
    bool inComment = false;
    std::uint32_t lineNumber = 0;
    for (std::size_t start = 0; start <= source.size();) {
        const auto end = std::min(source.find('\n', start), source.size());
        const std::string_view line = source.substr(start, end - start);
        start = end + 1;
        ++lineNumber;
        const std::string lineCode = removeComments(line, inComment);
        const std::string_view trimmed = trim(lineCode);
        if (trimmed == kShadowOffPragma) {
            shader.body += '\n';
            shader.castsShadows = false;
            parser.renderStateLine = parser.renderStateLine.value_or(lineNumber);
            continue;
        }
        if (trimmed == kLitPragma) {
            shader.body += '\n';
            shader.lit = true;
            continue;
        }
        if (trimmed == kScreenPragma || trimmed == kMeshPragma) {
            shader.body += '\n';
            (trimmed == kScreenPragma ? shader.screen : shader.mesh) = true;
            continue;
        }
        if (trimmed.starts_with("#pragma ") && parser.addRenderPragma(trimmed, lineNumber)) {
            shader.body += '\n';
            continue;
        }
        if (trimmed.starts_with("varying ")) {
            shader.body += '\n';
            parser.addVarying(trimmed, lineNumber);
            continue;
        }
        if (trimmed.starts_with("uniform ") || trimmed.starts_with("instance ")) {
            shader.body += '\n';
            parser.addDeclaration(trimmed, lineNumber);
            continue;
        }
        shader.body += line;
        shader.body += '\n';
        code += lineCode;
        code += '\n';
    }
    shader.body.pop_back();  // the loop added a '\n' the source did not end with
    shader.materialSize = alignUp(parser.materialCursor, 16);
    shader.materialDefaults.resize(shader.materialSize);
    std::memcpy(shader.instanceDefaults.data(), parser.instanceBlock.data(), parser.instanceBlock.size());
    parser.finish(collapseSpaces(code), lineNumber);
    return std::move(parser.shader);
}

}  // namespace aylo::plugins::shader::detail
