/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Ktx2Decoding
*/

#include "plugins/graphics/Ktx2Decoding.hpp"

#include <KHR/khr_df.h>
#include <ktx.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/gtc/packing.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"

namespace aylo::plugins::graphics {

using contract::renderer::TextureEncoding;
using contract::renderer::TextureFormat;
using contract::renderer::TextureLayout;

namespace {

/// @brief What a KTX2 file starts with.
constexpr std::array<std::uint8_t, 12> kIdentifier{0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};

struct KtxDestroy {
    void operator()(ktxTexture2* texture) const noexcept { ktxTexture2_Destroy(texture); }
};
using KtxTexture = std::unique_ptr<ktxTexture2, KtxDestroy>;

/// @brief How the channels of an uncompressed file are stored.
enum class ChannelType : std::uint8_t { kByte, kHalf, kFloat };

/// @brief The pixels of an uncompressed file, which become RGBA.
struct Channels {
    std::size_t count;  ///< 3 or 4: RGB or RGBA.
    ChannelType type;
};

constexpr Channels kRgbBytes{.count = 3, .type = ChannelType::kByte};
constexpr Channels kRgbaBytes{.count = 4, .type = ChannelType::kByte};
constexpr Channels kRgbHalves{.count = 3, .type = ChannelType::kHalf};
constexpr Channels kRgbaHalves{.count = 4, .type = ChannelType::kHalf};
constexpr Channels kRgbFloats{.count = 3, .type = ChannelType::kFloat};
constexpr Channels kRgbaFloats{.count = 4, .type = ChannelType::kFloat};

/// @brief A format of a file, by its VkFormat number (the Vulkan specification, "Format Definition").
struct FileFormat {
    std::uint32_t vkFormat;
    TextureFormat format;
    std::optional<Channels> channels;  ///< For an uncompressed one.
};

/// @brief The formats read, their sRGB and linear versions alike: the file's transfer function says which it is.
constexpr std::array kFileFormats{
    FileFormat{.vkFormat = 23, .format = TextureFormat::kRgba, .channels = kRgbBytes},          // R8G8B8_UNORM
    FileFormat{.vkFormat = 29, .format = TextureFormat::kRgba, .channels = kRgbBytes},          // R8G8B8_SRGB
    FileFormat{.vkFormat = 37, .format = TextureFormat::kRgba, .channels = kRgbaBytes},         // R8G8B8A8_UNORM
    FileFormat{.vkFormat = 43, .format = TextureFormat::kRgba, .channels = kRgbaBytes},         // R8G8B8A8_SRGB
    FileFormat{.vkFormat = 90, .format = TextureFormat::kRgba, .channels = kRgbHalves},         // R16G16B16_SFLOAT
    FileFormat{.vkFormat = 97, .format = TextureFormat::kRgba, .channels = kRgbaHalves},        // R16G16B16A16_SFLOAT
    FileFormat{.vkFormat = 106, .format = TextureFormat::kRgba, .channels = kRgbFloats},        // R32G32B32_SFLOAT
    FileFormat{.vkFormat = 109, .format = TextureFormat::kRgba, .channels = kRgbaFloats},       // R32G32B32A32_SFLOAT
    FileFormat{.vkFormat = 131, .format = TextureFormat::kBc1, .channels = std::nullopt},       // BC1_RGB_UNORM_BLOCK
    FileFormat{.vkFormat = 132, .format = TextureFormat::kBc1, .channels = std::nullopt},       // BC1_RGB_SRGB_BLOCK
    FileFormat{.vkFormat = 133, .format = TextureFormat::kBc1Alpha, .channels = std::nullopt},  // BC1_RGBA_UNORM_BLOCK
    FileFormat{.vkFormat = 134, .format = TextureFormat::kBc1Alpha, .channels = std::nullopt},  // BC1_RGBA_SRGB_BLOCK
    FileFormat{.vkFormat = 137, .format = TextureFormat::kBc3, .channels = std::nullopt},       // BC3_UNORM_BLOCK
    FileFormat{.vkFormat = 138, .format = TextureFormat::kBc3, .channels = std::nullopt},       // BC3_SRGB_BLOCK
    FileFormat{.vkFormat = 139, .format = TextureFormat::kBc4, .channels = std::nullopt},       // BC4_UNORM_BLOCK
    FileFormat{.vkFormat = 141, .format = TextureFormat::kBc5, .channels = std::nullopt},       // BC5_UNORM_BLOCK
    FileFormat{.vkFormat = 143, .format = TextureFormat::kBc6h, .channels = std::nullopt},      // BC6H_UFLOAT_BLOCK
    FileFormat{.vkFormat = 145, .format = TextureFormat::kBc7, .channels = std::nullopt},       // BC7_UNORM_BLOCK
    FileFormat{.vkFormat = 146, .format = TextureFormat::kBc7, .channels = std::nullopt},       // BC7_SRGB_BLOCK
};

/// @brief ASTC_4x4_UNORM_BLOCK. The others follow, each with its sRGB version, in the order of TextureFormat.
constexpr std::uint32_t kFirstAstc = 157;
/// @brief ASTC_12x12_SRGB_BLOCK.
constexpr std::uint32_t kLastAstc = 184;

/// @brief One format a Basis Universal file can be made into.
struct BasisTarget {
    TextureFormat format;
    ktx_transcode_fmt_e target;
};

/// @brief What a Basis Universal file is made into: the first the renderer takes. Apple's GPUs read both, ASTC with
/// less loss; elsewhere a driver may say it reads ASTC and decompress it itself.
#ifdef __APPLE__
constexpr std::array kBasisTargets{BasisTarget{.format = TextureFormat::kAstc4x4, .target = KTX_TTF_ASTC_4x4_RGBA},
                                   BasisTarget{.format = TextureFormat::kBc7, .target = KTX_TTF_BC7_RGBA},
                                   BasisTarget{.format = TextureFormat::kBc3, .target = KTX_TTF_BC3_RGBA}};
#else
constexpr std::array kBasisTargets{BasisTarget{.format = TextureFormat::kBc7, .target = KTX_TTF_BC7_RGBA},
                                   BasisTarget{.format = TextureFormat::kBc3, .target = KTX_TTF_BC3_RGBA},
                                   BasisTarget{.format = TextureFormat::kAstc4x4, .target = KTX_TTF_ASTC_4x4_RGBA}};
#endif

/// @brief Refuses the file @p name.
[[noreturn]] void refuse(std::string_view name, std::string_view why) {
    throw core::asset::exceptions::AssetLoadException{std::format("'{}': {}", name, why)};
}

/// @brief Refuses the file @p name if @p result is an error of libktx.
void check(std::string_view name, ktx_error_code_e result) {
    if (result != KTX_SUCCESS) {
        refuse(name, std::format("cannot read the KTX2 file ({})", ktxErrorString(result)));
    }
}

/// @return The file, its images decompressed from zstd or zlib but not transcoded.
KtxTexture open(std::string_view name, std::span<const std::byte> file) {
    ktxTexture2* opened = nullptr;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): libktx reads unsigned bytes.
    const auto* bytes = reinterpret_cast<const ktx_uint8_t*>(file.data());
    check(name, ktxTexture2_CreateFromMemory(bytes, file.size(), KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &opened));
    return KtxTexture{opened};
}

/// @return Its images' bytes.
std::span<const std::byte> dataOf(const ktxTexture2& texture) {
    return std::as_bytes(std::span{texture.pData, texture.dataSize});
}

/// @brief Checks that @p texture is one of the layouts there are, and @return which, with its size and levels.
contract::renderer::TextureDesc shapeOf(std::string_view name, const ktxTexture2& texture,
                                        const contract::renderer::TextureDesc& asked) {
    if (texture.numDimensions != 2) {
        refuse(name, "only 2D images, arrays of them and cubes, not a 1D or 3D texture");
    }
    if (texture.isCubemap && texture.isArray) {
        refuse(name, "an array of cubes is not supported");
    }
    if (texture.orientation.y == KTX_ORIENT_Y_UP) {
        refuse(name, "its rows go from the bottom to the top: convert it with '--convert-texcoord-origin top-left'");
    }
    contract::renderer::TextureDesc desc{.size = {texture.baseWidth, texture.baseHeight},
                                         .filter = asked.filter,
                                         .repeat = asked.repeat,
                                         .levels = texture.numLevels};
    if (texture.isCubemap) {
        desc.layout = TextureLayout::kCube;
        desc.layers = contract::renderer::kCubeFaces;
    } else if (texture.isArray) {
        desc.layout = TextureLayout::kArray;
        desc.layers = texture.numLayers;
    }
    return desc;
}

/// @return Whether a pixel of @p rgba (8 bits a channel) is not opaque.
bool usesAlpha(std::span<const std::byte> rgba) {
    constexpr std::size_t kChannels = 4;
    for (std::size_t alpha = kChannels - 1; alpha < rgba.size(); alpha += kChannels) {
        if (rgba.subspan(alpha, 1).front() != std::byte{0xFF}) {
            return true;
        }
    }
    return false;
}

/// @brief Makes the Basis Universal file @p texture, read again from @p file if needed, into a format the renderer
/// takes. @return Which.
TextureFormat transcode(std::string_view name, KtxTexture& texture, std::span<const std::byte> file,
                        const contract::renderer::TextureDesc& desc, const TextureSupport& supports) {
    const std::uint32_t components = ktxTexture2_GetNumComponents(texture.get());
    const bool alpha = components == 4 || components == 2;
    if (alpha && desc.encoding == TextureEncoding::kSrgb && !desc.premultiplied) {
        check(name, ktxTexture2_TranscodeBasis(texture.get(), KTX_TTF_RGBA32, 0));
        if (usesAlpha(dataOf(*texture))) {
            return TextureFormat::kRgba;
        }
        texture = open(name, file);  // it has an alpha channel and does not use it
    }
    for (const BasisTarget& candidate : kBasisTargets) {
        if (supports(candidate.format, desc.layout, desc.encoding)) {
            check(name, ktxTexture2_TranscodeBasis(texture.get(), candidate.target, 0));
            return candidate.format;
        }
    }
    check(name, ktxTexture2_TranscodeBasis(texture.get(), KTX_TTF_RGBA32, 0));
    return TextureFormat::kRgba;
}

/// @return The format numbered @p vkFormat, or nothing if it is not one of those read.
std::optional<FileFormat> findFormat(std::uint32_t vkFormat) {
    if (vkFormat >= kFirstAstc && vkFormat <= kLastAstc) {
        const std::uint32_t offset = (vkFormat - kFirstAstc) / 2;
        return FileFormat{
            .vkFormat = vkFormat,
            .format = static_cast<TextureFormat>(static_cast<std::uint32_t>(TextureFormat::kAstc4x4) + offset),
            .channels = std::nullopt};
    }
    // The iterator of a std::array is a pointer for libstdc++ and libc++, a class for MSVC.
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found = std::ranges::find(kFileFormats, vkFormat, &FileFormat::vkFormat);
    return found != kFileFormats.end() ? std::optional{*found} : std::nullopt;
}

/// @return The number stored at the start of @p bytes.
template <typename T>
T readNumber(std::span<const std::byte> bytes) {
    std::array<std::byte, sizeof(T)> raw{};
    std::ranges::copy(bytes.first(sizeof(T)), raw.begin());
    return std::bit_cast<T>(raw);
}

/// @brief Appends @p image, an uncompressed image of @p channels, to @p rgba: as it is, or with an opaque alpha and its
/// half floats made floats.
void appendRgba(std::vector<std::byte>& rgba, std::span<const std::byte> image, const Channels& channels) {
    if (channels.type == ChannelType::kByte) {
        for (std::size_t pixel = 0; pixel + channels.count <= image.size(); pixel += channels.count) {
            const std::span<const std::byte> color = image.subspan(pixel, channels.count);
            rgba.insert(rgba.end(), color.begin(), color.end());
            if (channels.count == 3) {
                rgba.push_back(std::byte{0xFF});
            }
        }
        return;
    }
    const std::size_t channelBytes = channels.type == ChannelType::kHalf ? sizeof(std::uint16_t) : sizeof(float);
    const std::size_t pixelBytes = channels.count * channelBytes;
    for (std::size_t pixel = 0; pixel + pixelBytes <= image.size(); pixel += pixelBytes) {
        std::array<float, 4> color{0.0F, 0.0F, 0.0F, 1.0F};
        for (std::size_t channel = 0; channel < channels.count; ++channel) {
            const std::span<const std::byte> stored = image.subspan(pixel + (channel * channelBytes), channelBytes);
            color.at(channel) = channels.type == ChannelType::kHalf
                                    ? glm::unpackHalf1x16(readNumber<std::uint16_t>(stored))
                                    : readNumber<float>(stored);
        }
        const auto bytes = std::as_bytes(std::span{color});
        rgba.insert(rgba.end(), bytes.begin(), bytes.end());
    }
}

/// @return Every image of @p texture, level by level from the largest, layer by layer: as stored, or as RGBA if it has
/// @p channels.
std::vector<std::byte> collectImages(std::string_view name, ktxTexture2& texture,
                                     const contract::renderer::TextureDesc& desc,
                                     const std::optional<Channels>& channels) {
    std::vector<std::byte> pixels;
    pixels.reserve(contract::renderer::textureBytes(desc));
    const std::span<const std::byte> data = dataOf(texture);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): libktx's own way to its base "class", in C.
    auto* base = reinterpret_cast<ktxTexture*>(&texture);
    const bool cube = desc.layout == TextureLayout::kCube;
    for (std::uint32_t level = 0; level < desc.levels; ++level) {
        const std::size_t size = texture.vtbl->GetImageSize(base, level);
        for (std::uint32_t layer = 0; layer < desc.layers; ++layer) {
            ktx_size_t offset = 0;
            check(name, ktxTexture2_GetImageOffset(&texture, level, cube ? 0 : layer, cube ? layer : 0, &offset));
            if (offset > data.size() || size > data.size() - offset) {
                refuse(name, "the KTX2 file is cut short");
            }
            const std::span<const std::byte> image = data.subspan(offset, size);
            if (channels) {
                appendRgba(pixels, image, *channels);
            } else {
                pixels.insert(pixels.end(), image.begin(), image.end());
            }
        }
    }
    if (pixels.size() != contract::renderer::textureBytes(desc)) {
        refuse(name, "the KTX2 file does not hold the images its header says");
    }
    return pixels;
}

}  // namespace

