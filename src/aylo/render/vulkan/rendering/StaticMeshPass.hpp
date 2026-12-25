/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StaticMeshPass
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "render/vulkan/Export.hpp"
#include "render/vulkan/core/Device.hpp"
#include "render/vulkan/descriptor/DescriptorPool.hpp"
#include "render/vulkan/descriptor/DescriptorSetLayout.hpp"
#include "render/vulkan/material/GameMaterial.hpp"
#include "render/vulkan/memory/Allocator.hpp"
#include "render/vulkan/memory/Buffer.hpp"
#include "render/vulkan/pipeline/GraphicsPipeline.hpp"
#include "render/vulkan/pipeline/PipelineLayout.hpp"
#include "render/vulkan/pipeline/ShaderCache.hpp"
#include "render/vulkan/rendering/MaterialBinding.hpp"
#include "render/vulkan/rendering/MeshDrawOrder.hpp"
#include "render/vulkan/rendering/MeshPartTextures.hpp"
#include "render/vulkan/rendering/ShadowPlan.hpp"
#include "render/vulkan/rendering/StaticMeshConstants.hpp"
#include "render/vulkan/rendering/StaticMeshDrawData.hpp"
#include "render/vulkan/rendering/World3DFormat.hpp"

namespace aylo::render::vulkan::rendering {

/// @brief A static mesh uploaded to the GPU: its buffers and parts.
struct GpuStaticMesh {
    memory::Buffer vertices;                                   ///< Its StaticMeshVertex values.
    contract::renderer::StaticMeshBounds bounds;               ///< The box its vertices fit in.
    std::vector<contract::renderer::JointBounds> jointBounds;  ///< Their boxes by joint; empty: a rigid mesh.
    memory::Buffer indices;                                    ///< Its indices, 32-bit.
    std::vector<contract::renderer::StaticMeshPart> parts;     ///< Its runs of indices and their materials.
    std::optional<memory::Buffer> tangents;                    ///< Its tangents; none: the pass's defaults.
    std::optional<memory::Buffer> colors;                      ///< Its vertex colours; none: the pass's defaults.
    std::optional<memory::Buffer> uv2;                         ///< Its second texture coordinates; none: defaults.
    std::optional<memory::Buffer> joints;                      ///< Its skin's joints per vertex; none: a rigid mesh.
    std::optional<memory::Buffer> weights;                     ///< Their weights, with `joints`.
    /// Each part's set 1 (its textures), made the first time the part is drawn.
    mutable std::vector<std::unique_ptr<MeshPartTextures>> partTextures;
};

/// @brief The set of the frame's mesh draws (StaticMeshDrawData), in the static mesh pipelines' layout only.
inline constexpr std::uint32_t kMeshDrawSet = 3;
/// @brief The binding of the storage buffer of mesh draws in kMeshDrawSet.
inline constexpr std::uint32_t kMeshDrawBinding = 0;
/// @brief The binding of the storage buffer of the frame's lights (LightData.hpp) in kMeshDrawSet.
inline constexpr std::uint32_t kLightsBinding = 1;
/// @brief The binding of the storage buffer of the frame's shadow maps (ShadowTile) in kMeshDrawSet.
inline constexpr std::uint32_t kShadowTilesBinding = 2;
/// @brief The binding of the shadow atlas in kMeshDrawSet.
inline constexpr std::uint32_t kShadowAtlasBinding = 3;
/// @brief Binding of set 3 holding the sky's reflection, prefiltered for roughness in its mips (EnvironmentMaps).
inline constexpr std::uint32_t kSkySpecularBinding = 4;
/// @brief Binding of set 3 holding the sky's irradiance.
inline constexpr std::uint32_t kSkyDiffuseBinding = 5;
/// @brief The binding of the storage buffer of the frame's joint matrices in kMeshDrawSet.
inline constexpr std::uint32_t kJointsBinding = 6;
/// @brief The binding of the storage buffer of the calls' instances in kMeshDrawSet: which draw each one is.
inline constexpr std::uint32_t kInstancesBinding = 7;
/// @brief The binding of the storage buffer of the pictures' light clusters (LightClusters) in kMeshDrawSet.
inline constexpr std::uint32_t kLightClustersBinding = 8;
/// @brief Most shadow maps a frame has: the atlas cut in tiles of 512 texels.
inline constexpr std::uint32_t kMaxShadowTiles = 64;

/// @brief Draws static meshes in the 3D world: indexed triangles, with the depth test, each part with its material.
///
/// @details Owns the built-in pipelines (shaders/staticmesh.vert, staticmesh.frag and staticmesh_lit.frag: the shaders
/// ABI's mesh stages with no game code), one per lighting, culling (the part's doubleSided) and blending (its alpha
/// mode) used, built the first time; per frame in flight, the storage buffer of the frame's draws and the buffer of
/// its lights (set 3); and the default vertex data (tangents, colours, second UVs) of meshes without it. upload()
/// writes the frame's draws once; record() draws them, once per picture, the opaque ones first, then the blended ones
/// back to front. Each part is one indexed draw whose push constants are its material and its draw's index, its
/// textures in a set 1 of its own (MeshPartTextures). The meshes themselves live in the renderer (upload()).
/// @warning Destroy it before the Device and the Allocator.
class AYLO_RENDER_VULKAN_API StaticMeshPass {
  public:
    /// @brief One part of a mesh to draw this frame, found in the renderer's table.
    struct Draw {
        const GpuStaticMesh* mesh = nullptr;  ///< What to draw.
        std::uint32_t part{0};                ///< Which of its parts.
        glm::mat4 world{1.0F};                ///< Where.
        glm::vec4 color{1.0F};                ///< The tint.
        MaterialBinding material;             ///< Its game material for ShaderTarget::kMesh; a null pipeline: none.
        contract::renderer::ShaderInstanceValues instanceValues{};  ///< Its material's instance values.
        bool castShadows{true};                                     ///< Whether it is drawn into the shadow maps.
        bool receiveShadows{true};                                  ///< Whether shadows fall on it.
        std::uint32_t firstJoint{0};  ///< Its joint matrices in upload()'s joints; with jointCount 0, a rigid draw.
        std::uint32_t jointCount{0};  ///< How many; 0 when the mesh has no skin or the draw gave none.
        /// Its box in the world, out of which it is not drawn; none: always drawn.
        std::optional<contract::renderer::StaticMeshBounds> box;
        std::uint32_t layer{0};  ///< Which pass of its model it is (MeshDrawKey::layer).
    };

