/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** World3D
*/

#pragma once

#include <raylib.h>

#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <span>
#include <vector>

#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "backend/raylib/renderer/TextureTable.hpp"
#include "backend/raylib/renderer/draw/InstanceShader.hpp"
#include "backend/raylib/renderer/draw/SkinShader.hpp"

namespace aylo::backend::raylib::renderer::draw {

/// @brief The 3D world of the raylib renderer: its static meshes, and the frame's view, lines and mesh draws.
///
/// @details raylib draws at once, while the contract asks for the 3D world under the 2D one, whenever in the frame its
/// draws come: they are kept, and draw() draws them all with the depth test, in the 3D view's letterboxed viewport,
/// before the first 2D view of the frame (the RaylibRenderer calls it then), and once more at the end of the frame for
/// what came later (the physics debug view's lines, drawn then over the 2D world). Meshes are unlit, as in Vulkan:
/// each part's base colour times its texture times the draw's colour. A skinned mesh is drawn in the pose of its draw's
/// joint matrices by the SkinShader; the models that follow each other with one mesh and one colour are drawn by one
/// call per part (instanceRunOf(), InstanceShader).
class World3D {
  public:
    World3D() = default;
    /// @brief Frees the meshes left, if the window (and its OpenGL context) is still open.
    ~World3D();
    World3D(const World3D&) = delete;
    World3D& operator=(const World3D&) = delete;
    World3D(World3D&&) = delete;
    World3D& operator=(World3D&&) = delete;

    /// @brief Uploads a model: one raylib mesh per part, without indices (raylib's are 16 bits), with its skin if it
    /// has one.
    /// @throws std::invalid_argument If an index names no vertex, a part goes past the indices, or the joints and
    /// weights are not both empty or both one per vertex.
    [[nodiscard]] contract::renderer::StaticMeshId create(const contract::renderer::StaticMeshDesc& desc);
    /// @brief Frees a model; does nothing for an unknown or destroyed id.
    void destroy(contract::renderer::StaticMeshId id);

    /// @brief Starts a frame: no view, nothing kept.
    void begin();
    /// @brief Sets the frame's view, for a framebuffer of @p framebuffer pixels and a game of @p viewSize.
    void setView(const contract::renderer::View3D& view, glm::vec2 viewSize, glm::uvec2 framebuffer);
    /// @brief Keeps lines for the next draw().
    void add(const contract::renderer::Lines3D& lines);
    /// @brief Keeps a mesh draw for the next draw().
    void add(const contract::renderer::StaticMeshDraw& draw);
    /// @brief Draws what was kept since the last call, then forgets it; nothing without a view. Called outside the 2D
    /// camera and its clip.
    void draw(const TextureTable& textures, glm::uvec2 framebuffer);

  private:
    /// @brief A part of a model, uploaded.
    struct Part {
        ::Mesh mesh{};                            ///< Its triangles, unindexed.
        contract::renderer::Color baseColor;      ///< Its colour.
        contract::renderer::TextureId texture;    ///< Its texture; none: white.
        std::optional<SkinShader::Buffers> skin;  ///< Its joints and weights; none: a rigid part.
    };
    /// @brief A model, uploaded.
    struct Model {
        std::vector<Part> parts;                                   ///< Its parts, those with triangles.
        contract::renderer::StaticMeshBounds bounds;               ///< The box its vertices fit in.
        std::vector<contract::renderer::JointBounds> jointBounds;  ///< Their boxes by joint; empty: a rigid model.
    };
    /// @brief A segment, already in the world.
    struct Segment {
        glm::vec3 from;                   ///< Where it starts.
        glm::vec3 to;                     ///< Where it ends.
        contract::renderer::Color color;  ///< Its colour.
    };

    /// @return The model of @p id, or nullptr for an unknown or destroyed one.
    [[nodiscard]] const Model* find(contract::renderer::StaticMeshId id) const;
    /// @return The triangles of @p part of @p desc, uploaded, with their skin if the shader can draw it.
    [[nodiscard]] Part upload(const contract::renderer::StaticMeshDesc& desc,
                              const contract::renderer::StaticMeshPart& part);
    /// @brief Frees @p parts.
    static void release(const std::vector<Part>& parts);
    /// @brief Draws the kept meshes, those whose box the view shows.
    void drawMeshes(const TextureTable& textures);
    /// @brief Fills _transforms with where the draws of @p run, all of @p model, are, but for those @p frustum does not
    /// see.
    void placeSeen(const Model& model, std::span<const contract::renderer::StaticMeshDraw> run,
                   const contract::renderer::Frustum3D& frustum);
    /// @brief Draws @p model at each of _transforms, with the colour and the pose of @p draw.
    void drawPlaced(const Model& model, const contract::renderer::StaticMeshDraw& draw, const TextureTable& textures);

    std::vector<std::optional<Model>> _meshes;               ///< By StaticMeshId::index; empty: a free slot.
    std::vector<std::uint32_t> _generations;                 ///< By StaticMeshId::index.
    std::vector<std::uint32_t> _freeSlots;                   ///< Slots to reuse.
    std::optional<contract::renderer::CameraView3D> _view;   ///< The frame's view; none: no 3D world.
    std::vector<Segment> _segments;                          ///< Kept since the last draw().
    std::vector<contract::renderer::StaticMeshDraw> _draws;  ///< Kept since the last draw().
    std::optional<::Material> _material;                     ///< raylib's default material, made on first use.
    std::vector<::Matrix> _transforms;                       ///< The places of the models of a call, reused.
    InstanceShader _instanceShader;                          ///< Draws a model many times in one call.
    SkinShader _skinShader;                                  ///< Draws the skinned parts.
};

}  // namespace aylo::backend::raylib::renderer::draw
