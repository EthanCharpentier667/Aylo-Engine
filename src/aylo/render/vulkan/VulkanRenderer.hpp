/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** VulkanRenderer
*/

#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

#include "Export.hpp"
#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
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
#include "aylo/contract/renderer/stats/FrameStats.hpp"
#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "core/DebugMessenger.hpp"
#include "core/DeletionQueue.hpp"
#include "core/Device.hpp"
#include "core/Instance.hpp"
#include "core/PhysicalDevice.hpp"
#include "core/SlotMap.hpp"
#include "descriptor/DescriptorAllocator.hpp"
#include "descriptor/DescriptorSetLayout.hpp"
#include "frame/FrameGlobals.hpp"
#include "frame/FrameResources.hpp"
#include "interop/vulkan/IVulkanSurfaceSource.hpp"
#include "material/GameMaterial.hpp"
#include "material/GameShader.hpp"
#include "memory/Allocator.hpp"
#include "memory/Image.hpp"
#include "memory/Uploader.hpp"
#include "particle/GpuParticleSystem.hpp"
#include "particle/ParticleSimulationPass.hpp"
#include "pipeline/PipelineCache.hpp"
#include "pipeline/PipelineLayout.hpp"
#include "pipeline/ShaderCache.hpp"
#include "postprocess/ScreenPass.hpp"
#include "presentation/Swapchain.hpp"
#include "rendering/DrawList.hpp"
#include "rendering/EnvironmentMaps.hpp"
#include "rendering/Lines3DPass.hpp"
#include "rendering/MaterialBinding.hpp"
#include "rendering/MeshPass.hpp"
#include "rendering/ParticleConstants.hpp"
#include "rendering/ParticlePass.hpp"
#include "rendering/ShadowPlan.hpp"
#include "rendering/ShapeBatch.hpp"
#include "rendering/ShapePass.hpp"
#include "rendering/SpriteBatch.hpp"
#include "rendering/SpritePass.hpp"
#include "rendering/StaticMeshPass.hpp"
#include "texture/SamplerCache.hpp"
#include "texture/Texture.hpp"

namespace aylo::render::vulkan {

/// @brief The Vulkan implementation of IRenderer.
///
/// @details init() creates the instance, the debug messenger (if requested), the surface, the device, the swapchain,
/// the frames in flight and the allocator. beginFrame() acquires the next swapchain image and starts recording;
/// endFrame() records what must come before rendering (compute), clears the image with dynamic rendering, records the
/// draws and presents it. createTexture() uploads RGBA8 sRGB images, premultiplied by their alpha
/// (texture::premultiplySrgb()), and data (TextureEncoding::kLinear) as it is. draw(Sprite) and draw(Text) collect the
/// frame's sprites, and endFrame() draws them in batches (one instanced draw per run of sprites sharing a texture),
/// through the view given to setView(). draw(Shape) collects the frame's shapes, and endFrame() draws them after the
/// sprites, one instanced draw per run of shapes sharing a material, from their signed distance
/// (rendering/ShapePass.hpp). Sprites and shapes are blended with premultiplied alpha: every
/// contract::renderer::BlendMode is drawn by the same pipeline, read per instance (the shaders ABI's
/// fragment_common.glsl), so the mode never splits a batch. A sprite or a shape with a game material (createShader(),
/// createMaterial()) is drawn by its shader's pipeline, built the first time it is drawn, with the material's set 2
/// (material/GameMaterial.hpp); a run of sprites sharing a texture and a material stays one batch.
///
/// Needs a platform that implements interop::vulkan::IVulkanSurfaceSource (GlfwPlatform does).
class AYLO_RENDER_VULKAN_API VulkanRenderer final : public contract::renderer::IRenderer {
  public:
    /// @brief Settings of the Vulkan backend, given at construction. Set only what differs from the defaults:
    /// @code
    /// VulkanRenderer renderer(VulkanRenderer::Config{.layers = {"VK_LAYER_KHRONOS_validation"}, .debugging =
    /// true});
    /// @endcode
    struct Config {
        std::string engineName = "AYLO Engine";         ///< Reported to the driver, with the window title as app name.
        std::uint32_t apiVersion = VK_API_VERSION_1_3;  ///< Highest Vulkan version the renderer uses.
        std::vector<std::string> layers;           ///< Instance layers to enable, e.g. VK_LAYER_KHRONOS_validation.
        std::vector<std::string> extraExtensions;  ///< Enabled on top of the ones the window needs.
        bool debugging = false;                    ///< Whether to create the DebugMessenger
        vk::DebugUtilsMessageSeverityFlagBitsEXT minSeverity =
            vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning;  ///< Minimum severity of messages the DebugMessenger
                                                                 ///< prints.
        vk::PhysicalDeviceType preferredDeviceType =
            vk::PhysicalDeviceType::eDiscreteGpu;  ///< Type of GPU favored when several suitable ones are found.
        bool synchronizationValidation = true;     ///< Synchronization validation (missing barriers, hazards), when
                                                   ///< VK_LAYER_KHRONOS_validation is in layers. Slow.
        bool bestPractices = false;  ///< Best practices warnings, when VK_LAYER_KHRONOS_validation is in layers.
        vk::PresentModeKHR presentMode =
            vk::PresentModeKHR::eFifo;  ///< Swapchain present mode: FIFO (vsync, always supported), MAILBOX (vsync,
                                        ///< a newer image replaces the pending one instead of waiting) or IMMEDIATE
                                        ///< (no vsync, may tear; benchmarks); FIFO when unsupported.
        std::filesystem::path shaderDirectory = "shaders";  ///< Where the built-in SPIR-V shaders are loaded from.
                                                            ///< Relative: to the executable's directory, never to
                                                            ///< the working directory. Built-in shaders are embedded.
        std::filesystem::path pipelineCache = "pipeline_cache.bin";  ///< Where the compiled pipelines are kept between
                                                                     ///< launches: read by init(), written when the
                                                                     ///< renderer is destroyed. Relative: to the
                                                                     ///< user's cache directory's aylo folder
                                                                     ///< (getCacheDirectory()). Empty: not kept.
        glm::uvec2 virtualResolution{0};  ///< The resolution the game is designed for, e.g. 1920x1080: the camera shows
                                          ///< that many world units at zoom 1 whatever the window size, letterboxed.
                                          ///< 0x0: the window's framebuffer size, without bars.
    };