    /// @brief What a picture took to draw.
    struct Drawn {
        std::uint32_t parts{0};      ///< Parts of models drawn.
        std::uint32_t calls{0};      ///< Draw calls, each of one part and material, for one model or more.
        std::uint64_t triangles{0};  ///< Their triangles.
    };

    /// @brief What the parts' textures are found and allocated with.
    struct PartTextureSource {
        descriptor::DescriptorAllocator* descriptors = nullptr;   ///< Allocates the parts' sets; outlives the meshes.
        const descriptor::DescriptorSetLayout* layout = nullptr;  ///< Set 1 of the static mesh layout.
        material::GameMaterial::TextureFinder findTexture;        ///< How a texture is sampled, if it exists.
        contract::renderer::TextureId fallback;                   ///< What a missing texture is drawn as: white.
        std::size_t framesInFlight{0};                            ///< Sets per part.
    };

    /// @param layout The static mesh layout (sets 0 to 3); must outlive the pass.
    /// @param drawSetLayout The layout of kMeshDrawSet: the draws and the lights; must outlive the pass.
    /// @param format What the 3D world is drawn into.
    /// @throws vk::SystemError If the descriptor pool or a buffer cannot be created.
    /// @param shadowAtlas The shadow atlas the lit shaders read (set 3, binding 3), with @p sampler.
    /// @param fallback What the shadow pass binds there instead: an image it does not write (a white pixel).
    StaticMeshPass(const core::Device& device, const memory::Allocator& allocator, pipeline::ShaderCache& shaders,
                   const pipeline::PipelineLayout& layout, const descriptor::DescriptorSetLayout& drawSetLayout,
                   const World3DFormat& format, const vk::raii::PipelineCache* cache, std::size_t framesInFlight,
                   vk::ImageView shadowAtlas, vk::ImageView fallback, vk::Sampler sampler);
    ~StaticMeshPass() = default;
    StaticMeshPass(const StaticMeshPass&) = delete;
    StaticMeshPass& operator=(const StaticMeshPass&) = delete;
    StaticMeshPass(StaticMeshPass&&) = delete;
    StaticMeshPass& operator=(StaticMeshPass&&) = delete;

    /// @return The pipeline of a game shader's ShaderTarget::kMesh variant (a `#pragma mesh` shader): the static mesh
    /// vertices drawn into @p format as @p state says (culling, blending, depth, depth bias).
    [[nodiscard]] static pipeline::GraphicsPipeline createMaterialPipeline(
        const core::Device& device, const vk::raii::ShaderModule& vertex, const vk::raii::ShaderModule& fragment,
        const pipeline::PipelineLayout& layout, const World3DFormat& format, const vk::raii::PipelineCache* cache,
        const contract::renderer::RenderState& state);

    /// @return @p desc uploaded into new buffers, written once (host-visible memory, like the other passes'), with its
    /// bounds; its tangents, colours and second UVs only if it has them.
    /// @throws std::invalid_argument If an index or a part goes past the vertices or the indices, or a list of vertex
    /// data is neither empty nor as long as the vertices.
    /// @throws vk::SystemError If a buffer cannot be created.
    [[nodiscard]] static GpuStaticMesh upload(const memory::Allocator& allocator,
                                              const contract::renderer::StaticMeshDesc& desc);

