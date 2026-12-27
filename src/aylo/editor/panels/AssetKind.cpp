/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetKind
*/

#include "AssetKind.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace aylo::editor::panels {

namespace {
using Extension = std::pair<std::string_view, AssetKind>;  ///< An extension in lower case, with its dot, and its kind.

constexpr std::array kExtensions = std::to_array<Extension>({
    {".scene", AssetKind::kScene},
    {".actor", AssetKind::kActor},
    {".capsule", AssetKind::kCapsule},
    {".luau", AssetKind::kScript},
    {".lua", AssetKind::kScript},
    {".png", AssetKind::kImage},
    {".jpg", AssetKind::kImage},
    {".jpeg", AssetKind::kImage},
    {".gif", AssetKind::kImage},
    {".bmp", AssetKind::kImage},
    {".tga", AssetKind::kImage},
    {".mp3", AssetKind::kAudio},
    {".ogg", AssetKind::kAudio},
    {".wav", AssetKind::kAudio},
    {".flac", AssetKind::kAudio},
    {".ttf", AssetKind::kFont},
    {".otf", AssetKind::kFont},
    {".json", AssetKind::kData},
    {".tmj", AssetKind::kData},
    {".tmx", AssetKind::kData},
    {".txt", AssetKind::kText},
    {".md", AssetKind::kText},
    {".glsl", AssetKind::kShader},
    {".material", AssetKind::kMaterial},
    {".glb", AssetKind::kModel},
    {".gltf", AssetKind::kModel},
    {".fbx", AssetKind::kModel},
    {".obj", AssetKind::kModel},
    {".particles", AssetKind::kParticles},
    {".animgraph", AssetKind::kAnimGraph},
});

constexpr std::size_t kUtf8TwoBytes = 0x80;
constexpr std::size_t kUtf8ThreeBytes = 0x800;
constexpr std::size_t kUtf8FourBytes = 0x10000;
constexpr unsigned kContinuation = 0x80;
constexpr unsigned kSixBits = 0x3F;
}  // namespace

AssetKind kindOf(std::string_view name, bool isFolder) {
    if (isFolder) {
        return AssetKind::kFolder;
    }
    std::string extension = std::filesystem::path{name}.extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const auto& [known, kind] : kExtensions) {
        if (known == extension) {
            return kind;
        }
    }
    return AssetKind::kOther;
}

AssetKind scriptKindOf(std::string_view relative, std::span<const std::string> entries, bool isFolder) {
    const AssetKind kind = kindOf(relative, isFolder);
    if (kind != AssetKind::kScript) {
        return kind;
    }
    if (relative.ends_with(".d.luau")) {
        return AssetKind::kTypes;
    }
    if (relative.starts_with("behaviours/")) {
        return AssetKind::kBehaviour;
    }
    const std::string stem = std::filesystem::path{relative}.replace_extension().generic_string();
    return std::ranges::find(entries, stem) != entries.end() ? AssetKind::kEntry : AssetKind::kScript;
}

char32_t iconOf(AssetKind kind, bool open) {
    switch (kind) {
        case AssetKind::kFolder:
            return open ? U'\uf07c' : U'\uf07b';
        case AssetKind::kScene:
            return U'\uf1b2';
        case AssetKind::kActor:
            return U'\uf007';
        case AssetKind::kCapsule:
            return U'\uf1b3';
        case AssetKind::kScript:
            return U'\uf121';  // </>
        case AssetKind::kBehaviour:
            return U'\uf12e';  // a puzzle piece: it fits on an entity
        case AssetKind::kEntry:
            return U'\uf04b';  // play: where the scripts start
        case AssetKind::kTypes:
            return U'\uf02c';  // tags
        case AssetKind::kImage:
            return U'\uf03e';
        case AssetKind::kAudio:
            return U'\uf001';
        case AssetKind::kFont:
            return U'\uf031';
        case AssetKind::kShader:
            return U'\uf0d0';  // a magic wand
        case AssetKind::kMaterial:
            return U'\uf1fc';  // a paint brush
        case AssetKind::kParticles:
            return U'\uf06d';  // a flame
        case AssetKind::kAnimGraph:
            return U'\uf0e8';  // a sitemap: states and their transitions
        case AssetKind::kModel:
            return U'\uf487';  // a box: the scene has the cube; ImGui draws no code point above U+FFFF
        case AssetKind::kData:
            return U'\uf1c0';
        case AssetKind::kText:
            return U'\uf15c';
        case AssetKind::kOther:
            break;
    }
    return U'\uf016';
}

