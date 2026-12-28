/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** IRenderer
*/

#pragma once

#include <cstddef>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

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
#include "aylo/contract/renderer/particle/Particle.hpp"
#include "aylo/contract/renderer/particle/ParticleSystemDesc.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/shaders/ScreenEffect.hpp"
#include "aylo/contract/renderer/stats/FrameStats.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "core/Export.hpp"

namespace aylo::contract::renderer {

/// @brief 2D rendering, implemented by a graphics backend (Vulkan for now; SFML, SDL or raylib would fit too).
///
/// @details Kept at the level every 2D library offers: textures, a view, sprites and shapes (rectangles, circles,
/// capsules, lines). How they reach the screen (batching, pipelines...) is up to the backend. Conventions, the ones of
/// those libraries:
/// - World units, X to the right and Y down; angles in radians, clockwise on screen.
/// - Sprites are drawn in call order: the last one drawn is on top, so sort by layer before drawing. Shapes are
///   overlays, drawn in call order among themselves, on top of the sprites.
///
/// A frame looks like:
/// @code
/// renderer.beginFrame(Color{0.0F, 0.0F, 0.0F, 1.0F});
/// renderer.setView(view);
/// renderer.draw(background);
/// renderer.draw(ship);
/// renderer.endFrame();
/// @endcode
class AYLO_HEADER_ONLY_API IRenderer {
  public:
    IRenderer() = default;
    virtual ~IRenderer() = default;
    IRenderer(const IRenderer&) = delete;
    IRenderer& operator=(const IRenderer&) = delete;
    IRenderer(IRenderer&&) = delete;
    IRenderer& operator=(IRenderer&&) = delete;

    /// @brief Sets the platform up before its window exists. Called once by the engine, before IPlatform::init().
    /// @details The only moment to change how the platform will create its window (Vulkan: which loader GLFW
    /// uses). A renderer that can already tell the platform does not fit should throw here, before a window
    /// opens. Optional. Default: does nothing.
    /// @throws platform::exceptions::UnsupportedFeatureException If the platform does not provide what this renderer
    /// needs.
    virtual void setup(platform::IPlatform& /*platform*/) {}

    /// @brief Attaches the renderer to the window. Called once by the engine, after IPlatform::init().
    /// @details Takes what it needs from the platform: its framebuffer size, and whatever its graphics API needs
    /// through an interop interface the platform implements (Vulkan: interop::vulkan::IVulkanSurfaceSource).
    /// @throws platform::exceptions::UnsupportedFeatureException If the platform does not provide what this renderer
    /// needs.
    virtual void init(platform::IPlatform& platform) = 0;

    /// @brief Adapts to a new framebuffer size. Called by the engine on every Resized event.
    virtual void resize(glm::uvec2 framebufferSize) = 0;

    /// @return The resolution the game is designed for, which setView() fits in the window with bars (the viewSize of
    /// contract::renderer::CameraView); 0x0 when the view is the framebuffer itself, one world unit per pixel at
    /// zoom 1.
    [[nodiscard]] virtual glm::vec2 getViewSize() const { return glm::vec2{0.0F}; }

    /// @name Textures
    /// @brief The ids own nothing: destroy() frees a texture early, and the renderer frees every texture left when it
    /// is destroyed. Games load textures through the TextureAssets resource, which also decodes image files.
    /// @{

    /// @param pixels RGBA pixels, 8 bits per channel, row by row from the top: desc.size.x * desc.size.y * 4 bytes.
    [[nodiscard]] virtual TextureId createTexture(const TextureDesc& desc, std::span<const std::byte> pixels) = 0;

    /// @brief Destroys a texture. Safe to call while the backend may still be drawing it.
    virtual void destroy(TextureId texture) = 0;
    /// @}

    /// @name Frame
    /// @{

    /// @brief Starts a frame, cleared with the given colour.
    virtual void beginFrame(const Color& clearColor) = 0;

    /// @brief Shows what was drawn since beginFrame().
    virtual void endFrame() = 0;
    /// @}

    /// @name The 3D world (docs/3d/design.md)
    /// @brief Optional: a renderer that does not draw 3D keeps the defaults, and the graphics plugin then skips the 3D
    /// world with one warning. One that does draws it first in the frame, with a depth buffer, under the 2D world and
    /// the overlay. Between beginFrame() and endFrame().
    /// @{

