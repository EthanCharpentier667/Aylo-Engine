/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BuiltinMeshes
*/

#include "BuiltinMeshes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"

namespace aylo::plugins::mesh {
namespace {
using contract::renderer::StaticMeshDesc;

constexpr float kHalf = 0.5F;            ///< Half a side, and the radius of what is round.
constexpr std::uint32_t kSegments = 48;  ///< Around the axis of what is round.
constexpr std::uint32_t kRings = 12;     ///< From the equator to a pole.
constexpr float kTurn = 2.0F * std::numbers::pi_v<float>;

/// @brief One point of the outline a round shape is turned from, from its top to its bottom.
struct Outline {
    float radius;      ///< From the axis.
    float height;      ///< Along the axis.
    glm::vec2 normal;  ///< The surface's direction: away from the axis, then up.
    float v;           ///< Its vertical texture coordinate.
};

/// @brief Adds a vertex to @p mesh, its tangent along the texture's U.
void addVertex(StaticMeshDesc& mesh, const glm::vec3& position, const glm::vec3& normal, const glm::vec2& uv,
               const glm::vec3& tangent) {
    mesh.vertices.push_back({.position = position, .normal = normal, .uv = uv});
    mesh.tangents.emplace_back(tangent, 1.0F);
}

/// @brief Adds a flat square of side 1 around @p centre, facing @p normal, its U along @p right.
void addSquare(StaticMeshDesc& mesh, const glm::vec3& centre, const glm::vec3& normal, const glm::vec3& right) {
    const glm::vec3 up = glm::cross(normal, right);
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const glm::vec2 corner : {glm::vec2{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}}) {
        addVertex(mesh, centre + (right * (corner.x - kHalf)) + (up * (kHalf - corner.y)), normal, corner, right);
    }
    for (const std::uint32_t index : {0U, 3U, 2U, 0U, 2U, 1U}) {
        mesh.indices.push_back(first + index);
    }
}

/// @brief Turns @p outline around the Y axis.
void addTurned(StaticMeshDesc& mesh, std::span<const Outline> outline) {
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const Outline& point : outline) {
        for (std::uint32_t segment = 0; segment <= kSegments; ++segment) {
            const float u = static_cast<float>(segment) / static_cast<float>(kSegments);
            const float sine = std::sin(u * kTurn);
            const float cosine = std::cos(u * kTurn);
            addVertex(mesh, {point.radius * sine, point.height, point.radius * cosine},
                      {point.normal.x * sine, point.normal.y, point.normal.x * cosine}, {u, point.v},
                      {cosine, 0.0F, -sine});
        }
    }
    constexpr std::uint32_t kRow = kSegments + 1;
    for (std::uint32_t ring = 0; ring + 1 < outline.size(); ++ring) {
        for (std::uint32_t segment = 0; segment < kSegments; ++segment) {
            const std::uint32_t above = first + (ring * kRow) + segment;
            const std::uint32_t below = above + kRow;
            if (outline.subspan(ring).front().radius > 0.0F) {  // at a pole, one of the two triangles is flat
                mesh.indices.insert(mesh.indices.end(), {above, below, above + 1});
            }
            if (outline.subspan(ring + 1).front().radius > 0.0F) {
                mesh.indices.insert(mesh.indices.end(), {above + 1, below, below + 1});
            }
        }
    }
}

/// @brief Adds a disc of radius kHalf at @p height, facing up or down.
void addDisc(StaticMeshDesc& mesh, float height, bool isUp) {
    const glm::vec3 normal{0.0F, isUp ? 1.0F : -1.0F, 0.0F};
    const float side = isUp ? 1.0F : -1.0F;
    const auto centre = static_cast<std::uint32_t>(mesh.vertices.size());
    addVertex(mesh, {0.0F, height, 0.0F}, normal, {kHalf, kHalf}, {1.0F, 0.0F, 0.0F});
    for (std::uint32_t segment = 0; segment <= kSegments; ++segment) {
        const float angle = static_cast<float>(segment) / static_cast<float>(kSegments) * kTurn;
        const float x = kHalf * std::sin(angle);
        const float z = kHalf * std::cos(angle);
        addVertex(mesh, {x, height, z}, normal, {kHalf + x, kHalf + (z * side)}, {1.0F, 0.0F, 0.0F});
    }
    for (std::uint32_t segment = 0; segment < kSegments; ++segment) {
        const std::uint32_t rim = centre + 1 + segment;
        mesh.indices.insert(mesh.indices.end(), {centre, isUp ? rim : rim + 1, isUp ? rim + 1 : rim});
    }
}

