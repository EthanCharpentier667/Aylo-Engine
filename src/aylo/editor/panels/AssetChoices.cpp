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
}  // namespace

bool isFileField(std::string_view field) noexcept { return kindOfField(field).has_value(); }

std::vector<std::string> findAssetChoices(const std::filesystem::path& assets, std::string_view field) {
    const std::optional<AssetKind> kind = kindOfField(field);
    if (!kind) {
        return {};
    }
    std::vector<std::string> files;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator entry{assets, error}, end; !error && entry != end;
         entry.increment(error)) {
        if (!entry->is_regular_file(error)) {
            continue;
        }
        const std::string relative = entry->path().lexically_relative(assets).generic_string();
        // A font of the engine is a pair of files made from one (`.json` and `.png`), told by what is in it.
        if (*kind == AssetKind::kFont ? scene::isFontFile(entry->path()) : kindOf(relative, false) == *kind) {
            files.push_back(relative);
        }
    }
    std::ranges::sort(files);
    std::vector<std::string> choices;
    if (field == "mesh") {
        choices.assign(plugins::mesh::getBuiltinMeshNames().begin(), plugins::mesh::getBuiltinMeshNames().end());
    }
    choices.insert(choices.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
    return choices;
}

}  // namespace aylo::editor::panels
