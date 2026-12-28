/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ModelFile
*/

#include "ModelFile.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/graphics/ImageDecoding.hpp"

namespace aylo::editor::preview {

namespace {
namespace cr = contract::renderer;
using plugins::graphics::DecodedImage;

constexpr std::size_t kChannels = 4;  ///< Red, green, blue and alpha.
constexpr float kByte = 255.0F;       ///< The most an 8-bit channel holds.
constexpr float kGamma = 2.2F;        ///< About what sRGB encodes with.

static_assert(ModelFile::kMaps == model::kPartMapCount + 1, "A part's base colour, then its other maps");

/// @return The colour of pixel @p index of @p image, 0 to 1 per channel; an HDR one brought back under 1.
glm::vec4 colorAt(const DecodedImage& image, std::size_t index) {
    glm::vec4 color{0.0F};
    if (image.hdr) {
        std::memcpy(&color, std::next(image.pixels.data(), static_cast<std::ptrdiff_t>(index * sizeof(color))),
                    sizeof(color));
        const auto shown = [](float light) { return std::pow(light / (1.0F + light), 1.0F / kGamma); };
        return {shown(std::max(color.x, 0.0F)), shown(std::max(color.y, 0.0F)), shown(std::max(color.z, 0.0F)), 1.0F};
    }
    const std::span<const std::byte> pixel = std::span{image.pixels}.subspan(index * kChannels, kChannels);
    const auto channel = [pixel](std::ptrdiff_t at) {
        return static_cast<float>(std::to_integer<int>(*std::next(pixel.begin(), at))) / kByte;
    };
    return {channel(0), channel(1), channel(2), channel(3)};
}

/// @return The average of the pixels of @p image from @p from to @p until (not included), each weighted by its alpha
/// so what is transparent gives no colour.
glm::vec4 averageOf(const DecodedImage& image, glm::uvec2 from, glm::uvec2 until) {
    glm::vec4 sum{0.0F};
    float count = 0.0F;
    for (std::uint32_t y = from.y; y < until.y; ++y) {
        for (std::uint32_t x = from.x; x < until.x; ++x) {
            const glm::vec4 color = colorAt(image, (static_cast<std::size_t>(y) * image.size.x) + x);
            sum += glm::vec4{color.x * color.w, color.y * color.w, color.z * color.w, color.w};
            count += 1.0F;
        }
    }
    if (sum.w <= 0.0F) {
        return glm::vec4{0.0F};
    }
    return {sum.x / sum.w, sum.y / sum.w, sum.z / sum.w, sum.w / count};
}

/// @brief The images of a model being read, each decoded once per use (as colours, as data).
class TextureReader {
  public:
    TextureReader(const model::Model& model, const core::vfs::FileSource& source, std::uint32_t maxSide,
                  std::vector<ModelTexture>& textures)
        : _model{&model}, _source{&source}, _maxSide{maxSide}, _textures{&textures} {}

    /// @return Where image @p image is in the textures, decoded the first time; nothing if it cannot be read.
    std::optional<std::size_t> read(std::optional<std::size_t> image, bool linear) {
        if (!image) {
            return std::nullopt;
        }
        const auto [known, isNew] = _known.try_emplace({*image, linear});
        if (isNew) {
            known->second = decode(*image, linear);
        }
        return known->second;
    }

  private:
    /// @return Where image @p image was added; nothing if it cannot be read.
    std::optional<std::size_t> decode(std::size_t image, bool linear) {
        const model::ModelImage& file = _model->images.at(image);
        try {
            DecodedImage decoded = plugins::graphics::decodeImage(
                file.path, file.path.empty() ? file.encoded : core::vfs::readBytes(*_source, file.path));
            _textures->push_back(ModelTexture{.image = shrink(std::move(decoded), _maxSide), .linear = linear});
            return _textures->size() - 1;
        } catch (const core::asset::exceptions::AssetLoadException&) {
            return std::nullopt;  // the picture shows the model without it; the game says why when it loads it
        }
    }

