/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GeometryShapes
*/

#include "plugins/physics/detail/GeometryShapes.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Geometry/IndexedTriangle.h>
#include <Jolt/Math/Float3.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <string_view>
#include <utility>

#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/physics/detail/JoltMath.hpp"
#include "plugins/physics/exceptions/PhysicsExceptions.hpp"

namespace aylo::plugins::physics::detail {
namespace {
/// @brief Samples in a side of a block of a height field (HeightFieldShapeSettings::mBlockSize).
constexpr std::uint32_t kBlockSize = 2;
/// @brief The fewest blocks Jolt accepts in a side of a height field.
constexpr std::uint32_t kMinBlocks = 2;
/// @brief How far the stored heights may be from the given ones, in metres.
constexpr float kHeightError = 0.001F;

/// @return The shape Jolt built for the asset @p path.
/// @throws exceptions::PhysicsException When it refused.
JPH::RefConst<JPH::Shape> unwrap(const JPH::Shape::ShapeResult& result, std::string_view path) {
    if (result.HasError()) {
        throw exceptions::PhysicsException{std::format("'{}': cannot collide with it: {}", path, result.GetError())};
    }
    return result.Get();
}

/// @return The shape of a model's triangles, at the model's size.
JPH::RefConst<JPH::Shape> buildMesh(const ColliderMesh& mesh, std::string_view path) {
    JPH::VertexList vertices;
    vertices.reserve(mesh.vertices.size());
    for (const glm::vec3& vertex : mesh.vertices) {
        vertices.emplace_back(vertex.x, vertex.y, vertex.z);
    }
    JPH::IndexedTriangleList triangles;
    triangles.reserve(mesh.indices.size() / 3);
    for (std::size_t index = 0; index + 2 < mesh.indices.size(); index += 3) {
        triangles.emplace_back(mesh.indices.at(index), mesh.indices.at(index + 1), mesh.indices.at(index + 2));
    }
    const JPH::MeshShapeSettings settings{std::move(vertices), std::move(triangles)};
    if (settings.mIndexedTriangles.empty()) {
        throw exceptions::PhysicsException{std::format("'{}': the model has no triangle to collide with", path)};
    }
    return unwrap(settings.Create(), path);
}

/// @return The shape of a height field that spans @p size, centred like a box.
JPH::RefConst<JPH::Shape> buildHeights(const ColliderHeights& field, const glm::vec3& size, std::string_view path) {
    // Jolt's grids are square, in whole blocks: the samples past the field's own are holes.
    const std::uint32_t longest = std::max({field.columns, field.rows, kMinBlocks * kBlockSize});
    const std::uint32_t side = (longest + kBlockSize - 1) / kBlockSize * kBlockSize;
    JPH::HeightFieldShapeSettings settings;
    settings.mSampleCount = side;
    settings.mBlockSize = kBlockSize;
    settings.mOffset = toJolt(size * -0.5F);
    settings.mScale =
        JPH::Vec3{size.x / static_cast<float>(field.columns - 1), size.y, size.z / static_cast<float>(field.rows - 1)};
    settings.mHeightSamples.resize(static_cast<std::size_t>(side) * side,
                                   JPH::HeightFieldShapeConstants::cNoCollisionValue);
    for (std::size_t row = 0; row < field.rows; ++row) {
        for (std::size_t column = 0; column < field.columns; ++column) {
            settings.mHeightSamples.at((row * side) + column) = field.heights.at((row * field.columns) + column);
        }
    }
    settings.mBitsPerSample = settings.CalculateBitsPerSampleForError(kHeightError / size.y);
    return unwrap(settings.Create(), path);
}

/// @return The entry, once checked that it holds what the collider's shape needs.
/// @throws exceptions::PhysicsException When it does not.
const ColliderAssets::Entry& require(const Collider3D& collider, const ColliderAssets::Entry* geometry) {
    const bool mesh = collider.shape == Shape3DType::kMesh;
    const std::string_view shape = mesh ? "mesh" : "heightfield";
    const std::string_view form = mesh ? "engine.assets.collider" : "engine.assets.heightfield";
    if (geometry == nullptr) {
        throw exceptions::PhysicsException{
            std::format("A Collider3D of shape \"{}\" needs its asset, asked for with {}", shape, form)};
    }
    if (geometry->state == ColliderAssetState::kFailed) {
        throw exceptions::PhysicsException{std::format("Cannot collide with a {}: {}", shape, geometry->error)};
    }
    if (mesh ? geometry->mesh == nullptr : geometry->heights == nullptr) {
        throw exceptions::PhysicsException{std::format("'{}' is not a {}: a Collider3D of shape \"{}\" takes {}",
                                                       geometry->path, mesh ? "model" : "height field", shape, form)};
    }
    return *geometry;
}
}  // namespace

JPH::RefConst<JPH::Shape> GeometryShapes::shapeOf(const Collider3D& collider, const ColliderAssets::Entry* geometry) {
    const ColliderAssets::Entry& entry = require(collider, geometry);
    const glm::vec3& size = collider.size;
    if (!(size.x > 0.0F) || !(size.y > 0.0F) || !(size.z > 0.0F)) {
        throw exceptions::PhysicsException{
            std::format("Collider::size must be positive, got ({}, {}, {})", size.x, size.y, size.z)};
    }
    Built& built = _built[collider.asset];
    if (collider.shape == Shape3DType::kHeightfield) {
        if (built.source != entry.heights || built.size != size) {
            JPH::RefConst<JPH::Shape> shape = buildHeights(*entry.heights, size, entry.path);
            built = Built{.source = entry.heights, .size = size, .shape = std::move(shape)};
        }
        return built.shape;
    }
    if (built.source != entry.mesh) {
        JPH::RefConst<JPH::Shape> shape = buildMesh(*entry.mesh, entry.path);
        built = Built{.source = entry.mesh, .shape = std::move(shape)};
    }
    if (size == glm::vec3{1.0F}) {
        return built.shape;
    }
    return unwrap(JPH::ScaledShapeSettings{built.shape, toJolt(size)}.Create(), entry.path);
}

}  // namespace aylo::plugins::physics::detail
