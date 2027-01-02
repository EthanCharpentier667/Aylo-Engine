/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** VulkanRenderer
*/

#include "VulkanRenderer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/matrix.hpp>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/contract/platform/exceptions/PlatformExceptions.hpp"
#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Mesh.hpp"
#include "aylo/contract/renderer/drawing/Overlay.hpp"
#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "aylo/contract/renderer/drawing/Sprite.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Text.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/math/Rect.hpp"
#include "aylo/contract/renderer/particle/Particle.hpp"
#include "aylo/contract/renderer/particle/ParticleSystemDesc.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/shaders/ScreenEffect.hpp"
#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "command/CommandLabel.hpp"
#include "core/DebugMessenger.hpp"
#include "core/Instance.hpp"
#include "core/Loader.hpp"
#include "core/layout/Layout.hpp"
#include "core/system/CacheDirectory.hpp"
#include "core/system/ExecutablePath.hpp"
#include "descriptor/DescriptorAllocator.hpp"
#include "descriptor/DescriptorSetLayout.hpp"
#include "descriptor/DescriptorWriter.hpp"
#include "exceptions/ShaderException.hpp"
#include "frame/FrameData.hpp"
#include "interop/vulkan/IVulkanSurfaceSource.hpp"
#include "material/GameMaterial.hpp"
#include "material/GameShader.hpp"
#include "memory/Image.hpp"
#include "particle/GpuParticleData.hpp"
#include "particle/GpuParticleSystem.hpp"
#include "particle/ParticleSimulationPass.hpp"
#include "pipeline/PipelineCacheFile.hpp"
#include "postprocess/ScreenPass.hpp"
#include "rendering/DynamicRendering.hpp"
#include "rendering/FrameUniforms.hpp"
#include "rendering/LightData.hpp"
#include "rendering/MaterialBinding.hpp"
#include "rendering/ShaderLayout.hpp"
#include "rendering/ShapeBatch.hpp"
#include "rendering/ShapeInstance.hpp"
#include "rendering/ShapePass.hpp"
#include "rendering/SpriteBatch.hpp"
#include "rendering/SpritePass.hpp"
#include "texture/Premultiply.hpp"
#include "texture/SamplerCache.hpp"
#include "texture/Texture.hpp"

namespace aylo::render::vulkan {

namespace {

/// @brief Waits on fences and acquires images without a timeout.
constexpr std::uint64_t kNoTimeout = std::numeric_limits<std::uint64_t>::max();

/// @brief Format of the colour textures: the RGBA8 pixels IRenderer::createTexture() takes, decoded from sRGB when
/// sampled.
constexpr vk::Format kTextureFormat = vk::Format::eR8G8B8A8Srgb;

/// @brief Format of the data textures (TextureEncoding::kLinear): the same pixels, sampled as they are stored.
constexpr vk::Format kDataTextureFormat = vk::Format::eR8G8B8A8Unorm;

/// @brief Format of the scene: half-float, so a colour may exceed 1 (a bloom, a tonemap among the screen effects).
/// Every pass that draws the world renders into it, the window's format only comes with the copy of the frame
/// (postprocess::ScreenPass) and the meshes.
constexpr vk::Format kSceneFormat = vk::Format::eR16G16B16A16Sfloat;
/// @brief Format of a screen effect's 8-bit target (ScreenEffectPass::lowPrecision): half the memory, clamped to 0..1.
constexpr vk::Format kLowPrecisionFormat = vk::Format::eR8G8B8A8Unorm;
/// The format of the 3D world's depth buffer: supported as a depth attachment by every desktop GPU.
constexpr vk::Format kDepthFormat = rendering::kWorld3DDepthFormat;

/// @brief The shadow atlas, its contents discarded, to readable: what the previous frame's lit shaders read is waited
/// for.
constexpr rendering::ImageTransition kAtlasToShaderRead{.oldLayout = vk::ImageLayout::eUndefined,
                                                        .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
                                                        .srcStage = vk::PipelineStageFlagBits2::eFragmentShader,
                                                        .dstStage = vk::PipelineStageFlagBits2::eFragmentShader,
                                                        .dstAccess = vk::AccessFlagBits2::eShaderSampledRead,
                                                        .aspect = vk::ImageAspectFlagBits::eDepth};
/// @brief The shadow atlas, its contents discarded, to depth attachment for the frame's shadow maps.
constexpr rendering::ImageTransition kAtlasToDepthAttachment{
    .oldLayout = vk::ImageLayout::eUndefined,
    .newLayout = vk::ImageLayout::eDepthAttachmentOptimal,
    .srcStage = vk::PipelineStageFlagBits2::eFragmentShader,
    .dstStage = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
    .dstAccess = vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
    .aspect = vk::ImageAspectFlagBits::eDepth};
/// @brief The shadow atlas, drawn, to read by the lit shaders.
constexpr rendering::ImageTransition kAtlasDrawnToShaderRead{
    .oldLayout = vk::ImageLayout::eDepthAttachmentOptimal,
    .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
    .srcStage = vk::PipelineStageFlagBits2::eLateFragmentTests,
    .srcAccess = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
    .dstStage = vk::PipelineStageFlagBits2::eFragmentShader,
    .dstAccess = vk::AccessFlagBits2::eShaderSampledRead,
    .aspect = vk::ImageAspectFlagBits::eDepth};

/// @return The camera the cascades of a frame seen through @p view are fitted to.
rendering::ShadowCamera shadowCameraOf(const contract::renderer::View3D& view, glm::vec2 viewSize,
                                       glm::uvec2 framebufferSize) {
    const contract::renderer::CameraView3D shown{view, viewSize, framebufferSize};
    const contract::renderer::Viewport& area = shown.getViewport();
    rendering::ShadowCamera camera{.view = shown.getViewMatrix(),
                                   .aspect = area.size.y > 0.0F ? area.size.x / area.size.y : 1.0F};
    if (const auto* perspective = std::get_if<contract::renderer::Perspective>(&view.projection)) {
        camera.verticalFov = perspective->fieldOfView;
        camera.nearPlane = perspective->nearPlane;
        camera.farPlane = perspective->farPlane;
    } else if (const auto* orthographic = std::get_if<contract::renderer::Orthographic3D>(&view.projection)) {
        camera.verticalFov = 0.0F;
        camera.orthographicHeight = orthographic->height;
        camera.nearPlane = orthographic->nearPlane;
        camera.farPlane = orthographic->farPlane;
    }
    return camera;
}

/// @brief Texture sets per descriptor pool: a new pool is added each time this many textures are alive.
constexpr std::uint32_t kTextureSetsPerPool = 64;
/// @brief Most GPU particle systems' sets in one descriptor pool; a new pool is added when it is full.
constexpr std::uint32_t kParticleSetsPerPool = 32;
/// @return What builds the pipeline of a game shader's @p target.
material::GameShader::PipelineBuilder pipelineBuilderOf(contract::renderer::ShaderTarget target) noexcept {
    switch (target) {
        case contract::renderer::ShaderTarget::kShape:
            return &rendering::ShapePass::createMaterialPipeline;
        case contract::renderer::ShaderTarget::kParticle:
            return &rendering::ParticlePass::createMaterialPipeline;
        case contract::renderer::ShaderTarget::kScreen:
            return &postprocess::ScreenPass::createMaterialPipeline;
        case contract::renderer::ShaderTarget::kMesh:
            return &rendering::StaticMeshPass::createMaterialPipeline;
        case contract::renderer::ShaderTarget::kSprite:
        case contract::renderer::ShaderTarget::kGlyph:
            break;
    }
    return &rendering::SpritePass::createMaterialPipeline;
}

/// @brief Static mesh part sets (one per part and frame in flight) in one descriptor pool.
constexpr std::uint32_t kMeshPartSetsPerPool = 128;

/// @brief Material sets (one per material and frame in flight) in one descriptor pool.
constexpr std::uint32_t kMaterialSetsPerPool = 64;

/// @return @p color (x, y, z, w = red, green, blue, alpha) as a Vulkan clear value: linear, an sRGB swapchain encodes
/// it.
/// @return Where the pipeline cache is kept for the Config::pipelineCache @p configured: relative to the user's cache
/// directory's engine folder (layout::kUserFolder); empty if @p configured is empty or that directory is unknown.
std::filesystem::path resolvePipelineCachePath(const std::filesystem::path& configured) {
    if (configured.empty() || configured.is_absolute()) {
        return configured;
    }
    const std::filesystem::path cacheDirectory = ::aylo::core::system::getCacheDirectory();
    return cacheDirectory.empty() ? std::filesystem::path{}
                                  : cacheDirectory / ::aylo::core::layout::kUserFolder / configured;
}

/// @return The pipeline cache saved at @p path by a previous launch on @p device, or nothing if there is none, or it is
/// invalid or comes from another GPU or driver (it would be rebuilt anyway, and some drivers crash on it).
std::vector<std::byte> readPipelineCache(const std::filesystem::path& path, const core::PhysicalDevice& device) {
    if (path.empty()) {
        return {};
    }
    std::vector<std::byte> data = pipeline::readPipelineCacheFile(path);
    if (std::error_code error; data.empty() && std::filesystem::exists(path, error)) {
        std::cerr << "[Vulkan] The pipeline cache '" << path.string()
                  << "' is damaged: the pipelines are compiled again\n";
        return {};
    }
    if (!data.empty() && !pipeline::isCompatiblePipelineCache(data, device.getPhysicalDevice().getProperties())) {
        std::cerr << "[Vulkan] The pipeline cache '" << path.string()
                  << "' is invalid or comes from another GPU or driver: the pipelines are compiled again\n";
        return {};
    }
    return data;
}

/// @return Whether @p left and @p right clip the same part of the view.
bool sameClip(const std::optional<contract::renderer::math::Rect>& left,
              const std::optional<contract::renderer::math::Rect>& right) noexcept {
    if (!left || !right) {
        return !left && !right;
    }
    return left->getX() == right->getX() && left->getY() == right->getY() && left->getWidth() == right->getWidth() &&
           left->getHeight() == right->getHeight();
}

/// @return @p clip, in view pixels of @p viewSize, in the framebuffer pixels of @p viewport, and inside it.
vk::Rect2D toScissor(const contract::renderer::math::Rect& clip, const contract::renderer::Viewport& viewport,
                     glm::vec2 viewSize) noexcept {
    const glm::vec2 scale = viewport.size / glm::max(viewSize, glm::vec2{1.0F});
    const glm::vec2 position{clip.getX(), clip.getY()};
    const glm::vec2 size{clip.getWidth(), clip.getHeight()};
    const glm::vec2 start = glm::max(viewport.position + (position * scale), viewport.position);
    const glm::vec2 end = glm::min(viewport.position + ((position + size) * scale), viewport.position + viewport.size);
    const glm::vec2 extent = glm::max(end - start, glm::vec2{0.0F});
    return vk::Rect2D{vk::Offset2D{static_cast<std::int32_t>(start.x), static_cast<std::int32_t>(start.y)},
                      vk::Extent2D{static_cast<std::uint32_t>(extent.x), static_cast<std::uint32_t>(extent.y)}};
}

vk::ClearColorValue toClearColor(const contract::renderer::Color& color) {
    return vk::ClearColorValue{std::array{color.x, color.y, color.z, color.w}};
}

}  // namespace

VulkanRenderer::VulkanRenderer(Config config) : _config(std::move(config)) {}

VulkanRenderer::VulkanRenderer() : VulkanRenderer(Config{}) {}

VulkanRenderer::~VulkanRenderer() {
    if (!_device) {
        return;
    }
    try {
        _device->getDevice().waitIdle();
    } catch (const vk::SystemError& error) {
        std::cerr << "[Vulkan] vkDeviceWaitIdle failed at shutdown: " << error.what() << '\n';
    }
    if (_pipelineCache && !_pipelineCachePath.empty()) {
        try {
            pipeline::writePipelineCacheFile(_pipelineCachePath, _pipelineCache->getData());
        } catch (const std::exception& error) {
            std::cerr << "[Vulkan] The pipeline cache was not saved: " << error.what() << '\n';
        }
    }
}

void VulkanRenderer::setup(contract::platform::IPlatform& platform) {
    // The loader stays open for the process: the Instance created by init() opens the same one.
    surfaceSourceOf(platform).initLoader(core::Loader{}.getEntryPoint());
}

void VulkanRenderer::init(contract::platform::IPlatform& platform) {
    if (_instance) {
        throw std::runtime_error("VulkanRenderer::init() called twice");
    }

    interop::vulkan::IVulkanSurfaceSource& surfaceSource = surfaceSourceOf(platform);

    std::vector<const char*> extensions = surfaceSource.getRequiredExtensions();
    for (const std::string& extension : _config.extraExtensions) {
        extensions.push_back(extension.c_str());
    }
    if (_config.debugging) {
        extensions.push_back(core::DebugMessenger::kExtensionName);
    }
    std::vector<const char*> layers;
    layers.reserve(_config.layers.size());
    for (const std::string& layer : _config.layers) {
        layers.push_back(layer.c_str());
    }
    _instance.emplace(
        platform.getTitle(), _config.engineName, _config.apiVersion, std::move(extensions), std::move(layers),
        core::ValidationOptions{.synchronization = _config.synchronizationValidation,
                                .bestPractices = _config.bestPractices},
        _config.debugging ? std::optional{core::DebugMessenger::makeCreateInfo(_config.minSeverity)} : std::nullopt);
    if (_config.debugging) {
        _debugMessenger.emplace(*_instance, _config.minSeverity);
    }

    auto* const instance = static_cast<VkInstance>(*_instance->getInstance());
    _surface = vk::raii::SurfaceKHR(_instance->getInstance(), surfaceSource.createSurface(instance));
    _framebufferSize = platform.getFramebufferSize();
    _physicalDevice = std::make_unique<core::PhysicalDevice>(*_instance, _surface, _config.preferredDeviceType);
    _device = std::make_unique<core::Device>(*_physicalDevice, _config.debugging);
    _swapchain = std::make_unique<presentation::Swapchain>(*_physicalDevice, _surface, *_device, _framebufferSize,
                                                           _config.presentMode);
    _frames = std::make_unique<frame::FrameResources>(*_device, kFramesInFlight, _swapchain->getImages().size());

    _allocator = std::make_unique<memory::Allocator>(*_instance, *_physicalDevice, *_device);
    _uploader = std::make_unique<memory::Uploader>(*_device, *_allocator);
    const std::filesystem::path& shaderDirectory = _config.shaderDirectory;
    _shaders = std::make_unique<pipeline::ShaderCache>(
        *_device, shaderDirectory.is_absolute() ? shaderDirectory
                                                : ::aylo::core::system::getExecutableDirectory() / shaderDirectory);
    _pipelineCachePath = resolvePipelineCachePath(_config.pipelineCache);
    try {
        _pipelineCache = std::make_unique<pipeline::PipelineCache>(
            *_device, readPipelineCache(_pipelineCachePath, *_physicalDevice));
    } catch (const vk::SystemError& error) {
        // A cache the driver cannot load (MoltenVK compiles the shaders it holds) is only lost time: start without it.
        std::cerr << std::format("[vulkan] the pipeline cache could not be loaded ({}): starting without it\n",
                                 error.what());
        _pipelineCache = std::make_unique<pipeline::PipelineCache>(*_device, std::vector<std::byte>{});
    }
    _globals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight);
    _overlayGlobals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight);
    _meshGlobals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight);
    _device->setName(*_pipelineCache->getCache(), "Pipeline cache");
    _samplers = std::make_unique<texture::SamplerCache>(*_device, *_physicalDevice);
    _textureSetLayout = std::make_unique<descriptor::DescriptorSetLayout>(
        descriptor::DescriptorSetLayout::Builder{}
            .addBinding(rendering::kTextureBinding, vk::DescriptorType::eCombinedImageSampler,
                        vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment)
            .build(*_device));
    const std::array textureSizes{
        vk::DescriptorPoolSize{vk::DescriptorType::eCombinedImageSampler, kTextureSetsPerPool}};
    _textureDescriptors =
        std::make_unique<descriptor::DescriptorAllocator>(*_device, kTextureSetsPerPool, textureSizes, "Texture sets");
    _device->setName(*_textureSetLayout->getLayout(), "Texture set layout");
    descriptor::DescriptorSetLayout::Builder particleSet;
    for (std::uint32_t binding = 0; binding < particle::kBindingCount; ++binding) {
        particleSet.addBinding(binding, vk::DescriptorType::eStorageBuffer, vk::ShaderStageFlagBits::eCompute);
    }
    _particleSetLayout = std::make_unique<descriptor::DescriptorSetLayout>(particleSet.build(*_device));
    const std::array particleSizes{
        vk::DescriptorPoolSize{vk::DescriptorType::eStorageBuffer, kParticleSetsPerPool * particle::kBindingCount}};
    _particleDescriptors = std::make_unique<descriptor::DescriptorAllocator>(*_device, kParticleSetsPerPool,
                                                                             particleSizes, "Particle sets");
    _device->setName(*_particleSetLayout->getLayout(), "Particle set layout");
    _particleSimulation = std::make_unique<particle::ParticleSimulationPass>(*_device, *_shaders, *_particleSetLayout,
                                                                             &_pipelineCache->getCache());
    const std::array setLayouts{*_globals->getSetLayout().getLayout(), *_textureSetLayout->getLayout()};
    const std::array pushConstants{vk::PushConstantRange{
        vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment, 0, rendering::kMaxPushConstantsSize}};
    _layout = std::make_unique<pipeline::PipelineLayout>(*_device, setLayouts, pushConstants);
    descriptor::DescriptorSetLayout::Builder materialSet;
    const vk::ShaderStageFlags materialStages = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;
    materialSet.addBinding(material::kMaterialValuesBinding, vk::DescriptorType::eUniformBuffer, materialStages);
    for (std::uint32_t slot = 0; slot < contract::renderer::kShaderMaxTextures; ++slot) {
        materialSet.addBinding(material::kMaterialFirstTextureBinding + slot, vk::DescriptorType::eCombinedImageSampler,
                               materialStages);
    }
    _materialSetLayout = std::make_unique<descriptor::DescriptorSetLayout>(materialSet.build(*_device));
    const std::array materialSizes{
        vk::DescriptorPoolSize{vk::DescriptorType::eUniformBuffer, kMaterialSetsPerPool},
        vk::DescriptorPoolSize{vk::DescriptorType::eCombinedImageSampler,
                               kMaterialSetsPerPool * contract::renderer::kShaderMaxTextures}};
    _materialDescriptors = std::make_unique<descriptor::DescriptorAllocator>(*_device, kMaterialSetsPerPool,
                                                                             materialSizes, "Material sets");
    _device->setName(*_materialSetLayout->getLayout(), "Material set layout");

    const std::array materialSetLayouts{*_globals->getSetLayout().getLayout(), *_textureSetLayout->getLayout(),
                                        *_materialSetLayout->getLayout()};
    _materialLayout = std::make_unique<pipeline::PipelineLayout>(*_device, materialSetLayouts, pushConstants);
    _meshDrawSetLayout = std::make_unique<descriptor::DescriptorSetLayout>(
        descriptor::DescriptorSetLayout::Builder{}
            .addBinding(rendering::kMeshDrawBinding, vk::DescriptorType::eStorageBuffer, materialStages)
            .addBinding(rendering::kLightsBinding, vk::DescriptorType::eStorageBuffer, materialStages)
            .addBinding(rendering::kShadowTilesBinding, vk::DescriptorType::eStorageBuffer, materialStages)
            .addBinding(rendering::kShadowAtlasBinding, vk::DescriptorType::eCombinedImageSampler, materialStages)
            .addBinding(rendering::kSkySpecularBinding, vk::DescriptorType::eCombinedImageSampler, materialStages)
            .addBinding(rendering::kSkyDiffuseBinding, vk::DescriptorType::eCombinedImageSampler, materialStages)
            .addBinding(rendering::kJointsBinding, vk::DescriptorType::eStorageBuffer, materialStages)
            .build(*_device));
    // Set 1 of a mesh holds its part's five textures (base colour, metallic-roughness, normal, occlusion, emissive): a
    // game mesh shader only reads the first, as TEXTURE.
    descriptor::DescriptorSetLayout::Builder partSet;
    for (std::uint32_t binding = 0; binding < rendering::kMeshPartTextureCount; ++binding) {
        partSet.addBinding(binding, vk::DescriptorType::eCombinedImageSampler, materialStages);
    }
    _meshPartSetLayout = std::make_unique<descriptor::DescriptorSetLayout>(partSet.build(*_device));
    const std::array partSizes{vk::DescriptorPoolSize{vk::DescriptorType::eCombinedImageSampler,
                                                      kMeshPartSetsPerPool * rendering::kMeshPartTextureCount}};
    _meshPartDescriptors = std::make_unique<descriptor::DescriptorAllocator>(*_device, kMeshPartSetsPerPool, partSizes,
                                                                             "Static mesh part sets");
    _device->setName(*_meshPartSetLayout->getLayout(), "Static mesh part set layout");
    const std::array meshSetLayouts{*_globals->getSetLayout().getLayout(), *_meshPartSetLayout->getLayout(),
                                    *_materialSetLayout->getLayout(), *_meshDrawSetLayout->getLayout()};
    _meshLayout = std::make_unique<pipeline::PipelineLayout>(*_device, meshSetLayouts, pushConstants);
    _device->setName(*_meshDrawSetLayout->getLayout(), "Static mesh draws set layout");
    _device->setName(*_meshLayout->getLayout(), "Static mesh pipeline layout");
    _screenDepthSetLayout = std::make_unique<descriptor::DescriptorSetLayout>(
        descriptor::DescriptorSetLayout::Builder{}
            .addBinding(0, vk::DescriptorType::eCombinedImageSampler, vk::ShaderStageFlagBits::eFragment)
            .addBinding(1, vk::DescriptorType::eCombinedImageSampler, vk::ShaderStageFlagBits::eFragment)
            .addBinding(2, vk::DescriptorType::eCombinedImageSampler, vk::ShaderStageFlagBits::eFragment)
            .build(*_device));
    const std::array screenDepthSizes{vk::DescriptorPoolSize{vk::DescriptorType::eCombinedImageSampler, 12}};
    _effectSets.resize(kFramesInFlight);
    _screenDepthDescriptors =
        std::make_unique<descriptor::DescriptorAllocator>(*_device, 4, screenDepthSizes, "Screen depth sets");
    for (std::size_t frame = 0; frame < kFramesInFlight; ++frame) {
        _screenDepthSets.push_back(_screenDepthDescriptors->allocate(*_screenDepthSetLayout));
    }
    const std::array screenSetLayouts{*_globals->getSetLayout().getLayout(), *_textureSetLayout->getLayout(),
                                      *_materialSetLayout->getLayout(), *_screenDepthSetLayout->getLayout()};
    _screenLayout = std::make_unique<pipeline::PipelineLayout>(*_device, screenSetLayouts, pushConstants);
    _screenGlobals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight);
    _device->setName(*_screenLayout->getLayout(), "Screen effects pipeline layout");
    _device->setName(*_layout->getLayout(), "Shared pipeline layout");
    _device->setName(*_materialLayout->getLayout(), "Game shaders pipeline layout");
    constexpr std::array<std::byte, 4> kWhite{std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}};
    _fallbackTexture = createTexture(contract::renderer::TextureDesc{.size = {1, 1}}, kWhite);
    _shadowAtlas = std::make_unique<memory::Image>(
        *_device, *_allocator, vk::Extent2D{rendering::kShadowAtlasSize, rendering::kShadowAtlasSize}, kDepthFormat,
        vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled);
    _device->setName(*_shadowAtlas->getImage(), "Shadow atlas");
    createPasses();
    _startTime = std::chrono::steady_clock::now();
    _lastFrameTime = _startTime;
}