    /// @return Whether the renderer draws the 3D world: setView3D() and the 3D draws do something. Default: false.
    [[nodiscard]] virtual bool supports3D() const noexcept { return false; }

    /// @brief Sets the view the frame's 3D world is seen through; a frame where it is not called draws no 3D world.
    /// contract::renderer::CameraView3D computes what it shows. Default: does nothing.
    virtual void setView3D(const View3D& /*view*/) {}

    /// @brief Draws segments in the 3D world (grids, gizmos, debug shapes), with the depth test. Default: draws
    /// nothing.
    virtual void drawLines3D(const Lines3D& /*lines*/) {}

    /// @brief Uploads a 3D model: its vertices, indices and parts, kept until destroyStaticMesh(). Any time after
    /// init().
    /// @throws platform::exceptions::UnsupportedFeatureException If supports3D() is false (the default).
    /// @throws std::invalid_argument If an index or a part goes past the vertices or the indices.
    [[nodiscard]] virtual StaticMeshId createStaticMesh(const StaticMeshDesc& /*desc*/) {
        throw platform::exceptions::UnsupportedFeatureException("This renderer does not draw 3D meshes");
    }

    /// @brief Destroys a mesh of createStaticMesh(); a destroyed or unknown one is ignored. Default: does nothing.
    virtual void destroyStaticMesh(StaticMeshId /*mesh*/) {}

    /// @return Whether the renderer lights the 3D world: setLights3D() does something. Default: false.
    [[nodiscard]] virtual bool supportsLights3D() const noexcept { return false; }

    /// @brief Sets the lights of the frame's 3D world, in the world's space, and its ambient light; a frame where it is
    /// not called has none. Past kMaxLights3D, the renderer keeps the directional lights and the nearest others to the
    /// 3D camera. Default: does nothing.
    virtual void setLights3D(std::span<const Light3D> /*lights*/, const Environment3D& /*environment*/) {}

    /// @brief Draws a mesh in the 3D world, with the depth test, its parts unlit (base colour times texture, times the
    /// draw's colour). A destroyed mesh is skipped. Default: draws nothing.
    virtual void drawStaticMesh(const StaticMeshDraw& /*draw*/) {}
    /// @}

    /// @name Drawing (between beginFrame() and endFrame())
    /// @{

    /// @brief Sets the view the frame is seen through: call it once per frame, before drawing (a backend may apply
    /// the last view set to the whole frame, as Vulkan does). contract::renderer::CameraView computes what it shows.
    /// @details Until it is called, a frame shows the world in window pixels, origin at the top-left corner.
    virtual void setView(const View& view) = 0;

    virtual void draw(const Sprite& sprite) = 0;
    /// @brief Draws a shape (rectangle, circle, capsule, line), filled and/or outlined.
    /// @details A backend may draw every shape of a frame after its sprites, as Vulkan does (one draw call for them
    /// all): shapes are for overlays (debug views, outlines, UI), never under a sprite.
    virtual void draw(const Shape& shape) = 0;
    /// @brief Draws a text laid out by the text plugin: its glyphs, from an MSDF font atlas, in the order of the other
    /// sprites (Vulkan batches them with the sprites).
    virtual void draw(const Text& text) = 0;
    /// @brief Draws @p items over everything else of the frame, whatever the view: the frame's user interface.
    /// @details Unlike the other draws, these are placed in view pixels (getViewSize(), origin at the top-left corner)
    /// and stay in the order given, sprites, shapes and texts mixed, each one inside its clip. It can be called several
    /// times in a frame. A backend that cannot clip or keep this order draws them as it can: this default ignores the
    /// clips and the view.
    virtual void drawOverlay(std::span<const OverlayItem> items) {
        for (const OverlayItem& item : items) {
            std::visit([this](const auto& drawing) { draw(drawing); }, item.drawing);
        }
    }
    /// @}

    /// @name Particles
    /// @brief A renderer simulates particles on the GPU if it can (supportsGpuParticles()); every renderer draws the
    /// particles a CPU simulation hands it. The particle plugin picks the path of each emitter (docs/particles/).
    /// @{

    /// @return Whether createParticleSystem() and simulate() are implemented: false, the default, means every effect
    /// runs on the CPU.
    [[nodiscard]] virtual bool supportsGpuParticles() const noexcept { return false; }