    /// @brief Writes @p draws into frame @p frameIndex's buffer of mesh draws, and @p joints, the joint matrices of
    /// the skinned ones (Draw::firstJoint), into its buffer of joints, both grown if needed, and keeps the draws for
    /// record(). Once per frame, after that frame's fence was waited for.
    /// @throws vk::SystemError If a bigger buffer cannot be created.
    void upload(std::size_t frameIndex, std::span<const Draw> draws, std::span<const glm::mat4> joints = {});

    /// @brief Makes room in frame @p frameIndex for the calls of @p pictures pictures and shadow maps of its draws:
    /// after its upload(), before its set is bound.
    /// @throws vk::SystemError If a bigger buffer cannot be created.
    void reservePictures(std::size_t frameIndex, std::size_t pictures);

    /// @brief Writes the packed lights @p bytes (packLights()) into frame @p frameIndex's buffer of lights, grown if
    /// needed. Once per frame, after that frame's fence was waited for.
    /// @param lit Whether the frame has lights: models without a material are then drawn lit (staticmesh_lit.frag).
    /// @throws vk::SystemError If a bigger buffer cannot be created.
    void uploadLights(std::size_t frameIndex, std::span<const std::byte> bytes, bool lit);

    /// @brief Points frame @p frameIndex's set 3 at the light clusters @p buffer: once, before the frame's first use.
    void setLightClusters(std::size_t frameIndex, const memory::Buffer& buffer);

    /// @return Frame @p frameIndex's set 3, for the pass that sorts its lights (LightClusters::record()).
    [[nodiscard]] vk::DescriptorSet getSet(std::size_t frameIndex) const { return *_frames.at(frameIndex).set; }

    /// @brief Points frame @p frameIndex's set 3 at the sky's maps, read through @p sampler: call it when they are
    /// made again, once the frame's last use of its set is done.
    void setSky(std::size_t frameIndex, vk::ImageView specular, vk::ImageView diffuse, vk::Sampler sampler);

    /// @brief Writes the frame's shadow maps @p tiles (at most kMaxShadowTiles) for the shaders to read.
    void uploadShadows(std::size_t frameIndex, std::span<const ShadowTile> tiles);

    /// @brief Records the draws of the last upload() of @p frameIndex that cast shadows into shadow map @p tile, inside
    /// dynamic rendering with the atlas as depth attachment, @p viewport and @p scissor its tile; the frame's set 0
    /// must hold the tile's view (FrameUniforms::viewProjection). A game material draws with its shadow pipeline (its
    /// vertex(), and its fragment() if it cuts out), none for a blended one or one that says `#pragma shadow off`;
    /// a draw whose box is out of the tile is skipped;
    /// a model without one with the built-in one of its part (cut out for a mask part, none for a blended part).
    void recordShadows(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex, const ShadowTile& tile,
                       const vk::Viewport& viewport, const vk::Rect2D& scissor, const PartTextureSource& textures);

    /// @return A pipeline drawing the static mesh vertices with @p vertex into a shadow map (depth only, the atlas's
    /// format, a depth bias set per light), culling @p cull: with @p fragment when given (a shader that cuts out), else
    /// the empty shadow fragment stage.
    [[nodiscard]] pipeline::GraphicsPipeline createShadowPipeline(const vk::raii::ShaderModule& vertex,
                                                                  const vk::raii::ShaderModule* fragment,
                                                                  contract::renderer::CullMode cull) const;

    /// @brief Records the draws of the last upload() of @p frameIndex inside dynamic rendering with a depth
    /// attachment; the frame's set 0 (the 3D view) must be bound. A draw with a game material is drawn with its
    /// pipeline and set 2, the others with the built-in one of their part. The opaque draws go first, then the blended
    /// ones back to front from @p viewpoint, without those out of its frustum (orderMeshDraws()).
    Drawn record(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex, const vk::Viewport& viewport,
                 const vk::Rect2D& scissor, const MeshViewpoint& viewpoint, const PartTextureSource& textures);

  private:
    /// @brief What one frame in flight draws.
    struct Frame {
        std::optional<memory::Buffer> buffer;        ///< Its StaticMeshDrawData; none until a frame draws a mesh.
        std::optional<memory::Buffer> lights;        ///< Its lights (LightData.hpp), made with the pass.
        bool lit{false};                             ///< Whether it has lights: the built-in material is lit.
        vk::raii::DescriptorSet set{nullptr};        ///< kMeshDrawSet, pointing at buffer.
        vk::raii::DescriptorSet shadowSet{nullptr};  ///< The same, the atlas replaced: for the shadow pass.
        std::optional<memory::Buffer> shadowTiles;   ///< Its ShadowTile, kMaxShadowTiles of them.
        std::optional<memory::Buffer> joints;        ///< Its joint matrices; one identity until a frame has more.
        std::vector<Draw> draws;                     ///< The draws of its last upload().
        std::vector<MeshDrawKey> keys;               ///< What each draw binds and where it is, to order them.
        MeshDrawOrder order;                         ///< Their order, of its last upload().
        std::optional<memory::Buffer> instances;     ///< The draws of each call recorded, one picture after another.
        std::size_t instanceCount{0};                ///< How many of them are written.
    };

