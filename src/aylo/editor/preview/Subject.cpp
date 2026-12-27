/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Subject
*/

#include "Subject.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "aylo/contract/renderer/drawing/Sprite.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/math/Rect.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/preview/ModelFile.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/mesh/ModelDraws.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialFile.hpp"
#include "plugins/shader/MaterialInstance.hpp"
#include "plugins/shader/ShaderAssets.hpp"
#include "plugins/shader/ShaderHandles.hpp"
#include "plugins/shape/ShapeDrawing.hpp"
#include "plugins/shape/ShapeRenderer.hpp"
#include "plugins/sprite/SpriteDrawing.hpp"
#include "plugins/sprite/SpriteRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::preview {

namespace {
namespace capsule = plugins::capsule;
namespace cr = contract::renderer;
namespace graphics = plugins::graphics;
namespace mesh = plugins::mesh;
namespace shader = plugins::shader;
namespace shape = plugins::shape;
namespace sprite = plugins::sprite;
namespace transform = plugins::transform;

constexpr float kFieldOfView = 0.6F;   ///< The vertical angle of a picture: narrow, so a model is little deformed.
constexpr float kMargin = 1.08F;       ///< The room left around what a picture shows.
constexpr std::uint32_t kSquare = 64;  ///< The side of the square a 2D material is shown on, in pixels.
constexpr std::size_t kMaxDepth = 16;  ///< How deep capsules nested in one another are looked into.
constexpr cr::Color kBackground{0.018F, 0.02F, 0.025F, 1.0F};  ///< Behind everything: a little over the panels'.

/// @brief What a capsule shows, gathered node by node.
struct Gathering {
    ecs::World* world;                                         ///< The game's world: its assets.
    const capsule::Capsules* capsules;                         ///< The capsules a node may nest.
    Subject subject;                                           ///< What was found.
    std::vector<std::pair<std::int32_t, cr::Sprite>> sprites;  ///< The sprites, by layer.
    std::vector<std::pair<std::int32_t, cr::Shape>> shapes;    ///< The shapes, by layer.
    bool any3D{false};                                         ///< Whether a model was found.
    bool any2D{false};                                         ///< Whether a sprite or a shape was.
};

/// @brief Where a node is, in both worlds.
struct Placement {
    transform::GlobalTransform3D in3D;  ///< In the 3D one.
    transform::GlobalTransform2D in2D;  ///< In the 2D one.
};

/// @brief The values of the nodes that make one entity, the first that has a component giving it: the node that nests a
/// capsule, then the root of that capsule.
using Values = std::vector<const capsule::ComponentValues*>;

/// @return The component @p T the first of @p values that has one gives, or null.
template <ecs::Component T>
const T* valueOf(const Values& values, const ecs::Components& components) {
    for (const capsule::ComponentValues* given : values) {
        if (const T* value = given->get<T>(components)) {
            return value;
        }
    }
    return nullptr;
}

/// @brief Makes the box from @p min to @p max hold @p point; @p first when it held nothing.
template <typename Point>
void grow(Point& min, Point& max, const Point& point, bool first) {
    min = first ? point : glm::min(min, point);
    max = first ? point : glm::max(max, point);
}

/// @brief Makes the box of @p subject hold @p bounds placed by @p world.
void growByModel(Subject& subject, const cr::StaticMeshBounds& bounds, const glm::mat4& world, bool first) {
    for (const float x : {bounds.min.x, bounds.max.x}) {
        for (const float y : {bounds.min.y, bounds.max.y}) {
            for (const float z : {bounds.min.z, bounds.max.z}) {
                grow(subject.min, subject.max, glm::vec3{world * glm::vec4{x, y, z, 1.0F}}, first);
                first = false;
            }
        }
    }
}

/// @brief Makes the area of @p gathering's subject hold the points within @p reach of @p center.
void growByArea(Gathering& gathering, glm::vec2 center, float reach) {
    grow(gathering.subject.areaMin, gathering.subject.areaMax, center - glm::vec2{reach}, !gathering.any2D);
    gathering.any2D = true;
    grow(gathering.subject.areaMin, gathering.subject.areaMax, center + glm::vec2{reach}, false);
}

/// @brief Adds the model @p model, of the entity made of @p values.
void addModel(Gathering& gathering, const mesh::MeshRenderer& model, const Values& values,
              const transform::GlobalTransform3D& place) {
    ecs::Resources& resources = gathering.world->getResources();
    const auto* meshes = resources.get<mesh::MeshAssets>();
    const mesh::MeshAssets::Entry* entry = meshes != nullptr ? meshes->get(model.mesh) : nullptr;
    if (entry == nullptr || entry->state == mesh::MeshState::kFailed) {
        return;
    }
    if (entry->state != mesh::MeshState::kLoaded) {
        gathering.subject.state = SubjectState::kLoading;
        return;
    }
    const glm::mat4 world = transform::toMatrix(place);
    growByModel(gathering.subject, entry->bounds, world, !gathering.any3D);
    gathering.any3D = true;
    std::vector<cr::PictureModel> drawn = mesh::pictureModelsOf(
        resources, model, world, valueOf<shader::MaterialInstance>(values, gathering.world->getComponents()));
    std::ranges::move(drawn, std::back_inserter(gathering.subject.models));
}

/// @brief Adds the sprite @p drawn, of the entity made of @p values.
void addSprite(Gathering& gathering, const sprite::SpriteRenderer& drawn, const Values& values,
               const transform::GlobalTransform2D& place) {
    const ecs::Resources& resources = gathering.world->getResources();
    const auto* textures = resources.get<graphics::TextureAssets>();
    const auto* handles = resources.get<shader::ShaderHandles>();
    if (textures == nullptr || handles == nullptr) {
        return;
    }
    const std::optional<cr::Sprite> made = sprite::toSprite(
        place, drawn, valueOf<shader::MaterialInstance>(values, gathering.world->getComponents()), *textures, *handles);
    if (!made) {
        const graphics::TextureAssets::Entry* texture = textures->get(drawn.texture);
        if (texture != nullptr && texture->state == graphics::AssetState::kQueued) {
            gathering.subject.state = SubjectState::kLoading;
        }
        return;
    }
    // Its middle, from its pivot, turned with it.
    const glm::vec2 size = glm::vec2{made->source.getWidth(), made->source.getHeight()} * made->scale;
    const glm::vec2 middle = (size * 0.5F) - (made->origin * made->scale);
    const float cosine = std::cos(made->rotation);
    const float sine = std::sin(made->rotation);
    growByArea(
        gathering,
        made->position + glm::vec2{(middle.x * cosine) - (middle.y * sine), (middle.x * sine) + (middle.y * cosine)},
        glm::length(size) * 0.5F);
    gathering.sprites.emplace_back(drawn.layer, *made);
}

/// @brief Adds the shape @p drawn.
void addShape(Gathering& gathering, const shape::ShapeRenderer& drawn, const transform::GlobalTransform2D& place) {
    const cr::Shape made = shape::toShape(place, drawn);
    switch (made.kind) {
        case cr::ShapeKind::kRect:
            growByArea(gathering, made.position, glm::length(made.size) * 0.5F);
            break;
        case cr::ShapeKind::kCircle:
        case cr::ShapeKind::kCapsule:
            growByArea(gathering, made.position, std::abs(made.radius) + std::abs(made.halfHeight));
            break;
        case cr::ShapeKind::kLine:
            growByArea(gathering, made.position, std::abs(made.radius));
            growByArea(gathering, made.end, std::abs(made.radius));
            break;
    }
    gathering.shapes.emplace_back(drawn.layer, made);
}

/// @brief Adds what the entity made of @p values shows, at @p parent and its own place. @return Where it is.
Placement addEntity(Gathering& gathering, const Values& values, const Placement& parent) {
    const ecs::Components& components = gathering.world->getComponents();
    Placement place = parent;
    if (const auto* local = valueOf<transform::Transform3D>(values, components)) {
        place.in3D = transform::combine(parent.in3D, *local);
        if (const auto* model = valueOf<mesh::MeshRenderer>(values, components)) {
            addModel(gathering, *model, values, place.in3D);
        }
    }
    if (const auto* local = valueOf<transform::Transform2D>(values, components)) {
        place.in2D = transform::combine(parent.in2D, *local);
        if (const auto* drawn = valueOf<sprite::SpriteRenderer>(values, components)) {
            addSprite(gathering, *drawn, values, place.in2D);
        }
        if (const auto* drawn = valueOf<shape::ShapeRenderer>(values, components)) {
            addShape(gathering, *drawn, place.in2D);
        }
    }
    return place;
}

/// @brief Adds what @p shown shows at @p parent, its root taking @p given over its own values.
/// @return Where its root is.
// NOLINTNEXTLINE(misc-no-recursion): the depth is that of the capsules nested, kMaxDepth at most.
Placement addCapsule(Gathering& gathering, const capsule::Capsule& shown, const Values& given, const Placement& parent,
                     std::size_t depth) {
    std::vector<Placement> places;
    for (const capsule::CapsuleNode& node : shown.getNodes()) {
        const bool isRoot = node.parent == capsule::kNoParent;
        Values values = isRoot ? given : Values{};
        values.push_back(&node.values);
        const Placement& above = isRoot ? parent : places.at(node.parent);
        const capsule::Capsule* nested = node.instance ? gathering.capsules->find(node.instance->id) : nullptr;
        places.push_back(nested != nullptr && depth < kMaxDepth
                             ? addCapsule(gathering, *nested, values, above, depth + 1)
                             : addEntity(gathering, values, above));
    }
    return places.empty() ? parent : places.front();
}

/// @brief Adds the version of @p shown, then those of the capsules it nests, to @p versions.
// NOLINTNEXTLINE(misc-no-recursion): the depth is that of the capsules nested, kMaxDepth at most.
void addVersions(const capsule::Capsules& capsules, const capsule::Capsule& shown, std::size_t depth,
                 std::vector<std::uint32_t>& versions) {
    versions.push_back(shown.getVersion());
    for (const capsule::CapsuleNode& node : shown.getNodes()) {
        const capsule::Capsule* nested = node.instance ? capsules.find(node.instance->id) : nullptr;
        if (nested != nullptr && depth < kMaxDepth) {
            addVersions(capsules, *nested, depth + 1, versions);
        }
    }
}

/// @return The drawings of @p layered, the lowest layer first.
template <typename Drawing>
std::vector<Drawing> inOrder(std::vector<std::pair<std::int32_t, Drawing>> layered) {
    std::ranges::stable_sort(layered, {}, &std::pair<std::int32_t, Drawing>::first);
    std::vector<Drawing> drawings;
    drawings.reserve(layered.size());
    for (auto& [layer, drawing] : layered) {
        drawings.push_back(std::move(drawing));
    }
    return drawings;
}

/// @return A subject that failed because of @p error.
Subject failed(std::string error) {
    Subject subject;
    subject.state = SubjectState::kFailed;
    subject.error = std::move(error);
    return subject;
}

/// @return The engine's mesh @p shape is.
const char* meshOf(MaterialShape shape) {
    switch (shape) {
        case MaterialShape::kCube:
            return "@aylo/cube.mesh";
        case MaterialShape::kPlane:
            return "@aylo/plane.mesh";
        case MaterialShape::kSphere:
            break;
    }
    return "@aylo/sphere.mesh";
}

/// @return The 3D material @p id on the engine's mesh @p shape is.
Subject onMesh(ecs::World& world, core::asset::AssetId id, MaterialShape shape) {
    ecs::Resources& resources = world.getResources();
    auto meshes = resources.getMut<mesh::MeshAssets>();
    Subject subject;
    if (!meshes) {
        return subject;
    }
    const core::asset::AssetId model = meshes->load(meshOf(shape));
    const mesh::MeshAssets::Entry* entry = meshes->get(model);
    if (entry->state != mesh::MeshState::kLoaded) {
        subject.state = entry->state == mesh::MeshState::kFailed ? SubjectState::kEmpty : SubjectState::kLoading;
        return subject;
    }
    subject.state = SubjectState::kReady;
    subject.models =
        mesh::pictureModelsOf(resources, mesh::MeshRenderer{.mesh = model, .material = id}, glm::mat4{1.0F});
    growByModel(subject, entry->bounds, glm::mat4{1.0F}, true);
    return subject;
}

/// @return The lights of a picture: they turn with the camera, so whatever is turned towards it is seen.
std::vector<cr::Light3D> lightsOf(const scene::SceneCamera& camera) {
    const glm::vec3 key = glm::normalize(camera.forward() + (camera.right() * 0.6F) - (camera.up() * 0.8F));
    const glm::vec3 fill = glm::normalize(camera.forward() - (camera.right() * 0.9F) + (camera.up() * 0.2F));
    return {cr::Light3D{.kind = cr::LightKind3D::kDirectional, .direction = key, .intensity = 2.6F},
            cr::Light3D{.kind = cr::LightKind3D::kDirectional,
                        .direction = fill,
                        .color = {0.75F, 0.85F, 1.0F},
                        .intensity = 0.7F}};
}
}  // namespace

