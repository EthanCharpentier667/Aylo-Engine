/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Subject
*/

#pragma once

#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <string>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "aylo/contract/renderer/drawing/Sprite.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/Export.hpp"
#include "editor/preview/ModelFile.hpp"

/// @file What a picture of an asset shows (Subject), whatever the asset, and the picture made of it: what the Assets
/// panel's thumbnails and the Inspector's preview share.
namespace aylo::editor::preview {

/// @brief Whether a subject can be shown.
enum class SubjectState : std::uint8_t {
    kReady,    ///< It can.
    kLoading,  ///< Not all of it is loaded yet; what is can be shown.
    kEmpty,    ///< There is nothing to see in it: a scene without a model, a shader of screen effects.
    kFailed,   ///< It could not be read; Subject::error says why.
};

/// @brief What a picture shows: models with the box they fit in, or, without any, sprites and shapes with their area.
struct Subject {
    SubjectState state{SubjectState::kEmpty};              ///< Whether it can be shown.
    std::string error;                                     ///< Why it failed.
    std::vector<contract::renderer::PictureModel> models;  ///< The models.
    glm::vec3 min{0.0F};                                   ///< The smallest corner of their box.
    glm::vec3 max{0.0F};                                   ///< The largest.
    std::vector<contract::renderer::Sprite> sprites;       ///< The sprites, when there is no model.
    std::vector<contract::renderer::Shape> shapes;         ///< The shapes, the same.
    glm::vec2 areaMin{0.0F};                               ///< The top-left corner of what they cover.
    glm::vec2 areaMax{0.0F};                               ///< The bottom-right one.
};

/// @brief What a 3D material is shown on.
enum class MaterialShape : std::uint8_t {
    kSphere,
    kCube,
    kPlane,
};

/// @brief From where a subject is seen, around its middle.
struct Orbit {
    float yaw{0.6F};     ///< Radians around the vertical axis; 0 sees its front, the +Z side.
    float pitch{-0.4F};  ///< Radians; below 0: from above.
    float zoom{1.0F};    ///< 1: all of it fits; 2: twice as close.
};

/// @return The path the material of the shader @p path is known by in the game's MaterialAssets: a shader is shown
/// through one with its default values, that no file has.
[[nodiscard]] AYLO_EDITOR_API std::string shaderMaterialName(const std::string& path);

/// @brief Loads the material file @p path in the game's MaterialAssets if it is not there.
/// @return Why it could not be read; empty if it was.
[[nodiscard]] AYLO_EDITOR_API std::string ensureMaterial(ecs::World& world, const std::string& path);

/// @brief Loads the shader file @p path in the game's ShaderAssets, and makes its material (shaderMaterialName()), if
/// they are not there. @return Why it could not be read or compiled; empty if it was.
[[nodiscard]] AYLO_EDITOR_API std::string ensureShader(ecs::World& world, const std::string& path);

/// @return The material known by @p name, on @p shape if its shader draws models, else on a flat square of @p square
/// (makeSquare()).
[[nodiscard]] AYLO_EDITOR_API Subject materialSubject(ecs::World& world, const std::string& name, MaterialShape shape,
                                                      contract::renderer::TextureId square);

/// @return What the capsule file @p path shows, its nested capsules included: its models, or else its sprites and
/// shapes. Its texts and its interface are left out.
[[nodiscard]] AYLO_EDITOR_API Subject capsuleSubject(ecs::World& world, const std::string& path);

/// @return The version of the capsule @p path and of each it nests: another list, and its picture is out of date.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::uint32_t> capsuleVersions(const ecs::World& world,
                                                                         const std::string& path);

/// @return The model @p model.
[[nodiscard]] AYLO_EDITOR_API Subject modelSubject(const GpuModel& model);

/// @return A texture of a white rounded square, transparent around it, for the 2D materials.
[[nodiscard]] AYLO_EDITOR_API contract::renderer::TextureId makeSquare(contract::renderer::IRenderer& renderer);

/// @return The picture of @p subject, @p size pixels big: the models from @p orbit, with lights that turn with it; the
/// sprites and shapes flat, zoomed as it says.
[[nodiscard]] AYLO_EDITOR_API contract::renderer::Picture makePicture(const Subject& subject, const Orbit& orbit,
                                                                      glm::uvec2 size);

}  // namespace aylo::editor::preview