void VulkanRenderer::resize(glm::uvec2 framebufferSize) {
    _framebufferSize = framebufferSize;
    _swapchainOutOfDate = true;
}

void VulkanRenderer::addSwapchainListener(SwapchainListener listener) {
    _swapchainListeners.push_back(std::move(listener));
}

void VulkanRenderer::recreateSwapchain() {
    if (_framebufferSize.x == 0 || _framebufferSize.y == 0) {
        _swapchainOutOfDate = true;
        return;
    }
    _device->getDevice().waitIdle();
    auto swapchain = std::make_unique<presentation::Swapchain>(*_physicalDevice, _surface, *_device, _framebufferSize,
                                                               _config.presentMode, *_swapchain->getSwapchain());
    const std::size_t frameIndex = _frames->getFrameIndex();
    const vk::Format oldFormat = _swapchain->getFormat();
    _deletionQueue.defer(frameIndex, std::exchange(_swapchain, std::move(swapchain)));
    _deletionQueue.defer(frameIndex, _frames->recreateRenderFinished(*_device, _swapchain->getImages().size()));
    if (_swapchain->getFormat() != oldFormat) {
        createPasses();
    }
    _swapchainOutOfDate = false;
    for (const SwapchainListener& listener : _swapchainListeners) {
        listener(*_swapchain);
    }
}