    /// @brief Called after each swapchain recreation with the new swapchain: recreate there what depends on its size
    /// or format (depth, MSAA, HDR targets...).
    using SwapchainListener = std::function<void(const presentation::Swapchain&)>;

    explicit VulkanRenderer(Config config);
    /// @brief A renderer with the default Config.
    VulkanRenderer();
    ~VulkanRenderer() override;
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;
    VulkanRenderer(VulkanRenderer&&) = delete;
    VulkanRenderer& operator=(VulkanRenderer&&) = delete;

    /// @brief Finds the platform's IVulkanSurfaceSource, and makes it use this library's Vulkan loader.
    /// @throws exceptions::UnsupportedFeatureException If the platform does not implement IVulkanSurfaceSource.
    void setup(contract::platform::IPlatform& platform) override;

    /// @brief Creates the instance (with the platform's extensions), the debug messenger and the window surface.
    /// @throws exceptions::UnsupportedFeatureException If the platform does not implement IVulkanSurfaceSource.
    /// @throws std::runtime_error If a layer or an extension is missing, or init() was already called.
    void init(contract::platform::IPlatform& platform) override;

    /// @brief Records the new framebuffer size; the next beginFrame() recreates the swapchain (or skips frames while it
    /// is 0x0, i.e. minimized).
    void resize(glm::uvec2 framebufferSize) override;

    /// @brief Registers @p listener, called after every swapchain recreation.
    void addSwapchainListener(SwapchainListener listener);

    /// @brief Waits for the current frame in flight, acquires the next swapchain image and starts rendering into it,
    /// cleared to @p clearColor.
    /// @details Recreates the swapchain first when it is out of date (resize, VK_ERROR_OUT_OF_DATE_KHR,
    /// VK_SUBOPTIMAL_KHR). The frame is skipped, and endFrame() then does nothing, while the window is minimized or
    /// when the acquire reports the swapchain out of date.
    /// @throws std::logic_error If init() was not called, or the previous frame was not ended.
    void beginFrame(const contract::renderer::Color& clearColor) override;

    /// @brief Records the frame (rendering starts here: compute work is recorded before it), submits it and presents
    /// the image. Does nothing if beginFrame() skipped it.
    void endFrame() override;

    /// @brief Creates a sampled image of @p desc's size, R8G8B8A8_SRGB for colours or R8G8B8A8_UNORM for data
    /// (desc.encoding), uploads @p pixels into it before returning (one round trip to the GPU; colours premultiplied
    /// by their alpha, data as it is), and its descriptor set: the image with the sampler of desc's filter and repeat
    /// mode, at rendering::kTextureSet, rendering::kTextureBinding.
    /// @throws std::logic_error If init() was not called.
    /// @throws std::invalid_argument If a side of desc.size is 0 or above the GPU's limit, or @p pixels is not
    /// desc.size.x * desc.size.y * 4 bytes.
    /// @throws vk::SystemError If the image or its memory cannot be created, or the upload fails.
    [[nodiscard]] contract::renderer::TextureId createTexture(const contract::renderer::TextureDesc& desc,
                                                              std::span<const std::byte> pixels) override;

    /// @brief Forgets @p texture at once, and destroys its image once the frames that may draw it are done. Does
    /// nothing if @p texture was already destroyed or never created.
    void destroy(contract::renderer::TextureId texture) override;

    /// @return Config::virtualResolution, or 0x0 when the view is the framebuffer.
    [[nodiscard]] glm::vec2 getViewSize() const override;

    /// @brief Sets the view of the frame (contract::renderer::CameraView, with Config::virtualResolution): the last one
    /// set before endFrame() applies to every sprite of the frame. Until it is called, a frame shows the view from the
    /// world's origin at its top-left corner.
    void setView(const contract::renderer::View& view) override;

    /// @return True: the renderer draws the 3D world, first in the scene, with a depth buffer.
    [[nodiscard]] bool supports3D() const noexcept override;

    /// @brief Sets the frame's 3D view; a frame without one draws no 3D world. The last one set applies.
    void setView3D(const contract::renderer::View3D& view) override;

    /// @brief Adds @p lines to the frame's 3D world, placed by their world matrix. Does nothing if beginFrame() skipped
    /// the frame.
    void drawLines3D(const contract::renderer::Lines3D& lines) override;

    /// @return True: the 3D world's lights reach the mesh shaders (set 3, binding 1).
    [[nodiscard]] bool supportsLights3D() const noexcept override;

    /// @brief Sets the frame's lights and ambient light; the last call of a frame applies.
    void setLights3D(std::span<const contract::renderer::Light3D> lights,
                     const contract::renderer::Environment3D& environment) override;

    /// @brief Uploads a static mesh (rendering::StaticMeshPass::upload()), kept until destroyStaticMesh().
    /// @throws std::invalid_argument If an index or a part goes past the vertices or the indices.
    [[nodiscard]] contract::renderer::StaticMeshId createStaticMesh(
        const contract::renderer::StaticMeshDesc& desc) override;

    /// @brief Destroys a static mesh once the frames that draw it are done; an unknown one is ignored.
    void destroyStaticMesh(contract::renderer::StaticMeshId mesh) override;

    /// @brief Adds a static mesh to the frame's 3D world, drawn before the 3D lines. Does nothing if beginFrame()
    /// skipped the frame.
    void drawStaticMesh(const contract::renderer::StaticMeshDraw& draw) override;

    /// @brief Adds @p sprite to the frame, drawn by endFrame() on top of the sprites drawn before it. Does nothing if
    /// beginFrame() skipped the frame.
    /// @throws std::invalid_argument If its texture was destroyed or never created.
    void draw(const contract::renderer::Sprite& sprite) override;