    /// @brief Default vertex data, for meshes without their own: one buffer of the tangents, then the colours, the
    /// second UVs, the joints (0) and the weights ((1, 0, 0, 0)) of `capacity` vertices. Grown by replacing it; the old
    /// ones stay until the pass goes, as frames in flight may still read them.
    struct Defaults {
        std::optional<memory::Buffer> buffer;  ///< The current one.
        std::uint32_t capacity{0};             ///< Vertices it covers.
        std::vector<memory::Buffer> retired;   ///< The smaller ones before it.
    };

    /// @return The built-in pipeline for a part, @p lit or not, culling its back faces unless @p doubleSided, blended
    /// if @p blended; built the first time.
    const pipeline::GraphicsPipeline& builtInPipeline(bool lit, bool doubleSided, bool blended);

    /// @return The pipeline that draws @p draw in a picture: its game material's, or the built-in one of its part.
    const pipeline::GraphicsPipeline& pipelineOf(const Draw& draw, bool lit);

    /// @brief Records the calls of _batches, whose draws are in _instances, into frame @p frameIndex's set @p set, each
    /// with the pipeline @p findPipeline gives its draws: none are drawn for a null one.
    Drawn recordBatches(const vk::raii::CommandBuffer& commandBuffer, std::size_t frameIndex, vk::DescriptorSet set,
                        const PartTextureSource& textures,
                        const std::function<const pipeline::GraphicsPipeline*(const Draw&)>& findPipeline);

    /// @return The built-in shadow pipeline of a part: cut out by its alpha if @p cutout, culling @p cull.
    const pipeline::GraphicsPipeline& builtInShadowPipeline(bool cutout, contract::renderer::CullMode cull);

    /// @return Set 1 of @p draw's part for frame @p frameIndex: its textures, made the first time.
    [[nodiscard]] vk::DescriptorSet partTexturesOf(const Draw& draw, std::size_t frameIndex,
                                                   const PartTextureSource& textures) const;

    /// @return What draws @p draw (of part @p part) into a shadow map; nullptr if it casts none.
    const pipeline::GraphicsPipeline* shadowPipelineOf(const Draw& draw,
                                                       const contract::renderer::StaticMeshPart& part);

    /// @brief Writes @p joints into @p frame's buffer of joint matrices, grown if needed; nothing when it is empty.
    void uploadJoints(Frame& frame, std::span<const glm::mat4> joints);

    /// @brief Points binding @p binding of both of @p frame's sets at @p buffer.
    void writeBuffer(Frame& frame, std::uint32_t binding, const memory::Buffer& buffer) const;

    /// @brief Makes the default vertex data cover @p vertices.
    void ensureDefaults(std::uint32_t vertices);

    /// @brief Binds @p mesh's vertex and index buffers, its missing data from the defaults.
    void bindMesh(const vk::raii::CommandBuffer& commandBuffer, const GpuStaticMesh& mesh);

    const core::Device* _device;              ///< Builds the built-in pipelines.
    const memory::Allocator* _allocator;      ///< Allocates the buffers of draws.
    pipeline::ShaderCache* _shaders;          ///< The built-in shaders.
    const pipeline::PipelineLayout* _layout;  ///< The static mesh layout.
    World3DFormat _format;                    ///< What the pipelines draw into.
    const vk::raii::PipelineCache* _cache;    ///< Speeds up building them.
    /// The built-in pipelines, by lit, doubleSided and blended (builtInPipeline()).
    std::array<std::optional<pipeline::GraphicsPipeline>, 8> _builtIn;
    /// The built-in shadow pipelines, by cut out and culled faces (builtInShadowPipeline()).
    std::array<std::optional<pipeline::GraphicsPipeline>, 6> _builtInShadows;
    descriptor::DescriptorPool _pool;          ///< The frames' sets; declared before them.
    std::vector<Frame> _frames;                ///< One per frame in flight.
    Defaults _defaults;                        ///< Vertex data of meshes without their own.
    std::vector<StaticMeshDrawData> _staging;  ///< The draws of an upload(), reused.
    std::vector<std::uint32_t> _instances;     ///< The draws of a picture's calls, reused.
    std::vector<MeshBatch> _batches;           ///< A picture's calls, reused.
};

}  // namespace aylo::render::vulkan::rendering