std::string shaderMaterialName(const std::string& path) { return std::format("@editor/{}", path); }

std::string ensureMaterial(ecs::World& world, const std::string& path) {
    ecs::Resources& resources = world.getResources();
    auto materials = resources.getMut<shader::MaterialAssets>();
    auto shaders = resources.getMut<shader::ShaderAssets>();
    auto textures = resources.getMut<graphics::TextureAssets>();
    if (!materials || !shaders || !textures || materials->get(core::asset::AssetId::fromPath(path)) != nullptr) {
        return {};
    }
    try {
        static_cast<void>(shader::loadMaterialFile(path, *shaders, *materials, *textures));
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

std::string ensureShader(ecs::World& world, const std::string& path) {
    ecs::Resources& resources = world.getResources();
    auto materials = resources.getMut<shader::MaterialAssets>();
    auto shaders = resources.getMut<shader::ShaderAssets>();
    if (!materials || !shaders) {
        return {};
    }
    const core::asset::AssetId id = shaders->load(path);
    const std::string name = shaderMaterialName(path);
    if (materials->get(core::asset::AssetId::fromPath(name)) == nullptr) {
        static_cast<void>(materials->add(name, shader::Material{.shader = id}));
    }
    return shaders->getEntry(id)->error;
}

Subject materialSubject(ecs::World& world, const std::string& name, MaterialShape shape, cr::TextureId square) {
    const ecs::Resources& resources = world.getResources();
    const auto* materials = resources.get<shader::MaterialAssets>();
    const auto* shaders = resources.get<shader::ShaderAssets>();
    const auto* handles = resources.get<shader::ShaderHandles>();
    const core::asset::AssetId id = core::asset::AssetId::fromPath(name);
    const shader::Material* material = materials != nullptr ? materials->get(id) : nullptr;
    if (material == nullptr || shaders == nullptr || handles == nullptr) {
        return {};
    }
    const shader::ShaderAssets::Entry* source = shaders->getEntry(material->shader);
    const cr::CompiledShader* compiled = shaders->get(material->shader);
    if (compiled == nullptr) {
        return source != nullptr ? failed(source->error) : Subject{};
    }
    const bool in3D = compiled->findVariant(cr::ShaderTarget::kMesh) != nullptr;
    const bool onSprite = compiled->findVariant(cr::ShaderTarget::kSprite) != nullptr;
    const bool onShape = compiled->findVariant(cr::ShaderTarget::kShape) != nullptr;
    if (!in3D && !onSprite && !onShape) {
        return {};
    }
    const shader::ShaderHandles::Material* created = handles->getMaterial(id);
    if (created == nullptr) {
        Subject waiting;
        waiting.state = SubjectState::kLoading;
        return waiting;
    }
    if (in3D) {
        return onMesh(world, id, shape);
    }
    Subject subject;
    subject.state = SubjectState::kReady;
    constexpr auto kSide = static_cast<float>(kSquare);
    subject.areaMin = glm::vec2{kSide * -0.5F};
    subject.areaMax = glm::vec2{kSide * 0.5F};
    if (onSprite) {
        subject.sprites.push_back(cr::Sprite{.texture = square,
                                             .source = {glm::vec2{0.0F}, glm::vec2{kSide}},
                                             .origin = glm::vec2{kSide * 0.5F},
                                             .material = created->material,
                                             .instanceValues = created->instanceDefaults});
    } else {
        subject.shapes.push_back(cr::Shape{.kind = cr::ShapeKind::kRect,
                                           .size = glm::vec2{kSide},
                                           .material = created->material,
                                           .instanceValues = created->instanceDefaults});
    }
    return subject;
}

Subject capsuleSubject(ecs::World& world, const std::string& path) {
    const auto* capsules = world.getResources().get<capsule::Capsules>();
    const capsule::Capsule* shown = capsules != nullptr ? capsules->find(capsule::CapsuleId::fromPath(path)) : nullptr;
    if (shown == nullptr) {
        return {};
    }
    Gathering gathering{.world = &world, .capsules = capsules};
    static_cast<void>(addCapsule(gathering, *shown, {}, {}, 0));
    Subject subject = std::move(gathering.subject);
    if (!gathering.any3D) {
        subject.sprites = inOrder(std::move(gathering.sprites));
        subject.shapes = inOrder(std::move(gathering.shapes));
    }
    if (subject.state != SubjectState::kLoading && (gathering.any3D || gathering.any2D)) {
        subject.state = SubjectState::kReady;
    }
    return subject;
}

std::vector<std::uint32_t> capsuleVersions(const ecs::World& world, const std::string& path) {
    std::vector<std::uint32_t> versions;
    const auto* capsules = world.getResources().get<capsule::Capsules>();
    if (const capsule::Capsule* shown =
            capsules != nullptr ? capsules->find(capsule::CapsuleId::fromPath(path)) : nullptr) {
        addVersions(*capsules, *shown, 0, versions);
    }
    return versions;
}

Subject modelSubject(const GpuModel& model) {
    Subject subject;
    subject.state = SubjectState::kReady;
    subject.models.push_back(cr::PictureModel{.draw = {.mesh = model.mesh}, .partMaterials = {}});
    subject.min = model.bounds.min;
    subject.max = model.bounds.max;
    return subject;
}

cr::TextureId makeSquare(cr::IRenderer& renderer) {
    constexpr float kCorner = 10.0F;
    constexpr float kEdge = 6.0F;  // transparent around it, so an outline has room
    constexpr float kHalf = static_cast<float>(kSquare) * 0.5F;
    constexpr float kOpaque = 255.0F;
    std::vector<std::byte> pixels;
    pixels.reserve(std::size_t{kSquare} * kSquare * 4);
    for (std::uint32_t y = 0; y < kSquare; ++y) {
        for (std::uint32_t x = 0; x < kSquare; ++x) {
            const glm::vec2 fromMiddle =
                glm::abs(glm::vec2{static_cast<float>(x), static_cast<float>(y)} + 0.5F - kHalf);
            const glm::vec2 past = glm::max(fromMiddle - (kHalf - kEdge - kCorner), glm::vec2{0.0F});
            const float cover = std::clamp(kCorner - glm::length(past) + 0.5F, 0.0F, 1.0F);
            pixels.insert(pixels.end(), 3, std::byte{0xFF});
            pixels.push_back(static_cast<std::byte>(std::lround(cover * kOpaque)));
        }
    }
    return renderer.createTexture(cr::TextureDesc{.size = {kSquare, kSquare}, .filter = cr::TextureFilter::kLinear},
                                  pixels);
}

cr::Picture makePicture(const Subject& subject, const Orbit& orbit, glm::uvec2 size) {
    cr::Picture picture{.size = size, .background = kBackground};
    const float width = static_cast<float>(std::max(size.x, 1U));
    const float height = static_cast<float>(std::max(size.y, 1U));
    if (!subject.models.empty()) {
        const float radius = std::max(glm::length(subject.max - subject.min) * 0.5F, 1.0e-4F);
        // The sphere around the box fits in the narrowest of the two angles.
        const float vertical = kFieldOfView * 0.5F;
        const float narrow = std::atan(std::tan(vertical) * std::min(width / height, 1.0F));
        const float distance = radius * kMargin / (std::sin(narrow) * std::max(orbit.zoom, 0.01F));
        const scene::SceneCamera camera{.pivot = (subject.min + subject.max) * 0.5F,
                                        .yaw = orbit.yaw,
                                        .pitch = orbit.pitch,
                                        .distance = distance,
                                        .fieldOfView = kFieldOfView};
        picture.view3D = camera.view3D();
        picture.view3D.projection = cr::Perspective{.fieldOfView = kFieldOfView,
                                                    .nearPlane = std::max(distance - (radius * 1.5F), distance * 0.01F),
                                                    .farPlane = distance + (radius * 1.5F)};
        picture.models = subject.models;
        picture.lights = lightsOf(camera);
        picture.environment.ambient = glm::vec3{0.3F, 0.32F, 0.36F};
        return picture;
    }
    const glm::vec2 area = glm::max(subject.areaMax - subject.areaMin, glm::vec2{1.0e-3F}) * kMargin;
    picture.view = cr::View{.position = (subject.areaMin + subject.areaMax) * 0.5F,
                            .projection = cr::Orthographic{.zoom = std::min(width / area.x, height / area.y) *
                                                                   std::max(orbit.zoom, 0.01F)}};
    picture.sprites = subject.sprites;
    picture.shapes = subject.shapes;
    return picture;
}

}  // namespace aylo::editor::preview
