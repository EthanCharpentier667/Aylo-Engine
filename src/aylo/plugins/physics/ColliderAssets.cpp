/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ColliderAssets
*/

#include "plugins/physics/ColliderAssets.hpp"

// stb_image's implementation, compiled in the only file that uses it. Static, so it cannot clash with another module
// that compiles its own copy.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION

#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/AssetLoaders.hpp"

namespace aylo::plugins::physics {
namespace {
/// @brief The images a height field is read from.
constexpr std::array<std::string_view, 5> kHeightImages{".png", ".jpg", ".jpeg", ".bmp", ".tga"};

/// @brief Frees the pixels stb_image decoded.
struct StbFree {
    void operator()(stbi_us* pixels) const noexcept { stbi_image_free(pixels); }
};

/// @throws core::asset::exceptions::AssetLoadException When a grid of @p columns by @p rows is too small or too large.
void requireGrid(std::string_view name, std::uint32_t columns, std::uint32_t rows) {
    if (columns < 2 || rows < 2 || columns > kMaxHeightFieldSide || rows > kMaxHeightFieldSide) {
        throw core::asset::exceptions::AssetLoadException{
            std::format("'{}': a height field has from 2 to {} columns and rows, got {} by {}", name,
                        kMaxHeightFieldSide, columns, rows)};
    }
}

/// @return The triangles of the model at @p path: every node of the file, its materials left out.
ColliderMesh readMesh(const std::string& path, const core::vfs::FileSource& source) {
    model::Model model = model::loadModel(path, source);
    ColliderMesh mesh{.vertices = {}, .indices = std::move(model.mesh.indices)};
    mesh.vertices.reserve(model.mesh.vertices.size());
    for (const contract::renderer::StaticMeshVertex& vertex : model.mesh.vertices) {
        mesh.vertices.push_back(vertex.position);
    }
    return mesh;
}

/// @brief Reads @p entry's file from @p source, or records why it cannot be read.
void readEntry(ColliderAssets::Entry& entry, const core::vfs::FileSource& source) {
    try {
        if (ColliderAssets::isHeightImage(entry.path)) {
            entry.heights = std::make_shared<const ColliderHeights>(
                decodeHeights(entry.path, core::vfs::readBytes(source, entry.path)));
        } else {
            entry.mesh = std::make_shared<const ColliderMesh>(readMesh(entry.path, source));
        }
        entry.state = ColliderAssetState::kLoaded;
    } catch (const std::exception& error) {
        entry.error = error.what();
        entry.state = ColliderAssetState::kFailed;
    }
}
}  // namespace

ColliderHeights decodeHeights(std::string_view name, std::span<const std::byte> encoded) {
    int width = 0;
    int height = 0;
    int fileChannels = 0;
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): stb_image reads unsigned bytes.
    const std::unique_ptr<stbi_us, StbFree> pixels{
        stbi_load_16_from_memory(reinterpret_cast<const stbi_uc*>(encoded.data()), static_cast<int>(encoded.size()),
                                 &width, &height, &fileChannels, /*desired_channels=*/1)};
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    if (pixels == nullptr) {
        throw core::asset::exceptions::AssetLoadException{
            std::format("'{}': cannot decode the image ({})", name, stbi_failure_reason())};
    }
    ColliderHeights heights{
        .columns = static_cast<std::uint32_t>(width), .rows = static_cast<std::uint32_t>(height), .heights = {}};
    requireGrid(name, heights.columns, heights.rows);
    const std::span<const stbi_us> samples{pixels.get(),
                                           static_cast<std::size_t>(width) * static_cast<std::size_t>(height)};
    heights.heights.reserve(samples.size());
    for (const stbi_us sample : samples) {
        heights.heights.push_back(static_cast<float>(sample) / static_cast<float>(std::numeric_limits<stbi_us>::max()));
    }
    return heights;
}

void ColliderAssets::setSource(std::shared_ptr<const core::vfs::FileSource> source) { _source = std::move(source); }

bool ColliderAssets::isHeightImage(std::string_view path) {
    const std::string extension = AssetLoaders::lowercase(std::filesystem::path{path}.extension().string());
    return std::ranges::find(kHeightImages, extension) != kHeightImages.end();
}

bool ColliderAssets::isColliderFile(std::string_view path) { return isHeightImage(path) || model::isModelFile(path); }

core::asset::AssetId ColliderAssets::idOf(const std::string& name) const {
    const core::asset::AssetId id = core::asset::AssetId::fromPath(name);
    if (const Entry* known = get(id); known != nullptr && known->path != name) {
        throw core::asset::exceptions::AssetLoadException{
            std::format("Collider '{}' has the same id as '{}': rename one of them", name, known->path)};
    }
    return id;
}

core::asset::AssetId ColliderAssets::load(const std::filesystem::path& path) {
    std::string name = path.lexically_normal().generic_string();
    if (!isColliderFile(name)) {
        throw core::asset::exceptions::AssetLoadException{std::format(
            "'{}': a collider is read from a model (.gltf, .glb, .fbx, .obj) or an image (.png, .jpg, .bmp, .tga)",
            name)};
    }
    const core::asset::AssetId id = idOf(name);
    _entries.try_emplace(id, Entry{.path = std::move(name)});
    return id;
}

core::asset::AssetId ColliderAssets::add(std::string_view name, ColliderHeights heights) {
    requireGrid(name, heights.columns, heights.rows);
    const std::size_t expected = static_cast<std::size_t>(heights.columns) * heights.rows;
    if (heights.heights.size() != expected) {
        throw core::asset::exceptions::AssetLoadException{
            std::format("'{}': {} columns by {} rows need {} heights, got {}", name, heights.columns, heights.rows,
                        expected, heights.heights.size())};
    }
    if (!std::ranges::all_of(heights.heights, [](float height) { return std::isfinite(height); })) {
        throw core::asset::exceptions::AssetLoadException{std::format("'{}': every height must be a number", name)};
    }
    std::string key{name};
    const core::asset::AssetId id = idOf(key);
    _entries.insert_or_assign(id, Entry{.path = std::move(key),
                                        .state = ColliderAssetState::kLoaded,
                                        .heights = std::make_shared<const ColliderHeights>(std::move(heights))});
    return id;
}

const ColliderAssets::Entry* ColliderAssets::get(core::asset::AssetId id) const {
    const auto found = _entries.find(id);
    return found != _entries.end() ? &found->second : nullptr;
}

const ColliderAssets::Entry* ColliderAssets::read(core::asset::AssetId id) {
    const auto found = _entries.find(id);
    if (found == _entries.end()) {
        return nullptr;
    }
    if (found->second.state == ColliderAssetState::kQueued) {
        if (!_source) {
            _source = std::make_shared<core::vfs::DirectorySource>(std::filesystem::path{});
        }
        readEntry(found->second, *_source);
    }
    return &found->second;
}

}  // namespace aylo::plugins::physics