void VulkanRenderer::createPasses() {
    auto spritePass = std::make_unique<rendering::SpritePass>(*_device, *_allocator, *_shaders, *_layout, kSceneFormat,
                                                              &_pipelineCache->getCache(), kFramesInFlight);
    auto particlePass = std::make_unique<rendering::ParticlePass>(
        *_device, *_allocator, *_shaders, *_layout, kSceneFormat, &_pipelineCache->getCache(), kFramesInFlight);
    auto shapePass = std::make_unique<rendering::ShapePass>(*_device, *_allocator, *_shaders, *_layout, kSceneFormat,
                                                            &_pipelineCache->getCache(), kFramesInFlight);
    auto overlaySpritePass = std::make_unique<rendering::SpritePass>(
        *_device, *_allocator, *_shaders, *_layout, kSceneFormat, &_pipelineCache->getCache(), kFramesInFlight);
    auto overlayShapePass = std::make_unique<rendering::ShapePass>(
        *_device, *_allocator, *_shaders, *_layout, kSceneFormat, &_pipelineCache->getCache(), kFramesInFlight);
    auto meshPass =
        std::make_unique<rendering::MeshPass>(*_device, *_allocator, *_shaders, *_layout, _swapchain->getFormat(),
                                              &_pipelineCache->getCache(), kFramesInFlight);
    auto screenPass = std::make_unique<postprocess::ScreenPass>(
        *_device, *_shaders, *_textureSetLayout, *_samplers->get(contract::renderer::TextureFilter::kLinear, false),
        kSceneFormat, _swapchain->getFormat(), &_pipelineCache->getCache());
    const std::size_t frameIndex = _frames->getFrameIndex();
    if (_screenPass) {
        _deletionQueue.defer(frameIndex, std::exchange(_screenPass, std::move(screenPass)));
    } else {
        _screenPass = std::move(screenPass);
    }
    if (_overlaySpritePass) {
        _deletionQueue.defer(frameIndex, std::exchange(_overlaySpritePass, std::move(overlaySpritePass)));
        _deletionQueue.defer(frameIndex, std::exchange(_overlayShapePass, std::move(overlayShapePass)));
    } else {
        _overlaySpritePass = std::move(overlaySpritePass);
        _overlayShapePass = std::move(overlayShapePass);
    }
    if (_spritePass) {
        _deletionQueue.defer(frameIndex, std::exchange(_spritePass, std::move(spritePass)));
    } else {
        _spritePass = std::move(spritePass);
    }
    if (_particlePass) {
        _deletionQueue.defer(frameIndex, std::exchange(_particlePass, std::move(particlePass)));
    } else {
        _particlePass = std::move(particlePass);
    }
    if (_shapePass) {
        _deletionQueue.defer(frameIndex, std::exchange(_shapePass, std::move(shapePass)));
    } else {
        _shapePass = std::move(shapePass);
    }
    if (!_world3D) {
        // The 3D world's formats are the scene's, which no swapchain changes.
        _world3D = std::make_unique<World3D>(makeWorld3D());
        _environmentMaps = std::make_unique<rendering::EnvironmentMaps>(
            *_device, *_allocator, *_shaders, kSceneFormat, kDepthFormat, &_pipelineCache->getCache(), kFramesInFlight);
    }
    if (_meshPass) {
        _deletionQueue.defer(frameIndex, std::exchange(_meshPass, std::move(meshPass)));
    } else {
        _meshPass = std::move(meshPass);
    }
}

rendering::FrameUniforms VulkanRenderer::makeFrameUniforms(const contract::renderer::CameraView& view,
                                                           vk::Extent2D extent) const {
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    return rendering::FrameUniforms{
        .time = std::chrono::duration<float>{now - _startTime}.count(),
        .deltaTime = std::chrono::duration<float>{now - _lastFrameTime}.count(),
        .framebufferSize = glm::vec2{static_cast<float>(extent.width), static_cast<float>(extent.height)},
        .viewProjection = view.getViewProjection(),
        .projection = view.getViewProjection(),
        .inverseProjection = glm::inverse(view.getViewProjection()),
    };
}

std::size_t VulkanRenderer::getLastRecordedFrame() const {
    const std::size_t frameIndex = _frames->getFrameIndex();
    return _acquiredImage ? frameIndex : (frameIndex + kFramesInFlight - 1) % kFramesInFlight;
}

contract::renderer::TextureId VulkanRenderer::createTexture(const contract::renderer::TextureDesc& desc,
                                                            std::span<const std::byte> pixels) {
    if (!_uploader) {
        throw std::logic_error("VulkanRenderer::createTexture() called before init()");
    }
    const std::uint32_t maxSize = _physicalDevice->getLimits().maxImageDimension2D;
    if (desc.size.x == 0 || desc.size.y == 0 || desc.size.x > maxSize || desc.size.y > maxSize) {
        throw std::invalid_argument(
            std::format("VulkanRenderer::createTexture(): a {}x{} texture, sides must be 1 to {}", desc.size.x,
                        desc.size.y, maxSize));
    }
    const bool data = desc.encoding == contract::renderer::TextureEncoding::kLinear;
    const bool hdr = desc.encoding == contract::renderer::TextureEncoding::kHdr;
    vk::Format format = data ? kDataTextureFormat : kTextureFormat;
    if (hdr) {
        format = vk::Format::eR32G32B32A32Sfloat;
    }
    memory::Image image{*_device, *_allocator, vk::Extent2D{desc.size.x, desc.size.y}, format,
                        vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst};
    if (data || hdr) {
        _uploader->upload(pixels, image);
    } else {
        // Premultiplied once here, so the shaders and the blending can assume it (rendering/Blend.hpp).
        _uploader->upload(texture::premultiplySrgb(pixels), image);
    }
    _uploader->flush();
    vk::raii::DescriptorSet set = _textureDescriptors->allocate(*_textureSetLayout);
    descriptor::DescriptorWriter{}
        .writeImage(rendering::kTextureBinding, *image.getImageView(), *_samplers->get(desc.filter, desc.repeat),
                    vk::ImageLayout::eShaderReadOnlyOptimal)
        .update(*_device, *set);
    const contract::renderer::TextureId id =
        _textures.insert(texture::Texture{.image = std::move(image), .desc = desc, .set = std::move(set)});
    const texture::Texture& created = *_textures.find(id);
    _device->setName(*created.image.getImage(), std::format("Texture {}", id.index));
    _device->setName(*created.image.getImageView(), std::format("Texture {} view", id.index));
    _device->setName(*created.set, std::format("Texture {} set", id.index));
    return id;
}

void VulkanRenderer::destroy(contract::renderer::TextureId texture) {
    std::optional<texture::Texture> removed = _textures.erase(texture);
    if (removed) {
        _deletionQueue.defer(getLastRecordedFrame(), std::move(*removed));
    }
}

void VulkanRenderer::beginFrame(const contract::renderer::Color& clearColor) {
    if (!_frames) {
        throw std::logic_error("VulkanRenderer::beginFrame() called before init()");
    }
    if (_acquiredImage) {
        throw std::logic_error("VulkanRenderer::beginFrame() called twice without endFrame()");
    }
    _view.reset();
    _view3D.reset();
    _lines3D.clear();
    _staticMeshDraws.clear();
    _staticMeshPartMaterials.clear();
    _staticMeshJoints.clear();
    _lights3D.clear();
    _environment3D = contract::renderer::Environment3D{};
    _lightsGiven = false;
    _sprites.clear();
    _particleInstances.clear();
    _particleRanges.clear();
    _drawList.clear();
    _simulations.clear();
    _shapes.clear();
    _overlaySprites.clear();
    _overlayShapes.clear();
    _overlayRuns.clear();
    _mesh.vertices.clear();
    _mesh.indices.clear();
    _mesh.commands.clear();
    if (_framebufferSize.x == 0 || _framebufferSize.y == 0) {
        return;
    }
    _frames->getCurrentFrame().getInFlight().wait();
    _deletionQueue.flush(_frames->getFrameIndex());
    if (_swapchainOutOfDate) {
        recreateSwapchain();
    }
    adoptTarget(_sceneSize, _sceneTexture, _sceneSizeRequest, "Scene");
    for (PreviewSlot& slot : _previews) {
        adoptTarget(slot.size, slot.texture, slot.request ? std::optional{slot.request->size} : std::nullopt,
                    "Preview");
        slot.shown = slot.request;
    }
    const frame::FrameData& frame = _frames->getCurrentFrame();

    std::uint32_t imageIndex = 0;
    try {
        const vk::ResultValue<std::uint32_t> acquired =
            _swapchain->getSwapchain().acquireNextImage(kNoTimeout, *frame.getImageAvailable().getSemaphore());
        imageIndex = acquired.value;
        _swapchainOutOfDate = _swapchainOutOfDate || acquired.result == vk::Result::eSuboptimalKHR;
    } catch (const vk::OutOfDateKHRError&) {
        recreateSwapchain();
        return;
    }
    frame.getInFlight().reset();
    frame.getCommandPool().reset();

    frame.getCommandBuffer().begin();
    _clearColor = clearColor;
    _acquiredImage = imageIndex;
}

void VulkanRenderer::endFrame() {
    if (!_acquiredImage) {
        return;
    }
    const std::uint32_t imageIndex = *_acquiredImage;
    _acquiredImage.reset();
    const frame::FrameData& frame = _frames->getCurrentFrame();
    const vk::raii::CommandBuffer& commandBuffer = frame.getCommandBuffer().getCommandBuffer();
    const std::size_t frameIndex = _frames->getFrameIndex();

    // The scene goes to its own texture when a tool asked for one (setSceneSize()); the window then only shows meshes.
    const vk::Extent2D windowExtent = _swapchain->getExtent();
    const glm::uvec2 windowSize{windowExtent.width, windowExtent.height};
    const texture::Texture* scene = _sceneSize ? _textures.find(_sceneTexture) : nullptr;
    const vk::Extent2D sceneExtent = scene != nullptr ? scene->image.getExtent() : windowExtent;
    const glm::uvec2 framebufferSize{sceneExtent.width, sceneExtent.height};
    const glm::vec2 viewSize{_config.virtualResolution};
    const contract::renderer::CameraView view{
        _view.value_or(contract::renderer::CameraView::makeDefaultView(viewSize, framebufferSize)), viewSize,
        framebufferSize};
    _globals->update(frameIndex, makeFrameUniforms(view, sceneExtent));
    _stats = contract::renderer::FrameStats{
        .sprites = static_cast<std::uint32_t>(_sprites.getInstances().size()),
        .shapes = static_cast<std::uint32_t>(_shapes.getInstances().size()),
        .overlayItems =
            static_cast<std::uint32_t>(_overlaySprites.getInstances().size() + _overlayShapes.getInstances().size()),
        .meshTriangles = static_cast<std::uint32_t>(_mesh.indices.size() / 3),
        .textures = static_cast<std::uint32_t>(_textures.getSize()),
    };
    {
        const command::CommandLabel label{*_device, commandBuffer, "Particle simulation"};
        recordParticleSimulations(commandBuffer);
    }

    // Rendering starts here, not in beginFrame(): work that cannot be recorded inside a rendering scope (compute
    // dispatches) is recorded above, before it. The world is uploaded first, for the previews and the scene.
    uploadWorld(frameIndex, viewSize, framebufferSize);
    updateSky(commandBuffer, frameIndex);
    for (PreviewSlot& slot : _previews) {
        recordPreview(commandBuffer, frameIndex, slot);
    }
    // The scene's shadows after the previews' own, which used the atlas; a picture has none but its shaders read it.
    recordShadows(commandBuffer, frameIndex, *_world3D);
    recordPictures(commandBuffer, frameIndex);
    // The scene goes to a floating-point image first, the screen effects run over it, and the result is copied where
    // it is shown: the tool's scene texture, or the window.
    const vk::DescriptorSet result =
        recordScene(commandBuffer, frameIndex, sceneExtent, view, viewSize, framebufferSize);
    if (scene != nullptr) {
        rendering::transitionImage(commandBuffer, *scene->image.getImage(), rendering::kSceneToColorAttachment);
        const vk::RenderingAttachmentInfo sceneColor =
            rendering::colorAttachment(*scene->image.getImageView(), toClearColor(_clearColor));
        commandBuffer.beginRendering(rendering::renderingInfo(sceneExtent, {&sceneColor, 1}));
        _screenPass->recordCopy(commandBuffer, result, sceneExtent, false);
        commandBuffer.endRendering();
        rendering::transitionImage(commandBuffer, *scene->image.getImage(), rendering::kSceneToShaderRead);
    }
    rendering::transitionImage(commandBuffer, _swapchain->getImages().at(imageIndex), rendering::kToColorAttachment);
    const vk::RenderingAttachmentInfo color =
        rendering::colorAttachment(*_swapchain->getImageViews().at(imageIndex), toClearColor(_clearColor));
    commandBuffer.beginRendering(rendering::renderingInfo(windowExtent, {&color, 1}));
    if (scene == nullptr) {
        _screenPass->recordCopy(commandBuffer, result, windowExtent, true);
    }
    clearWorld();
    recordMeshes(commandBuffer, frameIndex, windowSize);

    commandBuffer.endRendering();
    rendering::transitionImage(commandBuffer, _swapchain->getImages().at(imageIndex),
                               rendering::kColorAttachmentToPresent);
    frame.getCommandBuffer().end();
    _lastFrameTime = std::chrono::steady_clock::now();

    const vk::Semaphore renderFinished = *_frames->getRenderFinished(imageIndex).getSemaphore();
    const vk::SemaphoreSubmitInfo waitInfo{*frame.getImageAvailable().getSemaphore(), 0,
                                           vk::PipelineStageFlagBits2::eColorAttachmentOutput};
    const vk::CommandBufferSubmitInfo commandBufferInfo{*commandBuffer};
    const vk::SemaphoreSubmitInfo signalInfo{renderFinished, 0, vk::PipelineStageFlagBits2::eAllCommands};
    _device->getGraphicsQueue().handle.submit2(vk::SubmitInfo2{}
                                                   .setWaitSemaphoreInfos(waitInfo)
                                                   .setCommandBufferInfos(commandBufferInfo)
                                                   .setSignalSemaphoreInfos(signalInfo),
                                               *frame.getInFlight().getFence());

    const vk::SwapchainKHR swapchain = *_swapchain->getSwapchain();
    try {
        const vk::Result presented = _device->getPresentQueue().handle.presentKHR(vk::PresentInfoKHR{}
                                                                                      .setWaitSemaphores(renderFinished)
                                                                                      .setSwapchains(swapchain)
                                                                                      .setImageIndices(imageIndex));
        _swapchainOutOfDate = _swapchainOutOfDate || presented == vk::Result::eSuboptimalKHR;
    } catch (const vk::OutOfDateKHRError&) {
        _swapchainOutOfDate = true;
    }
    _frames->advance();
}

