/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TextureAssets
*/

#include "TextureAssets.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "core/asset/AssetFiles.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/graphics/ImageDecoding.hpp"
#include "plugins/graphics/Ktx2Decoding.hpp"

namespace aylo::plugins::graphics {
namespace {
/// @brief Bytes of one pixel: RGBA, 8 bits per channel.
constexpr std::size_t kChannels = 4;
}  // namespace

void TextureAssets::setDirectory(std::filesystem::path directory) {
    _source = std::make_shared<core::vfs::DirectorySource>(std::move(directory));
}

void TextureAssets::setSource(std::shared_ptr<const core::vfs::FileSource> source) {
    _source = source ? std::move(source) : std::make_shared<core::vfs::DirectorySource>(std::filesystem::path{});
}

const core::vfs::FileSource& TextureAssets::getSource() const noexcept { return *_source; }

std::size_t TextureAssets::getCount() const noexcept { return _entries.size(); }

core::asset::AssetId TextureAssets::load(const std::filesystem::path& path,
                                         const contract::renderer::TextureDesc& desc) {
    return request(core::asset::normalizePath(path), {}, {}, desc);
}

core::asset::AssetId TextureAssets::load(const std::string& name, std::span<const std::byte> encoded,
                                         const contract::renderer::TextureDesc& desc) {
    return request(core::asset::normalizePath(name), {encoded.begin(), encoded.end()}, {}, desc);
}

core::asset::AssetId TextureAssets::loadPixels(const std::string& name, std::span<const std::byte> pixels,
                                               const contract::renderer::TextureDesc& desc) {
    const std::size_t expected = static_cast<std::size_t>(desc.size.x) * desc.size.y * kChannels;
    if (desc.size.x == 0 || desc.size.y == 0 || pixels.size() != expected) {
        throw core::asset::exceptions::AssetLoadException{
            std::format("Texture '{}': {} bytes for {}x{} RGBA pixels", name, pixels.size(), desc.size.x, desc.size.y)};
    }
    return request(core::asset::normalizePath(name), {}, {pixels.begin(), pixels.end()}, desc);
}

const TextureAssets::Entry* TextureAssets::get(core::asset::AssetId id) const {
    const auto found = _entries.find(id);
    return found != _entries.end() ? &found->second : nullptr;
}

std::optional<contract::renderer::TextureId> TextureAssets::getTexture(core::asset::AssetId id) const {
    const Entry* entry = get(id);
    return entry != nullptr && entry->state == AssetState::kLoaded ? std::optional{entry->texture} : std::nullopt;
}

bool TextureAssets::unload(core::asset::AssetId id) {
    const auto found = _entries.find(id);
    if (found == _entries.end()) {
        return false;
    }
    if (found->second.state == AssetState::kLoaded) {
        _unloaded.push_back(found->second.texture);
    }
    std::erase(_queued, id);
    _entries.erase(found);
    return true;
}

const std::vector<core::asset::AssetId>& TextureAssets::getQueued() const noexcept { return _queued; }

void TextureAssets::setLoaded(core::asset::AssetId id, contract::renderer::TextureId texture,
                              const contract::renderer::TextureDesc& desc) {
    if (Entry* entry = dequeue(id)) {
        entry->state = AssetState::kLoaded;
        entry->texture = texture;
        entry->desc = desc;
        entry->encoded = {};
        entry->pixels = {};
    }
}

void TextureAssets::setFailed(core::asset::AssetId id, std::string error) {
    if (Entry* entry = dequeue(id)) {
        entry->state = AssetState::kFailed;
        entry->error = std::move(error);
        entry->encoded = {};
        entry->pixels = {};
    }
}

std::vector<contract::renderer::TextureId> TextureAssets::takeUnloaded() { return std::exchange(_unloaded, {}); }

core::asset::AssetId TextureAssets::request(std::string path, std::vector<std::byte> encoded,
                                            std::vector<std::byte> pixels,
                                            const contract::renderer::TextureDesc& desc) {
    const core::asset::AssetId id = core::asset::AssetId::fromPath(path);
    if (const Entry* known = get(id)) {
        if (known->path != path) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Texture '{}' has the same id as '{}': rename one of them", path, known->path)};
        }
        return id;
    }
    _entries.emplace(
        id, Entry{.path = std::move(path), .desc = desc, .encoded = std::move(encoded), .pixels = std::move(pixels)});
    _queued.push_back(id);
    return id;
}

TextureAssets::Entry* TextureAssets::dequeue(core::asset::AssetId id) {
    const auto queued = std::ranges::find(_queued, id);
    if (queued == _queued.end()) {
        return nullptr;
    }
    _queued.erase(queued);
    return &_entries.at(id);
}

void updateTextures(TextureAssets& assets, contract::renderer::IRenderer& renderer) {
    for (const contract::renderer::TextureId texture : assets.takeUnloaded()) {
        renderer.destroy(texture);
    }
    const std::vector<core::asset::AssetId> queued = assets.getQueued();
    for (const core::asset::AssetId id : queued) {
        const TextureAssets::Entry& entry = *assets.get(id);
        try {
            contract::renderer::TextureDesc desc = entry.desc;
            if (!entry.pixels.empty()) {
                assets.setLoaded(id, renderer.createTexture(desc, entry.pixels), desc);
                continue;
            }
            const std::vector<std::byte> file =
                entry.encoded.empty() ? core::vfs::readBytes(assets.getSource(), entry.path) : entry.encoded;
            if (isKtx2(file)) {
                const DecodedTexture decoded = decodeKtx2(
                    entry.path, file, desc,
                    [&renderer](contract::renderer::TextureFormat format, contract::renderer::TextureLayout layout,
                                contract::renderer::TextureEncoding encoding) {
                        return renderer.supportsTexture(format, layout, encoding);
                    });
                assets.setLoaded(id, renderer.createTexture(decoded.desc, decoded.pixels), decoded.desc);
                continue;
            }
            const DecodedImage image = decodeImage(entry.path, file);
            desc.size = image.size;
            if (image.hdr) {
                desc.encoding = contract::renderer::TextureEncoding::kHdr;
            }
            assets.setLoaded(id, renderer.createTexture(desc, image.pixels), desc);
        } catch (const std::exception& error) {
            const std::string message = std::format("Texture {}", error.what());
            std::cerr << "[TextureAssets] " << message << '\n';
            assets.setFailed(id, message);
        }
    }
}
}  // namespace aylo::plugins::graphics