    /// @brief Adds @p shape to the frame, drawn by endFrame() after every sprite, on top of the shapes drawn before
    /// it, with its material (the default one if it no longer exists). Does nothing if beginFrame() skipped the frame.
    void draw(const contract::renderer::Shape& shape) override;

    /// @brief Adds the glyphs of @p text to the frame's sprites, one instance each, drawn by the glyph variant of the
    /// default shader (shaders/glyph.frag): batched with the glyphs before and after it that share its atlas, in the
    /// sprites' draw order. Does nothing if beginFrame() skipped the frame.
    /// @throws std::invalid_argument If its texture was destroyed or never created.
    void draw(const contract::renderer::Text& text) override;

    /// @brief Records @p items for this frame's overlay, drawn at endFrame() over everything else: see
    /// IRenderer::drawOverlay(). Each run of items of one kind and one clip is a scissored draw of its own.
    /// @throws std::invalid_argument If the texture of an item was destroyed or never created.
    void drawOverlay(std::span<const contract::renderer::OverlayItem> items) override;

    /// @return true: particle systems are simulated by compute shaders and drawn indirectly.
    [[nodiscard]] bool supportsGpuParticles() const noexcept override;

    /// @brief Creates a particle::GpuParticleSystem: its buffers, filled before this returns, and its descriptor set.
    /// @throws std::logic_error If init() was not called.
    /// @throws exceptions::ParticleException If @p desc is invalid.
    [[nodiscard]] contract::renderer::ParticleSystemId createParticleSystem(
        const contract::renderer::ParticleSystemDesc& desc) override;
    /// @brief Destroys a GPU particle system once the GPU is done with it; does nothing for one already destroyed.
    void destroy(contract::renderer::ParticleSystemId system) override;
    /// @brief Simulates @p system this frame with @p emission (particle::ParticleSimulationPass), recorded by
    /// endFrame() before rendering begins. Called twice for one system in a frame, the last emission wins. Does
    /// nothing but check @p system if beginFrame() skipped the frame.
    /// @throws std::invalid_argument If @p system was destroyed or never created.
    void simulate(contract::renderer::ParticleSystemId system,
                  const contract::renderer::ParticleEmission& emission) override;
    /// @brief Draws the instances of a CPU simulation, or the live particles of a GPU system (an indirect draw, as
    /// many as its last simulation left), among the sprites in call order (rendering/DrawList.hpp), with
    /// rendering::ParticlePass.
    /// @throws std::invalid_argument If the texture or the GPU system was destroyed or never created.
    void draw(const contract::renderer::ParticleDraw& particles) override;

    /// @return true: sprites and shapes are drawn with game shaders. Texts and particles are drawn with the default
    /// material for now.
    [[nodiscard]] bool supportsShaders() const noexcept override;

    /// @brief Creates the modules of @p shader's variants (material::GameShader); its pipelines are built the first
    /// time it is drawn.
    /// @throws std::logic_error If init() was not called.
    /// @throws std::invalid_argument If @p shader is invalid or a stage is not SPIR-V.
    [[nodiscard]] contract::renderer::ShaderId createShader(const contract::renderer::CompiledShader& shader) override;
    /// @brief Destroys a shader once the GPU is done with it; does nothing for one already destroyed. Its materials
    /// are then drawn as the default material.
    void destroy(contract::renderer::ShaderId shader) override;
    /// @brief Creates a material: per frame in flight, a uniform buffer for its values and its set 2. Unset textures
    /// are a white pixel.
    /// @throws std::logic_error If init() was not called.
    /// @throws std::invalid_argument If its shader or a texture was destroyed or never created, or the values are not
    /// the size of the shader's material block.
    [[nodiscard]] contract::renderer::MaterialId createMaterial(const contract::renderer::MaterialDesc& desc) override;
    /// @brief Changes a material's values and textures; each frame in flight takes them when it is next recorded.
    /// @throws std::invalid_argument As createMaterial(), or if @p material was destroyed or never created.
    void updateMaterial(contract::renderer::MaterialId material, const contract::renderer::MaterialDesc& desc) override;
    /// @brief Destroys a material once the GPU is done with it; does nothing for one already destroyed.
    void destroy(contract::renderer::MaterialId material) override;

    /// @brief Sets the screen effects, from the next frame recorded: the scene is drawn in a half-float image, then
    /// each effect runs over it (postprocess::ScreenPass), in the window and in a tool's scene texture alike.
    void setScreenMaterials(std::span<const contract::renderer::MaterialId> materials) override;

    /// @brief Sets the screen effects as passes, from the next frame recorded (see IRenderer::setScreenEffects()):
    /// named targets are made and resized as their passes ask, the picture before the effects stays readable
    /// (SCENE_TEXTURE), and the last result is kept when an effect reads PREVIOUS_FRAME.
    void setScreenEffects(std::span<const contract::renderer::ScreenEffectPass> passes) override;

    /// @brief Adds @p mesh to the frame's meshes, drawn by endFrame() in the window, over the scene and the overlay,
    /// by rendering::MeshPass. Does nothing if beginFrame() skipped the frame.
    void drawMesh(const contract::renderer::Mesh& mesh) override;

    /// @brief Asks for the scene to be drawn into a texture of @p size, or back into the window (nothing); the next
    /// beginFrame() makes the change (see IRenderer::setSceneSize()). The texture is half-float, as the scene is: it
    /// gets the screen effects, as the window does.
    void setSceneSize(std::optional<glm::uvec2> size) override;

    /// @return The size of the scene's texture as of the current frame; nothing while the scene goes to the window.
    [[nodiscard]] std::optional<glm::uvec2> getSceneSize() const override;

    /// @return The scene's texture, stable across resizes; none while the scene goes to the window.
    [[nodiscard]] contract::renderer::TextureId getSceneTexture() const override;

    /// @brief Asks for the world to be drawn once more, from @p preview's view, into a texture of its size, or for that
    /// to stop (nothing); the next beginFrame() makes the change. The 2D world's buffers are uploaded once and drawn
    /// for each preview, which has its own frame uniforms, lights and shadow maps, and neither the overlay nor the
    /// meshes.
    void setScenePreview(std::size_t slot, const std::optional<contract::renderer::ScenePreview>& preview) override;