void VulkanRenderer::setScreenMaterials(std::span<const contract::renderer::MaterialId> materials) {
    _screenEffects.clear();
    for (const contract::renderer::MaterialId material : materials) {
        _screenEffects.push_back(contract::renderer::ScreenEffectPass{.material = material});
    }
}

void VulkanRenderer::setScreenEffects(std::span<const contract::renderer::ScreenEffectPass> passes) {
    _screenEffects.assign(passes.begin(), passes.end());
}

const postprocess::ScreenPass::Targets& VulkanRenderer::acquireScreenTargets(std::size_t frameIndex,
                                                                             vk::Extent2D extent) {
    if (_screenTargets) {
        const vk::Extent2D current = _screenTargets->images.front().getExtent();
        if (current.width == extent.width && current.height == extent.height) {
            return *_screenTargets;
        }
        // The previous frames may still read the old images: they go when those frames are done.
        _deletionQueue.defer(frameIndex, std::move(_screenTargets));
    }
    _screenTargets = _screenPass->createTargets(*_allocator, *_textureDescriptors, *_textureSetLayout, extent);
    return *_screenTargets;
}

VulkanRenderer::ScreenTarget& VulkanRenderer::acquireScreenTarget(std::unique_ptr<ScreenTarget>& slot,
                                                                  std::size_t frameIndex, vk::Extent2D extent,
                                                                  vk::Format format, const std::string& name) {
    if (slot) {
        if (slot->image.getExtent() == extent && slot->image.getFormat() == format) {
            return *slot;
        }
        _deletionQueue.defer(frameIndex, std::move(slot));
    }
    memory::Image image = _screenPass->createImage(*_allocator, extent, format, name);
    vk::raii::DescriptorSet set = _textureDescriptors->allocate(*_textureSetLayout);
    _screenPass->writeSet(*set, image);
    slot = std::make_unique<ScreenTarget>(ScreenTarget{.image = std::move(image), .set = std::move(set)});
    return *slot;
}

vk::Extent2D VulkanRenderer::sizeOf(const contract::renderer::ScreenEffectPass& pass, vk::Extent2D extent) {
    if (pass.size.x > 0 && pass.size.y > 0) {
        return vk::Extent2D{pass.size.x, pass.size.y};
    }
    const auto scaled = [&pass](std::uint32_t length) {
        return std::max(1U, static_cast<std::uint32_t>(static_cast<float>(length) * pass.scale));
    };
    return vk::Extent2D{scaled(extent.width), scaled(extent.height)};
}

vk::DescriptorSet VulkanRenderer::effectMaterialSet(std::size_t frameIndex, std::size_t index,
                                                    const contract::renderer::ScreenEffectPass& pass,
                                                    const rendering::MaterialBinding& effect,
                                                    const postprocess::ScreenPass::Targets& targets) {
    if (pass.inputs.empty()) {
        return effect.set;
    }
    // A copy of the material's set with targets in place of some of its textures,
    // for this pass only.
    std::vector<vk::raii::DescriptorSet>& copies = _effectSets.at(frameIndex);
    while (copies.size() <= index) {
        copies.push_back(_materialDescriptors->allocate(*_materialSetLayout));
    }
    const vk::Sampler linear = *_samplers->get(contract::renderer::TextureFilter::kLinear, false);
    std::array<std::optional<material::GameMaterial::TextureBinding>, contract::renderer::kShaderMaxTextures>
        overrides{};
    for (const contract::renderer::ScreenEffectInput& input : pass.inputs) {
        const memory::Image& image = input.target == contract::renderer::kSceneTarget
                                         ? targets.images.front()
                                         : _effectTargets.at(input.target)->image;
        if (input.slot < overrides.size()) {
            overrides.at(input.slot) =
                material::GameMaterial::TextureBinding{.view = *image.getImageView(), .sampler = linear};
        }
    }
    _materials.find(pass.material)
        ->writeCopy(
            *_device, frameIndex, *copies.at(index), overrides,
            [this](contract::renderer::TextureId texture) { return findTextureBinding(texture); }, _fallbackTexture);
    return *copies.at(index);
}

void VulkanRenderer::writeScreenSet(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                    const postprocess::ScreenPass::Targets& targets, vk::Extent2D extent,
                                    bool keepDepth, bool keepPrevious) {
    const vk::ImageView white = *_textures.find(_fallbackTexture)->image.getImageView();
    if (keepPrevious && (!_previousFrame || _previousFrame->image.getExtent() != extent)) {
        // Black the first time.
        const ScreenTarget& made =
            acquireScreenTarget(_previousFrame, frameIndex, extent, kSceneFormat, "Previous frame");
        rendering::transitionImage(commandBuffer, *made.image.getImage(), rendering::kSceneToColorAttachment);
        const vk::RenderingAttachmentInfo black =
            rendering::colorAttachment(*made.image.getImageView(), vk::ClearColorValue{});
        commandBuffer.beginRendering(rendering::renderingInfo(extent, {&black, 1}));
        commandBuffer.endRendering();
        rendering::transitionImage(commandBuffer, *made.image.getImage(), rendering::kSceneToShaderRead);
    }
    const vk::Sampler linear = *_samplers->get(contract::renderer::TextureFilter::kLinear, false);
    descriptor::DescriptorWriter{}
        .writeImage(0, keepDepth && _world3D->depth ? *_world3D->depth->getImageView() : white,
                    *_samplers->get(contract::renderer::TextureFilter::kNearest, false),
                    vk::ImageLayout::eShaderReadOnlyOptimal)
        .writeImage(1, *targets.images.front().getImageView(), linear, vk::ImageLayout::eShaderReadOnlyOptimal)
        .writeImage(2, keepPrevious ? *_previousFrame->image.getImageView() : white, linear,
                    vk::ImageLayout::eShaderReadOnlyOptimal)
        .update(*_device, *_screenDepthSets.at(frameIndex));
}

std::size_t VulkanRenderer::recordScreenEffects(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                                const postprocess::ScreenPass::Targets& targets, vk::Extent2D extent,
                                                std::span<const rendering::MaterialBinding> effects, bool keepDepth) {
    if (_screenEffects.empty()) {
        return 0;
    }
    if (const std::optional<std::string> problem = contract::renderer::checkScreenEffects(_screenEffects)) {
        if (*problem != _screenEffectsProblem) {
            std::cerr << std::format("[vulkan] The screen effects cannot run: {}\n", *problem);
            _screenEffectsProblem = *problem;
        }
        return 0;
    }
    // A pass whose material is not ready would leave a target unwritten: the
    // effects wait for all of them.
    if (std::ranges::any_of(effects,
                            [](const rendering::MaterialBinding& effect) { return effect.pipeline == nullptr; })) {
        return 0;
    }
    const bool keepPrevious = std::ranges::any_of(
        effects, [](const rendering::MaterialBinding& effect) { return effect.readsPreviousFrame; });
    // The targets no pass writes any more, and the last frame no effect reads, go once the frame is done.
    std::erase_if(_effectTargets, [&](auto& entry) {
        const bool named =
            std::ranges::contains(_screenEffects, entry.first, &contract::renderer::ScreenEffectPass::output);
        if (!named) {
            _deletionQueue.defer(frameIndex, std::move(entry.second));
        }
        return !named;
    });
    if (!keepPrevious && _previousFrame) {
        _deletionQueue.defer(frameIndex, std::move(_previousFrame));
    }
    writeScreenSet(commandBuffer, frameIndex, targets, extent, keepDepth, keepPrevious);
    const vk::DescriptorSet screenSet = *_screenDepthSets.at(frameIndex);
    std::size_t current = 0;  // the scene, then the chain's images 1 and 2 in turns
    for (std::size_t index = 0; index < _screenEffects.size(); ++index) {
        const contract::renderer::ScreenEffectPass& pass = _screenEffects.at(index);
        const rendering::MaterialBinding& effect = effects.subspan(index, 1).front();
        vk::DescriptorSet input = *targets.sets.at(current);
        if (pass.input == contract::renderer::kSceneTarget) {
            input = *targets.sets.front();
        } else if (!pass.input.empty()) {
            input = *_effectTargets.at(pass.input)->set;
        }
        postprocess::ScreenPass::Pass recorded{.pipeline = effect.pipeline,
                                               .input = input,
                                               .material = effectMaterialSet(frameIndex, index, pass, effect, targets)};
        if (pass.output.empty()) {
            current = current == 1 ? 2 : 1;
            const memory::Image& image = targets.images.at(current);
            recorded.image = *image.getImage();
            recorded.view = *image.getImageView();
            recorded.extent = extent;
        } else {
            const vk::Extent2D size = sizeOf(pass, extent);
            const ScreenTarget& target = acquireScreenTarget(_effectTargets[pass.output], frameIndex, size,
                                                             pass.lowPrecision ? kLowPrecisionFormat : kSceneFormat,
                                                             std::format("Screen target '{}'", pass.output));
            recorded.image = *target.image.getImage();
            recorded.view = *target.image.getImageView();
            recorded.extent = size;
        }
        _screenPass->recordPass(commandBuffer, recorded, *_screenGlobals, frameIndex, screenSet);
    }
    if (keepPrevious) {
        // The result, for the next frame's PREVIOUS_FRAME: copied before the
        // interface goes over it.
        const vk::Image previous = *_previousFrame->image.getImage();
        rendering::transitionImage(commandBuffer, previous, rendering::kSceneToColorAttachment);
        // The copy covers the whole image: nothing to load.
        const vk::RenderingAttachmentInfo attachment =
            rendering::colorAttachment(*_previousFrame->image.getImageView(), vk::ClearColorValue{});
        commandBuffer.beginRendering(rendering::renderingInfo(extent, {&attachment, 1}));
        _screenPass->recordCopy(commandBuffer, *targets.sets.at(current), extent, false);
        commandBuffer.endRendering();
        rendering::transitionImage(commandBuffer, previous, rendering::kSceneToShaderRead);
    }
    return current;
}
vk::DescriptorSet VulkanRenderer::recordScene(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                              vk::Extent2D extent, const contract::renderer::CameraView& view,
                                              glm::vec2 viewSize, glm::uvec2 framebufferSize) {
    const postprocess::ScreenPass::Targets& targets = acquireScreenTargets(frameIndex, extent);
    const memory::Image& sceneImage = targets.images.front();
    // The effects first: the 3D depth is only kept when one of them reads it.
    std::vector<rendering::MaterialBinding> effects;
    effects.reserve(_screenEffects.size());
    for (const contract::renderer::ScreenEffectPass& pass : _screenEffects) {
        effects.push_back(findMaterial(pass.material, contract::renderer::ShaderTarget::kScreen, frameIndex,
                                       pass.lowPrecision ? kLowPrecisionFormat : kSceneFormat));
    }
    const bool keepDepth = _view3D && std::ranges::any_of(effects, [](const rendering::MaterialBinding& effect) {
                               return effect.pipeline != nullptr && effect.readsDepth;
                           });
    {
        const command::CommandLabel label{*_device, commandBuffer, "Scene"};
        rendering::transitionImage(commandBuffer, *sceneImage.getImage(), rendering::kSceneToColorAttachment);
        // The 3D world first, in a scope of its own (its pipelines have a depth attachment), then the 2D world over it.
        if (_view3D) {
            recordWorld3D(commandBuffer, frameIndex,
                          World3DTarget{.view = &*_view3D,
                                        .color = *sceneImage.getImageView(),
                                        .extent = extent,
                                        .viewSize = viewSize,
                                        .framebufferSize = framebufferSize,
                                        .world = _world3D.get(),
                                        .depthName = "Scene depth",
                                        .keepDepth = keepDepth});
        }
        const vk::RenderingAttachmentInfo sceneColor =
            _view3D ? rendering::loadedColorAttachment(*sceneImage.getImageView())
                    : rendering::colorAttachment(*sceneImage.getImageView(), toClearColor(_clearColor));
        commandBuffer.beginRendering(rendering::renderingInfo(extent, {&sceneColor, 1}));
        recordWorld(commandBuffer, frameIndex, view, *_globals);
        commandBuffer.endRendering();
        rendering::transitionImage(commandBuffer, *sceneImage.getImage(), rendering::kSceneToShaderRead);
    }
    // The effects see the 2D view and the 3D camera, and the depth (the white pixel, far, without it).
    rendering::FrameUniforms screenUniforms = makeFrameUniforms(view, extent);
    if (_view3D) {
        const contract::renderer::CameraView3D shown{*_view3D, viewSize, framebufferSize};
        rendering::setCamera(screenUniforms, shown.getViewMatrix(), shown.getProjection(), _view3D->position,
                             std::holds_alternative<contract::renderer::Perspective>(_view3D->projection));
        screenUniforms.viewProjection = makeFrameUniforms(view, extent).viewProjection;
    }
    _screenGlobals->update(frameIndex, screenUniforms);
    const std::size_t result = recordScreenEffects(commandBuffer, frameIndex, targets, extent, effects, keepDepth);
    if (!_overlayRuns.empty()) {
        // Over the effects, so they leave the interface alone.
        const memory::Image& resultImage = targets.images.at(result);
        rendering::transitionImage(commandBuffer, *resultImage.getImage(), rendering::kShaderReadToColorAttachment);
        const vk::RenderingAttachmentInfo overlayColor = rendering::loadedColorAttachment(*resultImage.getImageView());
        commandBuffer.beginRendering(rendering::renderingInfo(extent, {&overlayColor, 1}));
        commandBuffer.setViewport(0, vk::Viewport{0.0F, 0.0F, static_cast<float>(extent.width),
                                                  static_cast<float>(extent.height), 0.0F, 1.0F});
        commandBuffer.setScissor(0, vk::Rect2D{vk::Offset2D{0, 0}, extent});
        recordOverlay(commandBuffer, frameIndex, view, viewSize, framebufferSize);
        commandBuffer.endRendering();
        rendering::transitionImage(commandBuffer, *resultImage.getImage(), rendering::kSceneToShaderRead);
    }
    return *targets.sets.at(result);
}