    /// @brief Creates a GPU particle system for @p desc: its buffers, sized by its capacity, and its baked curves.
    /// @throws platform::exceptions::UnsupportedFeatureException If supportsGpuParticles() is false.
    [[nodiscard]] virtual ParticleSystemId createParticleSystem(const ParticleSystemDesc& desc) = 0;

    /// @brief Destroys a GPU particle system. Safe to call while the backend may still be simulating it; does nothing
    /// for a system already destroyed.
    virtual void destroy(ParticleSystemId system) = 0;

    /// @brief Advances a GPU particle system by one frame: emits @p emission.spawnCount particles at the emitter's
    /// transform, then moves, ages and kills them. Between beginFrame() and endFrame(), once per system per frame.
    /// @throws std::invalid_argument If @p system was destroyed or never created.
    virtual void simulate(ParticleSystemId system, const ParticleEmission& emission) = 0;

    /// @brief Draws the particles of one emitter, a GPU system or the instances of a CPU one, in the order of the
    /// sprites. Between beginFrame() and endFrame().
    /// @throws std::invalid_argument If a GPU system or the texture was destroyed or never created.
    virtual void draw(const ParticleDraw& particles) = 0;
    /// @}

    /// @name Shaders and materials
    /// @brief Shaders written by the game (docs/Shaders.md), compiled by the shader plugin into a CompiledShader that
    /// says nothing of any graphics API, and drawn through the materials Sprite, Shape, Text and ParticleDraw name.
    /// Optional: a renderer without them draws every drawing with the default material, ignoring the one it names.
    /// @{

    /// @return Whether createShader() and createMaterial() are implemented: false, the default, means every drawing
    /// is drawn with the default material.
    [[nodiscard]] virtual bool supportsShaders() const noexcept { return false; }

    /// @brief Creates a shader from @p shader's code for each target it serves (SPIR-V, to use or translate).
    /// @throws platform::exceptions::UnsupportedFeatureException If supportsShaders() is false.
    /// @throws std::invalid_argument If @p shader is invalid (validate()) or its code is rejected.
    [[nodiscard]] virtual ShaderId createShader(const CompiledShader& shader) {
        throw platform::exceptions::UnsupportedFeatureException{
            std::format("This renderer does not run game shaders: '{}'", shader.name)};
    }

    /// @brief Destroys a shader. Safe while the backend may still be drawing with it; does nothing for one already
    /// destroyed. Its materials must be destroyed first. Default: does nothing.
    virtual void destroy(ShaderId /*shader*/) {}

    /// @brief Creates a material: @p desc's shader with its values and extra textures.
    /// @throws platform::exceptions::UnsupportedFeatureException If supportsShaders() is false.
    /// @throws std::invalid_argument If the shader or a texture was destroyed or never created, or the values are not
    /// the size of the shader's material block.
    [[nodiscard]] virtual MaterialId createMaterial(const MaterialDesc& /*desc*/) {
        throw platform::exceptions::UnsupportedFeatureException{"This renderer does not run game shaders: no material"};
    }

    /// @brief Changes @p material's values and textures, from the next frame drawn; its shader stays.
    /// @throws std::invalid_argument As createMaterial(), or if @p material was destroyed or never created.
    virtual void updateMaterial(MaterialId /*material*/, const MaterialDesc& /*desc*/) {
        throw std::invalid_argument{"IRenderer::updateMaterial(): the material was destroyed or never created"};
    }

    /// @brief Destroys a material. Safe while the backend may still be drawing with it; does nothing for one already
    /// destroyed. Drawings that still name it get the default material. Default: does nothing.
    virtual void destroy(MaterialId /*material*/) {}

    /// @brief Sets the screen effects: materials of shaders that serve ShaderTarget::kScreen, run in this order over
    /// the whole scene once the world is drawn, each reading what the previous one wrote, from the next frame drawn.
    /// The scene they read is in floating point, so a colour may exceed 1 (a bloom, a tonemap). The overlay is drawn
    /// after them, so they leave it alone. A material destroyed, or whose shader does not serve kScreen, is skipped.
    /// Empty, the default: the scene is shown as drawn. Default: does nothing.
    virtual void setScreenMaterials(std::span<const MaterialId> /*materials*/) {}

