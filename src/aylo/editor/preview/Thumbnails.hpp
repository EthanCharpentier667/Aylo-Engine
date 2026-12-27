/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Thumbnails
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/Export.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/preview/ModelFile.hpp"
#include "editor/preview/Subject.hpp"
#include "plugins/graphics/ImageDecoding.hpp"
#include "plugins/shader/Material.hpp"

namespace aylo::editor::preview {

/// @brief The small pictures of the assets the Assets panel shows in place of their icons: images, models, materials,
/// shaders and capsules.
/// @details The panel asks for the files on screen (find()), and update() makes the missing and outdated ones, one at
/// a time so the editor stays smooth: images and models are read and decoded by another thread, straight from their
/// file, so the game does not load what is only looked at; materials, shaders and capsules are those of the game. A
/// picture is made again when its file, its material or its capsule changes, the old one shown meanwhile. The least
/// recently shown ones are forgotten past kMostKept.
class AYLO_EDITOR_API Thumbnails {
  public:
    static constexpr std::uint32_t kSide = 160;    ///< The side of a picture, in pixels.
    static constexpr std::size_t kMostKept = 256;  ///< How many are kept.

    /// @brief What is known of a file's picture.
    struct Thumbnail {
        contract::renderer::TextureId texture;  ///< Its picture; a default one: none (yet), show the icon.
        glm::uvec2 size{0};                     ///< Its size, in pixels.
        std::string error;                      ///< Why the file could not be read; empty: it was.
    };

    Thumbnails() = default;
    ~Thumbnails() = default;
    Thumbnails(const Thumbnails& other) = delete;
    Thumbnails& operator=(const Thumbnails& other) = delete;
    Thumbnails(Thumbnails&& other) = delete;
    Thumbnails& operator=(Thumbnails&& other) = delete;

    /// @return Whether files of @p kind have a picture; the others keep their icon.
    [[nodiscard]] static bool hasPicture(panels::AssetKind kind) noexcept;

    /// @brief Says the file @p path of the assets, of @p kind (hasPicture()) and last written at @p written, is on
    /// screen this frame. @return What is known of its picture now.
    const Thumbnail& find(const std::string& path, panels::AssetKind kind, std::filesystem::file_time_type written);

    /// @brief Goes on with the picture being made, or starts one of those find() was asked for since the last call.
    /// Once a frame, between beginFrame() and endFrame().
    /// @param assets The game's assets folder.
    void update(ecs::World& world, const std::filesystem::path& assets, contract::renderer::IRenderer& renderer);

    /// @return How many pictures are kept.
    [[nodiscard]] std::size_t getCount() const noexcept;

  private:
    /// @brief What a picture was made from: another one, and it is out of date.
    struct Stamp {
        std::filesystem::file_time_type written;          ///< When its file was last written.
        contract::renderer::MaterialId material;          ///< Materials, shaders: what the renderer created.
        std::optional<plugins::shader::Material> values;  ///< The same: its values.
        std::vector<std::uint32_t> versions;              ///< Capsules: capsuleVersions().

        [[nodiscard]] bool operator==(const Stamp& other) const = default;
    };

    /// @brief One file.
    struct Entry {
        Thumbnail thumbnail;                                ///< What the panel shows.
        panels::AssetKind kind{panels::AssetKind::kOther};  ///< What it is.
        std::filesystem::file_time_type written;            ///< When it was last written, as of find().
        std::optional<Stamp> made;                          ///< What it was made from; none: never tried.
        std::uint64_t seen{0};                              ///< The last update() it was on screen before.
        std::uint64_t order{0};                             ///< Its place on screen then.
    };

    /// @brief An image or a model read by another thread.
    struct ReadFile {
        std::optional<plugins::graphics::DecodedImage> image;  ///< The image.
        glm::uvec2 imageSize{0};                               ///< Its size in the file.
        std::optional<ModelFile> model;                        ///< The model.
        std::string error;                                     ///< Why it could not be read.
    };

    /// @brief The picture being made.
    struct Job {
        std::string path;                           ///< Its file.
        Stamp stamp;                                ///< What it is made from.
        std::optional<std::future<ReadFile>> read;  ///< Images, models: the file being read.
        std::uint32_t waited{0};                    ///< How many updates it waited for the game's assets.
    };

    /// @brief A model drawn in a picture, freed once the frame that shows it is over.
    struct Retired {
        GpuModel model;          ///< The model.
        std::uint64_t until{0};  ///< The update that frees it.
    };

    /// @return What the picture of @p path would be made from now.
    [[nodiscard]] static Stamp stampOf(const ecs::World& world, const std::string& path, const Entry& entry);

    /// @return The file whose picture to make next: the first on screen that has none or an outdated one; null if all
    /// have theirs.
    [[nodiscard]] std::unordered_map<std::string, Entry>::iterator nextOf(const ecs::World& world,
                                                                          contract::renderer::IRenderer& renderer);

    /// @brief Starts the job of @p path.
    void start(const std::string& path, const Entry& entry, Stamp stamp, const std::filesystem::path& assets);

    /// @return The image or the model @p path of @p assets, or why it could not be read. Called by another thread.
    [[nodiscard]] static ReadFile readFile(const std::string& path, panels::AssetKind kind,
                                           const std::filesystem::path& assets);

    /// @brief Goes on with @p job, the picture of @p entry. @return Whether it is over.
    [[nodiscard]] bool advance(Job& job, ecs::World& world, Entry& entry, contract::renderer::IRenderer& renderer);

    /// @brief Shows what was read for @p entry.
    void show(Entry& entry, ReadFile read, contract::renderer::IRenderer& renderer);

    /// @brief Draws @p subject as the picture of @p entry.
    static void draw(Entry& entry, const Subject& subject, contract::renderer::IRenderer& renderer);

    /// @brief Removes the picture of @p entry.
    static void clear(Entry& entry, contract::renderer::IRenderer& renderer);

    /// @brief Forgets the least recently shown pictures past kMostKept, and the models no longer drawn.
    void tidy(contract::renderer::IRenderer& renderer);

    std::unordered_map<std::string, Entry> _entries;       ///< By path in the assets.
    std::optional<Job> _job;                               ///< The picture being made; none: none is.
    std::vector<Retired> _retired;                         ///< The models drawn lately.
    std::optional<contract::renderer::TextureId> _square;  ///< What 2D materials are shown on (makeSquare()).
    std::uint64_t _update{1};                              ///< Counts the updates.
    std::uint64_t _order{0};                               ///< Counts the calls of find() since the last one.
};

}  // namespace aylo::editor::preview