/// @return A ball of radius kHalf cut at its equator, its halves @p straight apart: a sphere at 0, a capsule above.
StaticMeshDesc makeBall(float straight) {
    std::vector<Outline> outline;
    const float height = 1.0F + straight;
    for (const float half : {1.0F, -1.0F}) {
        for (std::uint32_t ring = 0; ring <= kRings; ++ring) {
            if (straight <= 0.0F && half < 0.0F && ring == 0) {
                continue;  // a sphere has one equator
            }
            const float turned = static_cast<float>(half > 0.0F ? ring : kRings - ring) / static_cast<float>(kRings);
            const float angle = turned * kTurn / 4.0F;  // from the pole to the equator
            const bool isPole = half > 0.0F ? ring == 0 : ring == kRings;
            const glm::vec2 normal{isPole ? 0.0F : std::sin(angle), half * std::cos(angle)};
            const float y = (normal.y * kHalf) + (half * straight * kHalf);
            outline.push_back({.radius = normal.x * kHalf, .height = y, .normal = normal, .v = kHalf - (y / height)});
        }
    }
    StaticMeshDesc mesh;
    addTurned(mesh, outline);
    return mesh;
}

StaticMeshDesc makeCube() {
    StaticMeshDesc mesh;
    constexpr glm::vec3 kX{1.0F, 0.0F, 0.0F};
    constexpr glm::vec3 kY{0.0F, 1.0F, 0.0F};
    constexpr glm::vec3 kZ{0.0F, 0.0F, 1.0F};
    addSquare(mesh, kX * kHalf, kX, -kZ);
    addSquare(mesh, -kX * kHalf, -kX, kZ);
    addSquare(mesh, kY * kHalf, kY, kX);
    addSquare(mesh, -kY * kHalf, -kY, kX);
    addSquare(mesh, kZ * kHalf, kZ, kX);
    addSquare(mesh, -kZ * kHalf, -kZ, -kX);
    return mesh;
}

StaticMeshDesc makePlane() {
    StaticMeshDesc mesh;
    addSquare(mesh, glm::vec3{0.0F}, {0.0F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F});
    return mesh;
}

StaticMeshDesc makeCylinder() {
    StaticMeshDesc mesh;
    constexpr glm::vec2 kOutward{1.0F, 0.0F};
    const std::array side{Outline{.radius = kHalf, .height = kHalf, .normal = kOutward, .v = 0.0F},
                          Outline{.radius = kHalf, .height = -kHalf, .normal = kOutward, .v = 1.0F}};
    addTurned(mesh, side);
    addDisc(mesh, kHalf, true);
    addDisc(mesh, -kHalf, false);
    return mesh;
}

/// @brief A mesh of the engine and what makes it.
struct Builtin {
    std::string_view name;
    StaticMeshDesc (*make)();
};

constexpr std::array kBuiltins{
    Builtin{.name = "@aylo/cube.mesh", .make = &makeCube},
    Builtin{.name = "@aylo/sphere.mesh", .make = [] { return makeBall(0.0F); }},
    Builtin{.name = "@aylo/plane.mesh", .make = &makePlane},
    Builtin{.name = "@aylo/cylinder.mesh", .make = &makeCylinder},
    // A Collider3D capsule by default: radius 0.5, and half a straight part of 0.5.
    Builtin{.name = "@aylo/capsule.mesh", .make = [] { return makeBall(1.0F); }},
};

constexpr auto kNames = [] {
    std::array<std::string_view, kBuiltins.size()> names;
    std::ranges::transform(kBuiltins, names.begin(), &Builtin::name);
    return names;
}();
}  // namespace

std::span<const std::string_view> getBuiltinMeshNames() noexcept { return kNames; }

bool isBuiltinMesh(std::string_view path) noexcept {
    return path.starts_with(kBuiltinMeshPrefix) && path.ends_with(kBuiltinMeshExtension);
}

std::optional<StaticMeshDesc> makeBuiltinMesh(std::string_view name) {
    const std::span<const Builtin> builtins{kBuiltins};
    const auto found = std::ranges::find(builtins, name, &Builtin::name);
    if (found == builtins.end()) {
        return std::nullopt;
    }
    StaticMeshDesc mesh = found->make();
    mesh.parts.push_back({.indexOffset = 0,
                          .indexCount = static_cast<std::uint32_t>(mesh.indices.size()),
                          .doubleSided = found->name == "@aylo/plane.mesh"});
    return mesh;
}

}  // namespace aylo::plugins::mesh
