/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetPreview
*/

#include "AssetPreview.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <future>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <utility>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "core/vfs/FileSource.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/preview/ModelFile.hpp"
#include "editor/preview/Subject.hpp"
#include "plugins/graphics/ImageDecoding.hpp"

namespace aylo::editor::preview {

namespace {
namespace cr = contract::renderer;
using panels::AssetKind;

constexpr std::uint32_t kImageSide = 1024;  ///< The biggest side of the images shown, in pixels.
constexpr float kTurnPerPixel = 0.01F;      ///< Radians per pixel of the mouse.
constexpr float kMostPitch = 1.5F;          ///< Just under a quarter turn: never over the top.
constexpr float kZoomStep = 1.15F;          ///< How much closer a notch of the wheel comes.
constexpr float kLeastZoom = 0.25F;         ///< The farthest it is seen from.
constexpr float kMostZoom = 20.0F;          ///< The closest.

/// @return Whether files of @p kind are read here, by another thread, rather than shown through the game's assets.
bool isReadHere(AssetKind kind) { return kind == AssetKind::kImage || kind == AssetKind::kModel; }
}  // namespace

void AssetPreview::show(const std::string& path, AssetKind kind, std::filesystem::file_time_type written,
                        glm::uvec2 size) {
    if (!_shown || _shown->path != path) {
        resetView();
    }
    _asked = Request{.path = path, .kind = kind, .written = written, .size = size};
}

void AssetPreview::turn(glm::vec2 pixels) {
    _orbit.yaw -= pixels.x * kTurnPerPixel;
    _orbit.pitch = std::clamp(_orbit.pitch - (pixels.y * kTurnPerPixel), -kMostPitch, kMostPitch);
}

void AssetPreview::zoom(float wheel) {
    _orbit.zoom = std::clamp(_orbit.zoom * std::pow(kZoomStep, wheel), kLeastZoom, kMostZoom);
}

void AssetPreview::resetView() { _orbit = Orbit{}; }

void AssetPreview::setShape(MaterialShape shape) noexcept { _shape = shape; }

MaterialShape AssetPreview::getShape() const noexcept { return _shape; }

cr::TextureId AssetPreview::getTexture() const noexcept { return _texture; }

glm::uvec2 AssetPreview::getSize() const noexcept { return _size; }

bool AssetPreview::isIn3D() const noexcept { return _in3D; }

bool AssetPreview::isLoading() const noexcept { return _loading; }

const std::string& AssetPreview::getError() const noexcept { return _error; }

const std::optional<AssetPreview::Facts>& AssetPreview::getFacts() const noexcept { return _facts; }

const Orbit& AssetPreview::getOrbit() const noexcept { return _orbit; }

AssetPreview::ReadFile AssetPreview::readFile(const std::string& path, AssetKind kind,
                                              const std::filesystem::path& assets) {
    ReadFile read;
    try {
        const core::vfs::DirectorySource source{assets};
        if (kind == AssetKind::kModel) {
            const ModelFile& model = read.model.emplace(readModelFile(path, source, kImageSide));
            read.facts.vertices = model.mesh.vertices.size();
            read.facts.triangles = model.mesh.indices.size() / 3;
            read.facts.parts = model.mesh.parts.size();
            read.facts.bones = model.bones;
            read.facts.bounds = cr::computeBounds(model.mesh);
        } else {
            plugins::graphics::DecodedImage image =
                plugins::graphics::decodeImage(path, core::vfs::readBytes(source, path));
            read.facts.imageSize = image.size;
            read.facts.isHdr = image.hdr;
            read.image = shrink(std::move(image), kImageSide);
        }
    } catch (const std::exception& error) {
        read.error = error.what();
    }
    return read;
}

void AssetPreview::take(cr::IRenderer& renderer) {
    if (!_read || _read->wait_for(std::chrono::seconds{0}) != std::future_status::ready) {
        return;
    }
    ReadFile read = _read->get();
    _read.reset();
    _error = std::move(read.error);
    if (!_error.empty()) {
        return;
    }
    _facts = read.facts;
    try {
        if (read.model) {
            _model = createModel(*read.model, renderer);
        } else if (read.image) {
            _texture = renderer.createTexture(
                cr::TextureDesc{.size = read.image->size,
                                .filter = std::max(read.image->size.x, read.image->size.y) < kImageSide / 4
                                              ? cr::TextureFilter::kNearest  // pixel art stays sharp
                                              : cr::TextureFilter::kLinear},
                read.image->pixels);
            _size = read.image->size;
        }
    } catch (const std::exception& error) {
        _error = error.what();
    }
}

Subject AssetPreview::subjectOf(const Request& shown, ecs::World& world, cr::IRenderer& renderer) {
    Subject subject;
    switch (shown.kind) {
        case AssetKind::kModel:
            return _model ? modelSubject(*_model) : subject;
        case AssetKind::kMaterial:
        case AssetKind::kShader: {
            const bool isShader = shown.kind == AssetKind::kShader;
            subject.error = isShader ? ensureShader(world, shown.path) : ensureMaterial(world, shown.path);
            if (!subject.error.empty()) {
                subject.state = SubjectState::kFailed;
                return subject;
            }
            if (!_square) {
                _square = makeSquare(renderer);
            }
            return materialSubject(world, isShader ? shaderMaterialName(shown.path) : shown.path, _shape, *_square);
        }
        default:
            return capsuleSubject(world, shown.path);
    }
}

void AssetPreview::clear(cr::IRenderer& renderer) {
    if (_read) {
        _dropped.push_back(std::move(*_read));  // destroying it here would wait for the file
        _read.reset();
    }
    if (_model) {
        destroyModel(*_model, renderer);
        _model.reset();
    }
    if (_texture != cr::TextureId{}) {
        renderer.destroy(_texture);
        _texture = cr::TextureId{};
    }
    _size = glm::uvec2{0};
    _error.clear();
    _facts.reset();
    _in3D = false;
    _loading = false;
}

void AssetPreview::update(ecs::World& world, const std::filesystem::path& assets, cr::IRenderer& renderer) {
    std::erase_if(_dropped, [](const std::future<ReadFile>& dropped) {
        return dropped.wait_for(std::chrono::seconds{0}) == std::future_status::ready;
    });
    std::optional<Request> asked = std::exchange(_asked, std::nullopt);
    if (!asked) {
        if (_shown) {
            clear(renderer);
            _shown.reset();
        }
        return;
    }
    const bool isNew = !_shown || _shown->path != asked->path || _shown->kind != asked->kind;
    const bool isWritten = !isNew && _shown->written != asked->written;
    const Request& shown = _shown.emplace(*std::move(asked));
    if (isNew || (isWritten && isReadHere(shown.kind))) {
        clear(renderer);
        if (isReadHere(shown.kind)) {
            _read = std::async(std::launch::async, &AssetPreview::readFile, shown.path, shown.kind, assets);
        }
    }
    take(renderer);
    if (shown.kind == AssetKind::kImage) {
        _loading = _read.has_value();
        return;
    }
    if (!renderer.supportsPictures()) {
        return;
    }
    const Subject subject = subjectOf(shown, world, renderer);
    _loading = _read.has_value() || subject.state == SubjectState::kLoading;
    if (!isReadHere(shown.kind)) {
        _error = subject.error;
    }
    if (subject.models.empty() && subject.sprites.empty() && subject.shapes.empty()) {
        if (!_loading && _texture != cr::TextureId{}) {
            renderer.destroy(_texture);
            _texture = cr::TextureId{};
        }
        return;
    }
    _in3D = !subject.models.empty();
    _size = glm::max(shown.size, glm::uvec2{1});
    _texture = renderer.drawPicture(makePicture(subject, _orbit, _size), _texture);
}

}  // namespace aylo::editor::preview