glm::vec2 VulkanRenderer::getViewSize() const { return glm::vec2{_config.virtualResolution}; }

void VulkanRenderer::setView(const contract::renderer::View& view) { _view = view; }

bool VulkanRenderer::supports3D() const noexcept { return true; }

void VulkanRenderer::setView3D(const contract::renderer::View3D& view) { _view3D = view; }

void VulkanRenderer::drawLines3D(const contract::renderer::Lines3D& lines) {
    if (_acquiredImage) {
        addLines(_lines3D, lines);
    }
}

void VulkanRenderer::addLines(std::vector<rendering::LineVertex3D>& vertices,
                              const contract::renderer::Lines3D& lines) {
    const std::size_t count = lines.points.size() - (lines.points.size() % 2);
    vertices.reserve(vertices.size() + count);
    for (std::size_t index = 0; index < count; ++index) {
        const glm::vec4 world = lines.world * glm::vec4{lines.points.at(index), 1.0F};
        vertices.push_back(rendering::LineVertex3D{.position = glm::vec3{world}, .color = lines.color});
    }
}

contract::renderer::StaticMeshId VulkanRenderer::createStaticMesh(const contract::renderer::StaticMeshDesc& desc) {
    if (!_allocator) {
        throw std::logic_error("VulkanRenderer::createStaticMesh() called before init()");
    }
    return _staticMeshes.insert(rendering::StaticMeshPass::upload(*_allocator, desc));
}

bool VulkanRenderer::supportsLights3D() const noexcept { return true; }

void VulkanRenderer::setLights3D(std::span<const contract::renderer::Light3D> lights,
                                 const contract::renderer::Environment3D& environment) {
    _lights3D.assign(lights.begin(), lights.end());
    _environment3D = environment;
    _lightsGiven = true;
}

void VulkanRenderer::destroyStaticMesh(contract::renderer::StaticMeshId mesh) {
    std::optional<rendering::GpuStaticMesh> removed = _staticMeshes.erase(mesh);
    if (removed) {
        _deletionQueue.defer(getLastRecordedFrame(), std::move(*removed));
    }
}

void VulkanRenderer::drawStaticMesh(const contract::renderer::StaticMeshDraw& draw) {
    if (_acquiredImage) {
        StaticMeshRequest request{.draw = draw,
                                  .firstPart = static_cast<std::uint32_t>(_staticMeshPartMaterials.size()),
                                  .partCount = static_cast<std::uint32_t>(draw.partMaterials.size()),
                                  .firstJoint = static_cast<std::uint32_t>(_staticMeshJoints.size()),
                                  .jointCount = static_cast<std::uint32_t>(draw.joints.size())};
        request.draw.partMaterials = {};
        request.draw.joints = {};
        _staticMeshPartMaterials.insert(_staticMeshPartMaterials.end(), draw.partMaterials.begin(),
                                        draw.partMaterials.end());
        _staticMeshJoints.insert(_staticMeshJoints.end(), draw.joints.begin(), draw.joints.end());
        _staticMeshDraws.push_back(request);
    }
}

const memory::Image& VulkanRenderer::acquireDepth(std::unique_ptr<memory::Image>& slot, std::size_t frameIndex,
                                                  vk::Extent2D extent, const char* name) {
    if (slot) {
        const vk::Extent2D current = slot->getExtent();
        if (current.width == extent.width && current.height == extent.height) {
            return *slot;
        }
        // The previous frames may still test against it: it goes when they are done.
        _deletionQueue.defer(frameIndex, std::move(slot));
    }
    slot = std::make_unique<memory::Image>(
        *_device, *_allocator, extent, kDepthFormat,
        vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled);
    _device->setName(*slot->getImage(), name);
    return *slot;
}

namespace {
/// @brief Where a 3D view is drawn in its target, and where the models are sorted from.
struct PlacedView {
    vk::Viewport viewport;               ///< The part of the target it fills.
    vk::Rect2D scissor;                  ///< The same, for the scissor.
    rendering::MeshViewpoint viewpoint;  ///< Its camera.
};

/// @return Where @p view, of @p camera, is drawn.
PlacedView placeView(const contract::renderer::CameraView3D& view, const contract::renderer::View3D& camera) {
    const contract::renderer::Viewport& area = view.getViewport();
    const glm::mat4 cameraToWorld = glm::inverse(view.getViewMatrix());
    return PlacedView{
        .viewport = vk::Viewport{area.position.x, area.position.y, area.size.x, area.size.y, 0.0F, 1.0F},
        .scissor =
            vk::Rect2D{
                vk::Offset2D{static_cast<std::int32_t>(area.position.x), static_cast<std::int32_t>(area.position.y)},
                vk::Extent2D{static_cast<std::uint32_t>(area.size.x), static_cast<std::uint32_t>(area.size.y)}},
        .viewpoint = rendering::MeshViewpoint{
            .position = glm::vec3{glm::column(cameraToWorld, 3)},
            .forward = -glm::normalize(glm::vec3{glm::column(cameraToWorld, 2)}),
            .perspective = std::holds_alternative<contract::renderer::Perspective>(camera.projection)}};
}
}  // namespace

rendering::StaticMeshPass::PartTextureSource VulkanRenderer::getPartTextures() const {
    return rendering::StaticMeshPass::PartTextureSource{
        .descriptors = _meshPartDescriptors.get(),
        .layout = _meshPartSetLayout.get(),
        .findTexture = [this](contract::renderer::TextureId texture) { return findTextureBinding(texture); },
        .fallback = _fallbackTexture,
        .framesInFlight = kFramesInFlight};
}

void VulkanRenderer::recordWorld3D(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                   const World3DTarget& target) {
    const command::CommandLabel label{*_device, commandBuffer, "World 3D"};
    const contract::renderer::CameraView3D view{*target.view, target.viewSize, target.framebufferSize};
    rendering::FrameUniforms uniforms = makeFrameUniforms(
        contract::renderer::CameraView{contract::renderer::View{}, target.viewSize, target.framebufferSize},
        target.extent);
    rendering::setCamera(uniforms, view.getViewMatrix(), view.getProjection(), target.view->position,
                         std::holds_alternative<contract::renderer::Perspective>(target.view->projection));
    World3D& world = *target.world;
    world.globals->update(frameIndex, uniforms);
    const memory::Image& depth = acquireDepth(world.depth, frameIndex, target.extent, target.depthName);
    rendering::transitionImage(commandBuffer, *depth.getImage(), rendering::kToDepthAttachment);
    const vk::RenderingAttachmentInfo colorAttachment =
        rendering::colorAttachment(target.color, toClearColor(_clearColor));
    vk::RenderingAttachmentInfo depthAttachment = rendering::depthAttachment(*depth.getImageView(), 1.0F);
    if (target.keepDepth) {
        depthAttachment.setStoreOp(vk::AttachmentStoreOp::eStore);
    }
    commandBuffer.beginRendering(rendering::renderingInfo(target.extent, {&colorAttachment, 1}, &depthAttachment));
    world.globals->bind(commandBuffer, *_layout, frameIndex);
    const auto [viewport, scissor, viewpoint] = placeView(view, *target.view);
    if (_environmentMaps->hasSky()) {
        // First, behind everything: the models drawn after cover it.
        commandBuffer.setViewport(0, viewport);
        commandBuffer.setScissor(0, scissor);
        _environmentMaps->recordSky(commandBuffer, glm::inverse(view.getProjection() * view.getViewMatrix()),
                                    _environment3D.skyIntensity);
        world.globals->bind(commandBuffer, *_layout, frameIndex);  // the sky bound a set 0 of its own
    }
    world.models->record(commandBuffer, frameIndex, viewport, scissor, viewpoint, getPartTextures());
    world.lines->record(commandBuffer, frameIndex, viewport, scissor);
    commandBuffer.endRendering();
    if (target.keepDepth) {
        // For the screen effects: DEPTH_TEXTURE.
        rendering::transitionImage(
            commandBuffer, *depth.getImage(),
            rendering::ImageTransition{.oldLayout = vk::ImageLayout::eDepthAttachmentOptimal,
                                       .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
                                       .srcStage = vk::PipelineStageFlagBits2::eLateFragmentTests,
                                       .srcAccess = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
                                       .dstStage = vk::PipelineStageFlagBits2::eFragmentShader,
                                       .dstAccess = vk::AccessFlagBits2::eShaderSampledRead,
                                       .aspect = vk::ImageAspectFlagBits::eDepth});
    }
}

void VulkanRenderer::draw(const contract::renderer::Sprite& sprite) {
    if (_acquiredImage) {
        addTo(_sprites, sprite);
    }
}

void VulkanRenderer::addTo(rendering::SpriteBatch& batch, const contract::renderer::Sprite& sprite) {
    const texture::Texture* texture = _textures.find(sprite.texture);
    if (texture == nullptr) {
        throw std::invalid_argument("VulkanRenderer::draw(): the sprite's texture was destroyed or never created");
    }
    const rendering::SpriteInstance instance = rendering::SpriteInstance::fromSprite(sprite, texture->desc.size);
    if (sprite.material != contract::renderer::MaterialId{} && _materials.find(sprite.material) != nullptr) {
        batch.add(sprite.texture, sprite.material, instance, sprite.instanceValues);
        return;
    }
    batch.add(sprite.texture, instance);
}

void VulkanRenderer::draw(const contract::renderer::Shape& shape) {
    if (_acquiredImage) {
        addTo(_shapes, shape);
    }
}

void VulkanRenderer::addTo(rendering::ShapeBatch& batch, const contract::renderer::Shape& shape) {
    const rendering::ShapeInstance instance = rendering::ShapeInstance::fromShape(shape);
    if (shape.material != contract::renderer::MaterialId{} && _materials.find(shape.material) != nullptr) {
        batch.add(shape.material, instance, shape.instanceValues);
        return;
    }
    batch.add(instance);
}

void VulkanRenderer::draw(const contract::renderer::Text& text) {
    if (_acquiredImage) {
        addTo(_sprites, text);
    }
}

void VulkanRenderer::addTo(rendering::SpriteBatch& batch, const contract::renderer::Text& text) {
    const texture::Texture* texture = _textures.find(text.texture);
    if (texture == nullptr) {
        throw std::invalid_argument("VulkanRenderer::draw(): the text's texture was destroyed or never created");
    }
    const contract::renderer::MaterialId material =
        _materials.find(text.material) != nullptr ? text.material : contract::renderer::MaterialId{};
    for (const contract::renderer::GlyphQuad& glyph : text.glyphs) {
        batch.addGlyph(text.texture, material, rendering::SpriteInstance::fromGlyph(text, glyph, texture->desc.size),
                       text.instanceValues);
    }
}

void VulkanRenderer::drawOverlay(const std::span<const contract::renderer::OverlayItem> items) {
    if (!_acquiredImage) {
        return;
    }
    for (const contract::renderer::OverlayItem& item : items) {
        const bool shapes = std::holds_alternative<contract::renderer::Shape>(item.drawing);
        // A run is what one scissor and one pass draw: a change of either starts a new one, in a batch of its own.
        if (_overlayRuns.empty() || _overlayRuns.back().shapes != shapes ||
            !sameClip(_overlayRuns.back().clip, item.clip)) {
            _overlaySprites.split();
            _overlayShapes.split();
            _overlayRuns.push_back(
                OverlayRun{.shapes = shapes,
                           .firstBatch = static_cast<std::uint32_t>(shapes ? _overlayShapes.getBatches().size()
                                                                           : _overlaySprites.getBatches().size()),
                           .clip = item.clip});
        }
        std::visit(
            [this](const auto& drawing) {
                if constexpr (std::is_same_v<std::decay_t<decltype(drawing)>, contract::renderer::Shape>) {
                    addTo(_overlayShapes, drawing);
                } else {
                    addTo(_overlaySprites, drawing);
                }
            },
            item.drawing);
        OverlayRun& run = _overlayRuns.back();
        const std::size_t batches = shapes ? _overlayShapes.getBatches().size() : _overlaySprites.getBatches().size();
        run.batchCount = static_cast<std::uint32_t>(batches) - run.firstBatch;
    }
}

