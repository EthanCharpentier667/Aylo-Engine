/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetPreview
*/

#pragma once

#include <cstddef>
#include <filesystem>
#include <future>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/Export.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/preview/ModelFile.hpp"
#include "editor/preview/Subject.hpp"
#include "plugins/graphics/ImageDecoding.hpp"

namespace aylo::editor::preview {

/// @brief The picture of the asset the Inspector shows: as a thumbnail's (Thumbnails), but as big as the panel wants,
/// turned with the mouse, and drawn every frame, so a material shows its edits at once and a shader its animation.
/// @details The panel says what it shows and how big (show()), and draws getTexture(); update() then draws it, from
/// the next frame on. What it holds is freed when it shows something else, or nothing.
class AYLO_EDITOR_API AssetPreview {
  public:
    /// @brief What a file is, in words, once it is read.
    struct Facts {
        glm::uvec2 imageSize{0};                      ///< Images: the size of the file, in pixels.
        bool isHdr{false};                            ///< Images: whether its colours may exceed 1.
        std::size_t vertices{0};                      ///< Models: its vertices.
        std::size_t triangles{0};                     ///< Models: its triangles.
        std::size_t parts{0};                         ///< Models: its parts, one per material.
        std::size_t bones{0};                         ///< Models: the bones that move it.
        contract::renderer::StaticMeshBounds bounds;  ///< Models: the box it fits in, in world units.
    };

    AssetPreview() = default;
    ~AssetPreview() = default;
    AssetPreview(const AssetPreview& other) = delete;
    AssetPreview& operator=(const AssetPreview& other) = delete;
    AssetPreview(AssetPreview&& other) = delete;
    AssetPreview& operator=(AssetPreview&& other) = delete;

    /// @brief Says the file @p path of the assets, of @p kind (Thumbnails::hasPicture()) and last written at
    /// @p written, is shown this frame, @p size pixels big. Another file is seen from the front again.
    void show(const std::string& path, panels::AssetKind kind, std::filesystem::file_time_type written,
              glm::uvec2 size);

    /// @brief Turns around what is shown by a mouse move of @p pixels.
    void turn(glm::vec2 pixels);

    /// @brief Comes closer (@p wheel above 0) or goes back.
    void zoom(float wheel);

    /// @brief Shows the 3D materials on @p shape, from the next update() on.
    void setShape(MaterialShape shape) noexcept;

    /// @return What the 3D materials are shown on.
    [[nodiscard]] MaterialShape getShape() const noexcept;

    /// @brief Goes back to where it is first seen from.
    void resetView();

    /// @brief Draws what show() asked for since the last call, or frees everything if it did not. Once a frame, between
    /// beginFrame() and endFrame().
    /// @param assets The game's assets folder.
    void update(ecs::World& world, const std::filesystem::path& assets, contract::renderer::IRenderer& renderer);

    /// @return The picture; a default id while there is none.
    [[nodiscard]] contract::renderer::TextureId getTexture() const noexcept;

    /// @return The size to show it at, in pixels: what show() asked for, or the image's own.
    [[nodiscard]] glm::uvec2 getSize() const noexcept;

    /// @return Whether it is a 3D picture, which turn() turns.
    [[nodiscard]] bool isIn3D() const noexcept;

    /// @return Whether show()'s file is still being read, or what it shows still loads.
    [[nodiscard]] bool isLoading() const noexcept;

    /// @return Why there is no picture; empty while there is one, or nothing to say.
    [[nodiscard]] const std::string& getError() const noexcept;

    /// @return What the file is; nothing until it is read, or for a kind it says nothing of.
    [[nodiscard]] const std::optional<Facts>& getFacts() const noexcept;

    /// @return From where it is seen.
    [[nodiscard]] const Orbit& getOrbit() const noexcept;

  private:
    /// @brief What show() asks for.
    struct Request {
        std::string path;                                   ///< The file.
        panels::AssetKind kind{panels::AssetKind::kOther};  ///< What it is.
        std::filesystem::file_time_type written;            ///< When it was last written.
        glm::uvec2 size{0};                                 ///< How big its picture is.
    };

    /// @brief An image or a model read by another thread.
    struct ReadFile {
        std::optional<plugins::graphics::DecodedImage> image;  ///< The image.
        std::optional<ModelFile> model;                        ///< The model.
        Facts facts;                                           ///< What it is.
        std::string error;                                     ///< Why it could not be read.
    };

    /// @return The image or the model @p path of @p assets, or why it could not be read. Called by another thread.
    [[nodiscard]] static ReadFile readFile(const std::string& path, panels::AssetKind kind,
                                           const std::filesystem::path& assets);

    /// @brief Takes what was read, once it is.
    void take(contract::renderer::IRenderer& renderer);

    /// @return What to draw of the file @p shown.
    [[nodiscard]] Subject subjectOf(const Request& shown, ecs::World& world, contract::renderer::IRenderer& renderer);

    /// @brief Frees everything of the file shown.
    void clear(contract::renderer::IRenderer& renderer);

    std::optional<Request> _asked;                         ///< From show(), since the last update().
    std::optional<Request> _shown;                         ///< What is shown.
    std::optional<std::future<ReadFile>> _read;            ///< Images, models: the file being read.
    std::vector<std::future<ReadFile>> _dropped;           ///< Those no longer wanted, let to end.
    std::optional<GpuModel> _model;                        ///< The model shown.
    contract::renderer::TextureId _texture;                ///< The picture, or the image itself.
    glm::uvec2 _size{0};                                   ///< The size to show it at.
    std::string _error;                                    ///< Why there is none.
    std::optional<Facts> _facts;                           ///< What the file is.
    bool _in3D{false};                                     ///< Whether it is a 3D picture.
    bool _loading{false};                                  ///< Whether what it shows still loads.
    MaterialShape _shape{MaterialShape::kSphere};          ///< What a 3D material is shown on.
    Orbit _orbit;                                          ///< From where it is seen.
    std::optional<contract::renderer::TextureId> _square;  ///< What 2D materials are shown on (makeSquare()).
};

}  // namespace aylo::editor::preview