    /// @return The texture of preview @p slot, stable across resizes; none while there is no such preview.
    [[nodiscard]] contract::renderer::TextureId getPreviewTexture(std::size_t slot) const override;

    /// @return true.
    [[nodiscard]] bool supportsPictures() const noexcept override;

    /// @brief Makes @p picture's texture, or the one of @p texture again if its size changed, and keeps the picture for
    /// endFrame() (recordPictures()): the next frame shown, if beginFrame() skipped this one.
    /// @throws std::logic_error If init() was not called.
    /// @throws std::invalid_argument If a side of its size is 0.
    [[nodiscard]] contract::renderer::TextureId drawPicture(contract::renderer::Picture picture,
                                                            contract::renderer::TextureId texture = {}) override;

    /// @return What the last frame ended drew.
    [[nodiscard]] contract::renderer::FrameStats getFrameStats() const override;

  private:
    /// @brief Frames the CPU may record while the GPU still works on previous ones.
    static constexpr std::size_t kFramesInFlight = 2;

    /// @brief A target of the screen effects: an image and the set that samples it.
    struct ScreenTarget {
        memory::Image image;          ///< Drawn into, then sampled.
        vk::raii::DescriptorSet set;  ///< Samples image (the texture set layout).
    };

    /// @brief Overlay draws that share a kind and a clip, recorded at endFrame().
    struct OverlayRun {
        bool shapes = false;                                 ///< Batches of _overlayShapes, or of _overlaySprites.
        std::uint32_t firstBatch = 0;                        ///< Index of its first batch.
        std::uint32_t batchCount = 0;                        ///< Number of batches.
        std::optional<contract::renderer::math::Rect> clip;  ///< What it stays in, in view pixels.
    };

    /// @brief A particle draw of the frame, recorded at endFrame().
    struct ParticleRange {
        contract::renderer::TextureId texture;   ///< Its set is found at endFrame(), as for the sprites.
        rendering::ParticleConstants constants;  ///< Uv rect, blend mode and alignment.
        std::uint32_t firstInstance = 0;         ///< First instance, in _particleInstances.
        std::uint32_t instanceCount = 0;         ///< Number of instances.
        std::optional<contract::renderer::ParticleSystemId> system;  ///< A GPU system, drawn indirectly.
        contract::renderer::MaterialId material;                     ///< Its material; the default one if 0.
        contract::renderer::ShaderInstanceValues instanceValues{};   ///< Of its material.
    };

    /// @brief A picture waiting for the end of a frame, and its texture.
    struct PictureRequest {
        contract::renderer::Picture picture;    ///< As given.
        contract::renderer::TextureId texture;  ///< Drawn into; skipped if it was destroyed since.
    };

    /// @brief What a picture is drawn with. The passes keep one upload per frame in flight, so the second picture of a
    /// frame needs a second set of them.
    struct PictureSlot {
        std::unique_ptr<rendering::StaticMeshPass> models;  ///< Its models and its lights.
        std::unique_ptr<rendering::SpritePass> sprites;     ///< Its sprites.
        std::unique_ptr<rendering::ShapePass> shapes;       ///< Its shapes.
        std::unique_ptr<frame::FrameGlobals> globals;       ///< The uniforms of its 2D view.
        std::unique_ptr<frame::FrameGlobals> globals3D;     ///< The uniforms of its 3D view.
        std::unique_ptr<memory::Image> depth;               ///< Its depth buffer, the size of its last picture.
    };

    /// @brief What one view of the frame's 3D world is drawn with: its buffers, its lights and its shadow maps, which
    /// are fitted to the view. The passes keep one upload per frame in flight, so each view has its own.
    struct World3D {
        std::unique_ptr<rendering::StaticMeshPass> models;        ///< The models and what lights them.
        std::unique_ptr<rendering::Lines3DPass> lines;            ///< The frame's lines, then the view's own.
        std::unique_ptr<frame::FrameGlobals> globals;             ///< The uniforms of the view.
        std::unique_ptr<memory::Image> depth;                     ///< The depth buffer, its picture's size.
        std::array<std::uint64_t, kFramesInFlight> skyWritten{};  ///< Per frame: the sky maps' version its set reads.
        rendering::ShadowPlan shadows;                            ///< The shadow maps, planned by uploadWorld3D().
        std::vector<std::unique_ptr<frame::FrameGlobals>> shadowGlobals;  ///< The view of each shadow map, set 0.
        std::vector<std::byte> packedLights;                              ///< The lights as the shaders read them.
    };

    /// @brief A preview (setScenePreview()): what was asked, and what it is drawn with.
    struct PreviewSlot {
        std::optional<contract::renderer::ScenePreview> request;  ///< From setScenePreview(): for beginFrame().
        std::optional<contract::renderer::ScenePreview> shown;    ///< The request, as of the current frame.
        std::optional<glm::uvec2> size;                           ///< Its texture's size now; empty: no preview.
        contract::renderer::TextureId texture;                    ///< Its texture in _textures.
        std::unique_ptr<frame::FrameGlobals> globals;             ///< The uniforms of its 2D view.
        std::unique_ptr<World3D> world;                           ///< Made the first time it shows the 3D world.
    };

    /// @return The platform's IVulkanSurfaceSource.
    /// @throws exceptions::UnsupportedFeatureException If the platform does not implement it.
    static interop::vulkan::IVulkanSurfaceSource& surfaceSourceOf(contract::platform::IPlatform& platform);

    /// @brief Waits for the GPU, builds a new swapchain from the old one (oldSwapchain) and new renderFinished
    /// semaphores, defers the old ones to the deletion queue, rebuilds the passes if the image format changed, then
    /// notifies the listeners. Does nothing but keep the swapchain out of date while the window is minimized.
    void recreateSwapchain();

    /// @brief Builds the sprite, particle and shape passes for the swapchain's image format, deferring the previous
    /// ones (their pipelines render into the old format) to the deletion queue.
    void createPasses();