void VulkanRenderer::addParts(std::vector<rendering::StaticMeshPass::Draw>& draws,
                              const contract::renderer::StaticMeshDraw& draw,
                              std::span<const contract::renderer::MaterialId> partMaterials, std::size_t frameIndex) {
    const rendering::GpuStaticMesh* mesh = _staticMeshes.find(draw.mesh);
    if (mesh == nullptr) {
        return;
    }
    for (std::uint32_t part = 0; part < mesh->parts.size(); ++part) {
        const contract::renderer::MaterialId own =
            part < partMaterials.size() ? partMaterials.subspan(part, 1).front() : contract::renderer::MaterialId{};
        if (draw.listedPartsOnly && own == contract::renderer::MaterialId{}) {
            continue;
        }
        const contract::renderer::MaterialId material = own != contract::renderer::MaterialId{} ? own : draw.material;
        draws.push_back(rendering::StaticMeshPass::Draw{
            .mesh = mesh,
            .part = part,
            .world = draw.world,
            .color = draw.color,
            .material = material != contract::renderer::MaterialId{}
                            ? findMaterial(material, contract::renderer::ShaderTarget::kMesh, frameIndex)
                            : rendering::MaterialBinding{},
            .instanceValues = draw.instanceValues,
            .castShadows = draw.castShadows,
            .receiveShadows = draw.receiveShadows});
    }
}

void VulkanRenderer::uploadWorld(std::size_t frameIndex, glm::vec2 viewSize, glm::uvec2 framebufferSize) {
    _spritePass->upload(frameIndex, _sprites);
    _particlePass->upload(frameIndex, _particleInstances);
    _shapePass->upload(frameIndex, _shapes);
    _meshDraws.clear();
    const std::span<const contract::renderer::MaterialId> partMaterials{_staticMeshPartMaterials};
    for (const StaticMeshRequest& request : _staticMeshDraws) {
        const std::size_t first = _meshDraws.size();
        addParts(_meshDraws, request.draw, partMaterials.subspan(request.firstPart, request.partCount), frameIndex);
        for (rendering::StaticMeshPass::Draw& draw : std::span{_meshDraws}.subspan(first)) {
            draw.firstJoint = request.firstJoint;
            draw.jointCount = request.jointCount;
        }
    }
    uploadWorld3D(*_world3D, frameIndex, _view3D, viewSize, framebufferSize, nullptr, {});
    for (PreviewSlot& slot : _previews) {
        if (slot.shown && slot.shown->view3D && slot.size) {
            if (!slot.world) {
                slot.world = std::make_unique<World3D>(makeWorld3D());
            }
            uploadWorld3D(*slot.world, frameIndex, slot.shown->view3D, glm::vec2{0.0F}, *slot.size,
                          slot.shown->lighting ? &*slot.shown->lighting : nullptr, slot.shown->lines);
        }
    }
}

VulkanRenderer::World3D VulkanRenderer::makeWorld3D() const {
    const vk::raii::PipelineCache* cache = &_pipelineCache->getCache();
    World3D world;
    world.models = std::make_unique<rendering::StaticMeshPass>(
        *_device, *_allocator, *_shaders, *_meshLayout, *_meshDrawSetLayout, kSceneFormat, kDepthFormat, cache,
        kFramesInFlight, *_shadowAtlas->getImageView(), *_textures.find(_fallbackTexture)->image.getImageView(),
        *_samplers->get(contract::renderer::TextureFilter::kNearest, false));
    world.lines = std::make_unique<rendering::Lines3DPass>(*_device, *_allocator, *_shaders, *_layout, kSceneFormat,
                                                           kDepthFormat, cache, kFramesInFlight);
    world.globals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight);
    return world;
}

void VulkanRenderer::uploadWorld3D(World3D& world, std::size_t frameIndex,
                                   const std::optional<contract::renderer::View3D>& view, glm::vec2 viewSize,
                                   glm::uvec2 framebufferSize, const contract::renderer::PreviewLighting* lighting,
                                   std::span<const contract::renderer::Lines3D> ownLines) {
    if (ownLines.empty()) {
        world.lines->upload(frameIndex, _lines3D);
    } else {
        std::vector<rendering::LineVertex3D> vertices = _lines3D;
        for (const contract::renderer::Lines3D& lines : ownLines) {
            addLines(vertices, lines);
        }
        world.lines->upload(frameIndex, vertices);
    }
    world.models->upload(frameIndex, _meshDraws, _staticMeshJoints);
    contract::renderer::Environment3D environment = _environment3D;
    if (lighting != nullptr) {
        environment.ambient = lighting->ambient;
        environment.strength = 1.0F;
    }
    const std::vector<contract::renderer::Light3D> lights = rendering::selectLights(
        lighting != nullptr ? lighting->lights : _lights3D, view ? view->position : glm::vec3{0.0F});
    // The cascades follow the view's own camera: from another one's, the shadows it sees would come and go.
    world.shadows = view ? rendering::planShadows(lights, environment, shadowCameraOf(*view, viewSize, framebufferSize))
                         : rendering::ShadowPlan{};
    rendering::packLights(lights, environment, world.shadows.firstTile, world.shadows.cascades, world.packedLights,
                          lighting != nullptr ? 0U : skyLightLevels());
    world.models->uploadLights(frameIndex, world.packedLights, _lightsGiven || lighting != nullptr);
    world.models->uploadShadows(frameIndex, world.shadows.tiles);
}

std::uint32_t VulkanRenderer::skyLightLevels() const {
    return _environment3D.lightingFromSky && skyImage() != vk::ImageView{} ? rendering::kSkySpecularLevels : 0U;
}

vk::ImageView VulkanRenderer::skyImage() const {
    switch (_environment3D.sky) {
        case contract::renderer::SkyKind::kGradient:
            return *_textures.find(_fallbackTexture)->image.getImageView();  // not read: the gradient needs no image
        case contract::renderer::SkyKind::kTexture: {
            const texture::Texture* texture = _textures.find(_environment3D.skyTexture);
            return texture != nullptr ? *texture->image.getImageView() : vk::ImageView{};
        }
        case contract::renderer::SkyKind::kNone:
            break;
    }
    return {};
}

void VulkanRenderer::updateSky(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex) {
    _environmentMaps->update(commandBuffer, frameIndex, _environment3D, skyImage(),
                             *_samplers->get(contract::renderer::TextureFilter::kLinear, true));
    const std::uint64_t version = _environmentMaps->getVersion();
    const auto point = [&](World3D& world) {
        if (version != 0 && world.skyWritten.at(frameIndex) != version) {
            world.models->setSky(frameIndex, _environmentMaps->getSpecular(), _environmentMaps->getDiffuse(),
                                 _environmentMaps->getSampler());
            world.skyWritten.at(frameIndex) = version;
        }
    };
    point(*_world3D);
    for (PreviewSlot& slot : _previews) {
        if (slot.world) {
            point(*slot.world);
        }
    }
}

void VulkanRenderer::recordShadows(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                   World3D& world) {
    const vk::Image atlas = *_shadowAtlas->getImage();
    if (world.shadows.tiles.empty()) {
        // Lit shaders read it anyway: readable, its contents unused.
        rendering::transitionImage(commandBuffer, atlas, kAtlasToShaderRead);
        return;
    }
    const command::CommandLabel label{*_device, commandBuffer, "Shadow maps"};
    rendering::transitionImage(commandBuffer, atlas, kAtlasToDepthAttachment);
    const vk::Extent2D extent{rendering::kShadowAtlasSize, rendering::kShadowAtlasSize};
    const auto depth = vk::RenderingAttachmentInfo{}
                           .setImageView(*_shadowAtlas->getImageView())
                           .setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
                           .setLoadOp(vk::AttachmentLoadOp::eClear)
                           .setStoreOp(vk::AttachmentStoreOp::eStore)
                           .setClearValue(vk::ClearDepthStencilValue{1.0F, 0});
    commandBuffer.beginRendering(rendering::renderingInfo(extent, {}, &depth));
    const rendering::StaticMeshPass::PartTextureSource textures = getPartTextures();
    const auto size = static_cast<float>(rendering::kShadowAtlasSize);
    for (std::size_t index = 0; index < world.shadows.tiles.size(); ++index) {
        const rendering::ShadowTile& tile = world.shadows.tiles.at(index);
        while (world.shadowGlobals.size() <= index) {
            world.shadowGlobals.push_back(
                std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight));
        }
        rendering::FrameUniforms uniforms;
        uniforms.viewProjection = tile.viewProjection;
        // The light's matrix is not cut into a view and a projection: the meshes go through it whole, from the origin.
        uniforms.projection = tile.viewProjection;
        world.shadowGlobals.at(index)->update(frameIndex, uniforms);
        world.shadowGlobals.at(index)->bind(commandBuffer, *_meshLayout, frameIndex);
        const vk::Viewport viewport{
            tile.rect.x * size, tile.rect.y * size, tile.rect.z * size, tile.rect.w * size, 0.0F, 1.0F};
        const vk::Rect2D scissor{
            vk::Offset2D{static_cast<std::int32_t>(viewport.x), static_cast<std::int32_t>(viewport.y)},
            vk::Extent2D{static_cast<std::uint32_t>(viewport.width), static_cast<std::uint32_t>(viewport.height)}};
        world.models->recordShadows(commandBuffer, frameIndex, tile, viewport, scissor, textures);
    }
    commandBuffer.endRendering();
    rendering::transitionImage(commandBuffer, atlas, kAtlasDrawnToShaderRead);
}

void VulkanRenderer::recordWorld(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                 const contract::renderer::CameraView& view, const frame::FrameGlobals& globals) {
    globals.bind(commandBuffer, *_layout, frameIndex);
    recordSpritesAndParticles(commandBuffer, frameIndex, view);
    const auto findShapeMaterial = [this, frameIndex](contract::renderer::MaterialId material,
                                                      contract::renderer::ShaderTarget target) {
        return findMaterial(material, target, frameIndex);
    };
    const command::CommandLabel label{*_device, commandBuffer, "Shapes"};
    _shapePass->record(commandBuffer, frameIndex, _shapes.getBatches(), view.getViewport(),
                       findTextureSet(_fallbackTexture), findShapeMaterial);
}

void VulkanRenderer::clearWorld() {
    _sprites.clear();
    _particleInstances.clear();
    _particleRanges.clear();
    _drawList.clear();
    _shapes.clear();
}

void VulkanRenderer::recordPreview(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                   PreviewSlot& slot) {
    const texture::Texture* preview = slot.size ? _textures.find(slot.texture) : nullptr;
    if (preview == nullptr || !slot.shown) {
        return;
    }
    const contract::renderer::ScenePreview& shown = *slot.shown;
    const command::CommandLabel label{*_device, commandBuffer, "Preview"};
    const vk::Extent2D extent = preview->image.getExtent();
    const glm::uvec2 size{extent.width, extent.height};
    // No virtual resolution: one world unit per pixel at zoom 1, the whole texture shown.
    const contract::renderer::CameraView view{shown.view, glm::vec2{0.0F}, size};
    if (!slot.globals) {
        slot.globals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight);
    }
    slot.globals->update(frameIndex, makeFrameUniforms(view, extent));
    if (shown.view3D) {
        recordShadows(commandBuffer, frameIndex, *slot.world);
    }
    rendering::transitionImage(commandBuffer, *preview->image.getImage(), rendering::kSceneToColorAttachment);
    if (shown.view3D) {
        recordWorld3D(commandBuffer, frameIndex,
                      World3DTarget{.view = &*shown.view3D,
                                    .color = *preview->image.getImageView(),
                                    .extent = extent,
                                    .viewSize = glm::vec2{0.0F},
                                    .framebufferSize = size,
                                    .world = slot.world.get(),
                                    .depthName = "Preview depth"});
    }
    if (shown.world2D || !shown.view3D) {
        const vk::RenderingAttachmentInfo color =
            shown.view3D ? rendering::loadedColorAttachment(*preview->image.getImageView())
                         : rendering::colorAttachment(*preview->image.getImageView(), toClearColor(_clearColor));
        commandBuffer.beginRendering(rendering::renderingInfo(extent, {&color, 1}));
        recordWorld(commandBuffer, frameIndex, view, *slot.globals);
        commandBuffer.endRendering();
    }
    rendering::transitionImage(commandBuffer, *preview->image.getImage(), rendering::kSceneToShaderRead);
}

bool VulkanRenderer::supportsPictures() const noexcept { return true; }

