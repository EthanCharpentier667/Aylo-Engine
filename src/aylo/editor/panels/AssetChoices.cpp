/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetChoices
*/

#include "AssetChoices.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "AssetKind.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "plugins/mesh/BuiltinMeshes.hpp"
#include "plugins/shader/BuiltinShaders.hpp"

namespace aylo::editor::panels {

namespace {
/// @brief The names the components of the engine give their asset fields, with the kind of file each holds.
constexpr auto kFields = std::to_array<std::pair<std::string_view, AssetKind>>({
    {"mesh", AssetKind::kModel},
    {"animations", AssetKind::kModel},
    {"material", AssetKind::kMaterial},
    {"materials", AssetKind::kMaterial},
    {"texture", AssetKind::kImage},
    {"image", AssetKind::kImage},
    {"font", AssetKind::kFont},
    {"sound", AssetKind::kAudio},
    {"effect", AssetKind::kParticles},
    {"graph", AssetKind::kAnimGraph},
    {"atlas", AssetKind::kData},
    {"map", AssetKind::kData},
});

/// @return The kind of file @p field holds, if it holds one.
std::optional<AssetKind> kindOfField(std::string_view field) noexcept {
    const std::span<const std::pair<std::string_view, AssetKind>> fields{kFields};
    const auto found = std::ranges::find(fields, field, &std::pair<std::string_view, AssetKind>::first);
    return found != fields.end() ? std::optional{found->second} : std::nullopt;
}

/// @return Whether the file @p path has one of the functions of a shader, vertex() or fragment(): a library has none.
bool isShaderFile(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    return text.contains("void fragment(") || text.contains("void vertex(");
}

/// @return The files of @p assets that @p keep accepts, by their path in it, sorted.
template <typename Keep>
std::vector<std::string> findFiles(const std::filesystem::path& assets, const Keep& keep) {
    std::vector<std::string> files;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator entry{assets, error}, end; !error && entry != end;
         entry.increment(error)) {
        if (entry->is_regular_file(error)) {
            std::string relative = entry->path().lexically_relative(assets).generic_string();
            if (keep(entry->path(), relative)) {
                files.push_back(std::move(relative));
            }
        }
    }
    std::ranges::sort(files);
    return files;
}
}  // namespace

bool isFileField(std::string_view field) noexcept { return kindOfField(field).has_value(); }

std::vector<std::string> findAssetChoices(const std::filesystem::path& assets, std::string_view field) {
    const std::optional<AssetKind> kind = kindOfField(field);
    if (!kind) {
        return {};
    }
    std::vector<std::string> files = findFiles(assets, [&](const std::filesystem::path& file, const std::string& path) {
        // A font of the engine is a pair of files made from one (`.json` and `.png`), told by what is in it.
        return *kind == AssetKind::kFont ? scene::isFontFile(file) : kindOf(path, false) == *kind;
    });
    std::vector<std::string> choices;
    if (field == "mesh") {
        choices.assign(plugins::mesh::getBuiltinMeshNames().begin(), plugins::mesh::getBuiltinMeshNames().end());
    }
    choices.insert(choices.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
    return choices;
}

std::vector<std::string> findShaderChoices(const std::filesystem::path& assets) {
    const std::span<const std::string_view> engine = plugins::shader::getModelShaderNames();
    std::vector<std::string> choices{engine.begin(), engine.end()};
    std::vector<std::string> files = findFiles(assets, [](const std::filesystem::path& file, const std::string& path) {
        return kindOf(path, false) == AssetKind::kShader && isShaderFile(file);
    });
    choices.insert(choices.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
    return choices;
}

std::vector<std::string> findScenes(const std::filesystem::path& assets) {
    std::vector<std::string> scenes;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator entry{assets, error}, end; !error && entry != end;
         entry.increment(error)) {
        if (entry->path().extension() == ".scene") {
            scenes.push_back(entry->path().lexically_relative(assets).generic_string());
        }
    }
    std::ranges::sort(scenes);
    return scenes;
}

}  // namespace aylo::editor::panels