    /// @brief Sets the screen effects as passes (ScreenEffectPass): each writes the chain or a named target at a scale
    /// of the screen, reading earlier targets and the scene; the list of setScreenMaterials() is a chain of passes at
    /// full size. Passes that checkScreenEffects() refuses are skipped. Default: the chain of their materials, their
    /// targets ignored.
    virtual void setScreenEffects(std::span<const ScreenEffectPass> passes) {
        std::vector<MaterialId> materials;
        for (const ScreenEffectPass& pass : passes) {
            if (pass.output.empty()) {
                materials.push_back(pass.material);
            }
        }
        setScreenMaterials(materials);
    }
    /// @}

    /// @name Tools
    /// @brief What a tool built on the renderer (a debug UI, an editor) needs: to draw its own triangles over the
    /// frame, to have the scene drawn into a texture it shows inside its own window, and to read what the frame drew.
    /// Optional: a renderer without them ignores the meshes, draws the scene into the window and reports nothing.
    /// @{

    /// @brief Draws @p mesh over everything else of the frame, in framebuffer pixels, after the overlay and whatever
    /// the scene target is. Between beginFrame() and endFrame(); it can be called several times in a frame. Default:
    /// draws nothing.
    virtual void drawMesh(const Mesh& /*mesh*/) {}

    /// @brief Draws the scene (sprites, shapes, texts, particles and the overlay) into a texture of @p size instead of
    /// the window, which then only shows the meshes; nothing: back to the window. The scene is seen as in a window
    /// of that size: the view, the letterboxing and getSceneSize() follow it.
    /// @details The change is made at the next beginFrame(), so a frame is drawn at one size only. Default: does
    /// nothing.
    virtual void setSceneSize(std::optional<glm::uvec2> /*size*/) {}

    /// @return The size the scene is drawn at when it goes to a texture (setSceneSize(), as of the current frame);
    /// nothing while it goes to the window.
    [[nodiscard]] virtual std::optional<glm::uvec2> getSceneSize() const { return std::nullopt; }

    /// @return The texture the scene is drawn into, to draw in a mesh: valid while getSceneSize() has a value and
    /// stays the same when the size changes. None otherwise. It holds the last scene drawn, so a mesh of the same
    /// frame shows that frame's scene.
    [[nodiscard]] virtual TextureId getSceneTexture() const { return TextureId{}; }

    /// @brief Draws the world of every frame once more, from @p preview's view, into a texture of its size; nothing:
    /// stops. The previews are independent, one per @p slot. The change is made at the next beginFrame(), as
    /// setSceneSize()'s. Default: does nothing.
    /// @param slot Which preview, below kMaxScenePreviews; another one is ignored.
    virtual void setScenePreview(std::size_t /*slot*/, const std::optional<ScenePreview>& /*preview*/) {}

    /// @return The texture the preview @p slot is drawn into, to draw in a mesh: valid while that preview is set and
    /// stable across its resizes. None otherwise.
    [[nodiscard]] virtual TextureId getPreviewTexture(std::size_t /*slot*/) const { return TextureId{}; }

    /// @return Whether drawPicture() is implemented. Default: false.
    [[nodiscard]] virtual bool supportsPictures() const noexcept { return false; }

    /// @brief Draws @p picture, which has nothing to do with the frame's world, into a texture that is kept until
    /// destroy(). It is drawn once, before the meshes of the next frame shown, so a mesh of the same frame shows it.
    /// What it names (meshes, textures, materials) must live until that frame ends; what is gone is left out.
    /// @details Each picture asked for in one frame costs its own buffers, kept for the next ones: a tool asks for a
    /// few per frame, and spreads the rest over the next ones.
    /// @param texture The texture of an earlier picture, drawn over: its id stays, whatever the new size. None, or one
    /// destroyed: a new texture.
    /// @return The texture, of picture.size.
    /// @throws platform::exceptions::UnsupportedFeatureException If supportsPictures() is false (the default).
    // NOLINTNEXTLINE(performance-unnecessary-value-param): a renderer that draws it keeps it until the frame ends.
    [[nodiscard]] virtual TextureId drawPicture(Picture /*picture*/, TextureId /*texture*/ = {}) {
        throw platform::exceptions::UnsupportedFeatureException{"This renderer does not draw pictures"};
    }

    /// @return What the last frame ended drew. Default: zeros.
    [[nodiscard]] virtual FrameStats getFrameStats() const { return FrameStats{}; }
    /// @}
};
}  // namespace aylo::contract::renderer