    /// @return The named target @p name of @p extent and @p format, made or made again if its size or format changed
    /// (the old one deferred to @p frameIndex).
    ScreenTarget& acquireScreenTarget(std::unique_ptr<ScreenTarget>& slot, std::size_t frameIndex, vk::Extent2D extent,
                                      vk::Format format, const std::string& name);

    /// @brief Records the screen effects over @p targets (the scene in the first image), of @p extent.
    /// @return The index of the image of @p targets holding the result, in SHADER_READ_ONLY_OPTIMAL.
    /// @return The size of @p pass's target, for a picture of @p extent.
    [[nodiscard]] static vk::Extent2D sizeOf(const contract::renderer::ScreenEffectPass& pass, vk::Extent2D extent);

    /// @return Set 2 of the pass @p index: its material's set, or a copy of it with the targets @p pass binds.
    vk::DescriptorSet effectMaterialSet(std::size_t frameIndex, std::size_t index,
                                        const contract::renderer::ScreenEffectPass& pass,
                                        const rendering::MaterialBinding& effect,
                                        const postprocess::ScreenPass::Targets& targets);

    /// @brief Writes set 3 of the effects for @p frameIndex (depth, scene, previous frame), making the previous frame's
    /// image when @p keepPrevious asks for it.
    void writeScreenSet(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                        const postprocess::ScreenPass::Targets& targets, vk::Extent2D extent, bool keepDepth,
                        bool keepPrevious);

    std::size_t recordScreenEffects(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                    const postprocess::ScreenPass::Targets& targets, vk::Extent2D extent,
                                    std::span<const rendering::MaterialBinding> effects, bool keepDepth);

    /// @return The images the scene is drawn into and the screen effects take turns on, for a scene of @p extent: the
    /// current ones, or new ones when the size changed (the old are deferred to @p frameIndex).
    [[nodiscard]] const postprocess::ScreenPass::Targets& acquireScreenTargets(std::size_t frameIndex,
                                                                               vk::Extent2D extent);

    /// @brief Records the frame's scene into a target of @p extent: the world into the first image, the screen effects
    /// over it, then the overlay.
    /// @return The set that samples the image holding the result, in SHADER_READ_ONLY_OPTIMAL, for
    /// ScreenPass::recordCopy().
    [[nodiscard]] vk::DescriptorSet recordScene(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                                vk::Extent2D extent, const contract::renderer::CameraView& view,
                                                glm::vec2 viewSize, glm::uvec2 framebufferSize);

    /// @return The FrameUniforms of a picture of @p extent seen through @p view, at the time of the frame being ended:
    /// what the frame's uniform buffers hold (one per picture: the scene and the preview).
    [[nodiscard]] rendering::FrameUniforms makeFrameUniforms(const contract::renderer::CameraView& view,
                                                             vk::Extent2D extent) const;

    /// @brief Adds @p sprite to @p batch.
    /// @throws std::invalid_argument If its texture was destroyed or never created.
    void addTo(rendering::SpriteBatch& batch, const contract::renderer::Sprite& sprite);

    /// @brief Adds the segments of @p lines, placed in the world, to @p vertices.
    static void addLines(std::vector<rendering::LineVertex3D>& vertices, const contract::renderer::Lines3D& lines);

    /// @brief Adds the glyphs of @p text to @p batch.
    /// @throws std::invalid_argument If its texture was destroyed or never created.
    void addTo(rendering::SpriteBatch& batch, const contract::renderer::Text& text);

    /// @brief Adds @p shape to @p batch.
    void addTo(rendering::ShapeBatch& batch, const contract::renderer::Shape& shape);

    /// @brief Records the overlay of the frame, in view pixels, inside dynamic rendering, then empties it.
    /// @param world The frame's view, for its viewport.
    void recordOverlay(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                       const contract::renderer::CameraView& world, glm::vec2 viewSize, glm::uvec2 framebufferSize);

    /// @brief Records the simulation of the frame's GPU systems (_simulations), before rendering begins.
    void recordParticleSimulations(const vk::raii::CommandBuffer& commandBuffer);

    /// @brief Records the frame's sprites and particles, uploaded, in the order of _drawList, into @p view's
    /// viewport.
    void recordSpritesAndParticles(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                                   const contract::renderer::CameraView& view);

    /// @brief Makes the size @p request asks for the current one of a texture the frame draws into (the scene's, the
    /// preview's): creates it, resizes it keeping its id, or destroys it. Between frames only: the GPU may still read
    /// the previous image, which is deferred.
    void adoptTarget(std::optional<glm::uvec2>& size, contract::renderer::TextureId& texture,
                     std::optional<glm::uvec2> request, std::string_view name);

    /// @return A texture of @p size and the swapchain's format, drawn into and then sampled, named @p name.
    [[nodiscard]] texture::Texture makeTargetTexture(glm::uvec2 size, std::string_view name) const;

    /// @return The depth buffer in @p slot, of @p extent: made again (the old one deferred) when the size changes.
    [[nodiscard]] const memory::Image& acquireDepth(std::unique_ptr<memory::Image>& slot, std::size_t frameIndex,
                                                    vk::Extent2D extent, const char* name);

    /// @brief What one picture of the 3D world is drawn from and into.
    struct World3DTarget {
        const contract::renderer::View3D* view;  ///< Where it is seen from.
        vk::ImageView color;                     ///< The image it clears and draws into.
        vk::Extent2D extent;                     ///< That image's size.
        glm::vec2 viewSize;                      ///< The resolution the picture is designed for; 0x0: its own.
        glm::uvec2 framebufferSize;              ///< The size the viewport is fitted in.
        World3D* world;                          ///< What it is drawn with, uploaded.
        const char* depthName;                   ///< The depth buffer's debug name.
        bool keepDepth = false;  ///< Whether its depth is kept and left readable (a screen effect reads it).
    };

    /// @brief Records a picture of the frame's 3D world into its target, cleared to the clear colour, with its own
    /// scope and depth buffer: the first thing of the picture, under the 2D world.
    void recordWorld3D(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                       const World3DTarget& target);

    /// @brief Copies the frame's world (sprites, particles, shapes, meshes, lights) into the frame's buffers, for
    /// recordWorld() and, for each view of the 3D world, recordWorld3D(): the scene's, of @p viewSize in
    /// @p framebufferSize, and the previews'.
    void uploadWorld(std::size_t frameIndex, glm::vec2 viewSize, glm::uvec2 framebufferSize);

