/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** World3D
*/

#include "World3D.hpp"

#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "backend/raylib/renderer/Convert.hpp"
#include "backend/raylib/renderer/TextureTable.hpp"
#include "backend/raylib/renderer/draw/InstanceRuns.hpp"
#include "backend/raylib/renderer/draw/InstanceShader.hpp"
#include "backend/raylib/renderer/draw/Skin.hpp"
#include "backend/raylib/renderer/draw/SkinShader.hpp"

namespace aylo::backend::raylib::renderer::draw {
namespace {
namespace cr = contract::renderer;

/// @return @p count floats, allocated by raylib, which UnloadMesh() frees.
float* allocateFloats(std::size_t count) {
    return static_cast<float*>(MemAlloc(static_cast<unsigned int>(count * sizeof(float))));
}

/// @return The triangles of @p part as an unindexed raylib mesh, of @p count corners, not uploaded yet.
::Mesh meshOf(const cr::StaticMeshDesc& desc, const cr::StaticMeshPart& part, std::size_t count) {
    ::Mesh mesh{};
    mesh.vertexCount = static_cast<int>(count);
    mesh.triangleCount = static_cast<int>(count / 3);
    mesh.vertices = allocateFloats(count * 3);
    mesh.normals = allocateFloats(count * 3);
    mesh.texcoords = allocateFloats(count * 2);
    const std::span<float> positions{mesh.vertices, count * 3};
    const std::span<float> normals{mesh.normals, count * 3};
    const std::span<float> uvs{mesh.texcoords, count * 2};
    for (std::size_t corner = 0; corner < count; ++corner) {
        const cr::StaticMeshVertex& vertex = desc.vertices.at(desc.indices.at(part.indexOffset + corner));
        const auto at = [corner](const std::span<float> values, std::size_t size) {
            return std::next(values.begin(), static_cast<std::ptrdiff_t>(corner * size));
        };
        std::ranges::copy(std::array{vertex.position.x, vertex.position.y, vertex.position.z}, at(positions, 3));
        std::ranges::copy(std::array{vertex.normal.x, vertex.normal.y, vertex.normal.z}, at(normals, 3));
        std::ranges::copy(std::array{vertex.uv.x, vertex.uv.y}, at(uvs, 2));
    }
    return mesh;
}

/// @return @p matrix as a raylib matrix, whose fields go row by row.
::Matrix toMatrix(const glm::mat4& matrix) {
    static_assert(sizeof(::Matrix) == sizeof(glm::mat4), "raylib's Matrix must be 16 floats");
    return std::bit_cast<::Matrix>(glm::transpose(matrix));
}

/// @return raylib's 1x1 white texture.
::Texture2D whiteTexture() {
    return ::Texture2D{.id = rlGetTextureIdDefault(),
                       .width = 1,
                       .height = 1,
                       .mipmaps = 1,
                       .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}
}  // namespace

World3D::~World3D() {
    if (!IsWindowReady()) {
        return;
    }
    for (const std::optional<Model>& model : _meshes) {
        if (model) {
            release(model->parts);
        }
    }
    if (_material) {
        MemFree(_material->maps);  // the default material's shader and texture are raylib's own
    }
}

World3D::Part World3D::upload(const cr::StaticMeshDesc& desc, const cr::StaticMeshPart& part) {
    const std::size_t count = part.indexCount - (part.indexCount % 3);
    Part uploaded{.mesh = meshOf(desc, part, count), .baseColor = part.baseColor, .texture = part.texture};
    UploadMesh(&uploaded.mesh, false);
    const std::optional<SkinAttributes> skin = skinAttributesOf(desc, part, count);
    if (skin && _skinShader.isAvailable()) {
        uploaded.skin = SkinShader::upload(uploaded.mesh, *skin);
    }
    return uploaded;
}

void World3D::release(const std::vector<Part>& parts) {
    for (const Part& part : parts) {
        if (part.skin) {
            SkinShader::release(*part.skin);
        }
        UnloadMesh(part.mesh);
    }
}

cr::StaticMeshId World3D::create(const cr::StaticMeshDesc& desc) {
    validateMesh(desc);
    std::vector<cr::StaticMeshPart> wanted = desc.parts;
    if (wanted.empty()) {
        wanted.push_back(
            cr::StaticMeshPart{.indexOffset = 0, .indexCount = static_cast<std::uint32_t>(desc.indices.size())});
    }
    Model model{.parts = {}, .bounds = cr::computeBounds(desc), .jointBounds = cr::computeJointBounds(desc)};
    for (const cr::StaticMeshPart& part : wanted) {
        if (part.indexCount < 3) {
            continue;
        }
        model.parts.push_back(upload(desc, part));
    }
    std::uint32_t index = 0;
    if (!_freeSlots.empty()) {
        index = _freeSlots.back();
        _freeSlots.pop_back();
        _meshes.at(index) = std::move(model);
    } else {
        index = static_cast<std::uint32_t>(_meshes.size());
        _meshes.emplace_back(std::move(model));
        _generations.push_back(0);
    }
    return {.index = index, .generation = ++_generations.at(index)};
}

void World3D::destroy(cr::StaticMeshId id) {
    const Model* model = find(id);
    if (model == nullptr) {
        return;
    }
    release(model->parts);
    _meshes.at(id.index).reset();
    ++_generations.at(id.index);
    _freeSlots.push_back(id.index);
}

const World3D::Model* World3D::find(cr::StaticMeshId id) const {
    if (id.generation == 0 || id.index >= _meshes.size() || _generations.at(id.index) != id.generation) {
        return nullptr;
    }
    const std::optional<Model>& model = _meshes.at(id.index);
    return model.has_value() ? &model.value() : nullptr;
}

void World3D::begin() {
    _view.reset();
    _segments.clear();
    _draws.clear();
}

void World3D::setView(const cr::View3D& view, glm::vec2 viewSize, glm::uvec2 framebuffer) {
    _view.emplace(view, viewSize, framebuffer);
}

void World3D::add(const cr::Lines3D& lines) {
    for (std::size_t index = 0; index + 1 < lines.points.size(); index += 2) {
        _segments.push_back(Segment{.from = glm::vec3{lines.world * glm::vec4{lines.points.at(index), 1.0F}},
                                    .to = glm::vec3{lines.world * glm::vec4{lines.points.at(index + 1), 1.0F}},
                                    .color = lines.color});
    }
}

void World3D::add(const cr::StaticMeshDraw& draw) { _draws.push_back(draw); }

void World3D::drawMeshes(const TextureTable& textures) {
    if (!_view) {
        return;
    }
    const cr::Frustum3D frustum{_view->getViewProjection()};
    std::span<const cr::StaticMeshDraw> left{_draws};
    while (!left.empty()) {
        const std::span<const cr::StaticMeshDraw> run = left.first(instanceRunOf(left));
        left = left.subspan(run.size());
        const Model* model = find(run.front().mesh);
        if (model == nullptr) {
            continue;
        }
        placeSeen(*model, run, frustum);
        if (!_transforms.empty()) {
            drawPlaced(*model, run.front(), textures);
        }
    }
}

void World3D::placeSeen(const Model& model, std::span<const cr::StaticMeshDraw> run, const cr::Frustum3D& frustum) {
    _transforms.clear();
    for (const cr::StaticMeshDraw& draw : run) {
        if (frustum.sees(draw.joints.empty() || model.jointBounds.empty()
                             ? cr::placeBounds(model.bounds, draw.world)
                             : cr::placeBounds(model.jointBounds, draw.joints, draw.world))) {
            _transforms.push_back(toMatrix(draw.world));
        }
    }
}

void World3D::drawPlaced(const Model& model, const cr::StaticMeshDraw& draw, const TextureTable& textures) {
    if (!_material) {
        _material = LoadMaterialDefault();
    }
    ::MaterialMap& diffuse = _material->maps[MATERIAL_MAP_DIFFUSE];  // NOLINT(*-pro-bounds-pointer-arithmetic)
    const bool instanced = _transforms.size() > 1 && _instanceShader.isAvailable();
    const bool posed = !draw.joints.empty();
    if (posed && _skinShader.isAvailable()) {
        _skinShader.setJoints(draw.joints);
    }
    for (const Part& part : model.parts) {
        const ::Texture2D* texture = textures.find(part.texture);
        diffuse.texture = texture != nullptr ? *texture : whiteTexture();
        diffuse.color = toColor(part.baseColor * draw.color);
        if (instanced) {
            DrawMeshInstanced(part.mesh, _instanceShader.instancing(*_material), _transforms.data(),
                              static_cast<int>(_transforms.size()));
            continue;
        }
        const ::Material material = part.skin && posed ? _skinShader.skinning(*_material) : *_material;
        for (const ::Matrix& transform : _transforms) {
            DrawMesh(part.mesh, material, transform);
        }
    }
}

void World3D::draw(const TextureTable& textures, glm::uvec2 framebuffer) {
    if (!_view || (_segments.empty() && _draws.empty())) {
        _segments.clear();
        _draws.clear();
        return;
    }
    const cr::Viewport& viewport = _view->getViewport();
    rlDrawRenderBatchActive();
    rlViewport(static_cast<int>(viewport.position.x),
               static_cast<int>(static_cast<float>(framebuffer.y) - viewport.position.y - viewport.size.y),
               static_cast<int>(viewport.size.x), static_cast<int>(viewport.size.y));
    rlMatrixMode(RL_PROJECTION);
    rlPushMatrix();
    rlLoadIdentity();
    rlMultMatrixf(glm::value_ptr(_view->getOpenGLProjection()));
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlMultMatrixf(glm::value_ptr(_view->getViewMatrix()));
    rlEnableDepthTest();
    rlDisableBackfaceCulling();  // as the Vulkan renderer: both faces of every triangle

    drawMeshes(textures);
    for (const Segment& segment : _segments) {
        DrawLine3D(::Vector3{.x = segment.from.x, .y = segment.from.y, .z = segment.from.z},
                   ::Vector3{.x = segment.to.x, .y = segment.to.y, .z = segment.to.z}, toColor(segment.color));
    }

    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlDisableDepthTest();
    rlMatrixMode(RL_PROJECTION);
    rlPopMatrix();
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlViewport(0, 0, static_cast<int>(framebuffer.x), static_cast<int>(framebuffer.y));
    _segments.clear();
    _draws.clear();
}

}  // namespace aylo::backend::raylib::renderer::draw