contract::renderer::TextureId VulkanRenderer::drawPicture(contract::renderer::Picture picture,
                                                          contract::renderer::TextureId texture) {
    if (!_device) {
        throw std::logic_error("VulkanRenderer::drawPicture() called before init()");
    }
    if (picture.size.x == 0 || picture.size.y == 0) {
        throw std::invalid_argument("VulkanRenderer::drawPicture(): a side of the picture is 0");
    }
    const texture::Texture* current = _textures.find(texture);
    std::optional<glm::uvec2> size = current != nullptr ? std::optional{current->desc.size} : std::nullopt;
    adoptTarget(size, texture, picture.size, "Picture");
    const auto waiting = std::ranges::find(_pictures, texture, &PictureRequest::texture);
    if (waiting != _pictures.end()) {
        waiting->picture = std::move(picture);
    } else {
        _pictures.push_back(PictureRequest{.picture = std::move(picture), .texture = texture});
    }
    return texture;
}

VulkanRenderer::PictureSlot& VulkanRenderer::acquirePictureSlot(std::size_t index) {
    while (_pictureSlots.size() <= index) {
        const vk::raii::PipelineCache* cache = &_pipelineCache->getCache();
        _pictureSlots.push_back(PictureSlot{
            .models = std::make_unique<rendering::StaticMeshPass>(
                *_device, *_allocator, *_shaders, *_meshLayout, *_meshDrawSetLayout, kSceneFormat, kDepthFormat, cache,
                kFramesInFlight, *_shadowAtlas->getImageView(), *_textures.find(_fallbackTexture)->image.getImageView(),
                *_samplers->get(contract::renderer::TextureFilter::kNearest, false)),
            .sprites = std::make_unique<rendering::SpritePass>(*_device, *_allocator, *_shaders, *_layout, kSceneFormat,
                                                               cache, kFramesInFlight),
            .shapes = std::make_unique<rendering::ShapePass>(*_device, *_allocator, *_shaders, *_layout, kSceneFormat,
                                                             cache, kFramesInFlight),
            .globals = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight),
            .globals3D = std::make_unique<frame::FrameGlobals>(*_device, *_allocator, kFramesInFlight),
            .depth = nullptr});
    }
    return _pictureSlots.at(index);
}

void VulkanRenderer::recordPictures(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex) {
    if (_pictures.empty()) {
        return;
    }
    const command::CommandLabel label{*_device, commandBuffer, "Pictures"};
    const std::vector<PictureRequest> pictures = std::exchange(_pictures, {});
    std::size_t slot = 0;
    for (const PictureRequest& request : pictures) {
        if (const texture::Texture* target = _textures.find(request.texture)) {
            recordPicture(commandBuffer, frameIndex, request.picture, *target, acquirePictureSlot(slot));
            ++slot;
        }
    }
}

void VulkanRenderer::recordPicture(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                   const contract::renderer::Picture& picture, const texture::Texture& target,
                                   PictureSlot& slot) {
    const vk::Extent2D extent = target.image.getExtent();
    rendering::transitionImage(commandBuffer, *target.image.getImage(), rendering::kSceneToColorAttachment);
    recordPictureModels(commandBuffer, frameIndex, picture, target, slot);
    rendering::SpriteBatch sprites;
    for (const contract::renderer::Sprite& sprite : picture.sprites) {
        if (_textures.find(sprite.texture) != nullptr) {
            addTo(sprites, sprite);
        }
    }
    rendering::ShapeBatch shapes;
    for (const contract::renderer::Shape& shape : picture.shapes) {
        addTo(shapes, shape);
    }
    if (!sprites.getBatches().empty() || !shapes.getBatches().empty()) {
        slot.sprites->upload(frameIndex, sprites);
        slot.shapes->upload(frameIndex, shapes);
        const contract::renderer::CameraView view{picture.view, glm::vec2{0.0F},
                                                  glm::uvec2{extent.width, extent.height}};
        slot.globals->update(frameIndex, makeFrameUniforms(view, extent));
        const vk::RenderingAttachmentInfo color = rendering::loadedColorAttachment(*target.image.getImageView());
        const auto findTarget = [this, frameIndex](contract::renderer::MaterialId material,
                                                   contract::renderer::ShaderTarget shaderTarget) {
            return findMaterial(material, shaderTarget, frameIndex);
        };
        commandBuffer.beginRendering(rendering::renderingInfo(extent, {&color, 1}));
        slot.globals->bind(commandBuffer, *_layout, frameIndex);
        slot.sprites->record(
            commandBuffer, frameIndex, sprites.getBatches(), view.getViewport(),
            [this](contract::renderer::TextureId texture) { return findTextureSet(texture); }, findTarget);
        slot.shapes->record(commandBuffer, frameIndex, shapes.getBatches(), view.getViewport(),
                            findTextureSet(_fallbackTexture), findTarget);
        commandBuffer.endRendering();
    }
    rendering::transitionImage(commandBuffer, *target.image.getImage(), rendering::kSceneToShaderRead);
}

void VulkanRenderer::recordPictureModels(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                         const contract::renderer::Picture& picture, const texture::Texture& target,
                                         PictureSlot& slot) {
    const vk::Extent2D extent = target.image.getExtent();
    const contract::renderer::CameraView3D view{picture.view3D, glm::vec2{0.0F},
                                                glm::uvec2{extent.width, extent.height}};
    rendering::FrameUniforms uniforms =
        makeFrameUniforms(contract::renderer::CameraView{contract::renderer::View{}, glm::vec2{0.0F},
                                                         glm::uvec2{extent.width, extent.height}},
                          extent);
    rendering::setCamera(uniforms, view.getViewMatrix(), view.getProjection(), picture.view3D.position,
                         std::holds_alternative<contract::renderer::Perspective>(picture.view3D.projection));
    slot.globals3D->update(frameIndex, uniforms);
    std::vector<rendering::StaticMeshPass::Draw> draws;
    for (const contract::renderer::PictureModel& model : picture.models) {
        addParts(draws, model.draw, model.partMaterials, frameIndex);
    }
    slot.models->upload(frameIndex, draws);
    // No light has a shadow map: the atlas holds those of the scene.
    const std::vector<contract::renderer::Light3D> lights =
        rendering::selectLights(picture.lights, picture.view3D.position);
    std::vector<std::byte> packed;
    rendering::packLights(lights, picture.environment, {}, 0, packed);
    slot.models->uploadLights(frameIndex, packed, !lights.empty());
    slot.models->uploadShadows(frameIndex, {});
    const memory::Image& depth = acquireDepth(slot.depth, frameIndex, extent, "Picture depth");
    rendering::transitionImage(commandBuffer, *depth.getImage(), rendering::kToDepthAttachment);
    const vk::RenderingAttachmentInfo color =
        rendering::colorAttachment(*target.image.getImageView(), toClearColor(picture.background));
    const vk::RenderingAttachmentInfo depthAttachment = rendering::depthAttachment(*depth.getImageView(), 1.0F);
    commandBuffer.beginRendering(rendering::renderingInfo(extent, {&color, 1}, &depthAttachment));
    slot.globals3D->bind(commandBuffer, *_layout, frameIndex);
    const auto [viewport, scissor, viewpoint] = placeView(view, picture.view3D);
    slot.models->record(commandBuffer, frameIndex, viewport, scissor, viewpoint, getPartTextures());
    commandBuffer.endRendering();
}

void VulkanRenderer::recordMeshes(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                  glm::uvec2 framebufferSize) {
    if (_mesh.commands.empty()) {
        return;
    }
    const command::CommandLabel label{*_device, commandBuffer, "Meshes"};
    // One unit per pixel, origin at the top-left corner: the meshes are placed in window pixels.
    const glm::vec2 size{framebufferSize};
    const contract::renderer::CameraView pixels{contract::renderer::CameraView::makeDefaultView(size, framebufferSize),
                                                size, framebufferSize};
    _meshGlobals->update(frameIndex, rendering::FrameUniforms{
                                         .time = 0.0F,
                                         .deltaTime = 0.0F,
                                         .framebufferSize = size,
                                         .viewProjection = pixels.getViewProjection(),
                                     });
    _meshGlobals->bind(commandBuffer, *_layout, frameIndex);
    _meshPass->upload(frameIndex, _mesh);
    _meshPass->record(
        commandBuffer, frameIndex, _mesh, framebufferSize,
        [this](contract::renderer::TextureId texture) { return findTextureSet(texture); },
        findTextureSet(_fallbackTexture));
}