    /// @return What a view of the 3D world is drawn with, made.
    [[nodiscard]] World3D makeWorld3D() const;

    /// @brief Copies the 3D world into @p world's buffers, @p ownLines after the frame's, lit by @p lighting or else by
    /// the frame's lights, and plans its shadow maps for @p view, of @p viewSize in @p framebufferSize; without a
    /// view, there is no shadow either.
    void uploadWorld3D(World3D& world, std::size_t frameIndex, const std::optional<contract::renderer::View3D>& view,
                       glm::vec2 viewSize, glm::uvec2 framebufferSize,
                       const contract::renderer::PreviewLighting* lighting,
                       std::span<const contract::renderer::Lines3D> ownLines);

    /// @return The image the sky is made from: the sky's texture (null until it is loaded), the fallback for a gradient
    /// (not read), null without a sky.
    [[nodiscard]] vk::ImageView skyImage() const;

    /// @return The levels of the sky's reflection when it lights the world this frame (packLights()), else 0.
    [[nodiscard]] std::uint32_t skyLightLevels() const;

    /// @brief Makes the sky's maps again if the sky changed (EnvironmentMaps::update()), and points frame
    /// @p frameIndex's mesh set of every view at them if they changed since it last did.
    void updateSky(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex);

    /// @brief Records the shadow maps of @p world into the atlas (rendering::ShadowPlan), over those of the view
    /// before, then leaves it for the lit shaders to read; without any, only makes it readable. Right before
    /// recordWorld3D() of the same view: the views take turns in the atlas.
    void recordShadows(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex, World3D& world);

    /// @brief Records the frame's world, uploaded, in the dynamic rendering scope already begun, seen through @p view
    /// with the frame uniforms of @p globals: what the scene and the preview both draw.
    void recordWorld(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                     const contract::renderer::CameraView& view, const frame::FrameGlobals& globals);

    /// @brief Forgets the frame's world, once every picture has recorded it.
    void clearWorld();

    /// @brief Records the preview @p slot into its texture, before the scene: its own rendering scope.
    void recordPreview(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex, PreviewSlot& slot);

    /// @brief Adds to @p draws one draw per part of @p draw's mesh (each has its material, and a blended part is sorted
    /// on its own), with @p partMaterials; none if the mesh was destroyed.
    void addParts(std::vector<rendering::StaticMeshPass::Draw>& draws, const contract::renderer::StaticMeshDraw& draw,
                  std::span<const contract::renderer::MaterialId> partMaterials, std::size_t frameIndex);

    /// @return How a static mesh pass finds and allocates the textures of the parts it draws.
    [[nodiscard]] rendering::StaticMeshPass::PartTextureSource getPartTextures() const;

    /// @brief Records the pictures asked for (drawPicture()) into their textures, each with a slot of its own.
    void recordPictures(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex);

    /// @brief Records @p picture into @p target, with @p slot: its models, then its sprites and shapes over them.
    void recordPicture(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                       const contract::renderer::Picture& picture, const texture::Texture& target, PictureSlot& slot);

    /// @brief Records the 3D part of recordPicture(), which clears the target.
    void recordPictureModels(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex,
                             const contract::renderer::Picture& picture, const texture::Texture& target,
                             PictureSlot& slot);

    /// @return Slot @p index, made the first time.
    [[nodiscard]] PictureSlot& acquirePictureSlot(std::size_t index);

    /// @brief Records the frame's meshes into the window, in the dynamic rendering scope already begun.
    void recordMeshes(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex, glm::uvec2 framebufferSize);

    /// @return How @p texture is sampled, or nothing if it no longer exists.
    [[nodiscard]] std::optional<material::GameMaterial::TextureBinding> findTextureBinding(
        contract::renderer::TextureId texture) const;

    /// @return The descriptor set of @p texture, or a null handle if it no longer exists.
    [[nodiscard]] vk::DescriptorSet findTextureSet(contract::renderer::TextureId texture) const;

    /// @return What @p target is drawn with for @p material in frame @p frameIndex: its shader's
    /// pipeline, built if needed, and its set, brought up to date; a null pipeline if it or its shader no longer
    /// exists, or if its shader does not serve @p target.
    [[nodiscard]] rendering::MaterialBinding findMaterial(contract::renderer::MaterialId material,
                                                          contract::renderer::ShaderTarget target,
                                                          std::size_t frameIndex,
                                                          vk::Format colorFormat = vk::Format::eUndefined);

    /// @brief Checks that @p desc fits @p shader: values of its block's size, and textures that exist.
    /// @throws std::invalid_argument Naming @p function if not.
    void checkMaterial(const contract::renderer::MaterialDesc& desc, const material::GameShader& shader,
                       std::string_view function) const;

    /// @return The frame in flight whose fence covers every use recorded so far: the current one while a frame is
    /// recorded, the previous one between frames. What the GPU may still use is deferred to it.
    [[nodiscard]] std::size_t getLastRecordedFrame() const;

    // Teardown order. Members are destroyed in reverse declaration order, after ~VulkanRenderer() has waited for the
    // GPU (vkDeviceWaitIdle). Each group below may only depend on the groups declared before it, so every Vulkan
    // object is destroyed before what it was created from. New members go in their group's slot, never at the end:
    //   1. Settings and state, no Vulkan object.
    //   2. Instance, debug messenger, surface, physical device, device (and its queues).
    //   3. Swapchain and its image views.
    //   4. Sync objects (fences, semaphores) and command pools / buffers.
    //   5. Allocator, then buffers, images and samplers (they must die before it).
    //   6. Pipelines, pipeline layouts, descriptor pools / sets, shader modules. The textures come last: each holds
    //      an image (group 5) and a descriptor set from _textureDescriptors.
    //   7. Deletion queue: last declared, so it is flushed first, while everything it may hold is still alive.
    // The window outlives the renderer: Backend declares its platform before its renderer.