bool isKtx2(std::span<const std::byte> file) noexcept {
    return file.size() >= kIdentifier.size() &&
           std::ranges::equal(file.first(kIdentifier.size()), std::as_bytes(std::span{kIdentifier}));
}

DecodedTexture decodeKtx2(std::string_view name, std::span<const std::byte> file,
                          const contract::renderer::TextureDesc& asked, const TextureSupport& supports) {
    if (!isKtx2(file)) {
        refuse(name, "not a KTX2 file");
    }
    KtxTexture texture = open(name, file);
    DecodedTexture decoded{.desc = shapeOf(name, *texture, asked)};
    contract::renderer::TextureDesc& desc = decoded.desc;
    const bool colors = ktxTexture2_GetTransferFunction_e(texture.get()) == KHR_DF_TRANSFER_SRGB;
    desc.encoding =
        colors && asked.encoding != TextureEncoding::kLinear ? TextureEncoding::kSrgb : TextureEncoding::kLinear;
    desc.premultiplied = ktxTexture2_GetPremultipliedAlpha(texture.get());
    std::optional<Channels> channels;
    if (ktxTexture2_NeedsTranscoding(texture.get())) {
        desc.format = transcode(name, texture, file, desc, supports);
    } else {
        const std::optional<FileFormat> format = findFormat(texture->vkFormat);
        if (!format) {
            refuse(name, std::format("its format (VkFormat {}) is not supported: RGB, RGBA, BCn, ASTC or Basis "
                                     "Universal",
                                     static_cast<std::uint32_t>(texture->vkFormat)));
        }
        desc.format = format->format;
        channels = format->channels;
        if (desc.format == TextureFormat::kBc6h || (channels && channels->type != ChannelType::kByte)) {
            desc.encoding = TextureEncoding::kHdr;
        }
    }
    if (!supports(desc.format, desc.layout, desc.encoding)) {
        if (desc.format == TextureFormat::kRgba) {
            refuse(name, "this renderer draws no texture arrays and no cubes");
        }
        refuse(name, std::format("the GPU or the renderer cannot read {} textures: encode it in Basis Universal "
                                 "('--encode uastc'), which every machine reads",
                                 contract::renderer::nameOf(desc.format)));
    }
    decoded.pixels = collectImages(name, *texture, desc, channels);
    return decoded;
}

}  // namespace aylo::plugins::graphics
