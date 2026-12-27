/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Thumbnails
*/

#include "Thumbnails.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <future>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "core/vfs/FileSource.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/preview/ModelFile.hpp"
#include "editor/preview/Subject.hpp"
#include "plugins/graphics/ImageDecoding.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/ShaderHandles.hpp"

namespace aylo::editor::preview {

namespace {
namespace cr = contract::renderer;
using panels::AssetKind;

/// How long, in updates, a picture waits for the models and materials it shows: past it, it is made of what there is.
constexpr std::uint32_t kLongestWait = 120;
/// How long a model stays once its picture is asked for: more than one frame, as a window resized may skip some.
constexpr std::uint64_t kModelStays = 5;

/// @return Whether files of @p kind are read here, by another thread, rather than shown through the game's assets.
bool isReadHere(AssetKind kind) { return kind == AssetKind::kImage || kind == AssetKind::kModel; }

/// @return The name in the game's MaterialAssets of what shows the file @p path of @p kind; empty if none does.
std::string materialNameOf(const std::string& path, AssetKind kind) {
    if (kind == AssetKind::kMaterial) {
        return path;
    }
    return kind == AssetKind::kShader ? shaderMaterialName(path) : std::string{};
}
}  // namespace

bool Thumbnails::hasPicture(AssetKind kind) noexcept {
    switch (kind) {
        case AssetKind::kImage:
        case AssetKind::kModel:
        case AssetKind::kMaterial:
        case AssetKind::kShader:
        case AssetKind::kScene:
        case AssetKind::kActor:
        case AssetKind::kCapsule:
            return true;
        default:
            return false;
    }
}

const Thumbnails::Thumbnail& Thumbnails::find(const std::string& path, AssetKind kind,
                                              std::filesystem::file_time_type written) {
    Entry& entry = _entries[path];
    entry.kind = kind;
    entry.written = written;
    entry.seen = _update;
    entry.order = _order++;
    return entry.thumbnail;
}

std::size_t Thumbnails::getCount() const noexcept {
    return static_cast<std::size_t>(std::ranges::count_if(
        _entries, [](const auto& known) { return known.second.thumbnail.texture != cr::TextureId{}; }));
}

Thumbnails::Stamp Thumbnails::stampOf(const ecs::World& world, const std::string& path, const Entry& entry) {
    Stamp stamp{.written = entry.written, .material = {}, .values = std::nullopt, .versions = {}};
    if (const std::string name = materialNameOf(path, entry.kind); !name.empty()) {
        const core::asset::AssetId id = core::asset::AssetId::fromPath(name);
        const ecs::Resources& resources = world.getResources();
        if (const auto* materials = resources.get<plugins::shader::MaterialAssets>()) {
            const plugins::shader::Material* material = materials->get(id);
            stamp.values = material != nullptr ? std::optional{*material} : std::nullopt;
        }
        if (const auto* handles = resources.get<plugins::shader::ShaderHandles>()) {
            const plugins::shader::ShaderHandles::Material* created = handles->getMaterial(id);
            stamp.material = created != nullptr ? created->material : cr::MaterialId{};
        }
    } else if (!isReadHere(entry.kind)) {
        stamp.versions = capsuleVersions(world, path);
    }
    return stamp;
}

std::unordered_map<std::string, Thumbnails::Entry>::iterator Thumbnails::nextOf(const ecs::World& world,
                                                                                cr::IRenderer& renderer) {
    auto next = _entries.end();
    for (auto known = _entries.begin(); known != _entries.end(); ++known) {
        const Entry& entry = known->second;
        if (entry.seen != _update || (next != _entries.end() && next->second.order < entry.order)) {
            continue;
        }
        if (entry.kind != AssetKind::kImage && !renderer.supportsPictures()) {
            continue;
        }
        if (!entry.made || *entry.made != stampOf(world, known->first, entry)) {
            next = known;
        }
    }
    return next;
}

void Thumbnails::start(const std::string& path, const Entry& entry, Stamp stamp, const std::filesystem::path& assets) {
    Job& job = _job.emplace(Job{.path = path, .stamp = std::move(stamp), .read = std::nullopt});
    if (isReadHere(entry.kind)) {
        job.read = std::async(std::launch::async, &Thumbnails::readFile, path, entry.kind, assets);
    }
}

Thumbnails::ReadFile Thumbnails::readFile(const std::string& path, AssetKind kind,
                                          const std::filesystem::path& assets) {
    ReadFile read;
    try {
        const core::vfs::DirectorySource source{assets};
        if (kind == AssetKind::kModel) {
            read.model = readModelFile(path, source, kSide * 2);
        } else {
            plugins::graphics::DecodedImage image =
                plugins::graphics::decodeImage(path, core::vfs::readBytes(source, path));
            read.imageSize = image.size;
            read.image = shrink(std::move(image), kSide);
        }
    } catch (const std::exception& error) {
        read.error = error.what();
    }
    return read;
}

void Thumbnails::clear(Entry& entry, cr::IRenderer& renderer) {
    if (entry.thumbnail.texture != cr::TextureId{}) {
        renderer.destroy(entry.thumbnail.texture);
    }
    entry.thumbnail = Thumbnail{};
}

void Thumbnails::draw(Entry& entry, const Subject& subject, cr::IRenderer& renderer) {
    entry.thumbnail.size = glm::uvec2{kSide};
    entry.thumbnail.error.clear();
    entry.thumbnail.texture =
        renderer.drawPicture(makePicture(subject, Orbit{}, entry.thumbnail.size), entry.thumbnail.texture);
}

void Thumbnails::show(Entry& entry, ReadFile read, cr::IRenderer& renderer) {
    if (read.error.empty()) {
        try {
            if (read.image) {
                clear(entry, renderer);
                const bool isSmall = read.imageSize == read.image->size;  // pixel art stays sharp
                entry.thumbnail.texture = renderer.createTexture(
                    cr::TextureDesc{.size = read.image->size,
                                    .filter = isSmall ? cr::TextureFilter::kNearest : cr::TextureFilter::kLinear},
                    read.image->pixels);
                entry.thumbnail.size = read.image->size;
            } else if (read.model) {
                const GpuModel model = createModel(*read.model, renderer);
                _retired.push_back(Retired{.model = model, .until = _update + kModelStays});
                draw(entry, modelSubject(model), renderer);
            }
            return;
        } catch (const std::exception& error) {
            read.error = error.what();
        }
    }
    clear(entry, renderer);
    entry.thumbnail.error = std::move(read.error);
}

bool Thumbnails::advance(Job& job, ecs::World& world, Entry& entry, cr::IRenderer& renderer) {
    if (job.read) {
        if (job.read->wait_for(std::chrono::seconds{0}) != std::future_status::ready) {
            return false;
        }
        show(entry, job.read->get(), renderer);
        return true;
    }
    Subject subject;
    if (entry.kind == AssetKind::kMaterial || entry.kind == AssetKind::kShader) {
        subject.error =
            entry.kind == AssetKind::kMaterial ? ensureMaterial(world, job.path) : ensureShader(world, job.path);
        if (subject.error.empty()) {
            if (!_square) {
                _square = makeSquare(renderer);
            }
            subject = materialSubject(world, materialNameOf(job.path, entry.kind), MaterialShape::kSphere, *_square);
        } else {
            subject.state = SubjectState::kFailed;
        }
    } else {
        subject = capsuleSubject(world, job.path);
    }
    if (subject.state == SubjectState::kLoading && job.waited < kLongestWait) {
        ++job.waited;
        return false;
    }
    if (subject.models.empty() && subject.sprites.empty() && subject.shapes.empty()) {
        clear(entry, renderer);
        entry.thumbnail.error = std::move(subject.error);
    } else {
        draw(entry, subject, renderer);
    }
    // Loading the material, or waiting for it, changed what it is made from.
    job.stamp = stampOf(world, job.path, entry);
    return true;
}

void Thumbnails::update(ecs::World& world, const std::filesystem::path& assets, cr::IRenderer& renderer) {
    if (!_job) {
        if (const auto next = nextOf(world, renderer); next != _entries.end()) {
            start(next->first, next->second, stampOf(world, next->first, next->second), assets);
        }
    }
    if (_job) {
        Job& job = *_job;
        const auto entry = _entries.find(job.path);
        if (entry == _entries.end()) {
            _job.reset();
        } else if (advance(job, world, entry->second, renderer)) {
            entry->second.made = std::move(job.stamp);
            _job.reset();
        }
    }
    tidy(renderer);
    ++_update;
    _order = 0;
}

void Thumbnails::tidy(cr::IRenderer& renderer) {
    std::erase_if(_retired, [&](const Retired& retired) {
        if (retired.until > _update) {
            return false;
        }
        destroyModel(retired.model, renderer);
        return true;
    });
    while (_entries.size() > kMostKept) {
        const auto oldest = std::ranges::min_element(_entries, {}, [](const auto& known) { return known.second.seen; });
        // One on screen stays, whatever their number, and so does the one being made.
        if (oldest->second.seen + 1 >= _update || (_job && _job->path == oldest->first)) {
            return;
        }
        clear(oldest->second, renderer);
        _entries.erase(oldest);
    }
}

}  // namespace aylo::editor::preview