    // 1. Settings and state.
    Config _config;                               ///< Settings given at construction.
    glm::uvec2 _framebufferSize{0};               ///< Size of the window's framebuffer, in pixels.
    std::optional<std::uint32_t> _acquiredImage;  ///< Swapchain image of the frame being recorded, between
                                                  ///< beginFrame() and endFrame(); empty when the frame was skipped.
    bool _swapchainOutOfDate = false;  ///< Set on resize, VK_ERROR_OUT_OF_DATE_KHR or VK_SUBOPTIMAL_KHR; the next
                                       ///< beginFrame() recreates the swapchain and clears it.
    std::vector<SwapchainListener> _swapchainListeners;    ///< Called after each swapchain recreation.
    std::chrono::steady_clock::time_point _startTime;      ///< When init() ran: origin of FrameUniforms::time.
    std::chrono::steady_clock::time_point _lastFrameTime;  ///< When the previous frame ended: for deltaTime.
    std::optional<contract::renderer::View> _view;         ///< From setView(); reset by beginFrame().
    std::optional<contract::renderer::View3D> _view3D;     ///< From setView3D(); reset by beginFrame().
    std::vector<rendering::LineVertex3D> _lines3D;  ///< The frame's 3D lines, in the world; cleared by beginFrame().
    /// @brief A static mesh draw of the frame, its part materials copied into _staticMeshPartMaterials.
    struct StaticMeshRequest {
        contract::renderer::StaticMeshDraw draw;  ///< As given, its partMaterials span cleared.
        std::uint32_t firstPart{0};               ///< Its part materials in _staticMeshPartMaterials.
        std::uint32_t partCount{0};               ///< How many.
        std::uint32_t firstJoint{0};              ///< Its joint matrices in _staticMeshJoints.
        std::uint32_t jointCount{0};              ///< How many; 0 for a rigid draw.
    };
    std::vector<StaticMeshRequest> _staticMeshDraws;  ///< The frame's meshes; cleared by beginFrame().
    std::vector<contract::renderer::MaterialId> _staticMeshPartMaterials;  ///< Their part materials, one after another.
    std::vector<glm::mat4>
        _staticMeshJoints;  ///< Their joint matrices, one draw after another; cleared by beginFrame().
    std::vector<contract::renderer::Light3D> _lights3D;  ///< From setLights3D(); cleared by beginFrame().
    contract::renderer::Environment3D _environment3D;    ///< From setLights3D(); reset by beginFrame().
    bool _lightsGiven{false};  ///< Whether setLights3D() was called this frame: models without a material are lit.
    std::vector<rendering::StaticMeshPass::Draw> _meshDraws;  ///< _staticMeshDraws found, for the upload; reused.
    std::filesystem::path _pipelineCachePath;     ///< Config::pipelineCache resolved by init(); empty: not kept.
    contract::renderer::Color _clearColor{0.0F};  ///< From beginFrame(): what endFrame() clears with.
    rendering::SpriteBatch _sprites;              ///< The frame's sprites; cleared by beginFrame().
    rendering::ShapeBatch _shapes;                ///< The frame's shapes; cleared by beginFrame().
    rendering::SpriteBatch _overlaySprites;       ///< The overlay's sprites and glyphs; cleared by beginFrame().
    rendering::ShapeBatch _overlayShapes;         ///< The overlay's shapes; cleared by beginFrame().
    std::vector<OverlayRun> _overlayRuns;         ///< The overlay, in draw order; cleared by beginFrame().
    std::vector<contract::renderer::ParticleInstance> _particleInstances;  ///< The frame's CPU particles.
    std::vector<ParticleRange> _particleRanges;  ///< The frame's particle draws; cleared by beginFrame().
    rendering::DrawList _drawList;               ///< Where the particle draws sit among the sprite batches.
    std::vector<std::pair<contract::renderer::ParticleSystemId, contract::renderer::ParticleEmission>>
        _simulations;  ///< The GPU systems to simulate this frame, by id; cleared by beginFrame().
    contract::renderer::TextureId _fallbackTexture;  ///< A white pixel: a material's unset textures.
    std::optional<glm::uvec2> _sceneSizeRequest;     ///< From setSceneSize(): taken by the next beginFrame().
    std::optional<glm::uvec2> _sceneSize;            ///< The scene texture's size now; empty: the scene is the window.
    contract::renderer::TextureId _sceneTexture;     ///< The scene's texture in _textures, while _sceneSize is set.
    contract::renderer::Mesh _mesh;                  ///< The frame's meshes, merged; cleared by beginFrame().
    std::vector<PictureRequest> _pictures;           ///< From drawPicture(): drawn by the next endFrame() that shows.
    contract::renderer::FrameStats _stats;           ///< What the last frame drew.
    std::vector<contract::renderer::ScreenEffectPass> _screenEffects;  ///< From setScreenEffects() (or materials).
    std::string _screenEffectsProblem;  ///< Why the effects last refused to run, said once.

    // 2. Context: created by init(), in this order.
    std::optional<core::Instance> _instance;                ///< The VkInstance.
    std::optional<core::DebugMessenger> _debugMessenger;    ///< Created by init() when debugging is enabled.
    vk::raii::SurfaceKHR _surface = nullptr;                ///< The window's surface.
    std::unique_ptr<core::PhysicalDevice> _physicalDevice;  ///< The chosen GPU.
    std::unique_ptr<core::Device> _device;                  ///< The logical device and its queues.

    // 3. Presentation.
    std::unique_ptr<presentation::Swapchain> _swapchain;  ///< The window's swapchain and its image views.
    // 4. Frames in flight: command pools / buffers and sync objects.
    std::unique_ptr<frame::FrameResources> _frames;  ///< Per-frame command buffers and sync objects.

    // 5. Memory: the allocator first, then the resources allocated from it.
    std::unique_ptr<memory::Allocator> _allocator;  ///< VMA allocator, destroyed after every buffer and image.
    std::unique_ptr<memory::Uploader> _uploader;    ///< Fills device local buffers and images through staging buffers.
    std::unique_ptr<texture::SamplerCache> _samplers;  ///< One sampler per filter and repeat mode.