    const model::Model* _model;                                                 ///< The model read.
    const core::vfs::FileSource* _source;                                       ///< Where its image files are.
    std::uint32_t _maxSide;                                                     ///< The biggest side kept.
    std::vector<ModelTexture>* _textures;                                       ///< Where they go.
    std::map<std::pair<std::size_t, bool>, std::optional<std::size_t>> _known;  ///< By image and use.
};
}  // namespace

DecodedImage shrink(DecodedImage image, std::uint32_t maxSide) {
    const std::uint32_t side = std::max(image.size.x, image.size.y);
    if (side <= maxSide && !image.hdr) {
        return image;
    }
    const auto scaled = [&](std::uint32_t length) {
        const std::uint64_t wanted = side <= maxSide ? length : std::uint64_t{length} * maxSide / side;
        return static_cast<std::uint32_t>(std::max<std::uint64_t>(wanted, 1));
    };
    DecodedImage smaller{.size = {scaled(image.size.x), scaled(image.size.y)}, .pixels = {}, .hdr = false};
    smaller.pixels.reserve(static_cast<std::size_t>(smaller.size.x) * smaller.size.y * kChannels);
    const auto edge = [](std::uint32_t index, std::uint32_t count, std::uint32_t from) {
        return static_cast<std::uint32_t>(std::uint64_t{index} * from / count);
    };
    for (std::uint32_t y = 0; y < smaller.size.y; ++y) {
        for (std::uint32_t x = 0; x < smaller.size.x; ++x) {
            const glm::uvec2 from{edge(x, smaller.size.x, image.size.x), edge(y, smaller.size.y, image.size.y)};
            const glm::uvec2 until{edge(x + 1, smaller.size.x, image.size.x),
                                   edge(y + 1, smaller.size.y, image.size.y)};
            const glm::vec4 color = averageOf(image, from, until);
            for (const float channel : {color.x, color.y, color.z, color.w}) {
                smaller.pixels.push_back(static_cast<std::byte>(std::lround(std::clamp(channel, 0.0F, 1.0F) * kByte)));
            }
        }
    }
    return smaller;
}

ModelFile readModelFile(const std::string& path, const core::vfs::FileSource& source, std::uint32_t maxSide) {
    model::Model model = model::loadModel(path, source);
    ModelFile file;
    TextureReader reader{model, source, maxSide, file.textures};
    file.parts.resize(model.mesh.parts.size());
    for (std::size_t part = 0; part < file.parts.size(); ++part) {
        std::array<std::optional<std::size_t>, ModelFile::kMaps>& maps = file.parts.at(part);
        if (part < model.partImages.size()) {
            maps.front() = reader.read(model.partImages.at(part), false);
        }
        if (part < model.partMaps.size()) {
            for (std::size_t map = 0; map < model::kPartMapCount; ++map) {
                const bool colour = map == static_cast<std::size_t>(model::PartMap::kEmissive);
                maps.at(map + 1) = reader.read(model.partMaps.at(part).at(map), !colour);
            }
        }
    }
    file.bones = model.skeleton.bones.size();
    file.mesh = std::move(model.mesh);
    return file;
}

GpuModel createModel(const ModelFile& file, cr::IRenderer& renderer) {
    GpuModel made;
    try {
        for (const ModelTexture& texture : file.textures) {
            made.textures.push_back(renderer.createTexture(
                cr::TextureDesc{.size = texture.image.size,
                                .filter = cr::TextureFilter::kLinear,
                                .repeat = true,
                                .encoding = texture.linear ? cr::TextureEncoding::kLinear : cr::TextureEncoding::kSrgb},
                texture.image.pixels));
        }
        cr::StaticMeshDesc mesh = file.mesh;
        for (std::size_t part = 0; part < std::min(mesh.parts.size(), file.parts.size()); ++part) {
            const auto map = [&](std::size_t index) {
                const std::optional<std::size_t>& texture = file.parts.at(part).at(index);
                return texture ? made.textures.at(*texture) : cr::TextureId{};
            };
            cr::StaticMeshPart& textured = mesh.parts.at(part);
            textured.texture = map(0);
            textured.metallicRoughnessTexture = map(1 + static_cast<std::size_t>(model::PartMap::kMetallicRoughness));
            textured.normalTexture = map(1 + static_cast<std::size_t>(model::PartMap::kNormal));
            textured.occlusionTexture = map(1 + static_cast<std::size_t>(model::PartMap::kOcclusion));
            textured.emissiveTexture = map(1 + static_cast<std::size_t>(model::PartMap::kEmissive));
        }
        made.mesh = renderer.createStaticMesh(mesh);
        made.bounds = cr::computeBounds(mesh);
    } catch (...) {
        for (const cr::TextureId texture : made.textures) {
            renderer.destroy(texture);
        }
        throw;
    }
    return made;
}

void destroyModel(const GpuModel& model, cr::IRenderer& renderer) {
    renderer.destroyStaticMesh(model.mesh);
    for (const cr::TextureId texture : model.textures) {
        renderer.destroy(texture);
    }
}

}  // namespace aylo::editor::preview