std::string_view labelOf(AssetKind kind) {
    switch (kind) {
        case AssetKind::kFolder:
            return "Folder";
        case AssetKind::kScene:
            return "Scene";
        case AssetKind::kActor:
            return "Actor";
        case AssetKind::kCapsule:
            return "Capsule";
        case AssetKind::kScript:
            return "Luau module";
        case AssetKind::kBehaviour:
            return "Behaviour";
        case AssetKind::kEntry:
            return "Entry point";
        case AssetKind::kTypes:
            return "Type definitions";
        case AssetKind::kImage:
            return "Image";
        case AssetKind::kAudio:
            return "Audio";
        case AssetKind::kFont:
            return "Font";
        case AssetKind::kShader:
            return "Shader";
        case AssetKind::kMaterial:
            return "Material";
        case AssetKind::kParticles:
            return "Particle effect";
        case AssetKind::kAnimGraph:
            return "Animation graph";
        case AssetKind::kModel:
            return "3D model";
        case AssetKind::kData:
            return "Data";
        case AssetKind::kText:
            return "Text";
        case AssetKind::kOther:
            break;
    }
    return "File";
}

std::uint32_t colorOf(AssetKind kind) {
    switch (kind) {
        case AssetKind::kFolder:
            return 0xE8B34A;
        case AssetKind::kScene:
            return 0x5AA9F2;
        case AssetKind::kActor:
            return 0x6CCB8B;
        case AssetKind::kCapsule:
            return 0x9C8CF2;
        case AssetKind::kScript:
            return 0x4FC1D9;
        case AssetKind::kBehaviour:
            return 0x8FD96C;
        case AssetKind::kEntry:
            return 0xF2C14F;
        case AssetKind::kTypes:
            return 0x7F8CA8;
        case AssetKind::kImage:
            return 0xE07AB0;
        case AssetKind::kAudio:
            return 0xF08C5A;
        case AssetKind::kFont:
            return 0xC4C9D4;
        case AssetKind::kShader:
            return 0xB57CF2;
        case AssetKind::kMaterial:
            return 0xF2795A;
        case AssetKind::kParticles:
            return 0xFFB347;
        case AssetKind::kAnimGraph:
            return 0x8CC8FF;
        case AssetKind::kModel:
            return 0x7AD9C2;
        case AssetKind::kData:
            return 0xD9C25A;
        case AssetKind::kText:
            return 0xB0B6C2;
        case AssetKind::kOther:
            break;
    }
    return 0x8A90A0;
}

std::string toUtf8(char32_t codePoint) {
    const auto value = static_cast<unsigned>(codePoint);
    std::string out;
    if (value < kUtf8TwoBytes) {
        out.push_back(static_cast<char>(value));
    } else if (value < kUtf8ThreeBytes) {
        out.push_back(static_cast<char>(0xC0U | (value >> 6U)));
        out.push_back(static_cast<char>(kContinuation | (value & kSixBits)));
    } else if (value < kUtf8FourBytes) {
        out.push_back(static_cast<char>(0xE0U | (value >> 12U)));
        out.push_back(static_cast<char>(kContinuation | ((value >> 6U) & kSixBits)));
        out.push_back(static_cast<char>(kContinuation | (value & kSixBits)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (value >> 18U)));
        out.push_back(static_cast<char>(kContinuation | ((value >> 12U) & kSixBits)));
        out.push_back(static_cast<char>(kContinuation | ((value >> 6U) & kSixBits)));
        out.push_back(static_cast<char>(kContinuation | (value & kSixBits)));
    }
    return out;
}

}  // namespace aylo::editor::panels