    // 6. Pipelines, descriptors and shaders.
    std::unique_ptr<pipeline::ShaderCache> _shaders;          ///< Shader modules, built-in and from the game.
    std::unique_ptr<pipeline::PipelineCache> _pipelineCache;  ///< Shared by every pipeline the renderer builds.
    std::unique_ptr<frame::FrameGlobals> _overlayGlobals;     ///< The frame uniforms of the overlay: its own view.
    std::unique_ptr<frame::FrameGlobals> _meshGlobals;        ///< The frame uniforms of the meshes: window pixels.
    std::unique_ptr<frame::FrameGlobals> _globals;            ///< Per-frame uniforms, at set 0, binding 0.
    std::unique_ptr<descriptor::DescriptorSetLayout> _textureSetLayout;     ///< Set 1: one combined image sampler.
    std::unique_ptr<descriptor::DescriptorAllocator> _textureDescriptors;   ///< Allocates the textures' sets.
    std::unique_ptr<descriptor::DescriptorSetLayout> _particleSetLayout;    ///< Set 0 of the particle compute shaders.
    std::unique_ptr<descriptor::DescriptorAllocator> _particleDescriptors;  ///< Allocates the GPU systems' sets.
    std::unique_ptr<descriptor::DescriptorSetLayout> _materialSetLayout;    ///< Set 2: a block and three textures.
    std::unique_ptr<descriptor::DescriptorAllocator> _materialDescriptors;  ///< Allocates the materials' sets.
    std::unique_ptr<pipeline::PipelineLayout> _layout;  ///< The shared layout (rendering/ShaderLayout.hpp) of every
                                                        ///< pipeline: sets 0 and 1, and the push constants.
    std::unique_ptr<pipeline::PipelineLayout> _materialLayout;  ///< The game shaders' layout: the shared one and set 2.
    std::unique_ptr<descriptor::DescriptorSetLayout> _meshDrawSetLayout;     ///< Set 3: the frame's mesh draws.
    std::unique_ptr<descriptor::DescriptorSetLayout> _meshPartSetLayout;     ///< Set 1 of a mesh: its part's textures.
    std::unique_ptr<descriptor::DescriptorAllocator> _meshPartDescriptors;   ///< Allocates the parts' sets.
    std::unique_ptr<descriptor::DescriptorSetLayout> _screenDepthSetLayout;  ///< Set 3 of a screen effect: the depth.
    std::unique_ptr<descriptor::DescriptorAllocator> _screenDepthDescriptors;  ///< Allocates the depth sets.
    std::vector<vk::raii::DescriptorSet> _screenDepthSets;    ///< One per frame in flight, written each frame.
    std::unique_ptr<pipeline::PipelineLayout> _screenLayout;  ///< Every screen effect's: sets 0 to 3.
    std::unordered_map<std::string, std::unique_ptr<ScreenTarget>> _effectTargets;  ///< The passes' named outputs.
    std::unique_ptr<ScreenTarget> _previousFrame;  ///< The last result, kept when an effect reads PREVIOUS_FRAME.
    std::vector<std::vector<vk::raii::DescriptorSet>> _effectSets;  ///< Per frame, per pass: set 2 with targets bound.
    std::unique_ptr<frame::FrameGlobals> _screenGlobals;  ///< The screen effects' uniforms: the 2D view, the 3D camera.
    std::unique_ptr<pipeline::PipelineLayout> _meshLayout;         ///< Every static mesh pipeline's: sets 0 to 3.
    std::unique_ptr<rendering::SpritePass> _spritePass;            ///< Draws _sprites at endFrame().
    std::unique_ptr<rendering::SpritePass> _overlaySpritePass;     ///< Draws _overlaySprites, with buffers of its own.
    std::unique_ptr<rendering::ShapePass> _overlayShapePass;       ///< Draws _overlayShapes, with buffers of its own.
    std::unique_ptr<rendering::ShapePass> _shapePass;              ///< Draws _shapes at endFrame(), after the sprites.
    std::unique_ptr<rendering::MeshPass> _meshPass;                ///< Draws _mesh at endFrame(), over everything.
    std::unique_ptr<rendering::EnvironmentMaps> _environmentMaps;  ///< The sky and its light.
    std::unique_ptr<memory::Image> _shadowAtlas;  ///< The shadow maps of one view at a time (kShadowAtlasSize).
    std::unique_ptr<World3D> _world3D;            ///< Draws _staticMeshDraws and _lines3D in the scene.
    std::array<PreviewSlot, contract::renderer::kMaxScenePreviews> _previews;  ///< By slot of setScenePreview().
    std::vector<PictureSlot> _pictureSlots;                  ///< As many as the most pictures a frame drew.
    std::unique_ptr<rendering::ParticlePass> _particlePass;  ///< Draws _particleRanges at endFrame(), among _sprites.
    std::unique_ptr<particle::ParticleSimulationPass> _particleSimulation;  ///< Runs _simulations at endFrame().
    std::unique_ptr<postprocess::ScreenPass> _screenPass;  ///< Runs the screen effects and shows the result.
    std::unique_ptr<postprocess::ScreenPass::Targets>
        _screenTargets;  ///< The HDR scene and the effects' other
                         ///< image; its sets come from _textureDescriptors.
    core::SlotMap<contract::renderer::TextureId, texture::Texture> _textures;                 ///< By TextureId.
    core::SlotMap<contract::renderer::StaticMeshId, rendering::GpuStaticMesh> _staticMeshes;  ///< By StaticMeshId.
    core::SlotMap<contract::renderer::ParticleSystemId, particle::GpuParticleSystem>
        _particleSystems;                                                              ///< By ParticleSystemId.
    core::SlotMap<contract::renderer::ShaderId, material::GameShader> _gameShaders;    ///< By ShaderId.
    core::SlotMap<contract::renderer::MaterialId, material::GameMaterial> _materials;  ///< By MaterialId.

    // 7. Deferred deletion.
    core::DeletionQueue _deletionQueue{kFramesInFlight};  ///< Resources the GPU may still use, one bucket per frame.
};
}  // namespace aylo::render::vulkan