void VulkanRenderer::drawMesh(const contract::renderer::Mesh& mesh) {
    if (!_acquiredImage) {
        return;
    }
    const auto baseVertex = static_cast<std::uint32_t>(_mesh.vertices.size());
    const auto baseIndex = static_cast<std::uint32_t>(_mesh.indices.size());
    _mesh.vertices.insert(_mesh.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    _mesh.indices.reserve(_mesh.indices.size() + mesh.indices.size());
    for (const std::uint32_t index : mesh.indices) {
        _mesh.indices.push_back(baseVertex + index);
    }
    for (contract::renderer::MeshCommand command : mesh.commands) {
        command.indexOffset += baseIndex;
        _mesh.commands.push_back(command);
    }
}

void VulkanRenderer::setSceneSize(std::optional<glm::uvec2> size) { _sceneSizeRequest = size; }

std::optional<glm::uvec2> VulkanRenderer::getSceneSize() const { return _sceneSize; }

contract::renderer::TextureId VulkanRenderer::getSceneTexture() const {
    return _sceneSize ? _sceneTexture : contract::renderer::TextureId{};
}

contract::renderer::FrameStats VulkanRenderer::getFrameStats() const { return _stats; }

texture::Texture VulkanRenderer::makeTargetTexture(glm::uvec2 size, std::string_view name) const {
    memory::Image image{*_device, *_allocator, vk::Extent2D{size.x, size.y}, kSceneFormat,
                        vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled};
    vk::raii::DescriptorSet set = _textureDescriptors->allocate(*_textureSetLayout);
    const contract::renderer::TextureDesc desc{.size = size, .filter = contract::renderer::TextureFilter::kLinear};
    descriptor::DescriptorWriter{}
        .writeImage(rendering::kTextureBinding, *image.getImageView(), *_samplers->get(desc.filter, desc.repeat),
                    vk::ImageLayout::eShaderReadOnlyOptimal)
        .update(*_device, *set);
    _device->setName(*image.getImage(), name);
    _device->setName(*image.getImageView(), std::format("{} view", name));
    _device->setName(*set, std::format("{} set", name));
    return texture::Texture{.image = std::move(image), .desc = desc, .set = std::move(set)};
}

void VulkanRenderer::adoptTarget(std::optional<glm::uvec2>& size, contract::renderer::TextureId& texture,
                                 std::optional<glm::uvec2> request, std::string_view name) {
    if (!request) {
        if (size) {
            destroy(texture);
            texture = contract::renderer::TextureId{};
            size.reset();
        }
        return;
    }
    const std::uint32_t maxSize = _physicalDevice->getLimits().maxImageDimension2D;
    const glm::uvec2 wanted{std::clamp(request->x, 1U, maxSize), std::clamp(request->y, 1U, maxSize)};
    texture::Texture* current = size ? _textures.find(texture) : nullptr;
    if (current != nullptr && size == wanted && current->image.getFormat() == kSceneFormat) {
        return;
    }
    texture::Texture made = makeTargetTexture(wanted, name);
    if (current != nullptr) {
        // The id stays: whoever draws the texture keeps its handle, the GPU finishes with the old image first.
        texture::Texture old = std::move(*current);
        *current = std::move(made);
        _deletionQueue.defer(getLastRecordedFrame(), std::move(old));
    } else {
        texture = _textures.insert(std::move(made));
    }
    size = wanted;
}

void VulkanRenderer::setScenePreview(std::size_t slot, const std::optional<contract::renderer::ScenePreview>& preview) {
    if (slot < _previews.size()) {
        _previews.at(slot).request = preview;
    }
}

contract::renderer::TextureId VulkanRenderer::getPreviewTexture(std::size_t slot) const {
    return slot < _previews.size() && _previews.at(slot).size ? _previews.at(slot).texture
                                                              : contract::renderer::TextureId{};
}

void VulkanRenderer::recordOverlay(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                   const contract::renderer::CameraView& world, glm::vec2 viewSize,
                                   glm::uvec2 framebufferSize) {
    if (_overlayRuns.empty()) {
        return;
    }
    const command::CommandLabel label{*_device, commandBuffer, "Overlay"};
    // Without a resolution set, view pixels are framebuffer pixels.
    if (viewSize.x <= 0.0F || viewSize.y <= 0.0F) {
        viewSize = glm::vec2{framebufferSize};
    }
    const contract::renderer::CameraView view{
        contract::renderer::CameraView::makeDefaultView(viewSize, framebufferSize), viewSize, framebufferSize};
    _overlayGlobals->update(frameIndex, rendering::FrameUniforms{
                                            .time = 0.0F,
                                            .deltaTime = 0.0F,
                                            .framebufferSize = glm::vec2{framebufferSize},
                                            .viewProjection = view.getViewProjection(),
                                        });
    _overlayGlobals->bind(commandBuffer, *_layout, frameIndex);
    _overlaySpritePass->upload(frameIndex, _overlaySprites);
    _overlayShapePass->upload(frameIndex, _overlayShapes);
    const auto findSet = [this](contract::renderer::TextureId texture) { return findTextureSet(texture); };
    const auto findOverlayMaterial = [this, frameIndex](contract::renderer::MaterialId material,
                                                        contract::renderer::ShaderTarget target) {
        return findMaterial(material, target, frameIndex);
    };
    const contract::renderer::Viewport& viewport = world.getViewport();
    for (const OverlayRun& run : _overlayRuns) {
        const std::optional<vk::Rect2D> scissor =
            run.clip ? std::optional{toScissor(*run.clip, viewport, viewSize)} : std::nullopt;
        if (scissor && (scissor->extent.width == 0 || scissor->extent.height == 0)) {
            continue;
        }
        if (run.shapes) {
            _overlayShapePass->record(commandBuffer, frameIndex,
                                      _overlayShapes.getBatches().subspan(run.firstBatch, run.batchCount), viewport,
                                      findTextureSet(_fallbackTexture), findOverlayMaterial, scissor);
        } else {
            _overlaySpritePass->record(commandBuffer, frameIndex,
                                       _overlaySprites.getBatches().subspan(run.firstBatch, run.batchCount), viewport,
                                       findSet, findOverlayMaterial, scissor);
        }
    }
    _overlaySprites.clear();
    _overlayShapes.clear();
    _overlayRuns.clear();
}

bool VulkanRenderer::supportsGpuParticles() const noexcept { return true; }

contract::renderer::ParticleSystemId VulkanRenderer::createParticleSystem(
    const contract::renderer::ParticleSystemDesc& desc) {
    if (!_uploader) {
        throw std::logic_error("VulkanRenderer::createParticleSystem() called before init()");
    }
    particle::GpuParticleSystem system{*_device, *_allocator, *_uploader, *_particleDescriptors, *_particleSetLayout,
                                       desc};
    _uploader->flush();
    return _particleSystems.insert(std::move(system));
}

void VulkanRenderer::destroy(contract::renderer::ParticleSystemId system) {
    std::optional<particle::GpuParticleSystem> removed = _particleSystems.erase(system);
    if (removed) {
        _deletionQueue.defer(getLastRecordedFrame(), std::move(*removed));
    }
}

void VulkanRenderer::simulate(contract::renderer::ParticleSystemId system,
                              const contract::renderer::ParticleEmission& emission) {
    if (_particleSystems.find(system) == nullptr) {
        throw std::invalid_argument("VulkanRenderer::simulate(): the particle system was destroyed or never created");
    }
    if (!_acquiredImage) {
        return;
    }
    const auto same = [system](const auto& simulation) { return simulation.first == system; };
    if (auto found = std::ranges::find_if(_simulations, same); found != _simulations.end()) {
        found->second = emission;
        return;
    }
    _simulations.emplace_back(system, emission);
}

void VulkanRenderer::recordParticleSimulations(const vk::raii::CommandBuffer& commandBuffer) {
    std::vector<particle::ParticleSimulationPass::Job> jobs;
    jobs.reserve(_simulations.size());
    for (const auto& [id, emission] : _simulations) {
        if (particle::GpuParticleSystem* system = _particleSystems.find(id)) {
            jobs.push_back(particle::ParticleSimulationPass::Job{.system = system, .emission = emission});
        }
    }
    _particleSimulation->record(commandBuffer, jobs);
    _simulations.clear();
}

void VulkanRenderer::draw(const contract::renderer::ParticleDraw& particles) {
    if (!_acquiredImage) {
        return;
    }
    const auto* system = std::get_if<contract::renderer::ParticleSystemId>(&particles.particles);
    if (system != nullptr && _particleSystems.find(*system) == nullptr) {
        throw std::invalid_argument("VulkanRenderer::draw(): the particle system was destroyed or never created");
    }
    const auto* instances = std::get_if<std::span<const contract::renderer::ParticleInstance>>(&particles.particles);
    if (instances != nullptr && instances->empty()) {
        return;
    }
    const texture::Texture* texture = _textures.find(particles.texture);
    if (texture == nullptr) {
        throw std::invalid_argument("VulkanRenderer::draw(): the particles' texture was destroyed or never created");
    }
    _drawList.addParticles(static_cast<std::uint32_t>(_sprites.getBatches().size()),
                           static_cast<std::uint32_t>(_particleRanges.size()));
    _sprites.split();
    ParticleRange range{.texture = particles.texture,
                        .constants = rendering::ParticleConstants::fromDraw(particles, texture->desc.size)};
    if (_materials.find(particles.material) != nullptr) {
        range.material = particles.material;
        range.instanceValues = particles.instanceValues;
    }
    if (system != nullptr) {
        range.system = *system;
    } else {
        range.firstInstance = static_cast<std::uint32_t>(_particleInstances.size());
        range.instanceCount = static_cast<std::uint32_t>(instances->size());
        _particleInstances.insert(_particleInstances.end(), instances->begin(), instances->end());
    }
    _particleRanges.push_back(range);
}

void VulkanRenderer::recordSpritesAndParticles(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                               const contract::renderer::CameraView& view) {
    const std::span<const rendering::SpriteBatch::Batch> batches = _sprites.getBatches();
    const auto findSet = [this](contract::renderer::TextureId texture) { return findTextureSet(texture); };
    const auto findSpriteMaterial = [this, frameIndex](contract::renderer::MaterialId material,
                                                       contract::renderer::ShaderTarget target) {
        return findMaterial(material, target, frameIndex);
    };
    for (const rendering::DrawList::Step& step : _drawList.getSteps(static_cast<std::uint32_t>(batches.size()))) {
        if (const auto* run = std::get_if<rendering::DrawList::SpriteRun>(&step)) {
            const command::CommandLabel label{*_device, commandBuffer, "Sprites"};
            _spritePass->record(commandBuffer, frameIndex, batches.subspan(run->firstBatch, run->batchCount),
                                view.getViewport(), findSet, findSpriteMaterial);
            continue;
        }
        const command::CommandLabel label{*_device, commandBuffer, "Particles"};
        const ParticleRange& range = _particleRanges.at(std::get<rendering::DrawList::ParticleStep>(step).draw);
        const rendering::MaterialBinding material =
            range.material != contract::renderer::MaterialId{}
                ? findMaterial(range.material, contract::renderer::ShaderTarget::kParticle, frameIndex)
                : rendering::MaterialBinding{};
        const rendering::ParticlePass::Draw draw{.constants = range.constants,
                                                 .textureSet = findTextureSet(range.texture),
                                                 .firstInstance = range.firstInstance,
                                                 .instanceCount = range.instanceCount,
                                                 .material = material,
                                                 .instanceValues = range.instanceValues};
        if (!range.system) {
            _particlePass->record(commandBuffer, frameIndex, draw, view.getViewport());
        } else if (const particle::GpuParticleSystem* system = _particleSystems.find(*range.system)) {
            _particlePass->recordIndirect(commandBuffer, draw, *system->getInstances().getBuffer(),
                                          *system->getIndirect().getBuffer(), view.getViewport());
        }
    }
}

std::optional<material::GameMaterial::TextureBinding> VulkanRenderer::findTextureBinding(
    contract::renderer::TextureId texture) const {
    const texture::Texture* found = _textures.find(texture);
    if (found == nullptr) {
        return std::nullopt;
    }
    return material::GameMaterial::TextureBinding{.view = *found->image.getImageView(),
                                                  .sampler = *_samplers->get(found->desc.filter, found->desc.repeat)};
}

vk::DescriptorSet VulkanRenderer::findTextureSet(contract::renderer::TextureId texture) const {
    const texture::Texture* found = _textures.find(texture);
    return found != nullptr ? *found->set : vk::DescriptorSet{};
}

bool VulkanRenderer::supportsShaders() const noexcept { return true; }

contract::renderer::ShaderId VulkanRenderer::createShader(const contract::renderer::CompiledShader& shader) {
    if (!_device) {
        throw std::logic_error("VulkanRenderer::createShader() called before init()");
    }
    try {
        return _gameShaders.insert(material::GameShader{*_device, shader});
    } catch (const exceptions::ShaderException& error) {
        throw std::invalid_argument(std::format("VulkanRenderer::createShader(): {}", error.what()));
    }
}

void VulkanRenderer::destroy(contract::renderer::ShaderId shader) {
    std::optional<material::GameShader> removed = _gameShaders.erase(shader);
    if (removed) {
        _deletionQueue.defer(getLastRecordedFrame(), std::move(*removed));
    }
}

contract::renderer::MaterialId VulkanRenderer::createMaterial(const contract::renderer::MaterialDesc& desc) {
    if (!_device) {
        throw std::logic_error("VulkanRenderer::createMaterial() called before init()");
    }
    const material::GameShader* shader = _gameShaders.find(desc.shader);
    if (shader == nullptr) {
        throw std::invalid_argument("VulkanRenderer::createMaterial(): the shader was destroyed or never created");
    }
    checkMaterial(desc, *shader, "createMaterial");
    return _materials.insert(material::GameMaterial{*_allocator, *_materialDescriptors, *_materialSetLayout,
                                                    shader->getMaterialSize(), desc, kFramesInFlight});
}

void VulkanRenderer::updateMaterial(contract::renderer::MaterialId material,
                                    const contract::renderer::MaterialDesc& desc) {
    material::GameMaterial* found = _materials.find(material);
    if (found == nullptr) {
        throw std::invalid_argument("VulkanRenderer::updateMaterial(): the material was destroyed or never created");
    }
    const material::GameShader* shader = _gameShaders.find(found->getShader());
    if (shader == nullptr) {
        throw std::invalid_argument("VulkanRenderer::updateMaterial(): the material's shader was destroyed");
    }
    checkMaterial(desc, *shader, "updateMaterial");
    found->update(desc);
}

void VulkanRenderer::destroy(contract::renderer::MaterialId material) {
    std::optional<material::GameMaterial> removed = _materials.erase(material);
    if (removed) {
        _deletionQueue.defer(getLastRecordedFrame(), std::move(*removed));
    }
}

void VulkanRenderer::checkMaterial(const contract::renderer::MaterialDesc& desc, const material::GameShader& shader,
                                   std::string_view function) const {
    if (desc.values.size() != shader.getMaterialSize()) {
        throw std::invalid_argument(
            std::format("VulkanRenderer::{}(): {} bytes of values for the {}-byte block of '{}'", function,
                        desc.values.size(), shader.getMaterialSize(), shader.getName()));
    }
    for (const contract::renderer::TextureId texture : desc.textures) {
        if (texture != contract::renderer::TextureId{} && _textures.find(texture) == nullptr) {
            throw std::invalid_argument(
                std::format("VulkanRenderer::{}(): a texture was destroyed or never created", function));
        }
    }
}

rendering::MaterialBinding VulkanRenderer::findMaterial(contract::renderer::MaterialId material,
                                                        contract::renderer::ShaderTarget target, std::size_t frameIndex,
                                                        vk::Format colorFormat) {
    material::GameMaterial* found = _materials.find(material);
    material::GameShader* shader = found != nullptr ? _gameShaders.find(found->getShader()) : nullptr;
    if (shader == nullptr) {
        return {};
    }
    // A mesh pipeline also reads the frame's mesh draws (set 3), a screen effect the 3D depth (set 3).
    const pipeline::PipelineLayout* layout = _materialLayout.get();
    if (target == contract::renderer::ShaderTarget::kMesh) {
        layout = _meshLayout.get();
    } else if (target == contract::renderer::ShaderTarget::kScreen) {
        layout = _screenLayout.get();
    }
    const contract::renderer::RenderState state = found->getRenderState().value_or(shader->getRenderState());
    const pipeline::GraphicsPipeline* pipeline = shader->getPipeline(
        target, *_device, *layout, colorFormat == vk::Format::eUndefined ? kSceneFormat : colorFormat,
        &_pipelineCache->getCache(), pipelineBuilderOf(target), state);
    if (pipeline == nullptr) {
        return {};
    }
    const auto findTexture = [this](contract::renderer::TextureId texture) { return findTextureBinding(texture); };
    return {.pipeline = pipeline,
            .set = found->prepare(*_device, frameIndex, findTexture, _fallbackTexture),
            .instanceValues = shader->hasInstanceValues(),
            .state = state,
            .readsDepth = shader->readsDepth(),
            .readsPreviousFrame = shader->readsPreviousFrame(),
            .shadowPipeline = target == contract::renderer::ShaderTarget::kMesh
                                  ? shader->getShadowPipeline(*_device, state.cull,
                                                              [this](const vk::raii::ShaderModule& vertex,
                                                                     const vk::raii::ShaderModule& fragment,
                                                                     bool cutsOut, contract::renderer::CullMode cull) {
                                                                  return _world3D->models->createShadowPipeline(
                                                                      vertex, cutsOut ? &fragment : nullptr, cull);
                                                              })
                                  : nullptr};
}

interop::vulkan::IVulkanSurfaceSource& VulkanRenderer::surfaceSourceOf(contract::platform::IPlatform& platform) {
    auto* surfaceSource = dynamic_cast<interop::vulkan::IVulkanSurfaceSource*>(&platform);
    if (surfaceSource == nullptr) {
        throw contract::platform::exceptions::UnsupportedFeatureException(
            "VulkanRenderer needs a platform that implements IVulkanSurfaceSource (glfw, sdl...)");
    }
    return *surfaceSource;
}

}  // namespace aylo::render::vulkan
